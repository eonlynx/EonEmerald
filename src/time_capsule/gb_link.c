#include "global.h"
#include "config/time_capsule.h"
#include "gpu_regs.h"
#include "main.h"
#include "time_capsule/gb_link.h"
#include "time_capsule/gb_protocol.h"
#include "time_capsule/tc_log.h"

#if TIME_CAPSULE_DEBUG_LOG
#include "gba/isagbprint.h"
#endif

// GBA side of the Gen I/II link.
//
// Master mode (default): normal 8-bit SIO with the internal clock.  Both
// reference implementations do the same (Pokemon-Gen3-to-GenX's
// `init_sio_normal(SIO_MASTER, SIO_8)` and Poke_Transporter_GB's
// `LinkSPI::Mode::MASTER_256KBPS`), and it is what keeps the sides in step:
// the GB cannot shift until the GBA clocks it.
//
// Slave mode: the GB drives the link clock.  The GBA configures normal 8-bit
// SIO without the internal-clock bit, preloads REG_SIODATA8, and waits for the
// GB pulse.  Once the role is resolved, the serial IRQ receives each byte,
// runs the protocol state machine and re-arms the next outgoing byte before
// the GB master can clock again.
//
// A Gen I/II byte takes ~1 ms (8192 bps), which is 14 scanlines.  In master
// mode the caller therefore paces itself with GbLink_WaitLines() and performs
// many exchanges per frame instead of one, which is what makes the GB's
// short-lived outgoing byte visible at all.

// Normal mode: bit 0 selects the clock source (1 = internal = master).
#define GB_SIO_INTERNAL_CLOCK 0x0001
// SERIAL_NO_DATA_BYTE / communicator SEND_NO_INFO.
#define GB_LINK_NO_DATA 0xFE

static IWRAM_DATA bool8 sActive;
static IWRAM_DATA bool8 sPending;
static IWRAM_DATA u8 sRole;
static IWRAM_DATA bool8 sSlaveIrq;
static IWRAM_DATA u8 sIrqLock;
static IWRAM_DATA u8 sLastTx;

// Original GBA SIO state, restored on GbLink_Shutdown().
static IWRAM_DATA u16 sSavedRcnt;
static IWRAM_DATA u16 sSavedSiocnt;
static IWRAM_DATA u16 sSavedSiodata8;
static IWRAM_DATA IntrCallback sSavedSerialCallback;
static IWRAM_DATA bool8 sSavedSerialIrq;
static IWRAM_DATA bool8 sSerialCbHooked;
static IWRAM_DATA bool8 sSerialIrqHooked;

#if TIME_CAPSULE_DEBUG_LOG
static EWRAM_DATA volatile u32 sDbgExchanges;
static EWRAM_DATA volatile u8 sDbgLastRx;
#endif

static void GbLink_SlaveSerialCallback(void);

static void GbLink_DisableSlaveIrq(void)
{
    if (!sSlaveIrq)
        return;

    DisableInterrupts(INTR_FLAG_SERIAL);
    REG_IF = INTR_FLAG_SERIAL;
    sSlaveIrq = FALSE;
    sIrqLock = 0;

    if (sSerialCbHooked)
    {
        if (gMain.serialCallback == GbLink_SlaveSerialCallback)
            gMain.serialCallback = sSavedSerialCallback;
        sSerialCbHooked = FALSE;
    }
}

static void GbLink_EnableSlaveIrq(void)
{
    DisableInterrupts(INTR_FLAG_SERIAL);
    REG_IF = INTR_FLAG_SERIAL;

    if (!sSerialCbHooked)
    {
        gMain.serialCallback = GbLink_SlaveSerialCallback;
        sSerialCbHooked = TRUE;
    }

    sSlaveIrq = TRUE;
    sIrqLock = 0;
    sSerialIrqHooked = TRUE;
    EnableInterrupts(INTR_FLAG_SERIAL);
}

static void GbLink_ConfigMaster(void)
{
    REG_SIOCNT = 0;
    REG_RCNT = 0;
    REG_IF = INTR_FLAG_SERIAL;
    REG_SIOCNT = SIO_8BIT_MODE | GB_SIO_INTERNAL_CLOCK;
    sLastTx = 0x01;
}

static void GbLink_ConfigSlave(bool8 enableIrq)
{
    if (sSlaveIrq)
    {
        DisableInterrupts(INTR_FLAG_SERIAL);
        REG_IF = INTR_FLAG_SERIAL;
    }
    else
    {
        REG_IF = INTR_FLAG_SERIAL;
    }

    REG_SIOCNT = 0;
    REG_RCNT = 0;
    REG_SIOCNT = SIO_8BIT_MODE;
    sLastTx = GB_LINK_NO_DATA;
    REG_SIODATA8 = GB_LINK_NO_DATA;

    if (enableIrq)
        GbLink_EnableSlaveIrq();
    else
        GbLink_DisableSlaveIrq();
}

