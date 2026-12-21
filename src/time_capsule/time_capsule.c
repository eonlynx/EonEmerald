#include "global.h"
#include "time_capsule.h"
#include "time_capsule/tc_log.h"
#include "time_capsule/gb_protocol.h"
#include "time_capsule/gb_convert.h"
#include "time_capsule/gb_trade_link.h"
#include "constants/event_object_movement.h"
#include "constants/event_objects.h"
#include "constants/cable_club.h"
#include "constants/map_groups.h"
#include "constants/maps.h"
#include "constants/trainer_types.h"
#include "event_data.h"
#include "event_object_movement.h"
#include "event_scripts.h"
#include "field_control_avatar.h"
#include "item.h"
#include "fieldmap.h"
#include "field_message_box.h"
#include "field_player_avatar.h"
#include "field_screen_effect.h"
#include "link.h"
#include "m4a.h"
#include "main.h"
#include "move.h"
#include "overworld.h"
#include "palette.h"
#include "pokemon.h"
#include "script.h"
#include "sound.h"
#include "string_util.h"
#include "strings.h"
#include "task.h"
#include "constants/songs.h"

#if TIME_CAPSULE_DEBUG_LOG
#include "gba/isagbprint.h"
#endif

// The Gen I/II trade room has two consoles in the middle of the room with a
// seat on each side of them.  The Gen I/II games draw the friend sitting at
// the other console, facing the machine (pokecrystal's maps/TradeCenter.asm
// and maps/TimeCapsule.asm, the "Chris" sprites at (3,4) and (6,4)).
//
// The GBA link can show the other player walking around the room, but the GB
// cannot, so the friend is already seated at the other console (it is an
// object event of the trade center map).
//
// The friend sits at the opposite console when the map loads.  Its side
// follows the negotiated link role (TimeCapsule_ConfigureTradeRoomPartner):
// as clock master the friend is on the right console, like pokecrystal does
// for the internal-clock player; as clock slave it is on the left, like
// pokecrystal's external-clock branch in CableClubCheckWhichChris.

// The Gen I/II link does not send the trainer's gender, so the partner uses a
// fixed sprite selected by generation and TIME_CAPSULE_PARTNER_IS_FEMALE:
// Gen II -> Gold/Kris (the Johto protagonists); Gen I -> Red/Leaf.
#if TIME_CAPSULE_PARTNER_IS_FEMALE
#define TIME_CAPSULE_PARTNER_GFX_GEN1 OBJ_EVENT_GFX_LEAF
#define TIME_CAPSULE_PARTNER_GFX_GEN2 OBJ_EVENT_GFX_KRIS
#else
#define TIME_CAPSULE_PARTNER_GFX_GEN1 OBJ_EVENT_GFX_RED
#define TIME_CAPSULE_PARTNER_GFX_GEN2 OBJ_EVENT_GFX_GOLD
#endif

static u16 GetTradePartnerGraphicsId(void)
{
    return (gTimeCapsuleGeneration == TIME_CAPSULE_GEN_1)
         ? TIME_CAPSULE_PARTNER_GFX_GEN1
         : TIME_CAPSULE_PARTNER_GFX_GEN2;
}

// The seat the player took (0 = the left console, 1 = the right one).  The
// chair trigger passes it in VAR_0x8005, like the vanilla
// PlayerEnteredTradeSeat does.
#define TIME_CAPSULE_SEAT_UNKNOWN 0xFF
static EWRAM_DATA u8 sTradeSeat;

// Public session state used by trade.c/link.c.
bool8 gTimeCapsuleActive;
u8 gTimeCapsuleGeneration;
u8 gTimeCapsuleRoom;
#if TIME_CAPSULE_DEBUG_LOG
u32 gTcLogFrame;
#define TC_FRAME_NOW() (gTcLogFrame)
#endif

#define tState data[0]
#define tTimer data[1]

static void Task_TimeCapsuleConnect(u8 taskId);
static void Task_TimeCapsuleExchange(u8 taskId);
static void Task_TimeCapsuleClose(u8 taskId);
static void Task_TimeCapsuleWarp(u8 taskId);
static void TimeCapsule_OnReturnToField(void);
static bool8 IsPartyRejectError(u8 result);
static void FillPartyRejectMessage(u8 gen);
static void SetPartyCheckMessage(u8 result, u16 arg1, u16 arg2);

