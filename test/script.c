#include "global.h"
#include "event_data.h"
#include "event_scripts.h"
#include "overworld.h"
#include "test/test.h"
#include "test/overworld_script.h"
#include "script.h"
#include "constants/cable_club.h"
#include "constants/decorations.h"
#include "constants/event_object_movement.h"
#include "constants/field_move.h"
#include "constants/flags.h"
#include "constants/map_groups.h"
#include "constants/maps.h"
#include "constants/map_event_ids.h"
#include "constants/metatile_behaviors.h"
#include "constants/moves.h"
#include "constants/vars.h"
#include "time_capsule.h"
#include "time_capsule/gb_protocol.h"

TEST("Script_HasNoEffect control flow")
{
    const u8 *script = OVERWORLD_SCRIPT(
        nop;
        nop1;
        checkflag FLAG_TEMP_1;
        checktrainerflag 0;
        compare VAR_TEMP_0, 0;
        goto_if_eq GoneTo;
      GoneTo:
        call Sub;
        call_if_eq Sub;
        end;

      Sub:
        goto SubRet;
      SubRet:
        return;
    );
    EXPECT(Script_HasNoEffect(script));
}

TEST("Time Capsule transition moves the attendant template for the return warp")
{
    static struct ObjectEventTemplate savedTemplates[OBJECT_EVENT_TEMPLATES_COUNT];
    struct ObjectEventTemplate *templates = gSaveBlock1Ptr->objectEventTemplates;
    struct ObjectEventTemplate *attendant = &templates[4];
    u16 savedState = VarGet(VAR_CABLE_CLUB_STATE);
    u16 savedLocalId = gSpecialVar_0x8007;

    // Give the test a clean template list with the Time Capsule attendant at
    // localId 5, as in most Pokemon Center 2F maps.
    memcpy(savedTemplates, templates, sizeof(savedTemplates));
    memset(templates, 0, sizeof(gSaveBlock1Ptr->objectEventTemplates));
    attendant->localId = 5;
    attendant->x = 15;
    attendant->y = 5;
    attendant->movementType = MOVEMENT_TYPE_FACE_DOWN;
    attendant->script = Common_EventScript_TimeCapsuleAttendant;
    gSpecialVar_0x8007 = 5;

    VarSet(VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE);
    RunScriptImmediately(TimeCapsule_EventScript_PositionAttendantOnTransition);
    EXPECT_EQ(attendant->x, 14);
    EXPECT_EQ(attendant->y, 5);
    EXPECT_EQ(attendant->movementType, MOVEMENT_TYPE_FACE_RIGHT);

    // VAR_0x8007 is a temporary script variable and is lost on a power
    // cycle/continue.  The transition must still find the attendant from her
    // map template while VAR_CABLE_CLUB_STATE survived in the save.
    attendant->x = 15;
    attendant->y = 5;
    attendant->movementType = MOVEMENT_TYPE_FACE_DOWN;
    gSpecialVar_0x8007 = 0;
    RunScriptImmediately(TimeCapsule_EventScript_PositionAttendantOnTransition);
    EXPECT_EQ(gSpecialVar_0x8007, 5);
    EXPECT_EQ(attendant->x, 14);
    EXPECT_EQ(attendant->y, 5);
    EXPECT_EQ(attendant->movementType, MOVEMENT_TYPE_FACE_RIGHT);
    gSpecialVar_0x8007 = 5;

    // The exit script restores the template so later map entries spawn her
    // back in front of the door.
    RunScriptImmediately(TimeCapsule_EventScript_RestoreAttendantTemplate);
    EXPECT_EQ(attendant->x, 15);
    EXPECT_EQ(attendant->y, 5);
    EXPECT_EQ(attendant->movementType, MOVEMENT_TYPE_FACE_DOWN);

    // Normal map transitions must leave the template alone.
    VarSet(VAR_CABLE_CLUB_STATE, 0);
    RunScriptImmediately(TimeCapsule_EventScript_PositionAttendantOnTransition);
    EXPECT_EQ(attendant->x, 15);
    EXPECT_EQ(attendant->y, 5);
    EXPECT_EQ(attendant->movementType, MOVEMENT_TYPE_FACE_DOWN);

    // Mauville and Mossdeep have an extra object event before the attendant,
    // so the transition must resolve VAR_0x8007 instead of assuming localId 5.
    memset(templates, 0, sizeof(gSaveBlock1Ptr->objectEventTemplates));
    attendant = &templates[5];
    attendant->localId = 6;
    attendant->x = 15;
    attendant->y = 5;
    attendant->movementType = MOVEMENT_TYPE_FACE_DOWN;
    attendant->script = Common_EventScript_TimeCapsuleAttendant;
    gSpecialVar_0x8007 = 6;

    VarSet(VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE);
    RunScriptImmediately(TimeCapsule_EventScript_PositionAttendantOnTransition);
    EXPECT_EQ(attendant->x, 14);
    EXPECT_EQ(attendant->y, 5);
    EXPECT_EQ(attendant->movementType, MOVEMENT_TYPE_FACE_RIGHT);

    // Same after a restart: resolve the extra-object map's localId (6) from
    // the template when VAR_0x8007 was cleared.
    attendant->x = 15;
    attendant->y = 5;
    attendant->movementType = MOVEMENT_TYPE_FACE_DOWN;
    gSpecialVar_0x8007 = 0;
    RunScriptImmediately(TimeCapsule_EventScript_PositionAttendantOnTransition);
    EXPECT_EQ(gSpecialVar_0x8007, 6);
    EXPECT_EQ(attendant->x, 14);
    EXPECT_EQ(attendant->y, 5);
    EXPECT_EQ(attendant->movementType, MOVEMENT_TYPE_FACE_RIGHT);

    VarSet(VAR_CABLE_CLUB_STATE, savedState);
    gSpecialVar_0x8007 = savedLocalId;
    memcpy(templates, savedTemplates, sizeof(savedTemplates));
}