void GbLink_Init(void)
{
    if (sActive)
        return;

    // Save the SIO state that existed before the Time Capsule session so a
    // clean exit can return the GBA link registers/callback to their original
    // state.
    sSavedRcnt = REG_RCNT;
    sSavedSiocnt = REG_SIOCNT;
    sSavedSiodata8 = REG_SIODATA8;
    sSavedSerialCallback = gMain.serialCallback;
    sSavedSerialIrq = (REG_IE & INTR_FLAG_SERIAL) != 0;
    sSerialCbHooked = FALSE;
    sSerialIrqHooked = FALSE;

    sActive = TRUE;
    sPending = FALSE;
    sRole = GB_LINK_ROLE_MASTER;
    sSlaveIrq = FALSE;
    sIrqLock = 0;
    sLastTx = 0x01;

    TC_LOGI("LINK init");
    REG_RCNT = 0;
    // Normal 8-bit mode, internal clock, no interrupt (the start bit is polled).
    REG_SIOCNT = SIO_8BIT_MODE | GB_SIO_INTERNAL_CLOCK;
    REG_SIODATA8 = 0x01;

#if TIME_CAPSULE_DEBUG_LOG
    sDbgExchanges = 0;
    sDbgLastRx = 0;
    DebugPrintfLevel(MGBA_LOG_ERROR, "TC init: siocnt=%04X rcnt=%04X",
                     REG_SIOCNT, REG_RCNT);
#endif
}

void GbLink_Shutdown(void)
{
    if (!sActive)
        return;

    TC_LOGI("LINK shutdown role=%u", sRole);
    GbLink_DisableSlaveIrq();
    REG_SIOCNT = 0;
    REG_RCNT = 0;
    REG_IF = INTR_FLAG_SERIAL;
    sPending = FALSE;
    sActive = FALSE;
    sIrqLock = 0;

    if (sSerialCbHooked
     || gMain.serialCallback == GbLink_SlaveSerialCallback)
    {
        gMain.serialCallback = sSavedSerialCallback;
        sSerialCbHooked = FALSE;
    }

    if (sSerialIrqHooked)
    {
        if (sSavedSerialIrq)
            EnableInterrupts(INTR_FLAG_SERIAL);
        else
            DisableInterrupts(INTR_FLAG_SERIAL);
        sSerialIrqHooked = FALSE;
    }

    // Restore the pre-session GBA SIO state.
    REG_RCNT = sSavedRcnt;
    REG_SIOCNT = sSavedSiocnt;
    REG_SIODATA8 = sSavedSiodata8;
    sRole = GB_LINK_ROLE_MASTER;
}

void GbLink_ListenAsSlave(void)
{
    if (!sActive)
        return;

    TC_LOGI("LINK listen slave");
    GbLink_DisableSlaveIrq();
    sRole = GB_LINK_ROLE_SLAVE;
    GbLink_ConfigSlave(FALSE);
}

void GbLink_SetRole(u8 role)
{
    if (role != GB_LINK_ROLE_MASTER && role != GB_LINK_ROLE_SLAVE)
        return;

    if (!sActive)
    {
        sRole = role;
        return;
    }

    TC_LOGI("LINK role=%u", role);
    sPending = FALSE;
    sRole = role;
    if (role == GB_LINK_ROLE_MASTER)
    {
        GbLink_DisableSlaveIrq();
        GbLink_ConfigMaster();
    }
    else
    {
        GbLink_ConfigSlave(TRUE);
    }
}

u8 GbLink_GetRole(void)
{
    return sRole;
}

bool8 GbLink_IsSlave(void)
{
    return sRole == GB_LINK_ROLE_SLAVE;
}

void GbLink_ResetTransfer(void)
{
    if (!sActive)
        return;

    if (sRole == GB_LINK_ROLE_SLAVE)
    {
        REG_IF = INTR_FLAG_SERIAL;
        REG_SIOCNT = 0;
        REG_RCNT = 0;
        REG_SIOCNT = SIO_8BIT_MODE | (sSlaveIrq ? SIO_INTR_ENABLE : 0);
        sPending = FALSE;
        sLastTx = GB_LINK_NO_DATA;
        REG_SIODATA8 = GB_LINK_NO_DATA;
    }
    else
    {
        GbLink_ConfigMaster();
        REG_SIODATA8 = 0x01;
        sPending = FALSE;
    }

#if TIME_CAPSULE_DEBUG_LOG
    sDbgExchanges = 0;
    sDbgLastRx = 0;
#endif
}

bool8 GbLink_IsBusy(void)
{
    return sPending;
}