// The GB link has to be serviced every frame for as long as the session is
// alive, not only while a particular script step is waiting: Crystal runs its
// own 0x75/0x76 handshake and its party exchange as soon as it enters the
// Cable Club room, and both time out after a few seconds.
//
// This is called once per frame from the main loop instead of from a task.
// Map loads, InitTradeMenu() and CB2_LinkTrade() call ResetTasks(), which
// repeatedly killed the old Task_TimeCapsuleLink at exactly the moments the
// GB needed an answer (warp into the trade room, trade animation, evolution,
// flash save).  Running the pump outside the task system makes those resets
// structurally harmless; no callback has to remember to recreate a task.
void TimeCapsule_UpdateLink(void)
{
#if TIME_CAPSULE_DEBUG_LOG
    gTcLogFrame++;
#endif
    if (!gTimeCapsuleActive || !GbProtocol_IsActive()
     || GbProtocol_IsFinished() || GbProtocol_IsError())
        return;

    GbProtocol_Update();
}

// Flash erase/program waits busy-loop for several emulated frames, during
// which the main loop cannot call TimeCapsule_UpdateLink().  Keep clocking the
// GB once per emulated frame while that happens, otherwise Crystal's short
// post-trade CheckLinkTimeout handshake (ten frames per action) can pass while
// the GBA is stuck inside a sector write.
void TimeCapsule_PollBlocked(void)
{
    static u16 sLastVCount;
    u16 vcount;

    if (!gTimeCapsuleActive)
        return;

    vcount = REG_VCOUNT;
    if (vcount < sLastVCount)
        TimeCapsule_UpdateLink();
    sLastVCount = vcount;
}

// The friend of the other game leaves the trade room together with the
// player.  It is an object event of the trade center map (see
// data/maps/TradeCenter), whose template is hidden through its visibility
// flag outside Time Capsule sessions.  Only touch it while actually in the
// trade center: localId 2 exists in other maps too (for example the Wireless
// Club attendant in Pokemon Center 2F).
static void RemoveTradePartner(void)
{
    if (gSaveBlock1Ptr->location.mapGroup != MAP_GROUP(MAP_TRADE_CENTER)
     || gSaveBlock1Ptr->location.mapNum != MAP_NUM(MAP_TRADE_CENTER))
        return;

    RemoveObjectEventByLocalIdAndMap(LOCALID_TRADE_CENTER_PARTNER,
                                      gSaveBlock1Ptr->location.mapNum,
                                      gSaveBlock1Ptr->location.mapGroup);
}

// Returns the localId of the Time Capsule attendant in the current map's
// object event templates.  VAR_0x8007 is a temporary script variable and is
// not stored in the save file: if the game is saved during a Time Capsule
// session and continued after a power cycle, VAR_CABLE_CLUB_STATE is still
// USING_TIME_CAPSULE_TRADE but VAR_0x8007 is 0.  Resolving the localId from
// the map template lets the attendant still step aside and return on exit.
u16 TimeCapsule_GetAttendantLocalId(void)
{
    u32 i;
    struct ObjectEventTemplate *templates = gSaveBlock1Ptr->objectEventTemplates;

    if (gMapHeader.events != NULL)
    {
        for (i = 0; i < gMapHeader.events->objectEventCount; i++)
        {
            if (templates[i].script == Common_EventScript_TimeCapsuleAttendant)
                return templates[i].localId;
        }
    }
    // Keep a previously resolved id when the map has no Time Capsule
    // attendant (also preserves the behaviour of existing tests).
    return gSpecialVar_0x8007;
}

static EWRAM_DATA bool8 sPeerExitTriggered;

