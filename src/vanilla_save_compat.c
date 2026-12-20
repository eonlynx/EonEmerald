#include "global.h"
#include "save.h"
#include "load_save.h"
#include "legacy3_link_compat.h"
#include "vanilla_save_compat.h"
#include "constants/flags.h"

#include "vanilla_save_tables.h"

#define VANILLA_SB1_SIZE 0x3D88
#define VANILLA_SB2_SIZE 0x0F2C
#define VANILLA_STORAGE_SIZE 0x83D0
#define VANILLA_DEX_FLAG_BYTES 0x34

struct VanillaSub0
{
    u16 species;
    u16 heldItem;
    u32 experience;
    u8 ppBonuses;
    u8 friendship;
    u16 filler;
};

struct VanillaSub1
{
    u16 moves[MAX_MON_MOVES];
    u8 pp[MAX_MON_MOVES];
};

struct VanillaSub2
{
    u8 hpEV, attackEV, defenseEV, speedEV, spAttackEV, spDefenseEV;
    u8 cool, beauty, cute, smart, tough, sheen;
};

struct VanillaSub3
{
    u8 pokerus;
    u8 metLocation;
    u16 metLevel:7;
    u16 metGame:4;
    u16 pokeball:4;
    u16 otGender:1;
    u32 hpIV:5;
    u32 attackIV:5;
    u32 defenseIV:5;
    u32 speedIV:5;
    u32 spAttackIV:5;
    u32 spDefenseIV:5;
    u32 isEgg:1;
    u32 abilityNum:1;
    u32 coolRibbon:3;
    u32 beautyRibbon:3;
    u32 cuteRibbon:3;
    u32 smartRibbon:3;
    u32 toughRibbon:3;
    u32 championRibbon:1;
    u32 winningRibbon:1;
    u32 victoryRibbon:1;
    u32 artistRibbon:1;
    u32 effortRibbon:1;
    u32 marineRibbon:1;
    u32 landRibbon:1;
    u32 skyRibbon:1;
    u32 countryRibbon:1;
    u32 nationalRibbon:1;
    u32 earthRibbon:1;
    u32 worldRibbon:1;
    u32 unusedRibbons:4;
    u32 modernFatefulEncounter:1;
};

union VanillaSubstruct
{
    struct VanillaSub0 s0;
    struct VanillaSub1 s1;
    struct VanillaSub2 s2;
    struct VanillaSub3 s3;
    u32 raw[3];
};

struct VanillaBoxPokemon
{
    u32 personality;
    u32 otId;
    u8 nickname[VANILLA_POKEMON_NAME_LENGTH];
    u8 language;
    u8 flags;
    u8 otName[PLAYER_NAME_LENGTH];
    u8 markings;
    u16 checksum;
    u16 unknown;
    union
    {
        u32 raw[12];
        union VanillaSubstruct substructs[4];
    } secure;
};

STATIC_ASSERT(sizeof(struct VanillaBoxPokemon) == 0x50, VanillaBoxPokemonSize);
STATIC_ASSERT(sizeof(union VanillaSubstruct) == 0x0C, VanillaSubstructSize);

// Same ordering table as GetSubstruct in src/pokemon.c.
static const u8 sVanillaSubstructOrder[4][24] =
{
    {0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 2, 3, 1, 1, 2, 3, 2, 3, 1, 1, 2, 3, 2, 3},
    {1, 1, 2, 3, 2, 3, 0, 0, 0, 0, 0, 0, 2, 3, 1, 1, 3, 2, 2, 3, 1, 1, 3, 2},
    {2, 3, 1, 1, 3, 2, 2, 3, 1, 1, 3, 2, 0, 0, 0, 0, 0, 0, 3, 2, 3, 2, 1, 1},
    {3, 2, 3, 2, 1, 1, 3, 2, 3, 2, 1, 1, 3, 2, 3, 2, 1, 1, 0, 0, 0, 0, 0, 0},
};

static u16 MapSpecies(u16 id)
{
    if (id < VANILLA_SPECIES_COUNT)
        return sVanillaSpeciesToEon[id];
    return SPECIES_NONE;
}

