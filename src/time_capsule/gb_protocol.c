#include "global.h"
#include "config/time_capsule.h"
#include "time_capsule.h"
#include "time_capsule/gb_protocol.h"
#include "time_capsule/gb_link.h"
#include "time_capsule/gb_convert.h"
#include "link.h"
#include "trade.h"
#include "pokemon.h"
#include "time_capsule/tc_log.h"

// Gen I/II link state machine.
//
// The Gen II side is a direct port of the generic protocol of
// Pokemon-Gen3-to-Gen-X (source/communicator.c):
//
//   process_data_arrived_gen2() -> check_if_continue() / communicate_buffer()
//
// with the master tables (the GBA drives the clock, so it is the "master"
// entity of that code):
//
//   enter room:  send 0x01 0x61 0xD1 0x00
//                recv 0x61 0xD1 0x00 0x00
//   start trade: send 0x75 0x75 0x76 0xFE 0xFE
//                recv 0x75 0x00 0xFD 0xFE 0xFE
//
// The important part is when 0x76 is presented.  pokecrystal's
// CheckLinkTimeout_Gen2 first sends action 5 (0x75) and waits for the other
// side's 0x75.  It then sends action 6 (0x76) and waits for the other side's
// 0x76 *reading the byte of the previous exchange*, because the GB is the
// external clock slave.  The master table therefore starts sending 0x76 as
// soon as it has seen the GB's 0x00 acknowledgement of action 5 (sends[2]),
// not when it sees the GB's 0x76.  Doing the latter loses the race against
// CheckLinkTimeout_Gen2 and Crystal reports "Too much time has elapsed.".
//
// After 0xFD (the GB's block preamble) the protocol waits for two 0xFE and
// then enters START_TRADE_SYN; the master initialises the transfer state and
// communicate_buffer() streams the three (or four, for the Trade Center)
// blocks with the reference chunk sizes, generating the 0xFD preamble of each
// chunk itself.  The GB's Serial_ExchangeBytes()/ExchangeBytes() skip those
// preamble bytes and tolerate the leading shift (see the union comment at
// wLinkReceivedPartyData in pokecrystal's ram/wram.asm).
//
// The Gen I path is kept from the previous implementation.  Gen I never runs
// the 0x75/0x76 exchange: after the 0x60/0xD4 handshake the GB sends the
// 0xFD preamble of the RNG block and the block is exchanged directly.

enum
{
    GB_STATE_IDLE = 0,
    GB_STATE_CONNECT,
    GB_STATE_GEN1_SYNC,
    GB_STATE_GEN1_ROOM_WAIT,
    GB_STATE_GEN2,
    GB_STATE_BULK, // Gen I block exchange
    GB_STATE_EXIT,
    GB_STATE_ERROR,
    GB_STATE_DONE,
};

// Port of enum START_TRADE_STATE (communicator.h).
enum
{
    TC_START_UNK = 0,
    TC_START_ENT,
    TC_START_WAI,
    TC_START_STA,
    TC_START_SYN,
    TC_START_PAR,
    TC_START_DON,
};

// Port of enum TRADING_STATE, reduced to the states the GB trade menu uses.
enum
{
    TC_TRADE_NO_INFO = 0,
    TC_TRADE_HAVE_OFFER,
    TC_TRADE_HAVE_ACCEPT,
    TC_TRADE_WAIT_ACK,
    TC_TRADE_WAIT_CONFIRM,
    TC_TRADE_LOCAL_CANCEL, // the GBA player chose Cancel trade? YES
    TC_TRADE_POST_CANCEL,  // both canceled: hold 0xF until Crystal finishes the exchange
    TC_TRADE_HAVE_SUCCESS,
};

// Gen I/II byte time: 8192 bps -> ~0.98 ms -> ~12 scanlines at 59.7 Hz.
// Pokemon-Gen3-to-Gen-X uses a VCOUNT wait of 900 us (~12 lines); this is the
// same effective byte rate.
#define GB_LINK_PACE_LINES    12
// Give up on this frame if the GB has not clocked back within this window;
// the transfer stays pending and is retried on the next frame.
#define GB_LINK_REPLY_LINES   10
// Keep the same 12-line byte slot the reference master uses.  The master does
// not wait for the GB to arm before clocking: just like LinkSPI with wait mode
// disabled in Poke_Transporter_GB and timed_sio_normal_master in
// Pokemon-Gen3-to-Gen-X, every slot starts a transfer.  An unarmed GB simply
// answers SERIAL_NO_DATA_BYTE (0xFE), which the protocol ignores and retries
// with the same outgoing byte on the next slot.  Waiting for SI to go low made
// the GBA miss the short windows where Crystal arms SB and stretched every
// byte to ~5 frames.
// 228 scanlines per frame.  Six exchanges at 12 lines each use 72 lines and
// leave 156 lines for the rest of the game loop.  The previous 14-exchange
// burst took 168 lines (74% of the frame) and made the main loop miss VBlanks
// whenever game logic took more than the remaining 60 lines, slowing every
// animation and the save down against Crystal's fixed handshake timeouts.
#define GB_LINK_BYTES_FRAME   6

#define GB_LINK_ALIVE_TIMEOUT      3600 // 60 seconds, only while streaming data
// A GB game that walked out of the trade room resets its serial connection:
// it stops arming external-clock transfers and stops completing our SIO
// slots.  Require a sustained period with no evidence of a live peer before
// treating it as gone (map transitions can briefly disable the GB's serial
// IRQ).  The arming probe is only used while waiting for the GB player, and
// has extra margin because the arming window is brief.
#define GB_NO_REPLY_LEFT_FRAMES    90
#define GB_NO_ARMED_LEFT_FRAMES    240
// After both games send the cancel byte, keep presenting it until Crystal's
// receive/acknowledge frames are over (its 0x00 acknowledge frames signal
// that).  This bounds a peer that never acknowledges.
#define GB_POST_CANCEL_RESET_FRAMES 60
// In slave role the GB master clocks only while it is inside a link routine;
// between exchanges it is silent (browsing its menu, walking in the room).
// Crystal's WaitForOtherPlayerToExit emits one externally clocked 0x00 before
// stopping the clock, so confirm that byte is not followed by the 0x75 of a
// new console exchange.  Right after a cancel reset/room return the trailing
// 0x00 acknowledge frames are still in flight, so ignore them for a short
// grace window.  The silent timers are the fallback for a powered-off console
// or an unplugged cable, where no byte arrives at all.
#define GB_SLAVE_LEAVE_CONFIRM_FRAMES 6
// Crystal's ExitLinkCommunications clears the trade menu (including a 24-frame
// palette rotation) before sending its final 0x00, so the window has to cover
// the whole cleanup as well as the remaining acknowledge frames.
#define GB_SLAVE_ROOM_GRACE_FRAMES    120 // ~2 s
// Fallback only: the bridge delivers an out-of-band 0xFF completion when the
// GB core resets/detaches (handled in GbProtocol_OnSlaveByte()).  On real
// hardware a powered-off console / cable pull produces no byte at all, so
// these timers still bound the idle wait generously (2 minutes).
#define GB_SLAVE_ROOM_SILENT_FRAMES   7200
#define GB_SLAVE_MENU_SILENT_FRAMES   7200
// Out-of-band slave completion sent by the GBA GBLink driver when the GB side
// resets or detaches while an external-clock transfer is armed.  0xFF is not
// a valid trade-menu/room-wait byte (it remains ordinary payload during PAR).
#define GB_SLAVE_DETACH_BYTE          0xFF

#define GB_BULK_TIMEOUT       3600
#define GB_SUCCESS_TIMEOUT    3600
// If Crystal never completes the post-trade re-exchange handshake/block
// (for example it showed "Too much time has elapsed" and left the link), the
// GBA must not stay forever on "Communication standby" in the trade menu.
#define GB_REEXCHANGE_TIMEOUT 3600
// Crystal waits up to ~50 frames in its "WAITING..!" prompt before it starts
// WaitLinkTransfer, then runs 10 receive and 10 acknowledge frames.  Keep the
// exit exchange alive while the peer is still exchanging bytes, and only tear
// the link down after it has been quiet for a few frames.  GB_EXIT_TIMEOUT is
// the hard cap for a peer that has gone silent or keeps probing forever.
#define GB_EXIT_TIMEOUT       180
#define GB_EXIT_IDLE_FRAMES_GEN2 8
#define GB_EXIT_IDLE_FRAMES_GEN1 4
// Crystal's success WaitLinkTransfer does ten receive frames and ten
// acknowledge frames after it detects our byte.  Keep presenting the success
// byte for that long before starting the next CheckLinkTimeout, otherwise a
// 0x75 can overwrite its wOtherPlayerLinkAction (important for Mew/Celebi).
#define GB_SUCCESS_HOLD_FRAMES 20
// Non-0xFE bytes Crystal may send while it is still acknowledging the
// selection.  24 covers ten receive + ten acknowledge frames plus margin.
#define GB_SELECT_ACK_TIMEOUT 24
// Frames the error state stays on screen before shutting the link down.
#define GB_ERROR_DISPLAY_FRAMES 30

// Live role negotiation: listen briefly for an externally clocked transfer
// (GB already acting as master).  A real GB master clock arrives after its
// own frame cadence, whereas the legacy mGBA bridge (before the GB-master
// bridge path) auto-completes an external-clock START in ~512 cycles; waiting
// the settle window filters that fake completion out and falls back to the
// historical master role without breaking the working master flow.
#define GB_ROLE_NEGOTIATE_FRAMES       12
#define GB_ROLE_NEGOTIATE_SETTLE_LINES 2

// ---------------------------------------------------------------------------
// Faithful Gen II protocol constants and tables.
// ---------------------------------------------------------------------------

// communicator.h
#define SEND_NO_INFO            0xFE
#define SYNCHRONIZE_BYTE        0xFD
#define SEND_0_INFO             0x00
#define START_TRADE_BYTE_GEN2   0x75
#define END_TRADE_BYTE_GEN2     0x7F
#define GEN2_TRADE_OFFER_START  0x70
#define CANCEL_VALUE            0x0F
#define DECLINE_VALUE           0x01
#define ACCEPT_VALUE            0x02

#define MIN_WAIT_FOR_SYN        3
#define MAX_WAIT_FOR_SYN        30

#define TC_MAX_CHUNKS           3
// 10 (RNG) + 444 (party) + 587 (patch list + mail) for the Gen II Trade
// Center.  The Colosseum has no mail (197) and Gen I has a smaller party.
#define TC_OUT_SIZE             (GB_RN_RANDOM_SIZE + GB_PARTY_DATA_GEN2 + GB_PATCH_DATA_SIZE + GB_MAIL_BLOCK_SIZE)

static EWRAM_DATA u8 sState;
static EWRAM_DATA u8 sGen;
static EWRAM_DATA u8 sRoom;
static EWRAM_DATA u8 sRole;
static EWRAM_DATA bool8 sRoleNegotiationArmed;
static EWRAM_DATA u8 sRoleNegotiationFrames;
static EWRAM_DATA u8 sResult;
static EWRAM_DATA bool8 sActive;
static EWRAM_DATA bool8 sFinished;
static EWRAM_DATA bool8 sPartyReady;
static EWRAM_DATA bool8 sPartyCheckPending;
static EWRAM_DATA bool8 sPendingEstablishesLink;
static EWRAM_DATA bool8 sLinkEstablished;
static EWRAM_DATA bool8 sPostTradeReexchange;
static EWRAM_DATA bool8 sPeerExited;
static EWRAM_DATA u16 sNoDataFrames;
static EWRAM_DATA u16 sNoReplyFrames;
static EWRAM_DATA u16 sNoArmedFrames;
static EWRAM_DATA u16 sFrameCounter;

// Full wire block (with preambles) built by the converter, and the block
// reassembled from the received payload for the parser.
static EWRAM_DATA u8 sBlock[GB_BLOCK_TRADE_GEN2];
static EWRAM_DATA u8 sBulk[GB_BLOCK_TRADE_GEN2];

// Port of the reference's communication buffers.  The preamble bytes are not
// stored here: communicate_buffer() generates them while synchronising, and
// the converter gets them back when the block is reassembled.
static EWRAM_DATA u8 sOut[TC_OUT_SIZE];
static EWRAM_DATA u8 sIn[TC_OUT_SIZE];
static EWRAM_DATA u16 sSizes[TC_MAX_CHUNKS];
static EWRAM_DATA u16 sSizesIndex;
static EWRAM_DATA u16 sBasePos;
static EWRAM_DATA u16 sBufferCounter;    // also check_if_continue's index
static EWRAM_DATA u16 sBufferCounterOut;
static EWRAM_DATA u8 sSynTransmitted;
static EWRAM_DATA u8 sSynRequired;
static EWRAM_DATA bool8 sHasTransmittedSyn;
// Slave clock offset: in the reference communicator.c the slave's last chunk
// completes one byte earlier than the master's.  Set when the first non-SYN
// byte arrives after synchronisation (and cleared only by the stall recovery
// or a fresh transfer), exactly like base_pos_out in communicator.c.
static EWRAM_DATA u16 sBasePosOut;

// Start-trade tables from communicator.c.  Index 1 (master) is the default and
// keeps EonEmerald compatible with existing master sessions; index 0 (slave)
// is selected when the link negotiation makes EonEmerald the clock slave.
// The room byte is filled in by TcApplyRoleTables().
static EWRAM_DATA u8 sEnterSend[4];
static EWRAM_DATA u8 sEnterRecv[4];
static EWRAM_DATA u8 sStartSend[5];
static EWRAM_DATA u8 sStartRecv[5];

static EWRAM_DATA u8 sStartState;
static EWRAM_DATA u8 sTxByte;

// Gen I block emitter/receiver.
static EWRAM_DATA bool8 sSendSynced;
static EWRAM_DATA u8 sSendChunk;
static EWRAM_DATA u16 sSendPos;
static EWRAM_DATA u16 sSendSize;
static EWRAM_DATA u16 sSendOffset;
static EWRAM_DATA bool8 sBulkStarted;
static EWRAM_DATA u8 sRecvChunk;
static EWRAM_DATA u16 sChunkPos;
static EWRAM_DATA u16 sChunkPayload;
static EWRAM_DATA bool8 sChunkSynced;
static EWRAM_DATA u16 sBulkCount;

// Trade menu (port of get_offer/get_accept/get_success).
static EWRAM_DATA u8 sTradingState;
// Each phase owns its own output value.  They are never shared: the party
// slot used during the selection must not be visible as a confirmation
// answer (0x70 is a valid slot and also a valid "accept" to Crystal).
static EWRAM_DATA u8 sSelectionOut;   // our party slot during selection
static EWRAM_DATA u8 sConfirmOut;     // ACCEPT_VALUE / DECLINE_VALUE
static EWRAM_DATA bool8 sConfirmOutValid;
static EWRAM_DATA bool8 sReceivedOnce;
static EWRAM_DATA bool8 sPeerCancelPending; // reported to the menu, not consumed yet
static EWRAM_DATA bool8 sIgnorePeerCancel;  // leftover 0xF while Crystal finishes a cancel exchange
static EWRAM_DATA bool8 sCancelAckSeen;     // partner sent the 0x00 cancel acknowledge
static EWRAM_DATA bool8 sLocalCancelPeerSeen; // peer 0xF seen after our cancel request
static EWRAM_DATA u16 sPostCancelFrames;
static EWRAM_DATA bool8 sWaitingAtSeat;
static EWRAM_DATA bool8 sTradeMenuActive;
static EWRAM_DATA u16 sMenuSilentFrames;
static EWRAM_DATA bool8 sGotDataFrame;
// Slave (GB master) liveness: the main loop sees the externally clocked bytes
// through these fields, updated by the serial IRQ and read with the IRQ locked.
static EWRAM_DATA volatile bool8 sSlaveClockedFrame;
static EWRAM_DATA u16 sSlaveIdleFrames;
static EWRAM_DATA u16 sSlaveRoomGraceFrames;
static EWRAM_DATA bool8 sSlaveLeaveCandidate;
static EWRAM_DATA u16 sSlaveLeaveFrames;
static EWRAM_DATA u8 sLastPeerAction;
static EWRAM_DATA u16 sTradeCmd;
static EWRAM_DATA u16 sTradeArg;
static EWRAM_DATA bool8 sHasTradeCmd;
// The selection exchange has to finish before we may present an accept:
// Crystal records the last 0x7X byte it reads there as our party slot.
static EWRAM_DATA bool8 sAcceptPending;
// Crystal may confirm before the GBA player does; remember it, because the
// GB stops repeating 0x72 as soon as its own confirmation exchange ends.
static EWRAM_DATA bool8 sPeerConfirmed;
static EWRAM_DATA u8 sAckWaitFrames;
// Keep the selection offer on the wire for one more full frame after it has
// been detected.  Crystal's main loop samples hSerialReceive once per frame;
// the detection itself only proves that its offer arrived, not that it has
// already sampled ours.
static EWRAM_DATA u8 sSelectionHoldFrames;