// Starts the Cable Club "Terminating link..." escort-out script when the GB
// abandons the room or disconnects while EonEmerald is still in the Trade
// Center room (walking around, seated, or waiting at the console).  The
// field loop calls this every frame; the seated wait task calls it too.
bool8 TimeCapsule_HandlePeerExitInRoom(void)
{
    if (!gTimeCapsuleActive || sPeerExitTriggered || !GbProtocol_PeerLeft())
        return FALSE;
    if (gSaveBlock1Ptr->location.mapGroup != MAP_GROUP(MAP_TRADE_CENTER)
     || gSaveBlock1Ptr->location.mapNum != MAP_NUM(MAP_TRADE_CENTER))
        return FALSE;
    if (VarGet(VAR_CABLE_CLUB_STATE) != USING_TIME_CAPSULE_TRADE)
        return FALSE;

    sPeerExitTriggered = TRUE;
    // If the player is still seated waiting for the link, stop that task
    // before showing the script message: otherwise it would run after the
    // script in the same frame and hide the "Terminating link..." message.
    {
        u8 taskId = FindTaskIdByFunc(Task_TimeCapsuleExchange);
        if (taskId != TASK_NONE)
            DestroyTask(taskId);
    }
    GbProtocol_SetWaitingAtSeat(FALSE);
    HideFieldMessageBox();
    ScriptContext_SetupScript(TimeCapsule_EventScript_TerminateLink);
    LockPlayerFieldControls();
    return TRUE;
}

// Wired Cable Club communication error screen for a Time Capsule session
// (for example the GB console was turned off inside the trade menu).
void TimeCapsule_LinkError(void)
{
    TC_LOGI("LINK ERROR screen");
    GbProtocol_Shutdown();
    GbProtocol_SetWaitingAtSeat(FALSE);
    GbProtocol_SetTradeMenuActive(FALSE);
    gTimeCapsuleActive = FALSE;
    RemoveTradePartner();
    HideFieldMessageBox();
    SetLinkErrorBuffer(0, 0, 0, FALSE);
    SetMainCallback2(CB2_LinkError);
}

// The player sits down at the console of the trade room.  Like the vanilla
// Cable Club (GetDirectionForEventScript in overworld.c) the sprite turns
// towards the machine.
static void FacePlayerAtTradeConsole(u8 seat)
{
    enum Direction dir = (seat == 0) ? DIR_EAST : DIR_WEST;
    struct ObjectEvent *playerObjEvent = &gObjectEvents[gPlayerAvatar.objectEventId];

    SetObjectEventDirection(playerObjEvent, dir);
    // Turn the sprite directly (like the script `turnobject` command).
    // PlayerFaceDirection() silently does nothing while the step that
    // triggered the chair coord event is still marked as active, and the
    // field controls are locked while the script waits on the special.
    ObjectEventTurn(playerObjEvent, dir);
}

// Ends the current `special` and returns to the script.  Only a clean session
// (link still up) keeps the GB link alive for the next step.
static void FinishSession(u8 taskId, u8 result)
{
    TC_LOGI("SESSION finish result=%u active=%u", result, gTimeCapsuleActive);
    gSpecialVar_Result = result;
    GbProtocol_SetWaitingAtSeat(FALSE);

    // A cable pull / GB power-off at any point shows the same black
    // "Communication error" screen as the vanilla Cable Club.
    if (result == TIME_CAPSULE_ERR_LINK_LOST)
    {
        TimeCapsule_LinkError();
        DestroyTask(taskId);
        return;
    }

    if (result != TIME_CAPSULE_OK && result != TIME_CAPSULE_LINK_ESTABLISHED
     && result != TIME_CAPSULE_WAIT_CANCELLED)
    {
        GbProtocol_Shutdown();
        gTimeCapsuleActive = FALSE;
        RemoveTradePartner();
    }
    ScriptContext_Enable();
    DestroyTask(taskId);
}

// TRUE when the GB link died before the current step finished.
static bool8 ProtocolFailed(u8 *result)
{
    if (GbProtocol_IsError())
    {
        *result = GbProtocol_GetResult();
        if (*result == GB_PROTO_RESULT_ONGOING || *result == TIME_CAPSULE_OK)
            *result = TIME_CAPSULE_ERR_TIMEOUT;
        return TRUE;
    }
    if (GbProtocol_IsFinished())
    {
        *result = TIME_CAPSULE_ERR_TIMEOUT;
        return TRUE;
    }
    return FALSE;
}

// The player cancels the link: the other game has to be told before the cable
// is torn down, otherwise it stays waiting in the Cable Club.  The exit byte
// is the same one the Gen I/II games use to leave a link room (0xF), and the
// link is kept alive for a moment so the other game can clock it.
#define TIME_CAPSULE_EXIT_FRAMES 240
#define TIME_CAPSULE_STATE_EXITING  5