static u16 MapItem(u16 id)
{
    if (id < VANILLA_ITEMS_COUNT)
        return sVanillaItemToEon[id];
    return ITEM_NONE;
}

static u16 MapMove(u16 id)
{
    if (id < VANILLA_MOVES_COUNT)
        return sVanillaMoveToEon[id];
    return MOVE_NONE;
}

static void ConvertBoxPokemon(struct BoxPokemon *dst)
{
    struct VanillaBoxPokemon v;
    union PokemonSubstruct eonSubs[4];
    union VanillaSubstruct *vsubs;
    struct PokemonSubstruct0 *e0;
    struct PokemonSubstruct1 *e1;
    struct PokemonSubstruct2 *e2;
    struct PokemonSubstruct3 *e3;
    const struct VanillaSub0 *v0;
    const struct VanillaSub1 *v1;
    const struct VanillaSub2 *v2;
    const struct VanillaSub3 *v3;
    u16 *words;
    u32 checksum;
    u32 key;
    s32 i;

    memcpy(&v, dst, sizeof(v));
    for (i = 0; i < 12; i++)
        v.secure.raw[i] ^= v.personality ^ v.otId;

    vsubs = v.secure.substructs;
    v0 = &vsubs[sVanillaSubstructOrder[SUBSTRUCT_TYPE_0][v.personality % 24]].s0;
    v1 = &vsubs[sVanillaSubstructOrder[SUBSTRUCT_TYPE_1][v.personality % 24]].s1;
    v2 = &vsubs[sVanillaSubstructOrder[SUBSTRUCT_TYPE_2][v.personality % 24]].s2;
    v3 = &vsubs[sVanillaSubstructOrder[SUBSTRUCT_TYPE_3][v.personality % 24]].s3;

    memset(eonSubs, 0, sizeof(eonSubs));
    e0 = &eonSubs[sVanillaSubstructOrder[SUBSTRUCT_TYPE_0][v.personality % 24]].type0;
    e1 = &eonSubs[sVanillaSubstructOrder[SUBSTRUCT_TYPE_1][v.personality % 24]].type1;
    e2 = &eonSubs[sVanillaSubstructOrder[SUBSTRUCT_TYPE_2][v.personality % 24]].type2;
    e3 = &eonSubs[sVanillaSubstructOrder[SUBSTRUCT_TYPE_3][v.personality % 24]].type3;

    e0->species = (enum Species)MapSpecies(v0->species);
    e0->teraType = 0;
    e0->heldItem = (enum Item)MapItem(v0->heldItem);
    e0->unused_02 = 0;
    e0->experience = v0->experience & 0x1FFFFF;
    e0->nickname11 = 0;
    e0->unused_04 = 0;
    e0->ppBonuses = v0->ppBonuses;
    e0->friendship = v0->friendship;
    e0->pokeball = MapItem(v3->pokeball) & 0x3F;
    e0->nickname12 = 0;
    e0->unused_0A = 0;

    e1->move1 = (enum Move)MapMove(v1->moves[0]);
    e1->evolutionTracker1 = 0;
    e1->move2 = (enum Move)MapMove(v1->moves[1]);
    e1->evolutionTracker2 = 0;
    e1->move3 = (enum Move)MapMove(v1->moves[2]);
    e1->unused_04 = 0;
    e1->move4 = (enum Move)MapMove(v1->moves[3]);
    e1->unused_06 = 0;
    e1->hyperTrainedHP = 0;
    e1->hyperTrainedAttack = 0;
    e1->pp1 = v1->pp[0] & 0x7F;
    e1->hyperTrainedDefense = 0;
    e1->pp2 = v1->pp[1] & 0x7F;
    e1->hyperTrainedSpeed = 0;
    e1->pp3 = v1->pp[2] & 0x7F;
    e1->hyperTrainedSpAttack = 0;
    e1->pp4 = v1->pp[3] & 0x7F;
    e1->hyperTrainedSpDefense = 0;

    e2->hpEV = v2->hpEV;
    e2->attackEV = v2->attackEV;
    e2->defenseEV = v2->defenseEV;
    e2->speedEV = v2->speedEV;
    e2->spAttackEV = v2->spAttackEV;
    e2->spDefenseEV = v2->spDefenseEV;
    e2->cool = v2->cool;
    e2->beauty = v2->beauty;
    e2->cute = v2->cute;
    e2->smart = v2->smart;
    e2->tough = v2->tough;
    e2->sheen = v2->sheen;

    e3->pokerus = v3->pokerus;
    e3->metLocation = v3->metLocation;
    e3->metLevel = v3->metLevel;
    e3->metGame = v3->metGame;
    e3->dynamaxLevel = 0;
    e3->otGender = v3->otGender;
    e3->hpIV = v3->hpIV;
    e3->attackIV = v3->attackIV;
    e3->defenseIV = v3->defenseIV;
    e3->speedIV = v3->speedIV;
    e3->spAttackIV = v3->spAttackIV;
    e3->spDefenseIV = v3->spDefenseIV;
    e3->isEgg = v3->isEgg;
    e3->gigantamaxFactor = 0;
    e3->coolRibbon = v3->coolRibbon;
    e3->beautyRibbon = v3->beautyRibbon;
    e3->cuteRibbon = v3->cuteRibbon;
    e3->smartRibbon = v3->smartRibbon;
    e3->toughRibbon = v3->toughRibbon;
    e3->championRibbon = v3->championRibbon;
    e3->winningRibbon = v3->winningRibbon;
    e3->victoryRibbon = v3->victoryRibbon;
    e3->artistRibbon = v3->artistRibbon;
    e3->effortRibbon = v3->effortRibbon;
    e3->marineRibbon = v3->marineRibbon;
    e3->landRibbon = v3->landRibbon;
    e3->skyRibbon = v3->skyRibbon;
    e3->countryRibbon = v3->countryRibbon;
    e3->nationalRibbon = v3->nationalRibbon;
    e3->earthRibbon = v3->earthRibbon;
    e3->worldRibbon = v3->worldRibbon;
    e3->isShadow = 0;
    e3->unused_0B = 0;
    e3->abilityNum = v3->abilityNum;
    e3->modernFatefulEncounter = v3->modernFatefulEncounter;

    words = (u16 *)eonSubs;
    checksum = 0;
    for (i = 0; i < 24; i++)
        checksum += words[i];

    memset(dst, 0, sizeof(*dst));
    dst->personality = v.personality;
    dst->otId = v.otId;
    memcpy(dst->nickname, v.nickname, sizeof(dst->nickname));
    dst->language = v.language & 7;
    dst->hiddenNatureModifier = 0;
    dst->isBadEgg = (v.flags >> 0) & 1;
    dst->hasSpecies = (v.flags >> 1) & 1;
    dst->isEgg = (v.flags >> 2) & 1;
    dst->blockBoxRS = (v.flags >> 3) & 1;
    dst->daysSinceFormChange = 0;
    dst->unused_13 = 0;
    memcpy(dst->otName, v.otName, sizeof(dst->otName));
    dst->markings = v.markings & 0xF;
    dst->compressedStatus = 0;
    dst->checksum = checksum;
    dst->hpLost = 0;
    dst->shinyModifier = 0;
    dst->unused_1E = 0;
    memcpy(dst->secure.substructs, eonSubs, sizeof(eonSubs));

    key = v.personality ^ v.otId;
    for (i = 0; i < 12; i++)
        dst->secure.raw[i] ^= key;
}

