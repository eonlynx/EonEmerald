#include "global.h"
#include "clock.h"
#include "new_game.h"
#include "random.h"
#include "clock.h"
#include "pokemon.h"
#include "roamer.h"
#include "pokemon_size_record.h"
#include "script.h"
#include "lottery_corner.h"
#include "play_time.h"
#include "mauville_old_man.h"
#include "match_call.h"
#include "lilycove_lady.h"
#include "load_save.h"
#include "pokeblock.h"
#include "dewford_trend.h"
#include "berry.h"
#include "rtc.h"
#include "easy_chat.h"
#include "event_data.h"
#include "money.h"
#include "trainer_hill.h"
#include "trainer_tower.h"
#include "tv.h"
#include "coins.h"
#include "text.h"
#include "overworld.h"
#include "mail.h"
#include "battle_records.h"
#include "item.h"
#include "pokedex.h"
#include "apprentice.h"
#include "frontier_util.h"
#include "pokedex.h"
#include "save.h"
#include "link_rfu.h"
#include "main.h"
#include "contest.h"
#include "item_menu.h"
#include "pokemon_storage_system.h"
#include "pokemon_jump.h"
#include "decoration_inventory.h"
#include "mom_savings.h"
#include "secret_base.h"
#include "string_util.h"
#include "player_pc.h"
#include "field_specials.h"
#include "berry_powder.h"
#include "mystery_gift.h"
#include "union_room_chat.h"
#include "constants/map_groups.h"
#include "constants/items.h"
#include "difficulty.h"
#include "follower_npc.h"
#include "challenge_menu.h"

extern const u8 EventScript_ResetAllMapFlags[];
extern const u8 EventScript_ResetAllMapFlagsFrlg[];

static void ClearFrontierRecord(void);
static void WarpToTruck(void);
static void ResetMiniGamesRecords(void);
static void ResetItemFlags(void);
static void ResetDexNav(void);

EWRAM_DATA bool8 gDifferentSaveFile = FALSE;
EWRAM_DATA bool8 gEnableContestDebugging = FALSE;

static const struct ContestWinner sContestWinnerPicDummy =
{
    .monName = _(""),
    .trainerName = _("")
};

void SetTrainerId(u32 trainerId, u8 *dst)
{
    dst[0] = trainerId;
    dst[1] = trainerId >> 8;
    dst[2] = trainerId >> 16;
    dst[3] = trainerId >> 24;
}

u32 GetTrainerId(u8 *trainerId)
{
    return (trainerId[3] << 24) | (trainerId[2] << 16) | (trainerId[1] << 8) | (trainerId[0]);
}

void CopyTrainerId(u8 *dst, u8 *src)
{
    s32 i;
    for (i = 0; i < TRAINER_ID_LENGTH; i++)
        dst[i] = src[i];
}

static void InitPlayerTrainerId(void)
{
    u32 trainerId = (Random() << 16) | GetGeneratedTrainerIdLower();
    SetTrainerId(trainerId, gSaveBlock2Ptr->playerTrainerId);
}

// L=A isnt set here for some reason.
static void SetDefaultOptions(void)
{
    gSaveBlock2Ptr->optionsTextSpeed = OPTIONS_TEXT_SPEED_MID;
    gSaveBlock2Ptr->optionsWindowFrameType = 0;
    gSaveBlock2Ptr->optionsSound = OPTIONS_SOUND_MONO;
    gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SHIFT;
    gSaveBlock2Ptr->optionsBattleSceneOff = FALSE;
    gSaveBlock2Ptr->regionMapZoom = FALSE;
}

static void ClearPokedexFlags(void)
{
    memset(&gSaveBlock1Ptr->dexCaught, 0, sizeof(gSaveBlock1Ptr->dexCaught));
    memset(&gSaveBlock1Ptr->dexSeen, 0, sizeof(gSaveBlock1Ptr->dexSeen));
}

void ClearAllContestWinnerPics(void)
{
    s32 i;

    ClearContestWinnerPicsInContestHall();

    // Clear Museum paintings
    for (i = MUSEUM_CONTEST_WINNERS_START; i < NUM_CONTEST_WINNERS; i++)
        gSaveBlock1Ptr->contestWinners[i] = sContestWinnerPicDummy;
}

static void ClearFrontierRecord(void)
{
    CpuFill32(0, &gSaveBlock2Ptr->frontier, sizeof(gSaveBlock2Ptr->frontier));

    gSaveBlock2Ptr->frontier.opponentNames[0][0] = EOS;
    gSaveBlock2Ptr->frontier.opponentNames[1][0] = EOS;
}