static void RequestLinkExit(u8 taskId)
{
    TC_LOGI("EXIT request by player");
    GbTrade_RequestExit();
    gTasks[taskId].tTimer = 0;
    gTasks[taskId].tState = TIME_CAPSULE_STATE_EXITING;
}

// Waits for the other game to clock the exit byte.  Returns TRUE when the
// cable can be torn down.
static bool8 WaitForLinkExit(u8 taskId)
{
    if (GbProtocol_IsFinished() || ++gTasks[taskId].tTimer > TIME_CAPSULE_EXIT_FRAMES)
    {
        TC_LOGI("EXIT wait done fin=%u t=%u", GbProtocol_IsFinished(), gTasks[taskId].tTimer);
        GbProtocol_Shutdown();
        gTimeCapsuleActive = FALSE;
        return TRUE;
    }

    return FALSE;
}

void TimeCapsule_TryConnect(void)
{
    u8 taskId;

    TC_LOGI("TRYCONNECT room=%u", gSpecialVar_0x8005);
    gTimeCapsuleRoom = gSpecialVar_0x8005;
    gTimeCapsuleGeneration = TIME_CAPSULE_GEN_NONE;
    gTimeCapsuleActive = TRUE;
    sTradeSeat = TIME_CAPSULE_SEAT_UNKNOWN;
    sPeerExitTriggered = FALSE;
    GbProtocol_SetWaitingAtSeat(FALSE);
    GbProtocol_SetTradeMenuActive(FALSE);

    // A Time Capsule session uses raw GB SIO, not the GBA link state
    // machine.  Drop any stale GBA link callback/error from a previous
    // activity so it cannot leak into the trade animation or exit path.
    ClearLinkCallback_2();
    gLinkErrorOccurred = FALSE;

    // Kanto/Johto species are outside the Hoenn dex; the trade menu refuses
    // them unless the National Dex is enabled.
    if (!IsNationalPokedexEnabled())
        EnableNationalPokedex();

    GbProtocol_Init(gTimeCapsuleRoom);

    taskId = CreateTask(Task_TimeCapsuleConnect, 80);
    gTasks[taskId].tState = 0;
    gTasks[taskId].tTimer = 0;
}

// Step 1: wait (with "Please wait." on screen) until the GB picks the same
// room.  This is the analogue of the Cable Club linkup, so the confirmation
// prompts come afterwards, exactly like in the GBA Cable Club.
static void Task_TimeCapsuleConnect(u8 taskId)
{
    s16 *data = gTasks[taskId].data;
    u8 result;

    if (tState == TIME_CAPSULE_STATE_EXITING)
    {
        if (WaitForLinkExit(taskId))
            FinishSession(taskId, TIME_CAPSULE_ERR_CANCELLED);
        return;
    }

    if (GbProtocol_IsLinkEstablished())
    {
        gTimeCapsuleGeneration = GbProtocol_GetGeneration();
        TC_LOGI("CONNECT established gen=%u", gTimeCapsuleGeneration);
        FinishSession(taskId, TIME_CAPSULE_LINK_ESTABLISHED);
        return;
    }

    if (ProtocolFailed(&result))
    {
        if (IsPartyRejectError(result))
        {
            gTimeCapsuleGeneration = GbProtocol_GetGeneration();
            FillPartyRejectMessage(gTimeCapsuleGeneration);
        }
        FinishSession(taskId, result);
        return;
    }

    if (JOY_NEW(B_BUTTON))
    {
        TC_LOGI("CONNECT B cancel");
        RequestLinkExit(taskId);
        return;
    }
}

// The player sits down at the console of the trade room.  Like the vanilla
// Cable Club the sprite turns towards the machine, and the friend of the
// other game is already sitting at the other console.

// Step 3: wait for the party block while the GB player presses A at its trade
// room console.  The GBA is already standing on a chair in its own trade room.
void TimeCapsule_StartExchange(void)
{
    u8 taskId = CreateTask(Task_TimeCapsuleExchange, 80);

    TC_LOGI("EXCHANGE wait start");

    // The chair the player took is passed in VAR_0x8005, like the vanilla
    // PlayerEnteredTradeSeat does.  Refresh it on every sit so a new trade
    // after returning to the room uses the chair the player actually took.
    sTradeSeat = gSpecialVar_0x8005;
    GbProtocol_SetWaitingAtSeat(TRUE);

    gTasks[taskId].tState = 0;
    gTasks[taskId].data[2] = sTradeSeat;
}