static void ConvertPokemon(struct Pokemon *mon)
{
    ConvertBoxPokemon(&mon->box);
}

static void ConvertItemSlot(struct ItemSlot *slot)
{
    if (slot->itemId != ITEM_NONE)
        slot->itemId = (enum Item)MapItem(slot->itemId);
}

static void ConvertBattleTowerMon(struct BattleTowerPokemon *mon)
{
    s32 i;

    mon->species = (enum Species)MapSpecies(mon->species);
    mon->heldItem = (enum Item)MapItem(mon->heldItem);
    for (i = 0; i < MAX_MON_MOVES; i++)
        mon->moves[i] = (enum Move)MapMove(mon->moves[i]);
}

static void ConvertBattleTowerRecord(struct EmeraldBattleTowerRecord *rec)
{
    s32 i;

    for (i = 0; i < (s32)ARRAY_COUNT(rec->party); i++)
        ConvertBattleTowerMon(&rec->party[i]);
}

static void CopyBits(const u8 *src, u16 srcBit, u8 *dst, u16 dstBit)
{
    if (src[srcBit / 8] & (1 << (srcBit % 8)))
        dst[dstBit / 8] |= (1 << (dstBit % 8));
}

static void ConvertFlags(const u8 *oldFlags, u8 *newFlags)
{
    u16 i;

    memset(newFlags, 0, NUM_FLAG_BYTES);
    for (i = 0; i < 0x860; i++)
        CopyBits(oldFlags, i, newFlags, i);
    for (i = 0; i < 0xC0; i++)
        CopyBits(oldFlags, 0x860 + i, newFlags, SYSTEM_FLAGS + i);
    for (i = 0; i < 0x40; i++)
        CopyBits(oldFlags, 0x920 + i, newFlags, DAILY_FLAGS_START + i);
}