TEST("Trade Center hides follower and gates the Time Capsule partner")
{
    u16 savedState = VarGet(VAR_CABLE_CLUB_STATE);

    // A normal Cable Club trade must not spawn the Time Capsule partner at
    // all, so its chair tile is free.
    VarSet(VAR_CABLE_CLUB_STATE, USING_TRADE_CENTER);
    FlagClear(FLAG_TEMP_HIDE_FOLLOWER);
    FlagClear(FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER);
    RunScriptImmediately(TradeCenter_OnTransition);
    EXPECT(FlagGet(FLAG_TEMP_HIDE_FOLLOWER));
    EXPECT(FlagGet(FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER));

    // A Time Capsule session spawns it and still hides the follower.
    VarSet(VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE);
    FlagClear(FLAG_TEMP_HIDE_FOLLOWER);
    FlagSet(FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER);
    RunScriptImmediately(TradeCenter_OnTransition);
    EXPECT(FlagGet(FLAG_TEMP_HIDE_FOLLOWER));
    EXPECT(!FlagGet(FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER));

    VarSet(VAR_CABLE_CLUB_STATE, savedState);
    FlagClear(FLAG_TEMP_HIDE_FOLLOWER);
    FlagClear(FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER);
}

TEST("Time Capsule partner seat follows the link clock role")
{
    u16 savedState = VarGet(VAR_CABLE_CLUB_STATE);
    struct ObjectEventTemplate savedPartner =
        gSaveBlock1Ptr->objectEventTemplates[LOCALID_TRADE_CENTER_PARTNER - 1];
    struct ObjectEventTemplate *partner =
        &gSaveBlock1Ptr->objectEventTemplates[LOCALID_TRADE_CENTER_PARTNER - 1];

    VarSet(VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE);

    // Master: EonEmerald clocks the link, so the partner sits on the right
    // and the player spawns on the left (5,8).
    GbProtocol_SetRole(TIME_CAPSULE_ROLE_MASTER);
    EXPECT_EQ(TimeCapsule_GetEntrySpawnX(), 5);
    partner->x = 0;
    partner->y = 0;
    partner->movementType = MOVEMENT_TYPE_FACE_DOWN;
    RunScriptImmediately(TradeCenter_OnTransition);
    EXPECT_EQ(partner->x, 7);
    EXPECT_EQ(partner->y, 5);
    EXPECT_EQ(partner->movementType, MOVEMENT_TYPE_FACE_LEFT);

    // Slave: the GB clocks the link, so the partner sits on the left and the
    // player spawns on the right (6,8).
    GbProtocol_SetRole(TIME_CAPSULE_ROLE_SLAVE);
    EXPECT_EQ(TimeCapsule_GetEntrySpawnX(), 6);
    partner->x = 0;
    partner->y = 0;
    partner->movementType = MOVEMENT_TYPE_FACE_DOWN;
    RunScriptImmediately(TradeCenter_OnTransition);
    EXPECT_EQ(partner->x, 4);
    EXPECT_EQ(partner->y, 5);
    EXPECT_EQ(partner->movementType, MOVEMENT_TYPE_FACE_RIGHT);

    GbProtocol_SetRole(TIME_CAPSULE_ROLE_UNKNOWN);
    *partner = savedPartner;
    VarSet(VAR_CABLE_CLUB_STATE, savedState);
}