static void TcClearConfirmOut(void)
{
    sConfirmOut = DECLINE_VALUE;
    sConfirmOutValid = FALSE;
}

static void TcSetConfirmOut(u8 value)
{
    sConfirmOut = value;
    sConfirmOutValid = TRUE;
}

static EWRAM_DATA u8 sSuccessValue; // anti-cloning nybble, not the full byte
static EWRAM_DATA bool8 sSuccessPrepared;
static EWRAM_DATA bool8 sSuccessDone;
static EWRAM_DATA u8 sSuccessHoldFrames;
static EWRAM_DATA bool8 sReexchangeStarted;
// When the 0x75 that starts the next CheckLinkTimeout arrives while the
// success phase was still active, Crystal's previous 0x00 acknowledge may
// still be in flight.  Require two action-5 bytes before accepting the 0x00
// that advances the start table to 0x76.
static EWRAM_DATA u8 sStartReexchangeGuard;
static EWRAM_DATA u16 sSuccessWaitFrames;
static EWRAM_DATA u8 sExitValue;
static EWRAM_DATA bool8 sExitHoldStarted;
static EWRAM_DATA bool8 sExitPeerActive;
static EWRAM_DATA u8 sExitIdleFrames;

static void SetError(u8 error);
static void MarkPeerLeft(void);
static void TcResetForNextExchange(void);
static void BeginExit(u8 exitValue);
static void FinishExit(void);
static bool8 TcParseReceivedBlock(void);
static void TcComputeSuccessValue(void);
static void ProcessByteInner(u8 byte);

static bool8 TcIsSlave(void)
{
    return sRole == TIME_CAPSULE_ROLE_SLAVE;
}

static void TcLockSlaveLink(void)
{
    if (TcIsSlave() && sActive)
        GbLink_LockSlaveIrq();
}

static void TcUnlockSlaveLink(void)
{
    if (TcIsSlave() && sActive)
        GbLink_UnlockSlaveIrq();
}

// Port of the role-dependent tables in communicator.c:
//   gen2_start_trade_enter_room / _next
//   gen2_start_trade_start_trade_procedure / _next
// The slave starts replying with 0x02 when it sees the master's 0x01 probe,
// expects 0x01 in its enter table and shifts the 0x76 start handshake by one
// byte.  Master behaviour is identical to the tables used before roles were
// introduced.
static void TcApplyRoleTables(void)
{
    u8 roomByte = 0xD0 | sRoom;

    if (TcIsSlave())
    {
        sEnterSend[0] = 0x02;
        sEnterSend[1] = 0x61;
        sEnterSend[2] = roomByte;
        sEnterSend[3] = 0x00;
        sEnterRecv[0] = 0x01;
        sEnterRecv[1] = 0x61;
        sEnterRecv[2] = roomByte;
        sEnterRecv[3] = 0x00;

        sStartSend[0] = START_TRADE_BYTE_GEN2;
        sStartSend[1] = START_TRADE_BYTE_GEN2;
        sStartSend[2] = 0x00;
        sStartSend[3] = 0x76;
        sStartSend[4] = 0x76;
        sStartRecv[0] = START_TRADE_BYTE_GEN2;
        sStartRecv[1] = START_TRADE_BYTE_GEN2;
        sStartRecv[2] = 0x76;
        sStartRecv[3] = 0x76;
        sStartRecv[4] = 0x76;
    }
    else
    {
        sEnterSend[0] = 0x01;
        sEnterSend[1] = 0x61;
        sEnterSend[2] = roomByte;
        sEnterSend[3] = 0x00;
        sEnterRecv[0] = 0x61;
        sEnterRecv[1] = roomByte;
        sEnterRecv[2] = 0x00;
        sEnterRecv[3] = 0x00;

        sStartSend[0] = START_TRADE_BYTE_GEN2;
        sStartSend[1] = START_TRADE_BYTE_GEN2;
        sStartSend[2] = 0x76;
        sStartSend[3] = SEND_NO_INFO;
        sStartSend[4] = SEND_NO_INFO;
        sStartRecv[0] = START_TRADE_BYTE_GEN2;
        sStartRecv[1] = 0x00;
        sStartRecv[2] = SYNCHRONIZE_BYTE;
        sStartRecv[3] = SEND_NO_INFO;
        sStartRecv[4] = SEND_NO_INFO;
    }
}

#if TIME_CAPSULE_DEBUG_LOG
static void TcFormatBytes(char *dst, const u8 *bytes, u8 count)
{
    static const char sHex[] = "0123456789ABCDEF";
    u8 i;

    for (i = 0; i < count; i++)
    {
        *dst++ = sHex[bytes[i] >> 4];
        *dst++ = sHex[bytes[i] & 0xF];
        *dst++ = ' ';
    }
    *dst = '\0';
}
#endif

static u8 TradeBase(void)
{
    return (sGen == TIME_CAPSULE_GEN_1) ? 0x60 : 0x70;
}

// Single source of truth for the byte the GBA presents in each trade-menu
// phase.  Keeping this derived from the phase (instead of reusing one
// "trade offer" variable) is what prevents the selection slot from being
// sent as a confirmation answer: 0x70 means "first Pokémon" while selecting
// and "accept" while confirming.
static u8 TcTradeTxByte(void)
{
    u8 base = TradeBase();

    if (sState == GB_STATE_EXIT)
        return sExitValue;

    switch (sTradingState)
    {
    case TC_TRADE_HAVE_OFFER:
        return base + sSelectionOut;
    case TC_TRADE_LOCAL_CANCEL:
    case TC_TRADE_POST_CANCEL:
        return base + CANCEL_VALUE;
    case TC_TRADE_WAIT_ACK:
        return SEND_NO_INFO;
    case TC_TRADE_WAIT_CONFIRM:
    case TC_TRADE_HAVE_ACCEPT:
        return sConfirmOutValid ? base + sConfirmOut : SEND_NO_INFO;
    case TC_TRADE_HAVE_SUCCESS:
        return base | sSuccessValue;
    default:
        return SEND_NO_INFO;
    }
}

// Executable version of the receive table in the research document.  A byte
// is only interpreted by the phase that owns it; anything else is ignored.
static bool8 TcPhaseAccepts(u8 data)
{
    u8 base = TradeBase();

    switch (sTradingState)
    {
    case TC_TRADE_HAVE_OFFER:
    case TC_TRADE_LOCAL_CANCEL:
    case TC_TRADE_POST_CANCEL:
        return (data >= base && data < base + GB_PARTY_SIZE)
            || data == base + CANCEL_VALUE;
    case TC_TRADE_WAIT_ACK:
        return data == 0x00;
    case TC_TRADE_WAIT_CONFIRM:
    case TC_TRADE_HAVE_ACCEPT:
        return data == base + DECLINE_VALUE || data == base + ACCEPT_VALUE;
    case TC_TRADE_HAVE_SUCCESS:
        return (data & 0xF0) == (base & 0xF0);
    default:
        return FALSE;
    }
}

// The wire byte must follow the trade phase on every transfer, not only when
// a non-0xFE byte arrives.  Otherwise a phase change with no further input
// leaves the previous phase's byte on the wire: Crystal's confirmation
// WaitLinkTransfer reads the last received byte and would accept a stale
// selection slot (0x70..0x75) as its answer.
static void TcRefreshTradeTxByte(void)
{
    u8 base = TradeBase();

    if (sState == GB_STATE_EXIT)
    {
        sTxByte = sExitValue;
        return;
    }

    if (sState != GB_STATE_GEN2 || sStartState != TC_START_DON)
        return;

    if (sSelectionHoldFrames
     && (sTradingState == TC_TRADE_HAVE_OFFER
      || sTradingState == TC_TRADE_WAIT_ACK))
    {
        sTxByte = base + sSelectionOut;
        return;
    }

    if (sTradingState == TC_TRADE_HAVE_OFFER
     && sSynTransmitted < MIN_WAIT_FOR_SYN)
        sTxByte = SEND_NO_INFO;
    else
        sTxByte = TcTradeTxByte();
}


// Any 0xD0..0xDF byte is a room-sync byte (Link_EnsureSync): the GB only
// checks the high nibble, and it uses 0xD0 for the Time Capsule room and 0xD4
// in EnterTimeCapsule.  Accepting the whole range keeps its sync loop alive
// without weakening the 0xD1/0xD2 room check for the trade rooms.
static bool8 IsRoomSyncByte(u8 data)
{
    return (data & 0xF0) == 0xD0;
}

static u16 PartyDataSize(void)
{
    return (sGen == TIME_CAPSULE_GEN_1) ? GB_PARTY_DATA_GEN1 : GB_PARTY_DATA_GEN2;
}

// ---------------------------------------------------------------------------
// Payload <-> wire block conversion
// ---------------------------------------------------------------------------

static void TcSetSizes(void)
{
    sSizes[0] = GB_RN_RANDOM_SIZE;
    sSizes[1] = PartyDataSize();
    sSizes[2] = GB_PATCH_DATA_SIZE;
    if (sGen == TIME_CAPSULE_GEN_2 && sRoom == TIME_CAPSULE_ROOM_TRADE)
        sSizes[2] += GB_MAIL_BLOCK_SIZE;
}

// The converter builds the complete wire block (preambles included).  The
// reference protocol only streams the payload of each chunk and generates the
// preambles itself, so copy the payloads out of the block.
static bool8 TcBuildOutBuffer(void)
{
    u16 partySize = PartyDataSize();
    u16 partyOffset = GB_RN_BLOCK_SIZE + GB_PARTY_PREAMBLE_SIZE;
    u16 patchOffset = partyOffset + partySize + GB_PATCH_PREAMBLE_SIZE;

    // BuildTradeBlock validates the party before touching the destination, so
    // a failure leaves the previous block/out buffer intact for re-exchanges.
        if (GbConvert_BuildTradeBlock(sGen, sRoom, sBlock) == 0)
        {
            TC_LOGI("BUILD FAIL gen=%u room=%u", sGen, sRoom);
            return FALSE;
        }

    memcpy(sOut, sBlock + GB_RN_PREAMBLE_SIZE, GB_RN_RANDOM_SIZE);
    memcpy(sOut + GB_RN_RANDOM_SIZE, sBlock + partyOffset, partySize);
    memcpy(sOut + GB_RN_RANDOM_SIZE + partySize, sBlock + patchOffset, sSizes[2]);
    TC_LOGI("BUILD OK gen=%u room=%u party=%u", sGen, sRoom, partySize);
    return TRUE;
}

// Reassemble the wire layout the converter's parser expects.  The GB games
// skip leading control bytes (see Link_FindFirstNonControlCharacter_SkipZero
// and the wLinkReceivedPartyData union), so the preambles are not part of the
// received payload; put them back here.
static bool8 TcParseReceivedBlock(void)
{
    u16 partySize = PartyDataSize();
    u16 partyOffset = GB_RN_BLOCK_SIZE + GB_PARTY_PREAMBLE_SIZE;
    u16 patchOffset = partyOffset + partySize;
    u16 mailOffset = patchOffset + GB_PATCH_LIST_SIZE;
    u16 size = mailOffset;
    bool8 ok;

    memset(sBulk, 0, sizeof(sBulk));
    memset(sBulk, SYNCHRONIZE_BYTE, GB_RN_PREAMBLE_SIZE);
    memcpy(sBulk + GB_RN_PREAMBLE_SIZE, sIn, GB_RN_RANDOM_SIZE);

    memset(sBulk + GB_RN_BLOCK_SIZE, SYNCHRONIZE_BYTE, GB_PARTY_PREAMBLE_SIZE);
    memcpy(sBulk + partyOffset, sIn + GB_RN_RANDOM_SIZE, partySize);

    memset(sBulk + patchOffset, SYNCHRONIZE_BYTE, GB_PATCH_PREAMBLE_SIZE);
    memcpy(sBulk + patchOffset + GB_PATCH_PREAMBLE_SIZE,
           sIn + GB_RN_RANDOM_SIZE + partySize, GB_PATCH_DATA_SIZE);

    if (sGen == TIME_CAPSULE_GEN_2 && sRoom == TIME_CAPSULE_ROOM_TRADE)
    {
        memcpy(sBulk + mailOffset,
               sIn + GB_RN_RANDOM_SIZE + partySize + GB_PATCH_DATA_SIZE,
               GB_MAIL_BLOCK_SIZE);
        size += GB_MAIL_BLOCK_SIZE;
    }

    ok = GbConvert_ParseTradeBlock(sGen, sRoom, sBulk, size);

#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC bulk: parse=%u size=%u", ok, size);
#endif

    if (!ok)
    {
        SetError(TIME_CAPSULE_ERR_SPECIES);
        return FALSE;
    }

    sTxByte = SEND_NO_INFO;
    sPartyReady = TRUE;
    sPostTradeReexchange = FALSE;
    sResult = TIME_CAPSULE_OK;
    sTradingState = TC_TRADE_NO_INFO;
    sReceivedOnce = FALSE;
    sPeerCancelPending = FALSE;
    sIgnorePeerCancel = FALSE;
    sCancelAckSeen = FALSE;
    sPostCancelFrames = 0;
    sLastPeerAction = 0xFF;
    sAcceptPending = FALSE;
    sPeerConfirmed = FALSE;
    sSelectionHoldFrames = 0;
    sSynTransmitted = 0;

#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC bulk: ready");
#endif

    return TRUE;
}

// ---------------------------------------------------------------------------
// Port of communicator.c
// ---------------------------------------------------------------------------

static void TcResetTransferBetweenSync(void)
{
    sHasTransmittedSyn = FALSE;
    // The first chunk keeps the reference's three-byte minimum: the start
    // table and the START_TRADE_SYN state already consume the first two FD
    // bytes of Crystal's RN preamble.  The party chunk uses its real six-byte
    // preamble, so an idle 0x00 after a partial preamble cannot start the
    // next chunk early.  The patch chunk keeps the reference's three bytes.
    sSynTransmitted = 0;
    if (sSizesIndex == 0)
        sSynRequired = MIN_WAIT_FOR_SYN;
    else if (sSizesIndex == 1)
        sSynRequired = GB_PARTY_PREAMBLE_SIZE;
    else
        sSynRequired = GB_PATCH_PREAMBLE_SIZE;
    sBufferCounter = 0;
    sBufferCounterOut = 0;
}

static void TcInitTransferData(void)
{
    sBasePos = 0;
    sBasePosOut = 0;
    sSizesIndex = 0;
    TcResetTransferBetweenSync();
    sStartState = TC_START_PAR;
    sNoDataFrames = 0;
}

static u8 TcCheckIfContinue(u8 data, const u8 *sends, const u8 *recvs,
                            u16 size, u8 newState, u8 newSend, u8 filter)
{
    if (filter && data >= 0x10)
        data &= 0xF0;

    if (data == recvs[sBufferCounter])
    {
        sBufferCounter++;
        if (sBufferCounter >= size || sends[sBufferCounter] == SEND_NO_INFO)
        {
            sBufferCounter = 0;
            sStartState = newState;
            return newSend;
        }
    }

    return sends[sBufferCounter];
}