static void ConvertDexFlags(struct SaveBlock2 *sb2, const u8 *sb1Raw, u8 *seenOut, u8 *caughtOut)
{
    const u8 *owned = ((const u8 *)&sb2->pokedex) + 0x10;
    const u8 *seen = ((const u8 *)&sb2->pokedex) + 0x44;
    const u8 *seen1 = sb1Raw + 0x988;
    const u8 *seen2 = sb1Raw + 0x3B24;
    u16 i;

    memset(seenOut, 0, NUM_DEX_FLAG_BYTES);
    memset(caughtOut, 0, NUM_DEX_FLAG_BYTES);
    for (i = 0; i < VANILLA_DEX_FLAG_BYTES * 8; i++)
    {
        u8 mask = 1 << (i % 8);
        u8 byte = i / 8;

        if ((seen[byte] & mask) && (seen1[byte] & mask) && (seen2[byte] & mask))
        {
            seenOut[byte] |= mask;
            if (owned[byte] & mask)
                caughtOut[byte] |= mask;
        }
    }
    memset(((u8 *)&sb2->pokedex) + 0x10, 0, sizeof(sb2->pokedex.filler));
}

static void ConvertSaveBlock2(struct SaveBlock2 *sb2)
{
    s32 i, j;

    ConvertBattleTowerRecord(&sb2->frontier.towerPlayer);
    for (i = 0; i < BATTLE_TOWER_RECORD_COUNT; i++)
        ConvertBattleTowerRecord(&sb2->frontier.towerRecords[i]);
    sb2->frontier.towerInterview.playerSpecies = (enum Species)MapSpecies(sb2->frontier.towerInterview.playerSpecies);
    sb2->frontier.towerInterview.opponentSpecies = (enum Species)MapSpecies(sb2->frontier.towerInterview.opponentSpecies);
    (void)Legacy3_BattleTowerEReaderTrainerFromVanilla(&sb2->frontier.ereaderTrainer);
    for (i = 0; i < FRONTIER_LVL_MODE_COUNT; i++)
        for (j = 0; j < PYRAMID_BAG_ITEMS_COUNT; j++)
            sb2->frontier.pyramidBag.itemId[i][j] = (enum Item)MapItem(sb2->frontier.pyramidBag.itemId[i][j]);
    for (i = 0; i < (s32)ARRAY_COUNT(sb2->frontier.domePlayerPartyData); i++)
        for (j = 0; j < MAX_MON_MOVES; j++)
            sb2->frontier.domePlayerPartyData[i].moves[j] = (enum Move)MapMove(sb2->frontier.domePlayerPartyData[i].moves[j]);

    // Apprentice data uses indices/checksums tied to internal species IDs; clear it safely.
    memset(&sb2->playerApprentice, 0, sizeof(sb2->playerApprentice));
    memset(sb2->apprentices, 0, sizeof(sb2->apprentices));
}