TEST("Time Capsule south exit uses the Cable Club leave confirmation")
{
    struct WarpData savedLocation = gSaveBlock1Ptr->location;
    u16 savedState = VarGet(VAR_CABLE_CLUB_STATE);

    // The south arrow of the Trade Center in a Time Capsule session must be
    // routed through the confirmation script instead of a direct warp.
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_TRADE_CENTER);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_TRADE_CENTER);
    VarSet(VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE);
    EXPECT(Overworld_IsTimeCapsuleSouthExit(MB_SOUTH_ARROW_WARP, DIR_SOUTH));
    EXPECT(!Overworld_IsTimeCapsuleSouthExit(MB_SOUTH_ARROW_WARP, DIR_NORTH));
    EXPECT(!Overworld_IsTimeCapsuleSouthExit(MB_NORMAL, DIR_SOUTH));

    // Normal Cable Club Trade Center link rooms keep their usual link-player
    // south-exit handling (this predicate is only for the Time Capsule).
    VarSet(VAR_CABLE_CLUB_STATE, USING_TRADE_CENTER);
    EXPECT(!Overworld_IsTimeCapsuleSouthExit(MB_SOUTH_ARROW_WARP, DIR_SOUTH));

    // Another map is never intercepted.
    VarSet(VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE);
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LILYCOVE_CITY_POKEMON_CENTER_2F);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LILYCOVE_CITY_POKEMON_CENTER_2F);
    EXPECT(!Overworld_IsTimeCapsuleSouthExit(MB_SOUTH_ARROW_WARP, DIR_SOUTH));

    gSaveBlock1Ptr->location = savedLocation;
    VarSet(VAR_CABLE_CLUB_STATE, savedState);
}

TEST("Script_HasNoEffect variables")
{
    // Writes to special variables are not considered player-visible
    // because their values are indeterminate if the player has control.
    const u8 *writeSpecial = OVERWORLD_SCRIPT(
        setvar VAR_0x8000, 1;
        addvar VAR_0x8000, 1;
        subvar VAR_0x8000, VAR_TEMP_0;
        copyvar VAR_0x8000, VAR_TEMP_0;
        setorcopyvar VAR_0x8000, VAR_TEMP_0;
        specialvar VAR_RESULT, GetPlayerFacingDirection;
        getplayerxy VAR_0x8000, VAR_0x8001;
        getpartysize;
        checkitemspace ITEM_POTION, 1;
        checkitem ITEM_POTION, 1;
        checkitemtype ITEM_POTION;
        checkpcitem ITEM_POTION, 1;
        checkdecorspace DECOR_SNORLAX_DOLL;
        checkdecor DECOR_SNORLAX_DOLL;
        checkfieldmove 0, TRUE; // doesn't work with enums currently
        random 2;
        checkmoney 5000;
        getpokenewsactive POKENEWS_LILYCOVE;
        checkplayergender;
        checkcoins VAR_RESULT;
        checkmodernfatefulencounter 0;
        end;
    );

    // Writes to other variables are considered player-visible because
    // their values are preserved even while the player has control.
    const u8 *setVariable = OVERWORLD_SCRIPT(
        setvar VAR_TEMP_0, 1;
        end;
    );

    const u8 *addVariable = OVERWORLD_SCRIPT(
        addvar VAR_TEMP_0, 1;
        end;
    );

    const u8 *subVariable = OVERWORLD_SCRIPT(
        subvar VAR_TEMP_0, 1;
        end;
    );

    const u8 *copyVariable = OVERWORLD_SCRIPT(
        copyvar VAR_TEMP_0, VAR_RESULT;
        end;
    );

    const u8 *setorcopyVariable = OVERWORLD_SCRIPT(
        setorcopyvar VAR_TEMP_0, VAR_RESULT;
        end;
    );

    const u8 *specialvarVariable = OVERWORLD_SCRIPT(
        specialvar VAR_TEMP_0, GetPlayerFacingDirection;
        end;
    );

    const u8 *getPlayerXYVariable1 = OVERWORLD_SCRIPT(
        getplayerxy VAR_TEMP_0, VAR_RESULT;
        end;
    );

    const u8 *getPlayerXYVariable2 = OVERWORLD_SCRIPT(
        getplayerxy VAR_RESULT, VAR_TEMP_0;
        end;
    );

    const u8 *checkCoinsVariable = OVERWORLD_SCRIPT(
        checkcoins VAR_TEMP_0;
        end;
    );

    EXPECT(Script_HasNoEffect(writeSpecial));
    EXPECT(!Script_HasNoEffect(setVariable));
    EXPECT(!Script_HasNoEffect(addVariable));
    EXPECT(!Script_HasNoEffect(subVariable));
    EXPECT(!Script_HasNoEffect(copyVariable));
    EXPECT(!Script_HasNoEffect(setorcopyVariable));
    EXPECT(!Script_HasNoEffect(specialvarVariable));
    EXPECT(!Script_HasNoEffect(getPlayerXYVariable1));
    EXPECT(!Script_HasNoEffect(getPlayerXYVariable2));
    EXPECT(!Script_HasNoEffect(checkCoinsVariable));
}