static void Task_TimeCapsuleExchange(u8 taskId)
{
    s16 *data = gTasks[taskId].data;
    u8 result;

    if (tState == 0)
    {
        // The vanilla Cable Club shows "PLEASE WAIT FOR LINK..." while the
        // player takes a seat and waits for the other player.
        ShowFieldMessage(gText_PleaseWaitForLink);
        tTimer = 0;
        tState = 1;
    }

    if (tState == 1)
    {
        // The chair trigger runs while the step onto the tile may still be
        // active.  Because the script is waiting on the special, the finished
        // walk held movement is never cleared by the normal field input
        // path, which made ObjectEventIsMovementOverridden() stay true and
        // PlayerFaceDirection() do nothing.  Clear it once finished and turn
        // the sprite toward the console; with a bounded fallback so a stuck
        // animation can never block the trade menu.
        struct ObjectEvent *player = &gObjectEvents[gPlayerAvatar.objectEventId];

        if (ObjectEventIsMovementOverridden(player))
            ObjectEventClearHeldMovementIfFinished(player);

        if (!ObjectEventIsMovementOverridden(player) || ++tTimer > 30)
        {
            if (ObjectEventIsMovementOverridden(player))
                ObjectEventClearHeldMovement(player);
            FacePlayerAtTradeConsole(data[2]);
            tState = 2;
        }
    }

    if (GbProtocol_PeerLeft())
    {
        // The other game left the trade room (or stopped answering): the
        // player is escorted out of the room, like the vanilla Cable Club
        // does when the link is terminated.
        TC_LOGI("EXCHANGE peer left");
        GbProtocol_SetWaitingAtSeat(FALSE);
        DestroyTask(taskId);
        TimeCapsule_HandlePeerExitInRoom();
        return;
    }

    if (GbProtocol_IsReady() || GbProtocol_IsExchangeStarted())
    {
        // As soon as the GB starts the trade-menu exchange, leave the field
        // "Please wait / B cancel" message and open the trade menu, which
        // shows its own "Communication standby. Please wait." screen while
        // the party block finishes streaming.  Make sure the chair facing
        // was applied before the field controls are released.
        if (tState < 2)
        {
            ObjectEventClearHeldMovement(&gObjectEvents[gPlayerAvatar.objectEventId]);
            FacePlayerAtTradeConsole(data[2]);
            tState = 2;
        }
        HideFieldMessageBox();
        gTimeCapsuleGeneration = GbProtocol_GetGeneration();
        TC_LOGI("EXCHANGE start gen=%u ready=%u started=%u", gTimeCapsuleGeneration,
                GbProtocol_IsReady(), GbProtocol_IsExchangeStarted());
        FinishSession(taskId, TIME_CAPSULE_OK);
        return;
    }

    if (ProtocolFailed(&result))
    {
        if (IsPartyRejectError(result))
        {
            gTimeCapsuleGeneration = GbProtocol_GetGeneration();
            FillPartyRejectMessage(gTimeCapsuleGeneration);
        }
        HideFieldMessageBox();
        FinishSession(taskId, result);
        return;
    }

    if (JOY_NEW(B_BUTTON))
    {
        // Like the vanilla Cable Club: B cancels only the seat wait and gives
        // the player control back in the room.  The link stays alive; the
        // termination confirmation belongs to the south room exit only.
        TC_LOGI("EXCHANGE B cancel wait");
        HideFieldMessageBox();
        FinishSession(taskId, TIME_CAPSULE_WAIT_CANCELLED);
    }
}

void TimeCapsule_CloseLink(void)
{
    u8 taskId;

    TC_LOGI("CLOSE requested active=%u", gTimeCapsuleActive);
    // Always defer to a task.  If we called ScriptContext_Enable() directly
    // here, the waitstate that follows the `special` command would stop the
    // script again and the NPC would appear frozen at the next message.
    taskId = CreateTask(Task_TimeCapsuleClose, 80);
    gTasks[taskId].tState = 0;
    gTasks[taskId].tTimer = 0;

    // The main loop keeps pumping the protocol, even across the ResetTasks()
    // that leaves the trade center.
    if (gTimeCapsuleActive)
        GbTrade_RequestExit();
}