void GbLink_Start(u8 tx)
{
    if (!sActive || sPending)
        return;

    sLastTx = tx;
    REG_SIODATA8 = tx;
    if (sRole == GB_LINK_ROLE_MASTER)
    {
        REG_SIOCNT |= SIO_START;
    }
    else
    {
        // External clock (bit 0 = 0).  Keep the serial IRQ enabled once the
        // slave path is active; polled slave listen leaves it disabled.
        REG_SIOCNT = SIO_8BIT_MODE
                   | (sSlaveIrq ? SIO_INTR_ENABLE : 0)
                   | SIO_START;
    }
    sPending = TRUE;
}

void GbLink_UpdateSlaveTx(u8 tx)
{
    if (!sActive || sRole != GB_LINK_ROLE_SLAVE || !sPending)
        return;
    if (sLastTx == tx)
        return;

    // If the current transfer is still waiting for the external clock, just
    // update SIODATA8.  If it already completed, leave it alone: the serial
    // IRQ will read the received byte and arm the refreshed tx itself.
    if (!(REG_SIOCNT & SIO_START))
        return;

    sLastTx = tx;
    REG_SIODATA8 = tx;
}

// Polled completion for master mode and for the initial slave role-negotiation
// window.  Once the slave serial IRQ is active the IRQ path owns completion.
bool8 GbLink_Poll(u8 *rx)
{
    if (!sActive || !sPending || sSlaveIrq)
        return FALSE;

    if (REG_SIOCNT & SIO_START)
        return FALSE;

    *rx = REG_SIODATA8;
    sPending = FALSE;
#if TIME_CAPSULE_DEBUG_LOG
    sDbgExchanges++;
    sDbgLastRx = *rx;
#endif
    return TRUE;
}

void GbLink_LockSlaveIrq(void)
{
    if (!sActive || !sSlaveIrq)
        return;

    if (sIrqLock++ == 0)
        DisableInterrupts(INTR_FLAG_SERIAL);
}

void GbLink_UnlockSlaveIrq(void)
{
    if (!sActive || !sSlaveIrq)
        return;

    if (sIrqLock && --sIrqLock == 0)
        EnableInterrupts(INTR_FLAG_SERIAL);
}

// Serial IRQ path for the clock-slave role.  The GB clock completed the
// shift register, put the received byte in SIODATA8 and cleared START.  Feed
// it to the protocol and immediately re-arm the next outgoing byte so a GB
// master burst does not lose the following clock pulse.
static void GbLink_SlaveSerialCallback(void)
{
    u8 rx;
    u8 tx;

    if (!sActive || sRole != GB_LINK_ROLE_SLAVE || !sSlaveIrq)
        return;

    rx = REG_SIODATA8;
    tx = GbProtocol_OnSlaveByte(rx);

    // The protocol may have shut the link down from inside the callback
    // (peer left / finished).  Do not re-arm SIO in that case.
    if (!sActive || sRole != GB_LINK_ROLE_SLAVE || !sSlaveIrq)
        return;

    sLastTx = tx;
    REG_SIODATA8 = tx;
    REG_SIOCNT = SIO_8BIT_MODE | SIO_INTR_ENABLE | SIO_START;
    sPending = TRUE;

#if TIME_CAPSULE_DEBUG_LOG
    sDbgExchanges++;
    sDbgLastRx = rx;
#endif
}

void GbLink_WaitLines(u16 lines)
{
    u16 start = REG_VCOUNT;

    // The delta keeps growing when VCOUNT wraps around, so this always ends
    // after at most one frame even if we start near the end of a frame.
    while ((u16)(REG_VCOUNT - start) < lines)
        ;
}

// Normal-mode SI (SIOCNT bit 2) is driven by the other side: it is low while
// the GB has a byte armed in SB.  Writing SIOCNT (without START) makes the
// mGBA bridge refresh the bit.  This probe is only used to notice that a GB
// game left the trade room, so it is polled for one short window per frame
// instead of gating every transfer.
bool8 GbLink_ProbePeerReady(u16 lines)
{
    u16 start = REG_VCOUNT;

    if (!sActive || sPending || sRole != GB_LINK_ROLE_MASTER)
        return FALSE;

    do
    {
        REG_SIOCNT = REG_SIOCNT & ~SIO_START;

        if (!(REG_SIOCNT & 0x0004))
            return TRUE;
    } while ((u16)(REG_VCOUNT - start) < lines);

    return FALSE;
}

#if TIME_CAPSULE_DEBUG_LOG
void GbLink_LogDebug(void)
{
    DebugPrintfLevel(MGBA_LOG_ERROR,
        "TC link: x=%lu role=%u irq=%u tx=%02X rx=%02X siocnt=%04X",
        sDbgExchanges, sRole, sSlaveIrq, sLastTx, sDbgLastRx, REG_SIOCNT);
}
#endif