static void WarpToTruck(void)
{
    if (IS_FRLG)
        SetWarpDestination(MAP_GROUP(MAP_PALLET_TOWN_PLAYERS_HOUSE_2F), MAP_NUM(MAP_PALLET_TOWN_PLAYERS_HOUSE_2F), WARP_ID_NONE, 6, 6);
    else
        SetWarpDestination(MAP_GROUP(MAP_INSIDE_OF_TRUCK), MAP_NUM(MAP_INSIDE_OF_TRUCK), WARP_ID_NONE, -1, -1);
    WarpIntoMap();
}

void Sav2_ClearSetDefault(void)
{
    ClearSav2();
    SetDefaultOptions();
}

void SetDefaultChallengeSettings(void)
{
    gSaveBlock3Ptr->challengeSettings.followerEnable = 0;
    gSaveBlock3Ptr->challengeSettings.followerLargeEnable = 0;
    gSaveBlock3Ptr->challengeSettings.autoRun = 1;
    gSaveBlock3Ptr->challengeSettings.autorunSurf = 1;
    gSaveBlock3Ptr->challengeSettings.autorunDive = 1;
    gSaveBlock3Ptr->challengeSettings.fishing = 0;
    gSaveBlock3Ptr->challengeSettings.evenFasterJoy = 1;
    gSaveBlock3Ptr->challengeSettings.fastIntro = 1;
    gSaveBlock3Ptr->challengeSettings.fastBattle = 0;
    gSaveBlock3Ptr->challengeSettings.optionStyle = 0;
    gSaveBlock3Ptr->challengeSettings.genOneRecharge = 0;
    gSaveBlock3Ptr->challengeSettings.unitSystem = 0;
    gSaveBlock3Ptr->challengeSettings.disableMatchCall = 0;
    gSaveBlock3Ptr->challengeSettings.bikeMusic = 0;
    gSaveBlock3Ptr->challengeSettings.surfMusic = 0;
    gSaveBlock3Ptr->challengeSettings.lrToRun = 0;
    gSaveBlock3Ptr->challengeSettings.ballPrompt = 0;
    gSaveBlock3Ptr->challengeSettings.newBackgrounds = 0;
    gSaveBlock3Ptr->challengeSettings.newBattleUI = 0;
    gSaveBlock3Ptr->challengeSettings.musicOnOff = 0;
    gSaveBlock3Ptr->challengeSettings.runType = 0;

    // Challenge menu - "RECOMMENDED" defaults
    gSaveBlock3Ptr->challengeSettings.tx_Mode_Modern_Moves = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Mode_Synchronize = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Mode_Sturdy = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Mode_New_Citrus = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Mode_Fairy_Types = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Mode_Legendary_Abilities = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Mode_InfiniteTMs = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Mode_Mints = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Mode_PoisonSurvive = 1;

    // Randomizer defaults (shown when Randomizer is ON)
    gSaveBlock3Ptr->challengeSettings.tx_Random_Similar = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Random_MapBased = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Random_GenScope = 1;

    // Nuzlocke clause defaults (shown when Nuzlocke is NORMAL/HARD)
    gSaveBlock3Ptr->challengeSettings.tx_Nuzlocke_SpeciesClause = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Nuzlocke_ShinyClause = 1;
    gSaveBlock3Ptr->challengeSettings.tx_Nuzlocke_Nicknaming = 1;

    // One Type Challenge has no zero value; zero is TYPE_NONE, not "off".
    gSaveBlock3Ptr->challengeSettings.tx_Challenges_OneTypeChallenge = ONE_TYPE_OFF;
}

void ResetMenuAndMonGlobals(void)
{
    gDifferentSaveFile = FALSE;
    ResetPokedexScrollPositions();
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    ResetBagScrollPositions();
    ResetPokeblockScrollPositions();
}