static void Task_TimeCapsuleClose(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    if (!gTimeCapsuleActive)
    {
        ScriptContext_Enable();
        DestroyTask(taskId);
        return;
    }

    tTimer++;

    if (GbProtocol_IsFinished() || tTimer > TIME_CAPSULE_EXIT_FRAMES)
    {
        TC_LOGI("CLOSE done fin=%u timer=%u", GbProtocol_IsFinished(), tTimer);
        GbProtocol_Shutdown();
        ClearLinkCallback_2();
        SetMainCallback1(CB1_Overworld);
        gTimeCapsuleActive = FALSE;
        RemoveTradePartner();
        ScriptContext_Enable();
        DestroyTask(taskId);
    }
}

static bool8 IsPartyRejectError(u8 result)
{
    return result == TIME_CAPSULE_ERR_SPECIES || result == TIME_CAPSULE_ERR_MOVE
        || result == TIME_CAPSULE_ERR_ITEM || result == TIME_CAPSULE_ERR_MAIL
        || result == TIME_CAPSULE_ERR_EGG || result == TIME_CAPSULE_ERR_SHINY
        || result == TIME_CAPSULE_ERR_BAD_EGG;
}

static void SetPartyCheckMessage(u8 result, u16 arg1, u16 arg2)
{
    if (IsPartyRejectError(result))
    {
        if (arg1 != 0)
            StringCopy(gStringVar1, GetSpeciesName(arg1));
        if (arg2 != 0)
        {
            if (result == TIME_CAPSULE_ERR_ITEM)
                StringCopy(gStringVar2, GetItemName(arg2));
            else
                StringCopy(gStringVar2, GetMoveName(arg2));
        }
    }
}

static void FillPartyRejectMessage(u8 gen)
{
    u16 arg1 = 0;
    u16 arg2 = 0;
    u8 result = GbConvert_CheckParty(gen, &arg1, &arg2);

    SetPartyCheckMessage(result, arg1, arg2);
}

// Runs before any link traffic: the generation is not known yet, so validate
// against the more permissive Gen II profile. Anything that cannot exist in
// either Gen I or Gen II (Hoenn forms/species, mail, impossible shinies, no
// valid move...) is rejected at the attendant before the GB is even contacted.
// This prevents an invalid party from being serialized into the initial party
// block and appearing truncated (for example species 373 -> 0x75 = Seadra).
void TimeCapsule_CheckPartyPreflight(void)
{
    u16 arg1 = 0;
    u16 arg2 = 0;
    u8 result = GbConvert_CheckParty(TIME_CAPSULE_GEN_2, &arg1, &arg2);

    gSpecialVar_Result = result;
    SetPartyCheckMessage(result, arg1, arg2);

#if TIME_CAPSULE_DEBUG_LOG
    TC_LOGI("PREFLIGHT result=%u mon=%u move=%u", result, arg1, arg2);
#endif
}

void TimeCapsule_CheckParty(void)
{
    u16 arg1 = 0;
    u16 arg2 = 0;
    u8 result = GbConvert_CheckParty(gTimeCapsuleGeneration, &arg1, &arg2);

    gSpecialVar_Result = result;
    SetPartyCheckMessage(result, arg1, arg2);

#if TIME_CAPSULE_DEBUG_LOG
    TC_LOGI("PARTY result=%u mon=%u move=%u", result, arg1, arg2);
#endif
}

void TimeCapsule_StartBattle(void)
{
    // Colosseum is phase 2: it needs a full Gen II/Gen I battle engine.
    gSpecialVar_Result = TIME_CAPSULE_ERR_NOT_READY;
}

// The friend of the other game is drawn with the Gen II protagonist sprites
// (Gold/Kris) in a Gen II session and the Gen I protagonist sprites (Red/Leaf)
// when connected to a Gen I game.  The sprite is set both in the object event
// template before spawning and once the trade center has been loaded, so the
// shared dynamic graphics vars (VAR_OBJ_GFX_ID_*) that other maps use for
// their own NPCs are left alone.
static void SetTradePartnerGraphics(void)
{
    u8 objectEventId = GetObjectEventIdByLocalIdAndMap(LOCALID_TRADE_CENTER_PARTNER,
                                                       gSaveBlock1Ptr->location.mapNum,
                                                       gSaveBlock1Ptr->location.mapGroup);

    if (objectEventId != OBJECT_EVENTS_COUNT)
        ObjectEventSetGraphicsId(&gObjectEvents[objectEventId], GetTradePartnerGraphicsId());
}