// Faithful port of communicate_buffer(data, is_master = 0) from
// Pokemon-Gen3-to-Gen-X/source/communicator.c.  The slave's SIO stream is
// displaced by one byte: base_pos_out becomes 1 with the first real data byte
// and the last chunk finishes at size - base_pos_out.  If the master never
// synchronises, syn_transmitted exceeds MAX_WAIT_FOR_SYN and the slave accepts
// the first non-SYN byte as the start of the data stream without the offset.
static u8 TcCommunicateBufferSlave(u8 data)
{
    bool8 ignoreData = FALSE;

    if (!sHasTransmittedSyn)
    {
        if (sSynTransmitted > MAX_WAIT_FOR_SYN)
        {
            if (data == SYNCHRONIZE_BYTE)
            {
                sBasePosOut = 0;
                ignoreData = TRUE;
            }
            else
            {
                sHasTransmittedSyn = TRUE;
            }
        }
        else
        {
            if (sSynTransmitted < MIN_WAIT_FOR_SYN)
            {
                if (data != SEND_NO_INFO && data == SYNCHRONIZE_BYTE)
                    sSynTransmitted++;
                return SYNCHRONIZE_BYTE;
            }

            if (data != SEND_NO_INFO && data != SYNCHRONIZE_BYTE)
            {
                sHasTransmittedSyn = TRUE;
                sBasePosOut = 1;
            }
            else
            {
                if (data != SEND_NO_INFO)
                    sSynTransmitted++;
                return SYNCHRONIZE_BYTE;
            }
        }
    }

    if (!ignoreData && data != SEND_NO_INFO)
    {
        sIn[sBufferCounter + sBasePos] = data;
        sBufferCounter++;

        if (sBufferCounter == sSizes[sSizesIndex]
         || (sSizesIndex == TC_MAX_CHUNKS - 1
          && sBufferCounter == sSizes[sSizesIndex] - sBasePosOut))
        {
            sBasePos += sSizes[sSizesIndex];
            sSizesIndex++;
            TcResetTransferBetweenSync();
#if TIME_CAPSULE_DEBUG_LOG
            DebugPrintfLevel(MGBA_LOG_ERROR, "TC slave chunk done: next=%u base=%u rx=%02X syn=%u off=%u",
                             sSizesIndex, sBasePos, data, sSynTransmitted, sBasePosOut);
#endif

            if (sSizesIndex >= TC_MAX_CHUNKS)
            {
                sStartState = TC_START_DON;
                sTradingState = TC_TRADE_NO_INFO;
                if (!TcParseReceivedBlock())
                    return SEND_NO_INFO;
            }

            if (sBufferCounterOut < sSizes[sSizesIndex - 1])
                return sOut[sBasePos - 1];
            return SEND_0_INFO;
        }
    }

    sBufferCounterOut++;
    if (sBufferCounterOut > sSizes[sSizesIndex])
        sBufferCounterOut = sSizes[sSizesIndex];

    return sOut[sBufferCounterOut - 1 + sBasePos];
}

static u8 TcCommunicateBuffer(u8 data)
{
    bool8 ignoreData = FALSE;

    if (TcIsSlave())
        return TcCommunicateBufferSlave(data);

    if (!sHasTransmittedSyn)
    {
        if (sSynTransmitted >= MAX_WAIT_FOR_SYN)
            sSynTransmitted = MAX_WAIT_FOR_SYN;

        if (sSynTransmitted < sSynRequired)
        {
            if (data != SEND_NO_INFO && data == SYNCHRONIZE_BYTE)
                sSynTransmitted++;
            return SYNCHRONIZE_BYTE;
        }

        if (data != SEND_NO_INFO && data != SYNCHRONIZE_BYTE)
        {
            sHasTransmittedSyn = TRUE;
        }
        else
        {
            if (data != SEND_NO_INFO)
                sSynTransmitted++;
            return SYNCHRONIZE_BYTE;
        }
    }

    if (!ignoreData && data != SEND_NO_INFO)
    {
        sIn[sBufferCounter + sBasePos] = data;
        sBufferCounter++;

        if (sBufferCounter == sSizes[sSizesIndex])
        {
            sBasePos += sSizes[sSizesIndex];
            sSizesIndex++;
            TcResetTransferBetweenSync();
#if TIME_CAPSULE_DEBUG_LOG
            DebugPrintfLevel(MGBA_LOG_ERROR, "TC chunk done: next=%u base=%u rx=%02X syn=%u/%u",
                             sSizesIndex, sBasePos, data, sSynTransmitted, sSynRequired);
#endif

            if (sSizesIndex >= TC_MAX_CHUNKS)
            {
                sStartState = TC_START_DON;
                sTradingState = TC_TRADE_NO_INFO;
                if (!TcParseReceivedBlock())
                    return SEND_NO_INFO;
            }

            if (sBufferCounterOut < sSizes[sSizesIndex - 1])
                return sOut[sBasePos - 1];
            return SEND_0_INFO;
        }
    }

    sBufferCounterOut++;
    if (sBufferCounterOut > sSizes[sSizesIndex])
        sBufferCounterOut = sSizes[sSizesIndex];

    return sOut[sBufferCounterOut - 1 + sBasePos];
}

// ---------------------------------------------------------------------------
// Trade menu (port of get_offer/get_accept/get_success)
// ---------------------------------------------------------------------------

static void TcReportTradeCommand(u8 byte, u16 cmd, u16 arg)
{
    if (byte == sLastPeerAction)
        return;

    sLastPeerAction = byte;
    sTradeCmd = cmd;
    sTradeArg = arg;
    sHasTradeCmd = TRUE;

#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC peer: %02X cmd=%u arg=%u", byte, cmd, arg);
#endif
}

// Selection phase bytes (and the Gen I/II 0xF cancel byte) are debounced by
// requiring two incoming non-0xFE bytes with the same value.  A 0x7F/0x6F is a
// synchronized cancel action, not an immediate room exit: Crystal stays in its
// trade menu (showing WAITING..! until the partner acts), and only the
// both-cancel exchange ends the session.
static void TcProcessSelectionByte(u8 data, u8 base)
{
    if (sTradingState == TC_TRADE_POST_CANCEL)
    {
        // Keep presenting the cancel byte (0x7F/0x6F) while Crystal finishes
        // its receive frames.  Its 0x00 acknowledge frames prove that no more
        // Receive reads will overwrite wOtherPlayerLinkMode/ReceiveData, so
        // the session can safely go back to waiting for the next console use.
        // Only count a 0x00 after Crystal's cancel 0xF has been seen in this
        // cancel exchange; an older exchange's acknowledge can still be on
        // the wire when the menu queues BOTH_CANCEL, especially in slave role.
        if (data == 0x00 && sLocalCancelPeerSeen)
            TcResetForNextExchange();
        return;
    }

    if (data == 0x00)
    {
        if (sTradingState == TC_TRADE_LOCAL_CANCEL && sLocalCancelPeerSeen)
            sCancelAckSeen = TRUE;
        if (sIgnorePeerCancel)
        {
            // Crystal finished the old cancel exchange (acknowledge frames).
            // Re-arm cancel detection so a NEW press of Cancel is reported.
            sIgnorePeerCancel = FALSE;
            sLastPeerAction = 0xFF;
            sReceivedOnce = FALSE;
        }
        return;
    }

    if (!((data >= base && data < base + GB_PARTY_SIZE) || data == base + CANCEL_VALUE))
        return;

    if (sIgnorePeerCancel)
    {
        if (data == base + CANCEL_VALUE)
        {
            // Leftover copies of the same 0xF cancel action that Crystal keeps
            // sending during its cancel WaitLinkTransfer receive frames.  They
            // must not become a fresh partner-cancel status later.
            sLastPeerAction = data;
            return;
        }
        if (data >= base && data < base + GB_PARTY_SIZE)
        {
            // A new selection offer means Crystal finished the old exchange.
            sIgnorePeerCancel = FALSE;
            sLastPeerAction = 0xFF;
            sReceivedOnce = FALSE;
        }
        else
        {
            return;
        }
    }

    if (data == sLastPeerAction)
        return;

    if (!sReceivedOnce)
    {
        sReceivedOnce = TRUE;
        return;
    }

    sReceivedOnce = FALSE;

    if (data == base + CANCEL_VALUE)
    {
        if (sTradingState == TC_TRADE_LOCAL_CANCEL)
            sLocalCancelPeerSeen = TRUE;
        if (sPeerCancelPending)
        {
            // The same cancel action repeated while the menu already holds
            // this partner-cancel status.  Do not report it a second time as
            // a fresh cancel after the first one was consumed.
            sLastPeerAction = data;
            return;
        }
        // A fresh peer cancel starts a new cancel exchange: any 0x00 already
        // received belongs to the previous exchange and is not its ack.
        sCancelAckSeen = FALSE;
        TcReportTradeCommand(data, LINKCMD_REQUEST_CANCEL, 0);
        sPeerCancelPending = TRUE;
        return;
    }

    if (sTradingState == TC_TRADE_NO_INFO)
    {
        // The GBA player is still browsing its menu; leave the partner's
        // selection waiting, exactly like a second GB game would.
        return;
    }

    if (sTradingState == TC_TRADE_LOCAL_CANCEL)
    {
        // The partner picked a Pokemon while we are trying to cancel.
        // Crystal receives our cancel byte and returns to its party menu.
        TcReportTradeCommand(data, LINKCMD_READY_TO_TRADE, data - base);
        return;
    }

    // TC_TRADE_HAVE_OFFER: both selections are now known.
    TcReportTradeCommand(data, LINKCMD_READY_TO_TRADE, data - base);
    // The selection phase is over; its debounce byte must not hide Crystal's
    // later 0x72 confirmation (the same value as its slot-2 offer).  Start the
    // ack/confirm phase fresh.
    sLastPeerAction = 0xFF;
    sReceivedOnce = FALSE;
    // Gen II still has to acknowledge the selection (ten 0x00 frames).  Keep
    // our party slot on the wire for one more full frame so Crystal's main
    // loop can sample it, then switch to 0xFE: keeping it during the
    // confirmation would be read as an accept.  Gen I has no such phase.
    if (sGen == TIME_CAPSULE_GEN_2)
    {
        sTradingState = TC_TRADE_WAIT_ACK;
        sAckWaitFrames = 0;
        sSelectionHoldFrames = 1;
        TcClearConfirmOut();
        return;
    }

    sTradingState = TC_TRADE_NO_INFO;
}

static void TcGetAccept(u8 data)
{
    u8 base = TradeBase();

    if (data == base + DECLINE_VALUE || data == base + ACCEPT_VALUE)
    {
        if (data != sLastPeerAction)
        {
            if (!sReceivedOnce)
            {
                sReceivedOnce = TRUE;
            }
            else
            {
                sReceivedOnce = FALSE;

                if (data == base + ACCEPT_VALUE
                 && sConfirmOutValid
                 && sConfirmOut == ACCEPT_VALUE)
                {
                    TcReportTradeCommand(data, LINKCMD_INIT_BLOCK, 0);
                }
                else
                {
                    // The GB declined, or we had already declined: keep the
                    // decline value so the GB cannot start a trade this side
                    // did not accept.
                    TcSetConfirmOut(DECLINE_VALUE);
                    TcReportTradeCommand(data, LINKCMD_READY_CANCEL_TRADE, 0);
                }

                sTradingState = TC_TRADE_NO_INFO;
            }
        }
    }
}

static void TcGetSuccess(u8 data)
{
    u8 base = TradeBase();

    if (sGen == TIME_CAPSULE_GEN_1)
    {
        // Gen I has no anti-cloning exchange.  After its animation it starts
        // the re-exchange with 0x60, which is the signal that we may evolve
        // and save.
        if ((data & 0xF0) == (base & 0xF0))
        {
            sSuccessDone = TRUE;
            sSuccessHoldFrames = 0;
            sReexchangeStarted = FALSE;
        }
        return;
    }

    // Both sides derive the anti-cloning nybble from the same two traded
    // mons, so only our exact success byte completes the handshake.  This is
    // deliberately stricter than the reference's high-nibble test: after the
    // confirmation exchange Crystal sends 0x72 (accept), and that stale byte
    // must not be mistaken for the post-animation success exchange.
    if (data == (base | sSuccessValue))
    {
        if (!sReceivedOnce)
        {
            sReceivedOnce = TRUE;
        }
        else
        {
            // Crystal still has ten receive and ten acknowledge frames to
            // run.  Do not let the caller switch the wire to 0x75 until they
            // are over; wOtherPlayerLinkAction would be overwritten.
            sSuccessDone = TRUE;
            sSuccessHoldFrames = GB_SUCCESS_HOLD_FRAMES;
#if TIME_CAPSULE_DEBUG_LOG
            DebugPrintfLevel(MGBA_LOG_ERROR, "TC post: success seen value=%u hold=%u",
                             sSuccessValue, sSuccessHoldFrames);
#endif
        }
    }
}