void NewGameInitData(void)
{
#if IS_FRLG
    u8 rivalName[PLAYER_NAME_LENGTH + 1];
#endif
    struct ChallengeSettings savedChallenge = gSaveBlock3Ptr->challengeSettings;
    if (gSaveFileStatus == SAVE_STATUS_EMPTY || gSaveFileStatus == SAVE_STATUS_CORRUPT)
        RtcReset();

#if IS_FRLG
    StringCopy(rivalName, gSaveBlock1Ptr->rivalName);
#endif
    gDifferentSaveFile = TRUE;
    gSaveBlock2Ptr->encryptionKey = 0;
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    ResetPokedex();
    ClearFrontierRecord();
    ClearSav1();
    ClearSav3();
    SetDefaultChallengeSettings();
    gSaveBlock3Ptr->challengeSettings = savedChallenge;
    ClearAllMail();
    gSaveBlock2Ptr->specialSaveWarpFlags = 0;
    gSaveBlock2Ptr->gcnLinkFlags = 0;
    InitPlayerTrainerId();
    PlayTimeCounter_Reset();
    ClearPokedexFlags();
    InitEventData();
    ClearTVShowData();
    ResetGabbyAndTy();
    ClearSecretBases();
    ClearBerryTrees();
    SetMoney(&gSaveBlock1Ptr->money, 3000);
    SetCoins(0);
    ResetLinkContestBoolean();
    ResetGameStats();
    ClearAllContestWinnerPics();
    ClearPlayerLinkBattleRecords();
    InitSeedotSizeRecord();
    InitLotadSizeRecord();
    gPartiesCount[B_TRAINER_PLAYER] = 0;
    ZeroPlayerPartyMons();
    ResetPokemonStorageSystem();
    DeactivateAllRoamers();
    gSaveBlock1Ptr->registeredItem = ITEM_NONE;
	gSaveBlock1Ptr->registeredLongItem = ITEM_NONE;
    ClearBag();
    NewGameInitPCItems();
    ClearPokeblocks();
    ClearDecorationInventories();
    InitEasyChatPhrases();
    SetMauvilleOldMan();
    InitDewfordTrend();
    ResetFanClub();
    ResetLotteryCorner();
    UpdateDailySeed();
    WarpToTruck();
    if (IS_FRLG)
        RunScriptImmediately(EventScript_ResetAllMapFlagsFrlg);
    else
        RunScriptImmediately(EventScript_ResetAllMapFlags);
#if IS_FRLG
        StringCopy(gSaveBlock1Ptr->rivalName, rivalName);
#endif
    ResetMiniGamesRecords();
    InitUnionRoomChatRegisteredTexts();
    InitLilycoveLady();
    ResetAllApprenticeData();
    ClearRankingHallRecords();
    InitMatchCallCounters();
    ClearMysteryGift();
    WipeTrainerNameRecords();
    ResetTrainerHillResults();
    ResetTrainerTowerResults();
    ResetContestLinkResults();
    SetCurrentDifficultyLevel(DIFFICULTY_NORMAL);
    ResetItemFlags();
    ResetDexNav();
    ClearFollowerNPCData();
    InitMomSavings();
    // Sync engine flags from restored challenge settings
    if (!gSaveBlock3Ptr->challengeSettings.tx_Mode_Mints)
        FlagSet(FLAG_MINTS_DISABLED);
    else
        FlagClear(FLAG_MINTS_DISABLED);
    if (gSaveBlock3Ptr->challengeSettings.evenFasterJoy == 0)
        FlagSet(FLAG_EVEN_FASTER_JOY);
    else
        FlagClear(FLAG_EVEN_FASTER_JOY);
#if OW_FLAG_WISH_CHARM_INFINITE != 0
    FlagSet(OW_FLAG_WISH_CHARM_INFINITE);
#endif
}

static void ResetMiniGamesRecords(void)
{
    CpuFill16(0, &gSaveBlock2Ptr->berryCrush, sizeof(struct BerryCrush));
    SetBerryPowder(&gSaveBlock2Ptr->berryCrush.berryPowderAmount, 0);
    ResetPokemonJumpRecords();
    CpuFill16(0, &gSaveBlock2Ptr->berryPick, sizeof(struct BerryPickingResults));
}

static void ResetItemFlags(void)
{
#if OW_SHOW_ITEM_DESCRIPTIONS == OW_ITEM_DESCRIPTIONS_FIRST_TIME
    memset(&gSaveBlock3Ptr->itemFlags, 0, sizeof(gSaveBlock3Ptr->itemFlags));
#endif
}

static void ResetDexNav(void)
{
#if USE_DEXNAV_SEARCH_LEVELS == DEXNAV_SEARCH_LEVELS_PER_SPECIES
    memset(gSaveBlock3Ptr->dexNavSearchLevels, 0, sizeof(gSaveBlock3Ptr->dexNavSearchLevels));
#elif USE_DEXNAV_SEARCH_LEVELS == DEXNAV_SEARCH_LEVELS_REGISTERED_SPECIES
    VarSet(DN_VAR_SEARCH_LEVEL, 0);
#endif
    gSaveBlock3Ptr->dexNavChain = 0;
}