// The friend sits at the console opposite the player, depending on which side
// drives the GB clock:
//   - master (EonEmerald clocks the link): player on the left (4,5), friend on
//     the right (7,5) facing left, like pokecrystal's internal-clock player;
//   - slave (the GB clocks the link): friend on the left (4,5) facing right,
//     like pokecrystal's CableClubCheckWhichChris branch for an external-clock
//     player.
// The object event template is modified before the map spawns its objects
// (TradeCenter_OnTransition calls this through the script special), so the
// sprite is created directly on the right tile.
void TimeCapsule_ConfigureTradeRoomPartner(void)
{
    struct ObjectEventTemplate *partner =
        &gSaveBlock1Ptr->objectEventTemplates[LOCALID_TRADE_CENTER_PARTNER - 1];

    partner->graphicsId = GetTradePartnerGraphicsId();

    if (GbProtocol_IsMaster())
    {
        partner->x = 7;
        partner->y = 5;
        partner->movementType = MOVEMENT_TYPE_FACE_LEFT;
    }
    else
    {
        partner->x = 4;
        partner->y = 5;
        partner->movementType = MOVEMENT_TYPE_FACE_RIGHT;
    }
}

// Both players canceled the trade menu: return to the Trade Center room (not
// to the overworld) with the link session still alive, so the player can walk
// around and sit down again for another trade with the other game.
void TimeCapsule_OnReturnToTradeRoom(void)
{
    sPeerExitTriggered = FALSE;
    FieldCB_ReturnToFieldNoScriptCheckMusic();
    SetTradePartnerGraphics();
}

// Entry spawn in the Trade Center room.  The player and the partner sit at
// opposite consoles: master uses the left seat spawn (5,8), slave uses the
// right seat spawn (6,8), matching TimeCapsule_ConfigureTradeRoomPartner().
u8 TimeCapsule_GetEntrySpawnX(void)
{
    return GbProtocol_IsMaster() ? 5 : 6;
}

void TimeCapsule_DoWarp(void)
{
    TC_LOGI("WARP start");
    LockPlayerFieldControls();
    TryFadeOutOldMapMusic();
    WarpFadeOutScreen();
    PlaySE(SE_EXIT);
    CreateTask(Task_TimeCapsuleWarp, 10);
}

static void Task_TimeCapsuleWarp(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    switch (tState)
    {
    case 0:
        LockPlayerFieldControls();
        tState++;
        break;
    case 1:
        if (!gPaletteFade.active && BGMusicStopped())
            tState++;
        break;
    case 2:
        TC_LOGI("WARP load trade center");
        // The state has to be set before the map is loaded: the trade center's
        // on-warp-into-map table uses it to show the friend of the Time Capsule,
        // and the Cable Club's on-frame script (which reads it too) cannot run
        // any more once CB2_LoadMap clears CB1.
        VarSet(VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE);
        gFieldCallback = TimeCapsule_OnReturnToField;
        WarpIntoMap();
        // CB2_ReturnToField only resumes the previous map and never reloads
        // tilesets or the tilemap, which left the trade center corrupted.
        // CB2_LoadMap performs the full map load (and still runs
        // gFieldCallback from LoadMapInStepsLocal).
        SetMainCallback2(CB2_LoadMap);
        DestroyTask(taskId);
        break;
    }
}

// Runs once the trade center has finished loading.  Entering the room resets
// every task (ResumeMap -> ResetTasks), which used to leave the GB without a
// clock while the player walks to the seat and Crystal is already sending its
// 0x75/0x76 handshake.  The protocol is now pumped from the main loop, so the
// reset cannot drop it; this callback only sets up the room visuals.
//
// The friend of the other game is already sitting at the other console, like
// the Gen I/II trade room does.
static void TimeCapsule_OnReturnToField(void)
{
    TC_LOGI("WARP field loaded");
    FieldCB_DefaultWarpExit();
    SetTradePartnerGraphics();
}