static void TcProcessTradeMenu(u8 data)
{
    u8 base = TradeBase();

    // A restarted link (the GB went back to the Cable Club receptionist)
    // presents 0x61/0x62 / the room byte again.  0x71/0x72 are ambiguous with
    // offers/accepts, so only 0x61, 0x62 and the 0xD0 room byte restart here.
    if (sGen == TIME_CAPSULE_GEN_2 && (data == 0x61 || data == 0x62))
    {
        sStartState = TC_START_ENT;
        // The slave enter table has already consumed the master probe
        // (0x01) and expects the receptionist 0x61 at index 1; the master
        // table still expects the receptionist at index 0.
        sBufferCounter = TcIsSlave() ? 1 : 0;
        sPartyReady = FALSE;
        sTradingState = TC_TRADE_NO_INFO;
        sPeerCancelPending = FALSE;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sTxByte = TcIsSlave() ? sEnterSend[1] : 0x01;
        return;
    }

    if (data == 0xD1 || data == 0xD2)
    {
        if (data != (0xD0 | sRoom))
        {
            SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
            return;
        }

        sStartState = TC_START_ENT;
        sBufferCounter = 2;
        sPartyReady = FALSE;
        sLinkEstablished = TRUE;
        sTradingState = TC_TRADE_NO_INFO;
        sPeerCancelPending = FALSE;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sTxByte = TcIsSlave() ? sEnterSend[2] : data;
        return;
    }

    // After the trade the GB saves and jumps straight back into
    // Gen2ToGen2LinkComms, i.e. into a new CheckLinkTimeout_Gen2.  A 0x75
    // while we are presenting the anti-cloning byte can only be that
    // re-handshake (the success byte itself is 0x70..0x72).  This is the
    // fallback for a success exchange we did not observe (for example because
    // it happened while the trade animation was still using the accept byte).
    if (sTradingState == TC_TRADE_HAVE_SUCCESS && data == START_TRADE_BYTE_GEN2)
    {
        sSuccessDone = TRUE;
        sSuccessHoldFrames = 0;
        sReexchangeStarted = TRUE;
        sStartState = TC_START_STA;
        sBufferCounter = 0;
        sStartReexchangeGuard = TcIsSlave() ? 0 : 1;
        sTradingState = TC_TRADE_NO_INFO;
        sTxByte = START_TRADE_BYTE_GEN2;
#if TIME_CAPSULE_DEBUG_LOG
        DebugPrintfLevel(MGBA_LOG_ERROR, "TC post: 0x75 in success -> guarded start table");
#endif
        return;
    }

    // Selection phases: offers and the synchronized cancel byte (0x7F/0x6F)
    // share the same exchange.  Local cancel is in this group so the cancel
    // byte reaches Crystal immediately, without the offer's sync delay.
    if (sTradingState == TC_TRADE_HAVE_OFFER
     || sTradingState == TC_TRADE_LOCAL_CANCEL
     || sTradingState == TC_TRADE_POST_CANCEL
     || sTradingState == TC_TRADE_NO_INFO)
    {
        if (sTradingState == TC_TRADE_HAVE_OFFER
         && sSynTransmitted < MIN_WAIT_FOR_SYN)
        {
            sSynTransmitted++;
            sTxByte = SEND_NO_INFO;
            return;
        }
        sTxByte = TcTradeTxByte();
        TcProcessSelectionByte(data, base);
        return;
    }

    // The byte clocked in this exchange belongs to the phase that was active
    // before the handlers below run.  The handlers only change the phase;
    // the next exchange automatically presents the new phase's byte.  This
    // is the same one-byte delay as communicator.c and it means a value can
    // never be interpreted under the wrong phase.
    sTxByte = TcTradeTxByte();

    // Crystal acknowledges the selection with ten 0x00 frames.  Our offer
    // was presented until this phase; from now on TcTradeTxByte() returns
    // 0xFE, so the selection slot cannot leak into Crystal's confirmation.
    if (sTradingState == TC_TRADE_WAIT_ACK)
    {
        bool8 ackOver = FALSE;

        // Only 0x00 is meaningful in this phase: it is Crystal's selection
        // acknowledge.  0x7X bytes here are its repeated selection offer and
        // must not be interpreted as a confirmation (0x72 is also slot 2).
        if (data == 0x00)
        {
            ackOver = TRUE;
        }
        else if (++sAckWaitFrames > GB_SELECT_ACK_TIMEOUT)
        {
            // The 0x00 ack was missed (or the GB is unusually slow).  Move
            // on; a confirmation that is already repeating will be picked up
            // by the WAIT_CONFIRM handler on the next byte.
            ackOver = TRUE;
        }

        if (ackOver)
        {
            sTradingState = TC_TRADE_WAIT_CONFIRM;
            sLastPeerAction = 0xFF;
            sReceivedOnce = FALSE;

            if (sAcceptPending)
            {
                sAcceptPending = FALSE;
                TcSetConfirmOut(ACCEPT_VALUE);
                sTradingState = TC_TRADE_HAVE_ACCEPT;

                if (sPeerConfirmed)
                    TcReportTradeCommand(base + ACCEPT_VALUE, LINKCMD_INIT_BLOCK, 0);
            }
        }
        return;
    }

    if (sTradingState == TC_TRADE_WAIT_CONFIRM)
    {
        // Crystal's cancel must win over a simultaneous local accept: if we
        // answered 0x72, Crystal's WaitLinkTransfer would read it as "yes"
        // even though its player pressed NO.
        if (data == base + DECLINE_VALUE)
        {
            // Crystal's player canceled its confirmation.  Answer with the
            // same decline so its WaitLinkTransfer exits.
            TcReportTradeCommand(data, LINKCMD_READY_CANCEL_TRADE, 0);
            TcSetConfirmOut(DECLINE_VALUE);
            sAcceptPending = FALSE;
            sTradingState = TC_TRADE_HAVE_ACCEPT;
            return;
        }

        if (sAcceptPending)
        {
            sAcceptPending = FALSE;
            TcSetConfirmOut(ACCEPT_VALUE);
            sTradingState = TC_TRADE_HAVE_ACCEPT;

            if (sPeerConfirmed)
                TcReportTradeCommand(base + ACCEPT_VALUE, LINKCMD_INIT_BLOCK, 0);
            return;
        }

        if (data == base + ACCEPT_VALUE)
            sPeerConfirmed = TRUE;

        // 0xFE is ignored by WaitLinkTransfer; Crystal keeps waiting for this
        // player's answer instead of starting a trade on its own.
        return;
    }

    if (sSynTransmitted < MIN_WAIT_FOR_SYN)
    {
        sSynTransmitted++;
        return;
    }

    // Phase-scoped receive: the table above is the contract.
    if (!TcPhaseAccepts(data))
        return;

    switch (sTradingState)
    {
    case TC_TRADE_HAVE_ACCEPT:
        TcGetAccept(data);
        break;
    case TC_TRADE_HAVE_SUCCESS:
        TcGetSuccess(data);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// process_data_arrived_gen2 (master entity)
// ---------------------------------------------------------------------------

static void TcProcessIdle(u8 data)
{
    if (TcIsSlave())
    {
        // Port of the slave's default branch in process_data_arrived_gen2().
        // A clock slave never initiates the 0x75/0x76 exchange: it waits for
        // the GB master's CheckLinkTimeout, answering 0x02 to connection
        // probes and 0x61/0x75 only once the master sends them.
        if (data == 0x01 || data == 0x02)
        {
            sBufferCounter = 0;
            sStartState = TC_START_ENT;
            sTxByte = sEnterSend[0];
            return;
        }

        if (data == 0x61 || data == 0x62 || data == 0x71 || data == 0x72)
        {
            // The GB master went back to the receptionist.
            sBufferCounter = 1;
            sStartState = TC_START_ENT;
            sTxByte = sEnterSend[1];
            return;
        }

        if (IsRoomSyncByte(data))
        {
            if ((data == 0xD1 || data == 0xD2) && data != (0xD0 | sRoom))
            {
                SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
                return;
            }
            if (data == 0xD1 || data == 0xD2)
                sLinkEstablished = TRUE;
            sBufferCounter = 2;
            sStartState = TC_START_ENT;
            sTxByte = sEnterSend[2];
            return;
        }

        if (data == START_TRADE_BYTE_GEN2)
        {
            // The GB player may use its console first.  Until the GBA player
            // sits down, keep answering 0xFE so Crystal stays in WAITING..!.
            if (!sWaitingAtSeat)
            {
                sTxByte = SEND_NO_INFO;
                return;
            }
            sBufferCounter = 0;
            sStartState = TC_START_STA;
            sTxByte = sStartSend[0];
            return;
        }

        if (data == END_TRADE_BYTE_GEN2)
        {
            sPeerExited = TRUE;
            BeginExit(data);
            return;
        }

        if (data == 0x00)
        {
            // Crystal's internal-clock master is silent between link routines,
            // except for the single 0x00 sent by WaitForOtherPlayerToExit when
            // it leaves the trade room.  A new console exchange sends 0x75
            // right after its initial stale byte and clears the candidate in
            // GbProtocol_OnSlaveByte().  Ignore trailing cancel acknowledges
            // immediately after a reset/room return.
            if (sSlaveRoomGraceFrames == 0)
            {
                sSlaveLeaveCandidate = TRUE;
                sSlaveLeaveFrames = GB_SLAVE_LEAVE_CONFIRM_FRAMES;
            }
            sTxByte = SEND_NO_INFO;
            return;
        }

        sTxByte = SEND_NO_INFO;
        return;
    }

    if (data == 0x01 || data == 0x02)
    {
        // Establishment probe (USING_EXTERNAL_CLOCK / USING_INTERNAL_CLOCK).
        sBufferCounter = 0;
        sStartState = TC_START_ENT;
        sTxByte = sEnterSend[0];
        return;
    }

    if (data == 0x61 || data == 0x62 || data == 0x71 || data == 0x72)
    {
        // Receptionist byte (0x60|action, or 0x70|action after the GB has
        // already selected its room).  Normalise it for the enter table.
        sBufferCounter = 0;
        sStartState = TC_START_ENT;
        sTxByte = sEnterSend[0];
        return;
    }

    if (IsRoomSyncByte(data))
    {
        // Link_EnsureSync completed before we saw the receptionist byte.
        // 0xD1/0xD2 select the trade room and must match the one chosen on
        // the GBA; 0xD0/0xD4 are generic sync retries and are answered with
        // our room byte without confirming the link yet.
        if ((data == 0xD1 || data == 0xD2) && data != (0xD0 | sRoom))
        {
            SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
            return;
        }

        if (data == 0xD1 || data == 0xD2)
            sLinkEstablished = TRUE;

        sBufferCounter = 2;
        sStartState = TC_START_ENT;
        sTxByte = sEnterSend[2];
        return;
    }

    if (data == START_TRADE_BYTE_GEN2)
    {
        if (!sWaitingAtSeat)
        {
            // Keep presenting SEND_NO_INFO so the GB does not see our 0x75
            // before the GBA player has taken a seat.
            sTxByte = SEND_NO_INFO;
            return;
        }
        sBufferCounter = 0;
        sStartState = TC_START_STA;
        sTxByte = sStartSend[0];
        return;
    }

    if (data == END_TRADE_BYTE_GEN2)
    {
        sPeerExited = TRUE;
        BeginExit(data);
        return;
    }

    if (!sWaitingAtSeat)
        sTxByte = SEND_NO_INFO;
    else
        sTxByte = (sStartState == TC_START_UNK) ? sEnterSend[0] : sStartSend[0];
}

static void TcProcessGen2(u8 data)
{
    switch (sStartState)
    {
    case TC_START_ENT:
        if (!TcIsSlave() && sLinkEstablished && data == START_TRADE_BYTE_GEN2)
        {
            // The GB already finished the room sync and moved on to
            // CheckLinkTimeout_Gen2 (0x75) while a late 0xD0/0xD4 retry had
            // put us back in the enter table.  0x75 is unambiguous at this
            // point: answer it and enter the start-trade table instead of
            // waiting forever for the two 0x00 acks.
            sBufferCounter = 0;
            sStartState = TC_START_STA;
            sTxByte = sStartSend[0];
            break;
        }

        if (sBufferCounter == 0 && IsRoomSyncByte(data))
        {
            // Link_EnsureSync arrived before the repeating receptionist byte
            // was seen a second time.  Jump straight to the room ack step.
            if ((data == 0xD1 || data == 0xD2) && data != (0xD0 | sRoom))
            {
                SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
                break;
            }

            if (data == 0xD1 || data == 0xD2)
                sLinkEstablished = TRUE;

            sBufferCounter = 2;
            sTxByte = sEnterSend[2];
            break;
        }

        if (sBufferCounter == 0)
        {
            // The receptionist phase sends the action with the 0x60 high
            // nibble (0x61/0x62), or 0x71/0x72 if the GB still had a room
            // selected.  The table compares the normalised 0x61.
            if (data == 0x61 || data == 0x62 || data == 0x71 || data == 0x72)
                data = 0x61;
        }
        else if (sBufferCounter == 1 && IsRoomSyncByte(data))
        {
            // The GB's Link_EnsureSync may present 0xD0 (Time Capsule room)
            // or 0xD4 (EnterTimeCapsule) here.  Link_EnsureSync only checks
            // the high nibble, so accept any 0xD0..0xDF as our room byte.
            if ((data == 0xD1 || data == 0xD2) && data != (0xD0 | sRoom))
            {
                SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
                break;
            }

            if (data == 0xD1 || data == 0xD2)
                sLinkEstablished = TRUE;

            data = 0xD0 | sRoom;
        }
        else if (TcIsSlave() && sBufferCounter == 2 && IsRoomSyncByte(data))
        {
            // Slave enter table: recv[2] is the room byte (the master byte
            // follows index 0 = 0x01 and index 1 = 0x61).
            if ((data == 0xD1 || data == 0xD2) && data != (0xD0 | sRoom))
            {
                SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
                break;
            }

            if (data == 0xD1 || data == 0xD2)
                sLinkEstablished = TRUE;

            data = 0xD0 | sRoom;
        }

        sTxByte = TcCheckIfContinue(data, sEnterSend, sEnterRecv, 4,
                                    TC_START_WAI,
                                    (!TcIsSlave() && sWaitingAtSeat)
                                        ? sStartSend[0] : SEND_NO_INFO,
                                    0);
        if (sStartState == TC_START_WAI && TcIsSlave())
            sSlaveRoomGraceFrames = GB_SLAVE_ROOM_GRACE_FRAMES;
        break;

    case TC_START_STA:
        if (TcIsSlave())
        {
            // Direct port of the slave row of
            // gen2_start_trade_start_trade_procedure / _next:
            //   send 0x75 0x75 0x00 0x76 0x76
            //   recv 0x75 0x75 0x76 0x76 0x76
            sTxByte = TcCheckIfContinue(data, sStartSend, sStartRecv, 5,
                                        TC_START_SYN, SEND_NO_INFO, 0);
            break;
        }

        if (sStartReexchangeGuard)
        {
            // Entered from the success fallback.  Crystal's previous 0x00
            // acknowledge can still be in flight, so do not treat the first
            // 0x00 as the action-5 acknowledgement.  Wait for the action-5
            // bytes to repeat (or for an already-started action 6) first.
            if (data == 0x76)
            {
                sStartReexchangeGuard = 0;
                sBufferCounter = 2;
                sTxByte = 0x76;
                break;
            }

            if (data == START_TRADE_BYTE_GEN2)
            {
                if (sStartReexchangeGuard < 2)
                    sStartReexchangeGuard++;
                sTxByte = START_TRADE_BYTE_GEN2;
                break;
            }

            if (data == 0x00 && sStartReexchangeGuard >= 2)
            {
                // This is the real action-5 acknowledge.  Count the action-5
                // byte we already saw and let the table advance to 0x76.
                sStartReexchangeGuard = 0;
                sBufferCounter = 1;
            }
            else
            {
                sTxByte = START_TRADE_BYTE_GEN2;
                break;
            }
        }

        if (sBufferCounter < 2 && IsRoomSyncByte(data))
        {
            // The GB retried Link_EnsureSync (0xD0/0xD4) before offering
            // its start-trade byte.  Answer with the room byte; switching to
            // 0x75 here would make its sync loop fail.
            if ((data == 0xD1 || data == 0xD2) && data != (0xD0 | sRoom))
            {
                SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
                break;
            }

            sBufferCounter = 2;
            sStartState = TC_START_ENT;
            sTxByte = sEnterSend[2];
            break;
        }

        if (data == START_TRADE_BYTE_GEN2 && sBufferCounter >= 2)
        {
            // Crystal restarted CheckLinkTimeout_Gen2 (its check 6 failed).
            // Go back to the beginning of the start-trade table and answer
            // its action 5 again instead of deadlocking on 0x76.
            sBufferCounter = 0;
            sTxByte = sStartSend[0];
            break;
        }

        if (sPostTradeReexchange)
        {
            // Crystal's post-trade CheckLinkTimeout sends 0x75 for ten
            // frames and then acknowledges with 0x00 for ten frames.  A GBA
            // flash write can keep the main-loop pump busy long enough to
            // miss the 0x75 burst.  The 0x00 acknowledge still proves that
            // Crystal already received our 0x75 and finished action 5, so
            // move on to presenting 0x76.  Likewise, seeing 0x76 means it is
            // already waiting for action 6, and 0xFD means it has reached the
            // block exchange.  Without this the GBA stays at index 0 sending
            // 0x75; Crystal then reads that stale 0x75 as its action-6 answer
            // and aborts with "Too much time has elapsed".
            if (sBufferCounter == 0 && data == 0x00)
            {
                sBufferCounter = 1; // let the table consume the action-5 ack
            }
            else if (sBufferCounter < 2 && data == 0x76)
            {
                sBufferCounter = 2;
                sTxByte = 0x76;
                break;
            }
            else if (sBufferCounter < 2 && data == SYNCHRONIZE_BYTE)
            {
                sBufferCounter = 2; // let the table consume the preamble
            }
        }

        sTxByte = TcCheckIfContinue(data, sStartSend, sStartRecv, 5,
                                    TC_START_SYN, SEND_NO_INFO, 0);
        break;

    case TC_START_SYN:
        if (TcIsSlave())
        {
            // The slave only starts the transfer once it sees the master's
            // 0xFD preamble (or after MAX_WAIT_FOR_SYN bytes), matching
            // process_data_arrived_gen2() with is_master = 0.
            if (data == SYNCHRONIZE_BYTE || sBufferCounter == MAX_WAIT_FOR_SYN)
                TcInitTransferData();
            else
                sBufferCounter++;
            sTxByte = SEND_NO_INFO;
        }
        else
        {
            // The master does not wait for anything here: it initialises the
            // transfer state and starts the synchronisation phase.
            TcInitTransferData();
            sTxByte = SEND_NO_INFO;
        }
        break;

    case TC_START_PAR:
        sTxByte = TcCommunicateBuffer(data);
        break;

    case TC_START_DON:
        TcProcessTradeMenu(data);
        break;

    default:
        TcProcessIdle(data);
        break;
    }
}

// ---------------------------------------------------------------------------
// Gen I block exchange (unchanged)
// ---------------------------------------------------------------------------

static void SetTx(u8 byte)
{
    sTxByte = byte;
}

static void StartBlock(bool8 synced)
{
    (void)synced;
    // The block was built at the frame boundary (pending party validation),
    // not here in the middle of the serial exchange burst.
    sTxByte = 0xFE;

    sSendChunk = 0;
    sSendPos = 0;
    sSendOffset = GB_RN_PREAMBLE_SIZE;
    sSendSize = GB_RN_RANDOM_SIZE;
    sSendSynced = FALSE;

    sBulkStarted = FALSE;
    sBulkCount = 0;
    sRecvChunk = 0;
    sChunkPos = 0;
    sChunkPayload = GB_RN_RANDOM_SIZE;
    sChunkSynced = FALSE;

    sPartyReady = FALSE;
    sState = GB_STATE_BULK;
    sFrameCounter = 0;
    sNoDataFrames = 0;
}

static u8 NextTxByteGen1(void)
{
    if (sState != GB_STATE_BULK)
        return sTxByte;

    if (!sSendSynced)
        return 0xFD;

    if (sSendPos >= sSendSize)
    {
        if (sSendChunk + 1 >= 3)
            return 0xFD;

        sSendChunk++;
        switch (sSendChunk)
        {
        case 1:
            sSendOffset = GB_RN_BLOCK_SIZE + GB_PARTY_PREAMBLE_SIZE;
            sSendSize = PartyDataSize();
            break;
        case 2:
            sSendOffset = GB_RN_BLOCK_SIZE + GB_PARTY_PREAMBLE_SIZE + PartyDataSize()
                        + GB_PATCH_PREAMBLE_SIZE;
            sSendSize = GB_PATCH_DATA_SIZE;
            break;
        }
        sSendPos = 0;
        sSendSynced = FALSE;
        return 0xFD;
    }

    return sBlock[sSendOffset + sSendPos++];
}

static void BeginChunk(u8 chunk)
{
    u8 i;
    u8 preamble;
    u16 offset;

    switch (chunk)
    {
    case 0:
        preamble = GB_RN_PREAMBLE_SIZE;
        offset = 0;
        sChunkPayload = GB_RN_RANDOM_SIZE;
        break;
    case 1:
        preamble = GB_PARTY_PREAMBLE_SIZE;
        offset = GB_RN_BLOCK_SIZE;
        sChunkPayload = PartyDataSize();
        break;
    default:
        preamble = GB_PATCH_PREAMBLE_SIZE;
        offset = GB_RN_BLOCK_SIZE + GB_PARTY_PREAMBLE_SIZE + PartyDataSize();
        sChunkPayload = GB_PATCH_DATA_SIZE;
        break;
    }

    sRecvChunk = chunk;
    sChunkPos = 0;
    sBulkCount = offset;
    for (i = 0; i < preamble; i++)
        sBulk[sBulkCount++] = 0xFD;
    sChunkSynced = (preamble == 0);
}

static bool8 ParseBulk(void)
{
    bool8 ok = GbConvert_ParseTradeBlock(sGen, sRoom, sBulk, sBulkCount);

#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC bulk: parse=%u size=%u", ok, sBulkCount);
#endif

    sTxByte = 0xFE;
    if (!ok)
    {
        SetError(TIME_CAPSULE_ERR_SPECIES);
        return FALSE;
    }

    sPartyReady = TRUE;
    sPostTradeReexchange = FALSE;
    sResult = TIME_CAPSULE_OK;
    sStartState = TC_START_DON;
    sTradingState = TC_TRADE_NO_INFO;
    sReceivedOnce = FALSE;
    sPeerCancelPending = FALSE;
    sIgnorePeerCancel = FALSE;
    sCancelAckSeen = FALSE;
    sPostCancelFrames = 0;
    sLastPeerAction = 0xFF;
    sAcceptPending = FALSE;
    sPeerConfirmed = FALSE;
    sSelectionHoldFrames = 0;
    sSynTransmitted = 0;
    sState = GB_STATE_GEN2;
    sFrameCounter = 0;
    return TRUE;
}

static void ProcessBulkByte(u8 byte)
{
    if (!sBulkStarted)
    {
        if (byte != 0xFD)
            return;
        sBulkStarted = TRUE;
        BeginChunk(0);
    }

    if (!sChunkSynced)
    {
        if (byte == 0xFD)
            return;
        sChunkSynced = TRUE;
    }

    if (sBulkCount < ARRAY_COUNT(sBulk))
        sBulk[sBulkCount] = byte;
    sBulkCount++;
    sChunkPos++;

    if (sChunkPos >= sChunkPayload)
    {
        if (sRecvChunk + 1 >= 3)
            ParseBulk();
        else
            BeginChunk(sRecvChunk + 1);
    }
}

// ---------------------------------------------------------------------------
// State transitions and byte dispatch
// ---------------------------------------------------------------------------

static void SetError(u8 error)
{
    TC_LOGI("ERR code=%u st=%u/%u/%u fc=%u", error, sState, sStartState, sTradingState, sFrameCounter);
    sResult = error;
    sState = GB_STATE_ERROR;
    sFrameCounter = 0;
}



static void BeginExit(u8 exitValue)
{
    TC_LOGI("EXIT begin val=%02X gen=%u st=%u/%u/%u", exitValue, sGen, sState, sStartState, sTradingState);
    sExitValue = exitValue;
    sTxByte = exitValue;
    sState = GB_STATE_EXIT;
    sFrameCounter = 0;
    sExitHoldStarted = FALSE;
    sExitPeerActive = FALSE;
    sExitIdleFrames = 0;
}

static void NoteExitPeerActivity(void)
{
    sExitHoldStarted = TRUE;
    sExitPeerActive = TRUE;
    sExitIdleFrames = 0;
}

static void FinishExit(void)
{
    TC_LOGI("EXIT finish fc=%u", sFrameCounter);
    sFinished = TRUE;
    sExitPeerActive = FALSE;
    GbLink_Shutdown();
    sState = GB_STATE_DONE;
}

// The peer stopped completing external-clock transfers (it left the trade
// room, turned the console off or the cable was pulled).  There is nothing to
// clock or wait for: mark the session finished as a peer exit so the caller
// can show the Cable Club termination message and escort the player out.
static void MarkPeerLeft(void)
{
    TC_LOGI("PEER left: no reply for %u frames", sNoReplyFrames);
    sPeerExited = TRUE;
    sFinished = TRUE;
    sExitPeerActive = FALSE;
    GbLink_Shutdown();
    sState = GB_STATE_DONE;
}

// Both players canceled from the trade menu.  Crystal returns to the Cable
// Club room (ExitLinkCommunications + MAPSETUP_LINKRETURN) and the next use of
// the trade console starts a fresh trade exchange on the same link, so keep
// the session alive and wait for 0x75 (Gen II) / the 0x6X sync + block
// preamble (Gen I) again.
static void TcResetForNextExchange(void)
{
    TC_LOGI("RESET for next exchange gen=%u", sGen);
    sPartyReady = FALSE;
    sPartyCheckPending = TRUE;
    sPendingEstablishesLink = FALSE;
    sPostTradeReexchange = FALSE;
    sTradingState = TC_TRADE_NO_INFO;
    sSelectionOut = 0;
    TcClearConfirmOut();
    sReceivedOnce = FALSE;
    sPeerCancelPending = FALSE;
    sIgnorePeerCancel = FALSE;
    sCancelAckSeen = FALSE;
    sLocalCancelPeerSeen = FALSE;
    sPostCancelFrames = 0;
    sLastPeerAction = 0xFF;
    sAcceptPending = FALSE;
    sPeerConfirmed = FALSE;
    sSelectionHoldFrames = 0;
    sSynTransmitted = 0;
    sSuccessDone = FALSE;
    sSuccessHoldFrames = 0;
    sSuccessPrepared = FALSE;
    sStartReexchangeGuard = 0;
    sReexchangeStarted = FALSE;
    sNoDataFrames = 0;
    sNoReplyFrames = 0;
    sNoArmedFrames = 0;
    sMenuSilentFrames = 0;
    sGotDataFrame = FALSE;
    sTradeMenuActive = FALSE;
    sSlaveIdleFrames = 0;
    sSlaveLeaveCandidate = FALSE;
    sSlaveLeaveFrames = 0;
    sSlaveRoomGraceFrames = GB_SLAVE_ROOM_GRACE_FRAMES;
    sFrameCounter = 0;
    sBufferCounter = 0;
    sBasePosOut = 0;
    sStartState = TC_START_WAI;
    // A slave never initiates the next 0x75 exchange: it waits for the GB
    // master's CheckLinkTimeout.  The master only presents 0x75 once its
    // player takes a seat again; otherwise the GB could start the next trade
    // alone on the slave's clock slots.
    sTxByte = (!TcIsSlave() && sWaitingAtSeat) ? sStartSend[0] : SEND_NO_INFO;
    if (sGen == TIME_CAPSULE_GEN_1)
    {
        sState = GB_STATE_GEN1_ROOM_WAIT;
        sStartState = TC_START_UNK;
        sTxByte = TcIsSlave() ? SEND_NO_INFO
                              : ((sRoom == TIME_CAPSULE_ROOM_TRADE) ? 0xD4 : 0xD5);
    }
    else
    {
        sState = GB_STATE_GEN2;
    }
}

void GbProtocol_SetWaitingAtSeat(bool8 waiting)
{
    TcLockSlaveLink();
    sWaitingAtSeat = waiting;
    if (sActive && sState == GB_STATE_GEN2 && sStartState == TC_START_WAI)
    {
        // Master: once seated, present 0x75 (the GB slave sees the action and
        // starts CheckLinkTimeout_Gen2).  Before sitting, present 0xFE so the
        // GB player alone cannot open the trade menu.  Slave: always wait for
        // the GB master to clock 0x75, but only answer it while seated.
        if (TcIsSlave())
            sTxByte = SEND_NO_INFO;
        else
            sTxByte = waiting ? sStartSend[0] : SEND_NO_INFO;
        if (TcIsSlave())
            GbLink_UpdateSlaveTx(sTxByte);
    }
    TcUnlockSlaveLink();
}

void GbProtocol_SetTradeMenuActive(bool8 active)
{
    TcLockSlaveLink();
    sTradeMenuActive = active;
    if (!active)
    {
        sMenuSilentFrames = 0;
        sGotDataFrame = FALSE;
        // Any remaining Crystal acknowledge bytes after returning to the room
        // must not be mistaken for WaitForOtherPlayerToExit's leaving byte.
        if (TcIsSlave())
            sSlaveRoomGraceFrames = GB_SLAVE_ROOM_GRACE_FRAMES;
    }
    else if (TcIsSlave())
    {
        sSlaveIdleFrames = 0;
    }
    TcUnlockSlaveLink();
}

static void ProcessByteInner(u8 byte)
{
    switch (sState)
    {
    case GB_STATE_CONNECT:
        if (TcIsSlave())
        {
            // A clock slave only answers the master's connection probes
            // (0x01 / 0x02).  The 0x00 acknowledge frames from
            // LinkDataReceived are ignored; the first real marker decides
            // the generation below.
            if (byte == 0x01 || byte == 0x02)
            {
                sTxByte = 0x02;
                break;
            }
            if (byte == 0x00)
                break;
        }

        // Gen I markers first: they never run the Gen II handshake.
        if (byte == 0x60)
        {
            TC_LOGI("DETECT gen1 byte=%02X", byte);
            sGen = TIME_CAPSULE_GEN_1;
            sResult = TIME_CAPSULE_OK;
            SetTx(0x60);
            sState = GB_STATE_GEN1_SYNC;
            sFrameCounter = 0;
            sPartyCheckPending = TRUE;
        }
        else if (byte == 0xD4 || byte == 0xD5)
        {
            TC_LOGI("DETECT gen1 room byte=%02X", byte);
            sGen = TIME_CAPSULE_GEN_1;
            sResult = TIME_CAPSULE_OK;
            SetTx(byte);
            sState = GB_STATE_GEN1_ROOM_WAIT;
            sFrameCounter = 0;
            sPartyCheckPending = TRUE;
            sPendingEstablishesLink = TRUE;
        }
        else if (byte == 0xDE)
        {
            SetError(TIME_CAPSULE_ERR_NO_LINK);
        }
        else if (byte == 0x61 || byte == 0x62 || byte == 0x71 || byte == 0x72
              || byte == 0xD1 || byte == 0xD2 || byte == 0x75
              || byte == END_TRADE_BYTE_GEN2)
        {
            // First unambiguous Gen II byte.  From now on the reference
            // state machine drives the link.
            TC_LOGI("DETECT gen2 byte=%02X", byte);
            sGen = TIME_CAPSULE_GEN_2;
            sResult = TIME_CAPSULE_OK;
            sState = GB_STATE_GEN2;
            sStartState = TC_START_UNK;
            sBufferCounter = 0;
            sPartyCheckPending = TRUE;
            if (TcIsSlave())
            {
                // Slave enter table recv[0] is the master probe (0x01),
                // which CONNECT already answered with 0x02.  The first
                // receptionist byte is therefore left unconsumed while the
                // table is positioned at index 1 (0x61).  The master GB
                // repeats it while its LinkTransfer waits.
                if (byte == 0x61 || byte == 0x62 || byte == 0x71 || byte == 0x72)
                {
                    sStartState = TC_START_ENT;
                    sBufferCounter = 1;
                    sTxByte = sEnterSend[1];
                }
                else if (byte == START_TRADE_BYTE_GEN2)
                {
                    sStartState = TC_START_STA;
                    sTxByte = sStartSend[0];
                }
                else if (byte == 0xD1 || byte == 0xD2)
                {
                    if (byte != (0xD0 | sRoom))
                    {
                        SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
                        break;
                    }
                    sStartState = TC_START_ENT;
                    sBufferCounter = 2;
                    sTxByte = sEnterSend[2];
                    sLinkEstablished = TRUE;
                }
                else if (byte == END_TRADE_BYTE_GEN2)
                {
                    sPeerExited = TRUE;
                    BeginExit(byte);
                }
                sFrameCounter = 0;
                break;
            }
            TcProcessGen2(byte);
            sFrameCounter = 0;
        }
        break;

    case GB_STATE_GEN2:
        TcProcessGen2(byte);
        break;

    case GB_STATE_GEN1_SYNC:
        if (byte == 0x60)
        {
            SetTx(0x60);
        }
        else if (byte == 0xD4 || byte == 0xD5)
        {
            u8 wanted = (sRoom == TIME_CAPSULE_ROOM_TRADE) ? 0xD4 : 0xD5;

            if (byte != wanted)
            {
                SetError(TIME_CAPSULE_ERR_WRONG_ROOM);
                break;
            }
            SetTx(byte);
            sLinkEstablished = TRUE;
            sState = GB_STATE_GEN1_ROOM_WAIT;
            sFrameCounter = 0;
        }
        else if (byte == 0xD6)
        {
            SetError(TIME_CAPSULE_ERR_NO_LINK);
        }
        else if (byte == 0xD0)
        {
            SetTx(0xFE);
        }
        break;

    case GB_STATE_GEN1_ROOM_WAIT:
        if ((byte & 0xF0) == 0x60)
        {
            // The Gen I console handshake can use any 0x6X action byte
            // (it is 0x60 on the first use and can carry the previous trade
            // menu action when the room is used again).  Answer with 0x60;
            // only the high nibble is checked by Red/Blue/Yellow.
            SetTx(0x60);
        }
        else if (byte == 0xFD)
        {
            StartBlock(TRUE);
            ProcessBulkByte(byte);
        }
        break;

    case GB_STATE_BULK:
        if (!sSendSynced && byte == 0xFD)
            sSendSynced = TRUE;
        ProcessBulkByte(byte);
        break;

    case GB_STATE_EXIT:
        if (byte == sExitValue
         || (sFrameCounter > 10 && (byte == 0x00 || byte == 0x01 || byte == 0x02)))
        {
            // The peer echoed our exit byte, acknowledged it with 0x00, or
            // has already gone back to the Cable Club receptionist and is
            // probing with 0x01/0x02.  Keep clocking while it keeps sending
            // bytes so its receive and acknowledge frames finish cleanly.
            NoteExitPeerActivity();
        }
        else if (sExitHoldStarted)
        {
            // Any other byte from the peer also proves it is still clocking
            // the link; reset the idle window before tearing it down.
            sExitPeerActive = TRUE;
            sExitIdleFrames = 0;
        }
        break;

    default:
        break;
    }
}

static void ProcessByte(u8 byte)
{
#if TIME_CAPSULE_DEBUG_LOG
    u8 oldState = sState;
    u8 oldSub = sStartState;
#endif

    // SERIAL_NO_DATA_BYTE: the other side had nothing to send on this
    // exchange.  The reference only feeds non-0xFE bytes to the protocol, so
    // 0xFE never advances a table or a buffer.
    if (byte == 0xFE)
        return;

    sNoDataFrames = 0;
    sGotDataFrame = TRUE;
    ProcessByteInner(byte);

#if TIME_CAPSULE_DEBUG_LOG
    if (sState != oldState || sStartState != oldSub)
        TC_LOGI("TRANS rx=%02X state %u->%u sub %u->%u idx %u tx=%02X",
                 byte, oldState, sState, oldSub, sStartState, sBufferCounter, sTxByte);
#endif
}

// Waits (bounded by one scanline window) for the pending transfer.
static bool8 WaitReply(u8 *rx)
{
    u16 start = REG_VCOUNT;

    while (!GbLink_Poll(rx))
    {
        if ((u16)(REG_VCOUNT - start) >= GB_LINK_REPLY_LINES)
            return FALSE;
    }

    return TRUE;
}

// The other game has to keep answering.  When it stops sending bytes its
// console was turned off or the cable was pulled.
static void CheckPeerIsAlive(void)
{
    u16 timeout;

    switch (sState)
    {
    case GB_STATE_CONNECT:
        // The GB is at the Cable Club receptionist: it may still be
        // discovering the link, saving the game or waiting for its player.
        // The reference master routine has no timeout here; the GB's own
        // link timeout is the one that decides.  Cancelling with B is always
        // possible on the GBA side.
        return;

    case GB_STATE_GEN2:
        // Between trades the GB player thinks at its menu; the GB keeps
        // answering 0xFE, so there is nothing to time out.
        if (sStartState == TC_START_DON)
            return;

        // The room sync, the start-trade handshake and the wait for the GB
        // player to press A at the console are controlled by the other game.
        // pokecrystal itself keeps retrying (CheckLinkTimeout_Gen2) and only
        // reports a timeout after its own frames counter expires, so the GBA
        // must not give up first.  Only the actual block exchange, where both
        // sides are streaming data, has a bounded timeout.
        if (sStartState == TC_START_PAR)
            timeout = GB_LINK_ALIVE_TIMEOUT;
        else
            return;
        break;

    case GB_STATE_GEN1_SYNC:
    case GB_STATE_GEN1_ROOM_WAIT:
        // Same as above: wait for the Gen I/II player, never time out.
        return;

    case GB_STATE_BULK:
        timeout = GB_LINK_ALIVE_TIMEOUT;
        break;

    default:
        return;
    }

    if (++sNoDataFrames > timeout)
        SetError(TIME_CAPSULE_ERR_LINK_LOST);
}

// ---------------------------------------------------------------------------
// Public interface
// ---------------------------------------------------------------------------

void GbProtocol_Init(u8 room)
{
    TC_LOGI("INIT room=%u", room);
    GbProtocol_Shutdown();

    sState = GB_STATE_CONNECT;
    sGen = TIME_CAPSULE_GEN_NONE;
    sRoom = room;
    // EonEmerald defaults to the master role until the link negotiation
    // resolves it with GbProtocol_ResolveRole()/GbProtocol_SetRole().
    sRole = TIME_CAPSULE_ROLE_UNKNOWN;
    sResult = GB_PROTO_RESULT_ONGOING;
    sActive = TRUE;
    sFinished = FALSE;
    sPartyReady = FALSE;
    sPartyCheckPending = FALSE;
    sPendingEstablishesLink = FALSE;
    sLinkEstablished = FALSE;
    sPostTradeReexchange = FALSE;
    sFrameCounter = 0;
    sBulkCount = 0;
    sBulkStarted = FALSE;
    sSendSynced = FALSE;
    sSendChunk = 0;
    sSendPos = 0;
    sSendSize = 0;
    sSendOffset = 0;
    sHasTradeCmd = FALSE;
    sPeerExited = FALSE;
    sNoDataFrames = 0;
    sNoReplyFrames = 0;
    sNoArmedFrames = 0;
    sMenuSilentFrames = 0;
    sGotDataFrame = FALSE;
    sTradeMenuActive = FALSE;
    sSuccessDone = FALSE;
    sSuccessHoldFrames = 0;
    sStartReexchangeGuard = 0;
    sExitHoldStarted = FALSE;
    sExitPeerActive = FALSE;
    sExitIdleFrames = 0;
    sSuccessValue = 0;
    sSuccessPrepared = FALSE;
    sTradingState = TC_TRADE_NO_INFO;
    sSelectionOut = 0;
    TcClearConfirmOut();
    sReceivedOnce = FALSE;
    sPeerCancelPending = FALSE;
    sIgnorePeerCancel = FALSE;
    sCancelAckSeen = FALSE;
    sLocalCancelPeerSeen = FALSE;
    sPostCancelFrames = 0;
    sWaitingAtSeat = FALSE;
    sLastPeerAction = 0xFF;
    sAcceptPending = FALSE;
    sPeerConfirmed = FALSE;
    sSelectionHoldFrames = 0;
    sSlaveClockedFrame = FALSE;
    sSlaveIdleFrames = 0;
    sSlaveRoomGraceFrames = 0;
    sSlaveLeaveCandidate = FALSE;
    sSlaveLeaveFrames = 0;
    sStartState = TC_START_UNK;
    sBufferCounter = 0;
    sSizesIndex = 0;
    sBasePos = 0;
    sBasePosOut = 0;
    sBufferCounterOut = 0;
    sSynTransmitted = 0;
    sSynRequired = MIN_WAIT_FOR_SYN;
    sHasTransmittedSyn = FALSE;
    sRoleNegotiationArmed = FALSE;
    sRoleNegotiationFrames = 0;

    TcApplyRoleTables();

    GbLink_Init();
    // Start as a clock-slave listener for a short negotiation window.  If the
    // GB is already clocking the link we resolve to slave; otherwise the
    // timeout falls back to the historical master role.
    GbLink_ListenAsSlave();

#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC build: posttrade-2 %s %s", __DATE__, __TIME__);
#endif

    // Slave discovery preload: the first externally clocked probe is answered
    // with 0x02 by ResolveRole(); SEND_NO_INFO keeps the GB master probing
    // until the role is accepted.
    sTxByte = SEND_NO_INFO;
}

void GbProtocol_Shutdown(void)
{
    if (sActive)
        TC_LOGI("SHUT st=%u/%u/%u res=%u fin=%u", sState, sStartState, sTradingState, sResult, sFinished);
    if (sActive && TcIsSlave())
        GbLink_LockSlaveIrq();
    GbLink_Shutdown();
    sActive = FALSE;
    sPartyCheckPending = FALSE;
    sPendingEstablishesLink = FALSE;
    sLinkEstablished = FALSE;
    sPostTradeReexchange = FALSE;
    sRole = TIME_CAPSULE_ROLE_UNKNOWN;
    sRoleNegotiationArmed = FALSE;
    sRoleNegotiationFrames = 0;
    sSlaveClockedFrame = FALSE;
    sSlaveIdleFrames = 0;
    sSlaveRoomGraceFrames = 0;
    sSlaveLeaveCandidate = FALSE;
    sSlaveLeaveFrames = 0;
    sLocalCancelPeerSeen = FALSE;
    sState = GB_STATE_IDLE;
}

static void TcApplyRole(u8 role)
{
    sRole = role;
    TcApplyRoleTables();
}

void GbProtocol_SetRole(u8 role)
{
    if (role != TIME_CAPSULE_ROLE_UNKNOWN
     && role != TIME_CAPSULE_ROLE_MASTER
     && role != TIME_CAPSULE_ROLE_SLAVE)
        return;

    if (sActive && sRole == TIME_CAPSULE_ROLE_SLAVE)
        GbLink_LockSlaveIrq();

    TcApplyRole(role);
    sRoleNegotiationArmed = FALSE;
    sRoleNegotiationFrames = 0;

    if (sActive)
    {
        if (role == TIME_CAPSULE_ROLE_SLAVE)
        {
            // Configure external-clock SIO and the serial IRQ path, then arm
            // the initial byte with the serial IRQ temporarily masked.
            GbLink_SetRole(GB_LINK_ROLE_SLAVE);
            if (sState == GB_STATE_CONNECT)
                sTxByte = SEND_NO_INFO;
            if (sState != GB_STATE_IDLE && sState != GB_STATE_DONE
             && sState != GB_STATE_ERROR)
            {
                GbLink_LockSlaveIrq();
                GbLink_Start(sTxByte);
                GbLink_UnlockSlaveIrq();
            }
        }
        else if (role == TIME_CAPSULE_ROLE_MASTER)
        {
            GbLink_SetRole(GB_LINK_ROLE_MASTER);
            if (sState == GB_STATE_CONNECT)
                sTxByte = 0x01;
        }
        else
        {
            GbLink_ListenAsSlave();
            if (sState == GB_STATE_CONNECT)
                sTxByte = SEND_NO_INFO;
        }
    }

    if (sActive && TcIsSlave() && sRole == TIME_CAPSULE_ROLE_SLAVE)
        GbLink_UnlockSlaveIrq();
}

void GbProtocol_ResolveRole(bool8 clockedInternally, u8 received)
{
    u8 role = clockedInternally ? TIME_CAPSULE_ROLE_MASTER
                                : TIME_CAPSULE_ROLE_SLAVE;

    TC_LOGI("ROLE resolve %s rx=%02X", (role == TIME_CAPSULE_ROLE_MASTER) ? "master" : "slave", received);

    if (sActive && sRole == TIME_CAPSULE_ROLE_SLAVE)
        GbLink_LockSlaveIrq();

    TcApplyRole(role);
    sRoleNegotiationArmed = FALSE;
    sRoleNegotiationFrames = 0;

    if (!sActive)
        return;

    if (role == TIME_CAPSULE_ROLE_SLAVE)
    {
        // Configure external-clock SIO + serial IRQ before setting/arming the
        // final response byte so the first interrupt cannot race the state.
        GbLink_SetRole(GB_LINK_ROLE_SLAVE);
        GbLink_LockSlaveIrq();
        if (sState == GB_STATE_CONNECT)
        {
            // The link layer clocked us externally: answer the master probe
            // with 0x02 on the next exchange.  A probe byte itself is left
            // for CONNECT handling; a real marker is dispatched immediately.
            sTxByte = 0x02;
            if (received != 0x00 && received != SEND_NO_INFO
             && received != 0x01 && received != 0x02)
                ProcessByteInner(received);
        }
        if (sState != GB_STATE_IDLE && sState != GB_STATE_DONE
         && sState != GB_STATE_ERROR)
            GbLink_Start(sTxByte);
        GbLink_UnlockSlaveIrq();
    }
    else if (role == TIME_CAPSULE_ROLE_MASTER)
    {
        GbLink_SetRole(GB_LINK_ROLE_MASTER);
        if (sState == GB_STATE_CONNECT)
        {
            sTxByte = 0x01;
            if (received != 0x00 && received != SEND_NO_INFO
             && received != 0x01 && received != 0x02)
                ProcessByteInner(received);
        }
    }
    else
    {
        GbLink_ListenAsSlave();
        if (sState == GB_STATE_CONNECT)
            sTxByte = SEND_NO_INFO;
    }
}

u8 GbProtocol_GetRole(void)
{
    return sRole;
}

bool8 GbProtocol_IsMaster(void)
{
    // UNKNOWN keeps the historical master-compatible behaviour.
    return sRole != TIME_CAPSULE_ROLE_SLAVE;
}

static void TcResolveRoleMasterFallback(void)
{
    TC_LOGI("ROLE negotiation timeout -> master");
    sRoleNegotiationArmed = FALSE;
    sRoleNegotiationFrames = 0;
    GbProtocol_ResolveRole(TRUE, SEND_NO_INFO);
}

// Listens as a clock slave for a bounded window.  Any externally clocked byte
// that is not a legacy-bridge instant completion resolves the role to slave;
// otherwise the timeout falls back to master so neither role can hang.
static void TcUpdateRoleNegotiation(void)
{
    u8 rx;

    if (sState == GB_STATE_EXIT)
    {
        GbProtocol_ResolveRole(TRUE, SEND_NO_INFO);
        return;
    }

    if (!sRoleNegotiationArmed)
    {
        GbLink_Start(SEND_NO_INFO);
        sRoleNegotiationArmed = TRUE;

        // The current mGBA bridge (before the GB-master path) auto-completes
        // an external-clock transfer in ~512 cycles (< 1 scanline).  A real
        // GB master clock is at least ~1 ms.  Discard completions this fast.
        GbLink_WaitLines(GB_ROLE_NEGOTIATE_SETTLE_LINES);
        if (GbLink_Poll(&rx))
        {
            sRoleNegotiationArmed = FALSE;
            if (++sRoleNegotiationFrames >= GB_ROLE_NEGOTIATE_FRAMES)
                TcResolveRoleMasterFallback();
            return;
        }

        if (++sRoleNegotiationFrames >= GB_ROLE_NEGOTIATE_FRAMES)
            TcResolveRoleMasterFallback();
        return;
    }

    if (GbLink_Poll(&rx))
    {
        TC_LOGI("ROLE external clock rx=%02X", rx);
        GbProtocol_ResolveRole(FALSE, rx);
        return;
    }

    if (++sRoleNegotiationFrames >= GB_ROLE_NEGOTIATE_FRAMES)
        TcResolveRoleMasterFallback();
}

u8 GbProtocol_OnSlaveByte(u8 rx)
{
    if (!sActive || !TcIsSlave())
        return SEND_NO_INFO;

    sSlaveClockedFrame = TRUE;
    if (sState == GB_STATE_DONE || sState == GB_STATE_IDLE)
        return SEND_NO_INFO;

    // Out-of-band completion from the GBA GBLink driver when the GB core
    // reset or detached while an external-clock transfer was armed.  It is
    // only unambiguous outside the PAR/BULK block payloads (which may contain
    // any byte) and outside CONNECT.
    if (rx == GB_SLAVE_DETACH_BYTE)
    {
        if (sState == GB_STATE_GEN1_ROOM_WAIT
         || (sState == GB_STATE_GEN2 && sStartState == TC_START_WAI))
        {
            MarkPeerLeft();
            return SEND_NO_INFO;
        }
        if ((sState == GB_STATE_GEN2 && sStartState != TC_START_PAR)
         || sState == GB_STATE_GEN1_SYNC)
        {
            SetError(TIME_CAPSULE_ERR_LINK_LOST);
            GbLink_Shutdown();
            return SEND_NO_INFO;
        }
    }

    // Any non-zero externally clocked byte (0x75 from a new console use,
    // etc.) proves the GB did not just run WaitForOtherPlayerToExit.
    if (rx != 0x00)
        sSlaveLeaveCandidate = FALSE;
    ProcessByte(rx);
    if (sState == GB_STATE_BULK)
        sTxByte = NextTxByteGen1();
    TcRefreshTradeTxByte();
    return sTxByte;
}

static void TcUpdateFrame(void)
{
    u8 i;
    u8 rx;
    bool8 gotReply = FALSE;
#if TIME_CAPSULE_DEBUG_LOG
    u8 traceTx[GB_LINK_BYTES_FRAME];
    u8 traceRx[GB_LINK_BYTES_FRAME];
    u8 traceTxCount = 0;
    u8 traceRxCount = 0;
    u8 traceStop = 0;
    bool8 traceData = FALSE;
    u8 traceFeCount = 0;
    char traceTxStr[GB_LINK_BYTES_FRAME * 3 + 1];
    char traceRxStr[GB_LINK_BYTES_FRAME * 3 + 1];
#endif

    if (!sActive || sState == GB_STATE_DONE || sState == GB_STATE_IDLE)
        return;

    {
        bool8 gotDataFromIsr = TcIsSlave() ? sGotDataFrame : FALSE;
        bool8 gotSlaveClock = TcIsSlave() ? sSlaveClockedFrame : FALSE;
        sGotDataFrame = FALSE;
        sSlaveClockedFrame = FALSE;

    // Party validation and block building are deferred to the next frame
    // boundary.  Doing GetMonData/party conversion inside the 14-byte SIO
    // burst pauses the GBA clock master long enough for Crystal's serial
    // exchange to time out and retry, which made the connection take minutes.
    if (sPartyCheckPending)
    {
        u16 arg1 = 0;
        u16 arg2 = 0;
        u8 result;

        sPartyCheckPending = FALSE;
        TC_LOGI("PEND gen=%u", sGen);
        TcSetSizes();
        if (sGen == TIME_CAPSULE_GEN_2)
        {
            if (!TcBuildOutBuffer())
            {
                result = GbConvert_CheckParty(sGen, &arg1, &arg2);
                TC_LOGI("PEND FAIL res=%u mon=%u mv=%u", result, arg1, arg2);
                SetError(result != TIME_CAPSULE_OK ? result : TIME_CAPSULE_ERR_SPECIES);
                return;
            }
        }
        else
        {
            result = GbConvert_CheckParty(sGen, &arg1, &arg2);
            if (result != TIME_CAPSULE_OK)
            {
                TC_LOGI("PEND FAIL res=%u mon=%u mv=%u", result, arg1, arg2);
                SetError(result);
                return;
            }
            if (!TcBuildOutBuffer())
            {
                SetError(TIME_CAPSULE_ERR_SPECIES);
                return;
            }
        }
        if (sPendingEstablishesLink)
        {
            sPendingEstablishesLink = FALSE;
            sLinkEstablished = TRUE;
        }
    }

    sFrameCounter++;

    // Both-cancel hold timed out without the partner's 0x00 acknowledge:
    // go back to waiting for the next console use anyway.
    if (sTradingState == TC_TRADE_POST_CANCEL
     && ++sPostCancelFrames > GB_POST_CANCEL_RESET_FRAMES)
        TcResetForNextExchange();

    // Hold the success byte for the rest of Crystal's receive/acknowledge
    // frames before the caller starts the next CheckLinkTimeout.
    if (sSuccessHoldFrames)
    {
        sSuccessHoldFrames--;
        if (sSuccessHoldFrames == 0)
            TC_LOGI("SUCC hold expired");
    }

    // The trade is complete when the GB starts its next CheckLinkTimeout.
    // If it never comes back (for example the player turned the GB off right
    // after saving), release the GBA trade animation instead of hanging.
    if (sState == GB_STATE_GEN2 && sTradingState == TC_TRADE_HAVE_SUCCESS && !sSuccessDone)
    {
        if (++sSuccessWaitFrames > GB_SUCCESS_TIMEOUT)
        {
            sSuccessDone = TRUE;
            sSuccessHoldFrames = 0;
            sReexchangeStarted = FALSE;
        }
    }

    if ((sState == GB_STATE_BULK) && sFrameCounter > GB_BULK_TIMEOUT)
        SetError(TIME_CAPSULE_ERR_TIMEOUT);

    if (sPostTradeReexchange && sState == GB_STATE_GEN2
     && sFrameCounter > GB_REEXCHANGE_TIMEOUT)
        SetError(TIME_CAPSULE_ERR_TIMEOUT);

    CheckPeerIsAlive();

    // One full frame of selection hold: the offer stays on the wire for the
    // rest of the current frame, then the refresh switches to the new phase.
    if (sSelectionHoldFrames)
        sSelectionHoldFrames--;

    // The master clocks itself; one byte per ~12 scanlines, six per frame.
    // In slave mode the GB master drives the clock: the serial IRQ in
    // gb_link.c receives each externally clocked byte, calls
    // GbProtocol_OnSlaveByte() and re-arms the next outgoing byte.  Here the
    // main loop only refreshes the preloaded trade-menu byte and repairs an
    // unarmed transfer after a reset.
    if (TcIsSlave())
    {
        TcRefreshTradeTxByte();
        GbLink_UpdateSlaveTx(sTxByte);
        if (!GbLink_IsBusy() && sState != GB_STATE_DONE
         && sState != GB_STATE_IDLE && sState != GB_STATE_ERROR)
        {
            GbLink_Start(sTxByte);
        }
    }
    else
    {
        for (i = 0; i < GB_LINK_BYTES_FRAME; i++)
        {
            if (!sActive)
            {
#if TIME_CAPSULE_DEBUG_LOG
                traceStop = 4;
#endif
                break;
            }

            if (!GbLink_IsBusy())
            {
                // Re-derive the trade-menu byte from the current phase on every
                // transfer.  This is what prevents a stale selection/accept byte
                // from remaining on the wire while the other side is silent.
                TcRefreshTradeTxByte();

                GbLink_WaitLines(GB_LINK_PACE_LINES);
                GbLink_Start(sTxByte);
#if TIME_CAPSULE_DEBUG_LOG
                if (traceTxCount < ARRAY_COUNT(traceTx))
                    traceTx[traceTxCount++] = sTxByte;
#endif
            }

            if (!WaitReply(&rx))
            {
#if TIME_CAPSULE_DEBUG_LOG
                traceStop = 2;
#endif
                break;
            }
            gotReply = TRUE;
#if TIME_CAPSULE_DEBUG_LOG
            if (traceRxCount < ARRAY_COUNT(traceRx))
                traceRx[traceRxCount++] = rx;
            if (rx == SEND_NO_INFO)
                traceFeCount++;
            else
                traceData = TRUE;
#endif

            ProcessByte(rx);
            sTxByte = (sState == GB_STATE_BULK) ? NextTxByteGen1() : sTxByte;

            // Do not clock further bytes until the deferred party validation and
            // block build have run at the next frame boundary.
            if (sPartyCheckPending)
            {
#if TIME_CAPSULE_DEBUG_LOG
                traceStop = 3;
#endif
                break;
            }
        }
    }

    // A GB game that leaves the trade room resets its serial connection:
    // it stops arming and completing external-clock transfers.  While we
    // are waiting in the room for the GB player to use the trade console
    // (TC_START_WAI / GEN1_ROOM_WAIT) there is no other link timeout, so a
    // sustained period with no live-peer evidence means the GB player
    // abandoned the room.  Map transitions can briefly disable the GB's
    // serial IRQ, hence the generous windows.  Do not run this probe during
    // an active block exchange or the post-trade save (they have their own
    // timeouts and the GB may legitimately have interrupts busy).
    if (sSlaveRoomGraceFrames)
        sSlaveRoomGraceFrames--;

    if (sSlaveLeaveCandidate)
    {
        if (sSlaveLeaveFrames > 0)
            sSlaveLeaveFrames--;
        if (sSlaveLeaveFrames == 0)
        {
            sSlaveLeaveCandidate = FALSE;
            if (sActive && !sPeerExited && !sFinished
             && sState != GB_STATE_DONE && sState != GB_STATE_IDLE)
            {
                MarkPeerLeft();
                return;
            }
        }
    }

    if (!TcIsSlave() && sLinkEstablished && !sPeerExited
     && sState != GB_STATE_CONNECT && sState != GB_STATE_EXIT
     && sState != GB_STATE_ERROR && sState != GB_STATE_DONE)
    {
        bool8 roomWaiting =
            (sState == GB_STATE_GEN2 && sStartState == TC_START_WAI)
         || sState == GB_STATE_GEN1_ROOM_WAIT;
        bool8 menuWaiting = sTradeMenuActive
            && sState == GB_STATE_GEN2 && sStartState == TC_START_DON;
        bool8 menuStreaming = sTradeMenuActive && !menuWaiting;

        if (roomWaiting || menuWaiting)
        {
            if (gotReply)
            {
                sNoReplyFrames = 0;
            }
            else if (++sNoReplyFrames > GB_NO_REPLY_LEFT_FRAMES)
            {
                if (menuWaiting)
                    SetError(TIME_CAPSULE_ERR_LINK_LOST);
                else
                    MarkPeerLeft();
                return;
            }

            // Also verify that the GB still arms the external-clock
            // transfers.  A GB that walked out of the room (or was turned
            // off) resets its serial connection and stops arming them.
            if (GbLink_ProbePeerReady(12))
            {
                sNoArmedFrames = 0;
            }
            else if (++sNoArmedFrames > GB_NO_ARMED_LEFT_FRAMES)
            {
                if (menuWaiting)
                    SetError(TIME_CAPSULE_ERR_LINK_LOST);
                else
                    MarkPeerLeft();
                return;
            }
        }
        else
        {
            sNoReplyFrames = 0;
            sNoArmedFrames = 0;
        }

        // In the trade menu but still inside the initial trade-menu exchange
        // (start-timeout handshake / party block streaming): data bytes must
        // keep arriving.  The GB streams continuously there, unlike the idle
        // menu where only 0xFE is sent, so a sustained absence means the GB
        // was turned off or disconnected -> Communication error screen.
        if (menuStreaming)
        {
            if (sGotDataFrame || gotDataFromIsr)
                sMenuSilentFrames = 0;
            else if (++sMenuSilentFrames > GB_NO_REPLY_LEFT_FRAMES)
            {
                SetError(TIME_CAPSULE_ERR_LINK_LOST);
                return;
            }
        }
        else
        {
            sMenuSilentFrames = 0;
        }
    }
    else if (TcIsSlave() && sLinkEstablished && !sPeerExited
     && sState != GB_STATE_CONNECT && sState != GB_STATE_EXIT
     && sState != GB_STATE_ERROR && sState != GB_STATE_DONE)
    {
        // Slave liveness: the GB master drives the clock and goes silent
        // between link routines, so silence in the idle room/menu is normal
        // and uses the long fallback timers above.  WaitForOtherPlayerToExit
        // is detected explicitly through its 0x00 byte; during an active
        // trade-menu exchange the GB clocks every frame, so missing data for
        // 90 frames is a real disconnect just like the master path.
        bool8 roomWaiting =
            (sState == GB_STATE_GEN2 && sStartState == TC_START_WAI)
         || sState == GB_STATE_GEN1_ROOM_WAIT;
        bool8 menuWaiting = sTradeMenuActive
            && sState == GB_STATE_GEN2 && sStartState == TC_START_DON;
        bool8 menuStreaming = sTradeMenuActive && !menuWaiting;

        if (roomWaiting || menuWaiting)
        {
            if (gotSlaveClock)
            {
                sSlaveIdleFrames = 0;
            }
            else if (++sSlaveIdleFrames
                  > (menuWaiting ? GB_SLAVE_MENU_SILENT_FRAMES
                                 : GB_SLAVE_ROOM_SILENT_FRAMES))
            {
                if (menuWaiting)
                    SetError(TIME_CAPSULE_ERR_LINK_LOST);
                else
                    MarkPeerLeft();
                return;
            }
        }
        else
        {
            sSlaveIdleFrames = 0;
        }

        if (menuStreaming)
        {
            if (gotDataFromIsr)
                sMenuSilentFrames = 0;
            else if (++sMenuSilentFrames > GB_NO_REPLY_LEFT_FRAMES)
            {
                SetError(TIME_CAPSULE_ERR_LINK_LOST);
                return;
            }
        }
        else
        {
            sMenuSilentFrames = 0;
        }
    }

    switch (sState)
    {
    case GB_STATE_CONNECT:
        break;

    case GB_STATE_EXIT:
        if (sFrameCounter > GB_EXIT_TIMEOUT)
        {
            FinishExit();
        }
        else if (sExitHoldStarted)
        {
            if (sExitPeerActive)
            {
                sExitPeerActive = FALSE;
                sExitIdleFrames = 0;
            }
            else if (sExitIdleFrames < 0xFF)
            {
                sExitIdleFrames++;
                if (sExitIdleFrames >= ((sGen == TIME_CAPSULE_GEN_2)
                                        ? GB_EXIT_IDLE_FRAMES_GEN2
                                        : GB_EXIT_IDLE_FRAMES_GEN1))
                    FinishExit();
            }
        }
        break;

    case GB_STATE_ERROR:
        if (sFrameCounter > GB_ERROR_DISPLAY_FRAMES)
        {
            sFinished = TRUE;
            GbLink_Shutdown();
            sState = GB_STATE_DONE;
        }
        break;

    default:
        break;
    }

#if TIME_CAPSULE_DEBUG_LOG
    if (TIME_CAPSULE_TRACE_FRAMES && traceData && (traceTxCount != 0 || traceRxCount != 0))
    {
        TcFormatBytes(traceTxStr, traceTx, traceTxCount);
        TcFormatBytes(traceRxStr, traceRx, traceRxCount);
        TC_LOGI("F%u S%u/%u/%u idx%u tx%u[%s] rx%u[%s] x%u e%u",
                sFrameCounter, sState, sStartState, sTradingState,
                sBufferCounter, traceTxCount, traceTxStr,
                traceRxCount, traceRxStr, traceStop, sResult);
    }
    else if (traceStop == 2)
    {
        TC_LOGI("F%u S%u/%u/%u idx%u reply timeout", sFrameCounter, sState,
                sStartState, sTradingState, sBufferCounter);
    }
    else if ((sFrameCounter % 300) == 0)
    {
        GbLink_LogDebug();
        TC_LOGI("idle F%u S%u/%u/%u idx%u tx=%02X no=%u fe=%u e%u sh%u p%u%u g%u",
                sFrameCounter, sState, sStartState, sTradingState,
                sBufferCounter, sTxByte, sNoDataFrames, traceFeCount, sResult,
                sSuccessHoldFrames, sPartyCheckPending, sPostTradeReexchange,
                sLinkEstablished);
    }
#endif
    }
}

// Public entry point: resolve the role first (bounded slave listen, master
// fallback) and mask the slave serial IRQ around frame-boundary state updates
// so the ISR and main loop never race on the protocol buffers.
void GbProtocol_Update(void)
{
    if (!sActive || sState == GB_STATE_DONE || sState == GB_STATE_IDLE)
        return;

    if (sRole == TIME_CAPSULE_ROLE_UNKNOWN)
    {
        TcUpdateRoleNegotiation();
        return;
    }

    TcLockSlaveLink();
    TcUpdateFrame();
    TcUnlockSlaveLink();
}

bool8 GbProtocol_IsActive(void)
{
    return sActive;
}

bool8 GbProtocol_IsReady(void)
{
    return sPartyReady;
}

bool8 GbProtocol_IsExchangeStarted(void)
{
    // Gen I/II start the trade-menu data exchange only when the player uses
    // the console in the Cable Club room: Gen II runs CheckLinkTimeout_Gen2
    // (0x75/0x76, start table STA/SYN/PAR) and Gen I sends the 0xFD block
    // preamble (GB_STATE_BULK).  The receptionist phase (ENT/WAI) is not an
    // exchange yet.
    if (sState == GB_STATE_BULK)
        return TRUE;
    if (sState == GB_STATE_GEN2
     && sStartState != TC_START_UNK
     && sStartState != TC_START_ENT
     && sStartState != TC_START_WAI
     && sTradingState != TC_TRADE_POST_CANCEL)
        return TRUE;
    return FALSE;
}

bool8 GbProtocol_IsLinkEstablished(void)
{
    return sLinkEstablished;
}

bool8 GbProtocol_IsError(void)
{
    return sResult != GB_PROTO_RESULT_ONGOING && sResult != TIME_CAPSULE_OK;
}

bool8 GbProtocol_IsFinished(void)
{
    return sFinished;
}

bool8 GbProtocol_IsExiting(void)
{
    return sState == GB_STATE_EXIT;
}

bool8 GbProtocol_PeerLeft(void)
{
    return sPeerExited;
}

u8 GbProtocol_GetResult(void)
{
    return sResult;
}

u8 GbProtocol_GetGeneration(void)
{
    return sGen;
}

bool8 GbProtocol_HasTradeCommand(void)
{
    return sHasTradeCmd;
}

u16 GbProtocol_GetTradeCommand(void)
{
    return sTradeCmd;
}

u16 GbProtocol_GetTradeArg(void)
{
    return sTradeArg;
}

void GbProtocol_ClearTradeCommand(void)
{
    sHasTradeCmd = FALSE;
}

static void TcSendTradeCommand(u16 cmd, u16 arg)
{
    u8 base = TradeBase();

#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC trade: cmd=%u arg=%u state=%u", cmd, arg, sTradingState);
#endif

    switch (cmd)
    {
    case LINKCMD_READY_TO_TRADE:
        // Start of the selection exchange.  A new offer restarts the peer
        // debounce and the "space things out" counter, exactly like
        // try_to_offer() in communicator.c.  Only the selection output is
        // set here; the confirmation output is explicitly invalid.
        sReceivedOnce = FALSE;
        sLastPeerAction = 0xFF;
        sSynTransmitted = 0;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sCancelAckSeen = FALSE;
        sSelectionOut = arg & 0xF;
        TcClearConfirmOut();
        sTradingState = TC_TRADE_HAVE_OFFER;
        break;

    case LINKCMD_INIT_BLOCK:
        // Our player accepted.  The selection exchange may still be running
        // (HAVE_OFFER) or Crystal may still be acknowledging it (WAIT_ACK).
        // Keep the selection phase on the wire until it finishes; 0x72 is
        // presented afterwards.  Sending it early would make Crystal record
        // 0x72 (accept) as our party slot.
        if (sTradingState == TC_TRADE_HAVE_OFFER
         || sTradingState == TC_TRADE_WAIT_ACK
         || sTradingState == TC_TRADE_WAIT_CONFIRM)
        {
            sAcceptPending = TRUE;
            break;
        }

        sReceivedOnce = FALSE;
        sLastPeerAction = 0xFF;
        sSynTransmitted = 0;
        sPeerCancelPending = FALSE;
        sIgnorePeerCancel = FALSE;
        sCancelAckSeen = FALSE;
        TcSetConfirmOut(ACCEPT_VALUE);
        sTradingState = TC_TRADE_HAVE_ACCEPT;

        if (sPeerConfirmed)
        {
            // Crystal already confirmed; the GB may have stopped repeating
            // 0x72, so tell the menu immediately.
            TcReportTradeCommand(base + ACCEPT_VALUE, LINKCMD_INIT_BLOCK, 0);
        }
        break;

    case LINKCMD_READY_CANCEL_TRADE:
        // Local player declined the confirmation prompt: present 0x71/0x61
        // during the confirmation exchange so Crystal sees the decline.
        sReceivedOnce = FALSE;
        sLastPeerAction = 0xFF;
        sSynTransmitted = 0;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sPeerCancelPending = FALSE;
        sIgnorePeerCancel = FALSE;
        sCancelAckSeen = FALSE;
        TcSetConfirmOut(DECLINE_VALUE);
        sTradingState = TC_TRADE_HAVE_ACCEPT;
        break;

    case LINKCMD_REQUEST_CANCEL:
        // Local player chose Cancel trade? YES.  This is the Gen I/II 0xF
        // cancel action: present it on the wire but stay in the trade menu.
        // Crystal's menu is not closed; it only leaves after both games send
        // the cancel byte (BOTH_CANCEL) or a peer really leaves the room.
        sReceivedOnce = FALSE;
        sLastPeerAction = 0xFF;
        sSynTransmitted = 0;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sCancelAckSeen = FALSE;
        sLocalCancelPeerSeen = FALSE;
        TcClearConfirmOut();
        sTradingState = TC_TRADE_LOCAL_CANCEL;
        break;

    case LINKCMD_PLAYER_CANCEL_TRADE:
    case LINKCMD_PARTNER_CANCEL_TRADE:
        // The cancel exchange resolved: one side wanted to cancel while the
        // other presented a Pokemon.  Both games stay in the trade menu.  Go
        // back to idle (0xFE) so Crystal's cancel byte can never leak into a
        // later selection as a party slot (0x71 is slot 1).
        sReceivedOnce = FALSE;
        sLastPeerAction = 0xFF;
        sSynTransmitted = 0;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sPeerCancelPending = FALSE;
        sIgnorePeerCancel = TRUE;
        sCancelAckSeen = FALSE;
        sLocalCancelPeerSeen = FALSE;
        TcClearConfirmOut();
        sTradingState = TC_TRADE_NO_INFO;
        break;

    case LINKCMD_BOTH_CANCEL_TRADE:
        // Both games chose cancel: this is the synchronized trade-menu exit.
        // Keep presenting the cancel byte until Crystal finishes its receive
        // frames (its 0x00 acknowledge signals that), then reset for a fresh
        // console exchange so the room can be used again without leaving.
        sReceivedOnce = FALSE;
        sLastPeerAction = 0xFF;
        sSynTransmitted = 0;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sPeerCancelPending = FALSE;
        sIgnorePeerCancel = FALSE;
        TcClearConfirmOut();
        sPartyReady = FALSE;
        if (sCancelAckSeen)
        {
            TcResetForNextExchange();
            return;
        }
        sTradingState = TC_TRADE_POST_CANCEL;
        sPostCancelFrames = 0;
        sTxByte = base + CANCEL_VALUE;
        return;

    case LINKCMD_START_TRADE:
        // The success nybble is prepared when the trade menu has stored the
        // final selections (CB_WaitToStartTrade), not here: this command is
        // queued as soon as both players confirm, before the menu writes
        // gSelectedTradeMonPositions.  Preparing it from stale positions
        // would send 0x70 for a Mew/Celebi trade.
        sSuccessPrepared = FALSE;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sPeerCancelPending = FALSE;
        sIgnorePeerCancel = FALSE;
        sCancelAckSeen = FALSE;
        break;

    case LINKCMD_READY_FINISH_TRADE:
        GbProtocol_StartSuccess();
        break;

    default:
        // SET_MONS_TO_TRADE and the other menu-only commands have no Gen I/II
        // wire representation.  They must not reset the peer debounce (a
        // 0x72 offer followed by a 0x72 confirm is a legitimate sequence) or
        // clear a confirmation that is already in progress.
        break;
    }

    // The wire byte is always derived from the phase that is now active.
    sTxByte = TcTradeTxByte();

#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC trade: -> state=%u tx=%02X acceptPending=%u peerConfirmed=%u",
                     sTradingState, sTxByte, sAcceptPending, sPeerConfirmed);
#endif
}

void GbProtocol_SendTradeCommand(u16 cmd, u16 arg)
{
    TcLockSlaveLink();
    TcSendTradeCommand(cmd, arg);
    if (TcIsSlave())
        GbLink_UpdateSlaveTx(sTxByte);
    TcUnlockSlaveLink();
}

static void TcComputeSuccessValue(void)
{
    u16 playerSpecies = 0;
    u16 partnerSpecies = 0;
    u8 playerIndex = gSelectedTradeMonPositions[0];
    u8 partnerIndex = gSelectedTradeMonPositions[1] % PARTY_SIZE;
    u8 n = 0;

    if (playerIndex < PARTY_SIZE)
        playerSpecies = GetMonData(&gParties[B_TRAINER_PLAYER][playerIndex], MON_DATA_SPECIES);
    partnerSpecies = GetMonData(&gParties[B_TRAINER_OPPONENT_A][partnerIndex], MON_DATA_SPECIES);

    if (playerSpecies == SPECIES_MEW || partnerSpecies == SPECIES_MEW)
        n = 1;
    else if (playerSpecies == SPECIES_CELEBI || partnerSpecies == SPECIES_CELEBI)
        n = 2;

    sSuccessValue = n;
    sSuccessPrepared = TRUE;
}

static void TcStartSuccess(void)
{
    u8 base = TradeBase();

    if (!sSuccessPrepared)
        TcComputeSuccessValue();

    // The protocol may already have entered this phase at the start of the
    // trade animation, the 0x75 fallback may already have started the
    // re-exchange, or the next block stream may even be running (if Crystal
    // finished its save before our animation ended).  Do not wipe the
    // sightings / start table just because the animation callback calls us
    // again on the next frame.
    if (sStartState != TC_START_DON
     || sTradingState == TC_TRADE_HAVE_SUCCESS
     || sReexchangeStarted)
    {
        if (sStartState == TC_START_DON && sTradingState == TC_TRADE_HAVE_SUCCESS)
            sTxByte = base | sSuccessValue;
        return;
    }

    TC_LOGI("SUCC start value=%u gen=%u st=%u/%u/%u", sSuccessValue, sGen, sState, sStartState, sTradingState);
    sSuccessDone = FALSE;
    sSuccessHoldFrames = 0;
    sReexchangeStarted = FALSE;
    sStartReexchangeGuard = 0;
    sSuccessWaitFrames = 0;
    sTradingState = TC_TRADE_HAVE_SUCCESS;
    sReceivedOnce = FALSE;
    sPeerCancelPending = FALSE;
    sLastPeerAction = 0xFF;
    sAcceptPending = FALSE;
    sPeerConfirmed = FALSE;
    sSelectionHoldFrames = 0;
    TcClearConfirmOut();
    sSynTransmitted = 0;
    sTxByte = base | sSuccessValue;
#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC post: success start value=%u tx=%02X", sSuccessValue, sTxByte);
#endif
}

void GbProtocol_StartSuccess(void)
{
    TcLockSlaveLink();
    TcStartSuccess();
    if (TcIsSlave())
        GbLink_UpdateSlaveTx(sTxByte);
    TcUnlockSlaveLink();
}

bool8 GbProtocol_IsSuccessDone(void)
{
    return sSuccessDone && sSuccessHoldFrames == 0;
}

static void TcStartReexchange(void)
{
    if (!sActive || sState == GB_STATE_DONE)
        return;
    TC_LOGI("REEX start gen=%u guard=%u st=%u/%u/%u", sGen, sStartReexchangeGuard, sState, sStartState, sTradingState);
    if (sGen == TIME_CAPSULE_GEN_1)
    {
        // gen1_to_gen1 has no CheckLinkTimeout: after saving, the GB jumps
        // back to Gen2ToGen1LinkComms, sends 0x60 and then the 0xFD preamble
        // of the RNG block.  Wait for that preamble with the Gen I block
        // emitter.
        sState = GB_STATE_GEN1_ROOM_WAIT;
        sStartState = TC_START_UNK;
        sBufferCounter = 0;
        sPartyReady = FALSE;
        sSuccessDone = FALSE;
        sSuccessPrepared = FALSE;
        sReceivedOnce = FALSE;
        sLastPeerAction = 0xFF;
        sAcceptPending = FALSE;
        sPeerConfirmed = FALSE;
        sSelectionHoldFrames = 0;
        sTxByte = SEND_NO_INFO;
        sFrameCounter = 0;
        sNoDataFrames = 0;
        sPostTradeReexchange = TRUE;
        if (TcIsSlave())
            GbLink_UpdateSlaveTx(sTxByte);
        return;
    }

    // Crystal jumps straight from its save back into Gen2ToGen2LinkComms, i.e.
    // into CheckLinkTimeout_Gen2 and then the next block exchange.  Present
    // 0x75 immediately: Crystal's action-5 timeout is only a few frames, and
    // it ignores anything that is not 0x7X while it waits.
    //
    // Drop any half-finished SIO transfer (the reference stops and restarts
    // its transfer at this point).  A stale armed byte from the previous
    // block would otherwise be counted as the first byte of the next one.
    GbLink_ResetTransfer();

    TcSetSizes();
    TcBuildOutBuffer();

    sSizesIndex = 0;
    sBasePos = 0;
    sBasePosOut = 0;
    sHasTransmittedSyn = FALSE;
    sSynTransmitted = 0;
    sBufferCounterOut = 0;
    sTradingState = TC_TRADE_NO_INFO;
    sPartyReady = FALSE;
    sSuccessDone = FALSE;
    sSuccessHoldFrames = 0;
    sSuccessPrepared = FALSE;
    sReceivedOnce = FALSE;
    sLastPeerAction = 0xFF;
    sAcceptPending = FALSE;
    sPeerConfirmed = FALSE;
    sSelectionHoldFrames = 0;
    sState = GB_STATE_GEN2;

    if (!sReexchangeStarted)
        sStartReexchangeGuard = 0;
    sBufferCounter = 0;
    if (TcIsSlave())
    {
        // After saving, the GB master runs CheckLinkTimeout_Gen2 itself.
        // The slave must not pre-empt it with 0x75; wait in WAI for the
        // master's 0x75 and only then enter the start table.
        sStartState = TC_START_WAI;
        sTxByte = SEND_NO_INFO;
    }
    else
    {
        sStartState = TC_START_STA;
        sTxByte = START_TRADE_BYTE_GEN2;
    }
    sReexchangeStarted = FALSE;

#if TIME_CAPSULE_DEBUG_LOG
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC post: reexchange start guard=%u tx=%02X",
                     sStartReexchangeGuard, sTxByte);
#endif

    sFrameCounter = 0;
    sNoDataFrames = 0;
    sNoReplyFrames = 0;
    sNoArmedFrames = 0;
    sPostTradeReexchange = TRUE;

    if (TcIsSlave())
        GbLink_Start(sTxByte);
}