static void ConvertSaveBlock1(struct SaveBlock2 *sb2, struct SaveBlock1 *sb1)
{
    u8 *raw = (u8 *)sb1;
    u8 newFlags[NUM_FLAG_BYTES];
    u8 newSeen[NUM_DEX_FLAG_BYTES];
    u8 newCaught[NUM_DEX_FLAG_BYTES];
    u8 oldFlags[300];
    u8 oldTrainerHillTimes[16];
    u8 oldTrainerHill[12];
    u8 oldWalda[24];
    s32 i, j;

    memcpy(oldFlags, raw + 0x1270, sizeof(oldFlags));
    memcpy(oldTrainerHillTimes, raw + 0x3718, sizeof(oldTrainerHillTimes));
    memcpy(oldTrainerHill, raw + 0x3D64, sizeof(oldTrainerHill));
    memcpy(oldWalda, raw + 0x3D70, sizeof(oldWalda));

    ConvertDexFlags(sb2, raw, newSeen, newCaught);
    ConvertFlags(oldFlags, newFlags);

    // Shift fields that follow the vanilla flags array to their Eon offsets.
    memmove(raw + offsetof(struct SaveBlock1, gameStats), raw + 0x159C, 0x3598 - 0x159C);
    memmove(raw + offsetof(struct SaveBlock1, vars), raw + 0x139C, 0x200);
    memset(raw + offsetof(struct SaveBlock1, vars) + 0x200, 0,
           offsetof(struct SaveBlock1, gameStats) - (offsetof(struct SaveBlock1, vars) + 0x200));

    // Move the tail fields to their Eon positions.
    memmove(raw + offsetof(struct SaveBlock1, ramScript), raw + 0x3728, 0x3EC);
    memmove(raw + offsetof(struct SaveBlock1, recordMixingGift), raw + 0x3B14, 0x10);
    memmove(raw + offsetof(struct SaveBlock1, lilycoveLady), raw + 0x3B58, 0x40);
    memmove(raw + offsetof(struct SaveBlock1, trainerNameRecords), raw + 0x3B98, 0xF0);
    memmove(raw + offsetof(struct SaveBlock1, registeredTexts), raw + 0x3C88, 0xD2);
    memset(raw + offsetof(struct SaveBlock1, registeredTexts) + 0xD2, 0,
           offsetof(struct SaveBlock1, trainerHill) - (offsetof(struct SaveBlock1, registeredTexts) + 0xD2));

    memcpy(sb1->trainerHillTimes, oldTrainerHillTimes, sizeof(sb1->trainerHillTimes));
    memset(&sb1->trainerHill, 0, sizeof(sb1->trainerHill));
    memcpy(&sb1->trainerHill, oldTrainerHill, sizeof(oldTrainerHill));
    memcpy(&sb1->waldaPhrase, oldWalda, sizeof(oldWalda));
    memset(&sb1->momSavings, 0, sizeof(sb1->momSavings));

    memcpy(sb1->flags, newFlags, NUM_FLAG_BYTES);
    memset((u8 *)sb1->flags + NUM_FLAG_BYTES, 0,
           offsetof(struct SaveBlock1, vars) - (offsetof(struct SaveBlock1, flags) + NUM_FLAG_BYTES));
    memcpy(sb1->dexSeen, newSeen, NUM_DEX_FLAG_BYTES);
    memcpy(sb1->dexCaught, newCaught, NUM_DEX_FLAG_BYTES);
    memset((u8 *)sb1->dexCaught + NUM_DEX_FLAG_BYTES, 0,
           offsetof(struct SaveBlock1, trainerHillTimes) - (offsetof(struct SaveBlock1, dexCaught) + NUM_DEX_FLAG_BYTES));
    memset(sb1->filler1, 0, sizeof(sb1->filler1));

    // Convert IDs in the Eon-layout structures.
    for (i = 0; i < PARTY_SIZE; i++)
        ConvertPokemon(&sb1->playerParty[i]);
    sb1->registeredItem = (enum Item)MapItem(sb1->registeredItem);
    for (i = 0; i < PC_ITEMS_COUNT; i++)
        ConvertItemSlot(&sb1->pcItems[i]);
    for (i = 0; i < BAG_ITEMS_COUNT; i++)
        ConvertItemSlot(&sb1->bag.items[i]);
    for (i = 0; i < BAG_KEYITEMS_COUNT; i++)
        ConvertItemSlot(&sb1->bag.keyItems[i]);
    for (i = 0; i < BAG_POKEBALLS_COUNT; i++)
        ConvertItemSlot(&sb1->bag.pokeBalls[i]);
    for (i = 0; i < BAG_TMHM_COUNT; i++)
        ConvertItemSlot(&sb1->bag.TMsHMs[i]);
    for (i = 0; i < BAG_BERRIES_COUNT; i++)
        ConvertItemSlot(&sb1->bag.berries[i]);

    sb1->outbreakPokemonSpecies = (enum Species)MapSpecies(sb1->outbreakPokemonSpecies);
    for (i = 0; i < MAX_MON_MOVES; i++)
        sb1->outbreakPokemonMoves[i] = MapMove(sb1->outbreakPokemonMoves[i]);

    for (i = 0; i < MAIL_COUNT; i++)
    {
        sb1->mail[i].species = (enum Species)MapSpecies(sb1->mail[i].species);
        sb1->mail[i].itemId = (enum Item)MapItem(sb1->mail[i].itemId);
    }
    for (i = 0; i < NUM_CONTEST_WINNERS; i++)
        sb1->contestWinners[i].species = (enum Species)MapSpecies(sb1->contestWinners[i].species);
    for (i = 0; i < (s32)ARRAY_COUNT(sb1->daycare.mons); i++)
    {
        ConvertBoxPokemon(&sb1->daycare.mons[i].mon);
        sb1->daycare.mons[i].mail.message.species = (enum Species)MapSpecies(sb1->daycare.mons[i].mail.message.species);
        sb1->daycare.mons[i].mail.message.itemId = (enum Item)MapItem(sb1->daycare.mons[i].mail.message.itemId);
    }
    for (i = 0; i < (s32)ARRAY_COUNT(sb1->roamer); i++)
        sb1->roamer[i].species = (enum Species)MapSpecies(sb1->roamer[i].species);
    for (i = 0; i < SECRET_BASES_COUNT; i++)
    {
        struct SecretBaseParty *p = &sb1->secretBases[i].party;
        for (j = 0; j < PARTY_SIZE * MAX_MON_MOVES; j++)
            p->moves[j] = (enum Move)MapMove(p->moves[j]);
        for (j = 0; j < PARTY_SIZE; j++)
        {
            p->species[j] = (enum Species)MapSpecies(p->species[j]);
            p->heldItems[j] = (enum Item)MapItem(p->heldItems[j]);
        }
    }
    for (i = 0; i < BERRY_TREES_COUNT; i++)
        sb1->berryTrees[i].berry = Legacy3BerryFromVanilla(sb1->berryTrees[i].berry);
    Legacy3_RecordMixingGiftFromVanilla(&sb1->recordMixingGift);
    sb1->mysteryGift.card.iconSpecies = (enum Species)MapSpecies(sb1->mysteryGift.card.iconSpecies);
    Legacy3WonderCardMetadataFromVanilla(&sb1->mysteryGift.cardMetadata);
    sb1->mysteryGift.newsMetadata.berry = Legacy3BerryFromVanilla(sb1->mysteryGift.newsMetadata.berry);
    Legacy3_MysteryGiftFixCrcs(&sb1->mysteryGift);

    // TV content stores many species/move/item IDs in union variants; clear it safely.
    memset(sb1->tvShows, 0, sizeof(sb1->tvShows));
    memset(&sb1->pokeNews, 0, sizeof(sb1->pokeNews));
}

void VanillaSave_Convert(struct SaveBlock2 *sb2, struct SaveBlock1 *sb1, struct PokemonStorage *storage)
{
    s32 i, j;

    ConvertSaveBlock2(sb2);
    ConvertSaveBlock1(sb2, sb1);

    for (i = 0; i < TOTAL_BOXES_COUNT; i++)
        for (j = 0; j < IN_BOX_COUNT; j++)
            ConvertBoxPokemon(&storage->boxes[i][j]);
    memset(storage->fusions, 0, sizeof(storage->fusions));
}