void GbProtocol_StartReexchange(void)
{
    if (!sActive || sState == GB_STATE_DONE)
        return;
    TcLockSlaveLink();
    TcStartReexchange();
    if (TcIsSlave())
        GbLink_UpdateSlaveTx(sTxByte);
    TcUnlockSlaveLink();
}

// Rebuild the outgoing party block after a local evolution.  The re-exchange
// handshake may already be running; only rebuild while the block stream has
// not started (STA/UNK), otherwise the buffer is in use.
static void TcRebuildOutBufferIfIdle(void)
{
    if (!sActive || sState != GB_STATE_GEN2)
        return;

    if (sStartState == TC_START_PAR)
        return;

    TcSetSizes();
    TcBuildOutBuffer();
}

void GbProtocol_RebuildOutBufferIfIdle(void)
{
    TcLockSlaveLink();
    TcRebuildOutBufferIfIdle();
    TcUnlockSlaveLink();
}

void GbProtocol_RequestExit(void)
{
    u8 base = TradeBase();

    TcLockSlaveLink();
    if (!sActive || sState == GB_STATE_DONE || sState == GB_STATE_EXIT)
    {
        TC_LOGI("EXITREQ ignored active=%u st=%u", sActive, sState);
        TcUnlockSlaveLink();
        return;
    }

    TC_LOGI("EXITREQ st=%u/%u/%u", sState, sStartState, sTradingState);
    BeginExit(base + CANCEL_VALUE);
    if (TcIsSlave())
        GbLink_UpdateSlaveTx(sTxByte);
    TcUnlockSlaveLink();
}


