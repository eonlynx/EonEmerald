#include "global.h"
#include "pokemon.h"
#include "legacy3_link_compat.h"
#include "legacy3_gcn_bridge.h"

STATIC_ASSERT(sizeof(struct BoxPokemon) == 0x50, Legacy3BridgeBoxMonSize);
STATIC_ASSERT(sizeof(struct Pokemon) == 0x64, Legacy3BridgeMonSize);
STATIC_ASSERT(sizeof(struct Legacy3BoxPokemon) == 0x50, Legacy3BridgeVanillaBoxMonSize);
STATIC_ASSERT(sizeof(struct Legacy3Pokemon) == 0x64, Legacy3BridgeVanillaMonSize);

#define BRIDGE_PARTY_SIZE 6
#define BRIDGE_BOX_COUNT 14
#define BRIDGE_MONS_PER_BOX 30
#define BRIDGE_BOX_MON_COUNT (BRIDGE_BOX_COUNT * BRIDGE_MONS_PER_BOX)
#define BRIDGE_MON_COUNT (BRIDGE_PARTY_SIZE + BRIDGE_BOX_MON_COUNT)
#define BRIDGE_DEX_VALID_BITS 386
#define BRIDGE_DEX_VANILLA_BYTES 52
#define BRIDGE_DEX_EON_BYTES 129

#define E_SB2_POKEDEX 0x18
#define E_SB2_BERRY_POWDER 0x1F4
#define E_SB2_FRONTIER 0x64C
#define E_SB1_PARTY_COUNT 0x234
#define E_SB1_PARTY 0x238
#define E_SB1_MONEY 0x490
#define E_SB1_COINS 0x494
#define E_SB1_REGISTERED_ITEM 0x496
#define E_SB1_PC_ITEMS 0x498
#define E_SB1_BAG_ITEMS 0x560
#define E_SB1_BAG_KEY_ITEMS 0x5D8
#define E_SB1_BAG_POKE_BALLS 0x650
#define E_SB1_BAG_TMHM 0x690
#define E_SB1_BAG_BERRIES 0x790
#define E_SB1_POKEBLOCKS 0x848
#define E_SB1_FILLER1 0x988
#define E_SB1_BERRY_BLENDER_RECORDS 0x9BC
#define E_SB1_REGISTERED_LONG_ITEM 0x9C2
#define E_SB1_DAILY_SEED 0x9C4
#define E_SB1_TRAINER_REMATCH 0x9C8
#define E_SB1_FLAGS 0x1270
#define E_SB1_VARS 0x139E
#define E_SB1_GAME_STATS 0x15A0
#define E_SB1_BERRY_TREES 0x16A0
#define E_SB1_SECRET_BASES 0x1AA0
#define E_SB1_TV_SHOWS 0x27D0
#define E_SB1_POKE_NEWS 0x2B54
#define E_SB1_OUTBREAK 0x2B94
#define E_SB1_MAIL 0x2BE4
#define E_SB1_UNLOCKED_TRENDY 0x2E24
#define E_SB1_OLD_MAN 0x2E2C
#define E_SB1_DEWFORD_TRENDS 0x2E6C
#define E_SB1_CONTEST_WINNERS 0x2E94
#define E_SB1_DAYCARE 0x3034
#define E_SB1_LINK_BATTLE_RECORDS 0x3154
#define E_SB1_GIFT_RIBBONS 0x31AC
#define E_SB1_EXTERNAL_EVENT_DATA 0x31B7
#define E_SB1_EXTERNAL_EVENT_FLAGS 0x31CB
#define E_SB1_ROAMER 0x31E0
#define E_SB1_ENIGMA_BERRY 0x31FC
#define E_SB1_MYSTERY_GIFT 0x3230
#define E_SB1_DEX_SEEN 0x359C
#define E_SB1_DEX_CAUGHT 0x361D
#define E_SB1_TRAINER_HILL_TIMES 0x36A0
#define E_SB1_RAM_SCRIPT 0x36B0
#define E_SB1_RECORD_MIXING_GIFT 0x3A9C
#define E_SB1_LILYCOVE_LADY 0x3AAC
#define E_SB1_TRAINER_NAME_RECORDS 0x3AEC
#define E_SB1_REGISTERED_TEXTS 0x3BDC
#define E_SB1_TRAINER_HILL 0x3CB0
#define E_SB1_WALDA_PHRASE 0x3D74
#define E_SB1_MOM_SAVINGS 0x3D8C

#define V_SB1_PARTY_COUNT 0x234
#define V_SB1_PARTY 0x238
#define V_SB1_MONEY 0x490
#define V_SB1_COINS 0x494
#define V_SB1_REGISTERED_ITEM 0x496
#define V_SB1_PC_ITEMS 0x498
#define V_SB1_BAG_ITEMS 0x560
#define V_SB1_BAG_KEY_ITEMS 0x5D8
#define V_SB1_BAG_POKE_BALLS 0x650
#define V_SB1_BAG_TMHM 0x690
#define V_SB1_BAG_BERRIES 0x790
#define V_SB1_POKEBLOCKS 0x848
#define V_SB1_SEEN1 0x988
#define V_SB1_BERRY_BLENDER_RECORDS 0x9BC
#define V_SB1_TRAINER_REMATCH 0x9C8
#define V_SB1_FLAGS 0x1270
#define V_SB1_VARS 0x139C
#define V_SB1_GAME_STATS 0x159C
#define V_SB1_BERRY_TREES 0x169C
#define V_SB1_SECRET_BASES 0x1A9C
#define V_SB1_TV_SHOWS 0x27CC
#define V_SB1_POKE_NEWS 0x2B50
#define V_SB1_OUTBREAK 0x2B90
#define V_SB1_MAIL 0x2BE0
#define V_SB1_UNLOCKED_TRENDY 0x2E20
#define V_SB1_OLD_MAN 0x2E28
#define V_SB1_DEWFORD_TRENDS 0x2E68
#define V_SB1_CONTEST_WINNERS 0x2E90
#define V_SB1_DAYCARE 0x3030
#define V_SB1_LINK_BATTLE_RECORDS 0x3150
#define V_SB1_GIFT_RIBBONS 0x31A8
#define V_SB1_EXTERNAL_EVENT_DATA 0x31B3
#define V_SB1_EXTERNAL_EVENT_FLAGS 0x31C7
#define V_SB1_ROAMER 0x31DC
#define V_SB1_ENIGMA_BERRY 0x31F8
#define V_SB1_MYSTERY_GIFT 0x322C
#define V_SB1_UNUSED_3598 0x3598
#define V_SB1_TRAINER_HILL_TIMES 0x3718
#define V_SB1_RAM_SCRIPT 0x3728
#define V_SB1_RECORD_MIXING_GIFT 0x3B14
#define V_SB1_SEEN2 0x3B24
#define V_SB1_LILYCOVE_LADY 0x3B58
#define V_SB1_TRAINER_NAME_RECORDS 0x3B98
#define V_SB1_REGISTERED_TEXTS 0x3C88
#define V_SB1_TRAINER_HILL 0x3D64
#define V_SB1_WALDA_PHRASE 0x3D70

#define POKEDEX_OWNED_OFFSET 0x10
#define POKEDEX_SEEN_OFFSET 0x44
#define POKEDEX_OWNED_SIZE 0x34
#define POKEDEX_SEEN_SIZE 0x34

#define STORAGE_BOXES_OFFSET 0x0004
#define STORAGE_BOX_NAMES_OFFSET 0x8344
#define STORAGE_BOX_MON_SIZE 80
#define STORAGE_PARTY_MON_SIZE 100
#ifndef MAIL_COUNT
#define MAIL_COUNT 16
#endif
#define MAIL_RECORD_SIZE 36
#define CONTEST_WINNERS_COUNT 13
#define CONTEST_WINNER_SIZE 32
#define SECRET_BASES_COUNT 20
#define SECRET_BASE_SIZE 0xA0
#define SECRET_BASE_PARTY_OFFSET 0x34
#define SECRET_BASE_PARTY_MOVES_OFFSET 0x18
#define SECRET_BASE_PARTY_SPECIES_OFFSET 0x48
#define SECRET_BASE_PARTY_HELD_ITEMS_OFFSET 0x54
#define DAYCARE_MON_COUNT 2
#define DAYCARE_MON_SIZE 140
#define DAYCARE_MAIL_OFFSET 0x50
#define DAYCARE_MAIL_SPECIES_OFFSET (DAYCARE_MAIL_OFFSET + 0x1E)
#define DAYCARE_MAIL_ITEM_OFFSET (DAYCARE_MAIL_OFFSET + 0x20)

#define MYSTERY_GIFT_CARD_ICON_SPECIES_OFFSET 0x1C6
#define MYSTERY_GIFT_CARD_METADATA_ICON_SPECIES_OFFSET 0x31A
#define MYSTERY_GIFT_CARD_METADATA_STAMP_DATA_OFFSET 0x31C
#define MYSTERY_GIFT_NEWS_METADATA_BERRY_OFFSET 0x341
#define MYSTERY_GIFT_SIZE 0x36C

#define FRONTIER_TOWER_RECORD_SIZE 0xEC
#define FRONTIER_TOWER_RECORD_COUNT 5
#define FRONTIER_TOWER_PLAYER_OFFSET 0x64C
#define FRONTIER_TOWER_RECORDS_OFFSET 0x738
#define FRONTIER_TOWER_INTERVIEW_OFFSET 0xBD4
#define FRONTIER_EREADER_TRAINER_OFFSET 0xBEC
#define FRONTIER_EREADER_PARTY_OFFSET 0x34
#define FRONTIER_EREADER_PARTY_COUNT 3
#define FRONTIER_TOWER_MON_SIZE 0x2C
#define FRONTIER_TOWER_PARTY_OFFSET 0x34
#define FRONTIER_TOWER_PARTY_COUNT 4
#define FRONTIER_PYRAMID_BAG_OFFSET 0xE2C
#define FRONTIER_PYRAMID_BAG_ITEMS 20
#define FRONTIER_DOME_PARTY_DATA_OFFSET 0xEFC
#define FRONTIER_DOME_PARTY_DATA_COUNT 3
#define FRONTIER_DOME_MON_DATA_SIZE 16
#define FRONTIER_DOME_MOVES_COUNT 4

#define E_EXTRA_FLAG_BITS_COUNT 8
#define FLAG_SYSTEM_BASE 0x860
#define EON_FLAG_SYSTEM_BASE 0x862
#define EON_FLAG_DAILY_BASE 0x928
#define EON_FLAG_COUNT_BITS 2408
#define VANILLA_FLAG_COUNT_BITS 2400

static const u8 sBridgeSubstructOrder[4][24] =
{
    {0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 2, 3, 1, 1, 2, 3, 2, 3, 1, 1, 2, 3, 2, 3},
    {1, 1, 2, 3, 2, 3, 0, 0, 0, 0, 0, 0, 2, 3, 1, 1, 3, 2, 2, 3, 1, 1, 3, 2},
    {2, 3, 1, 1, 3, 2, 2, 3, 1, 1, 3, 2, 0, 0, 0, 0, 0, 0, 3, 2, 3, 2, 1, 1},
    {3, 2, 3, 2, 1, 1, 3, 2, 3, 2, 1, 1, 3, 2, 3, 2, 1, 1, 0, 0, 0, 0, 0, 0},
};

static u16 ReadU16(const u8 *p)
{
    return p[0] | (p[1] << 8);
}

static u32 ReadU32(const u8 *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

static void WriteU16(u8 *p, u16 value)
{
    p[0] = value;
    p[1] = value >> 8;
}

static u16 MapSpeciesToVanilla(u16 species)
{
    u16 mapped = Legacy3SpeciesToVanilla(species);
    return mapped == LEGACY3_INVALID_ID ? 0 : mapped;
}

static u16 MapSpeciesToEon(u16 species)
{
    if (species == 0)
        return 0;
    return Legacy3SpeciesFromVanilla(species);
}

static u16 MapItemToVanilla(u16 item)
{
    u16 mapped = Legacy3ItemToVanilla(item);
    return mapped == LEGACY3_INVALID_ID ? 0 : mapped;
}

static u16 MapItemToEon(u16 item)
{
    if (item == 0)
        return 0;
    return Legacy3ItemFromVanilla(item);
}

static u16 MapMoveToVanilla(u16 move)
{
    u16 mapped = Legacy3MoveToVanilla(move);
    return mapped == LEGACY3_INVALID_ID ? 0 : mapped;
}

static bool8 TestBit(const u8 *bits, u16 index)
{
    return (bits[index >> 3] & (1 << (index & 7))) != 0;
}

static void SetBit(u8 *bits, u16 index, bool8 value)
{
    u8 mask = 1 << (index & 7);

    if (value)
        bits[index >> 3] |= mask;
    else
        bits[index >> 3] &= ~mask;
}

static void CopyBit(const u8 *src, u16 srcBit, u8 *dst, u16 dstBit)
{
    SetBit(dst, dstBit, TestBit(src, srcBit));
}

static u16 GetEonBoxSpecies(const struct BoxPokemon *mon)
{
    struct BoxPokemon box = *mon;
    u32 key = box.personality ^ box.otId;
    s32 i;

    for (i = 0; i < 12; i++)
        box.secure.raw[i] ^= key;
    return box.secure.substructs[sBridgeSubstructOrder[SUBSTRUCT_TYPE_0][box.personality % 24]].type0.species;
}

static u16 GetVanillaBoxSpecies(const struct Legacy3BoxPokemon *mon)
{
    struct Legacy3BoxPokemon box = *mon;
    u32 key = box.personality ^ box.otId;
    s32 i;

    for (i = 0; i < 12; i++)
        box.secure.raw[i] ^= key;
    return box.secure.substructs[sBridgeSubstructOrder[SUBSTRUCT_TYPE_0][box.personality % 24]].s0.species;
}

static bool8 EonPartyMonIsEmpty(const u8 *ptr)
{
    struct Pokemon mon;

    memcpy(&mon, ptr, sizeof(mon));
    return GetEonBoxSpecies(&mon.box) == 0;
}

static bool8 EonBoxMonIsEmpty(const u8 *ptr)
{
    struct BoxPokemon mon;

    memcpy(&mon, ptr, sizeof(mon));
    return GetEonBoxSpecies(&mon) == 0;
}

static bool8 VanillaPartyMonIsEmpty(const u8 *ptr)
{
    struct Legacy3Pokemon mon;

    memcpy(&mon, ptr, sizeof(mon));
    return GetVanillaBoxSpecies(&mon.box) == 0;
}

static bool8 VanillaBoxMonIsEmpty(const u8 *ptr)
{
    struct Legacy3BoxPokemon mon;

    memcpy(&mon, ptr, sizeof(mon));
    return GetVanillaBoxSpecies(&mon) == 0;
}

static void ConvertEonBoxMonToVanilla(const u8 *src, u8 *dst)
{
    struct BoxPokemon eon;
    struct Legacy3BoxPokemon vanilla;

    memcpy(&eon, src, sizeof(eon));
    if (EonBoxMonIsEmpty(src) || !Legacy3BoxMon_ToVanilla(&eon, &vanilla))
        memset(dst, 0, sizeof(vanilla));
    else
        memcpy(dst, &vanilla, sizeof(vanilla));
}

static void ConvertVanillaPartyMonToEon(const u8 *src, u8 *dst)
{
    struct Legacy3Pokemon vanilla;
    struct Pokemon eon;

    memcpy(&vanilla, src, sizeof(vanilla));
    if (VanillaPartyMonIsEmpty(src) || !Legacy3Mon_FromVanilla(&vanilla, &eon))
        memset(dst, 0, sizeof(eon));
    else
        memcpy(dst, &eon, sizeof(eon));
}

static void ConvertVanillaBoxMonToEon(const u8 *src, u8 *dst)
{
    struct Legacy3BoxPokemon vanilla;
    struct BoxPokemon eon;

    memcpy(&vanilla, src, sizeof(vanilla));
    if (VanillaBoxMonIsEmpty(src) || !Legacy3BoxMon_FromVanilla(&vanilla, &eon))
        memset(dst, 0, sizeof(eon));
    else
        memcpy(dst, &eon, sizeof(eon));
}

static void ConvertItemSlotToVanilla(u8 *slot)
{
    u16 item = ReadU16(slot);

    if (item != 0)
        WriteU16(slot, MapItemToVanilla(item));
}

static void ConvertBagToVanilla(u8 *bag)
{
    static const struct
    {
        u16 offset;
        u8 count;
    } pockets[] =
    {
        { 0x000, 30 },
        { 0x078, 30 },
        { 0x0F0, 16 },
        { 0x130, 64 },
        { 0x230, 46 },
    };
    u32 p, i;

    for (p = 0; p < ARRAY_COUNT(pockets); p++)
    {
        for (i = 0; i < pockets[p].count; i++)
            ConvertItemSlotToVanilla(bag + pockets[p].offset + i * 4);
    }
}

static void ConvertTowerMonToVanilla(u8 *mon)
{
    u32 i;

    WriteU16(mon, MapSpeciesToVanilla(ReadU16(mon)));
    WriteU16(mon + 2, MapItemToVanilla(ReadU16(mon + 2)));
    for (i = 0; i < MAX_MON_MOVES; i++)
        WriteU16(mon + 4 + i * 2, MapMoveToVanilla(ReadU16(mon + 4 + i * 2)));
}

static void ConvertTowerRecordToVanilla(u8 *record)
{
    u32 i;

    for (i = 0; i < FRONTIER_TOWER_PARTY_COUNT; i++)
        ConvertTowerMonToVanilla(record + FRONTIER_TOWER_PARTY_OFFSET + i * FRONTIER_TOWER_MON_SIZE);
}

static void ConvertSaveBlock2ToVanilla(const u8 *eonSb2, const u8 *eonSb1, u8 *vanillaSb2)
{
    u32 i;

    memcpy(vanillaSb2, eonSb2, LEGACY3_VANILLA_SB2_SIZE);
    memcpy(vanillaSb2 + LEGACY3_VANILLA_SB2_GCN_LINK_FLAGS_OFFSET,
           eonSb2 + LEGACY3_EON_SB2_GCN_LINK_FLAGS_OFFSET, 4);

    // Apprentice records store internal Eon IDs/checksums. The Eon copy is
    // preserved in the backup; the temporary vanilla view starts unassigned.
    memset(vanillaSb2 + 0xB0, 0, 0x1EC - 0xB0);

    ConvertTowerRecordToVanilla(vanillaSb2 + FRONTIER_TOWER_PLAYER_OFFSET);
    for (i = 0; i < FRONTIER_TOWER_RECORD_COUNT; i++)
        ConvertTowerRecordToVanilla(vanillaSb2 + FRONTIER_TOWER_RECORDS_OFFSET + i * FRONTIER_TOWER_RECORD_SIZE);

    WriteU16(vanillaSb2 + FRONTIER_TOWER_INTERVIEW_OFFSET, MapSpeciesToVanilla(ReadU16(vanillaSb2 + FRONTIER_TOWER_INTERVIEW_OFFSET)));
    WriteU16(vanillaSb2 + FRONTIER_TOWER_INTERVIEW_OFFSET + 2, MapSpeciesToVanilla(ReadU16(vanillaSb2 + FRONTIER_TOWER_INTERVIEW_OFFSET + 2)));

    Legacy3_BattleTowerEReaderTrainerToVanilla(
        (struct BattleTowerEReaderTrainer *)(vanillaSb2 + FRONTIER_EREADER_TRAINER_OFFSET));

    for (i = 0; i < FRONTIER_PYRAMID_BAG_ITEMS; i++)
        WriteU16(vanillaSb2 + FRONTIER_PYRAMID_BAG_OFFSET + i * 2,
                 MapItemToVanilla(ReadU16(vanillaSb2 + FRONTIER_PYRAMID_BAG_OFFSET + i * 2)));

    for (i = 0; i < FRONTIER_DOME_PARTY_DATA_COUNT; i++)
    {
        u32 j;
        for (j = 0; j < FRONTIER_DOME_MOVES_COUNT; j++)
        {
            u8 *ptr = vanillaSb2 + FRONTIER_DOME_PARTY_DATA_OFFSET + i * FRONTIER_DOME_MON_DATA_SIZE + j * 2;
            WriteU16(ptr, MapMoveToVanilla(ReadU16(ptr)));
        }
    }

    // Clear the Pokedex owned/seen arrays; the caller fills them from Eon's
    // dexSeen/dexCaught arrays.
    memset(vanillaSb2 + E_SB2_POKEDEX + POKEDEX_OWNED_OFFSET, 0, POKEDEX_OWNED_SIZE);
    memset(vanillaSb2 + E_SB2_POKEDEX + POKEDEX_SEEN_OFFSET, 0, POKEDEX_SEEN_SIZE);
    (void)eonSb1;
}

static void BuildVanillaDexFlags(const u8 *eonSb1, u8 *vanillaSb2, u8 *vanillaSb1)
{
    const u8 *eonSeen = eonSb1 + E_SB1_DEX_SEEN;
    const u8 *eonCaught = eonSb1 + E_SB1_DEX_CAUGHT;
    u8 *owned = vanillaSb2 + E_SB2_POKEDEX + POKEDEX_OWNED_OFFSET;
    u8 *seenDex = vanillaSb2 + E_SB2_POKEDEX + POKEDEX_SEEN_OFFSET;
    u8 *seen1 = vanillaSb1 + V_SB1_SEEN1;
    u8 *seen2 = vanillaSb1 + V_SB1_SEEN2;
    u16 i;

    memset(owned, 0, POKEDEX_OWNED_SIZE);
    memset(seenDex, 0, POKEDEX_SEEN_SIZE);
    memset(seen1, 0, BRIDGE_DEX_VANILLA_BYTES);
    memset(seen2, 0, BRIDGE_DEX_VANILLA_BYTES);

    for (i = 0; i < BRIDGE_DEX_VALID_BITS; i++)
    {
        bool8 caught = TestBit(eonCaught, i);
        bool8 seen = TestBit(eonSeen, i) || caught;

        if (seen)
        {
            SetBit(seenDex, i, TRUE);
            SetBit(seen1, i, TRUE);
            SetBit(seen2, i, TRUE);
            if (caught)
                SetBit(owned, i, TRUE);
        }
    }
}

static void ConvertSecretBasesToVanilla(u8 *vanillaSb1)
{
    u32 i, j;

    for (i = 0; i < SECRET_BASES_COUNT; i++)
    {
        u8 *party = vanillaSb1 + V_SB1_SECRET_BASES + i * SECRET_BASE_SIZE + SECRET_BASE_PARTY_OFFSET;

        for (j = 0; j < 6 * MAX_MON_MOVES; j++)
        {
            u8 *move = party + SECRET_BASE_PARTY_MOVES_OFFSET + j * 2;
            WriteU16(move, MapMoveToVanilla(ReadU16(move)));
        }
        for (j = 0; j < 6; j++)
        {
            u8 *species = party + SECRET_BASE_PARTY_SPECIES_OFFSET + j * 2;
            u8 *item = party + SECRET_BASE_PARTY_HELD_ITEMS_OFFSET + j * 2;
            WriteU16(species, MapSpeciesToVanilla(ReadU16(species)));
            WriteU16(item, MapItemToVanilla(ReadU16(item)));
        }
    }
}

static void ConvertDaycareToVanilla(const u8 *eonSb1, u8 *vanillaSb1)
{
    u32 i;

    for (i = 0; i < DAYCARE_MON_COUNT; i++)
    {
        u32 offset = i * DAYCARE_MON_SIZE;
        u8 boxOut[sizeof(struct Legacy3BoxPokemon)];
        u8 eonMon[sizeof(struct BoxPokemon)];

        memcpy(eonMon, eonSb1 + E_SB1_DAYCARE + offset, sizeof(eonMon));
        if (EonBoxMonIsEmpty(eonMon))
            memset(boxOut, 0, sizeof(boxOut));
        else
            ConvertEonBoxMonToVanilla(eonMon, boxOut);
        memcpy(vanillaSb1 + V_SB1_DAYCARE + offset, boxOut, sizeof(boxOut));

        {
            u16 species = ReadU16(eonSb1 + E_SB1_DAYCARE + offset + DAYCARE_MAIL_SPECIES_OFFSET);
            u16 item = ReadU16(eonSb1 + E_SB1_DAYCARE + offset + DAYCARE_MAIL_ITEM_OFFSET);
            WriteU16(vanillaSb1 + V_SB1_DAYCARE + offset + DAYCARE_MAIL_SPECIES_OFFSET, MapSpeciesToVanilla(species));
            WriteU16(vanillaSb1 + V_SB1_DAYCARE + offset + DAYCARE_MAIL_ITEM_OFFSET, MapItemToVanilla(item));
        }
    }
}

static void ConvertMailToVanilla(const u8 *eonMail, u8 *vanillaMail)
{
    memcpy(vanillaMail, eonMail, MAIL_RECORD_SIZE);
    WriteU16(vanillaMail + 0x1E, MapSpeciesToVanilla(ReadU16(vanillaMail + 0x1E)));
    WriteU16(vanillaMail + 0x20, MapItemToVanilla(ReadU16(vanillaMail + 0x20)));
}

static void ConvertMysteryGiftToVanilla(const u8 *eonGift, u8 *vanillaGift)
{
    u32 i;

    memcpy(vanillaGift, eonGift, MYSTERY_GIFT_SIZE);

    WriteU16(vanillaGift + MYSTERY_GIFT_CARD_ICON_SPECIES_OFFSET,
             MapSpeciesToVanilla(ReadU16(vanillaGift + MYSTERY_GIFT_CARD_ICON_SPECIES_OFFSET)));
    WriteU16(vanillaGift + MYSTERY_GIFT_CARD_METADATA_ICON_SPECIES_OFFSET,
             MapSpeciesToVanilla(ReadU16(vanillaGift + MYSTERY_GIFT_CARD_METADATA_ICON_SPECIES_OFFSET)));
    for (i = 0; i < 7; i++)
    {
        u8 *stamp = vanillaGift + MYSTERY_GIFT_CARD_METADATA_STAMP_DATA_OFFSET + i * 2;
        WriteU16(stamp, MapSpeciesToVanilla(ReadU16(stamp)));
    }
    vanillaGift[MYSTERY_GIFT_NEWS_METADATA_BERRY_OFFSET] =
        Legacy3BerryToVanilla(vanillaGift[MYSTERY_GIFT_NEWS_METADATA_BERRY_OFFSET]);
    Legacy3_MysteryGiftFixCrcs((struct MysteryGiftSave *)vanillaGift);
}

static void ConvertMysteryGiftToEon(const u8 *vanillaGift, u8 *eonGift)
{
    u32 i;

    memcpy(eonGift, vanillaGift, MYSTERY_GIFT_SIZE);

    WriteU16(eonGift + MYSTERY_GIFT_CARD_ICON_SPECIES_OFFSET,
             MapSpeciesToEon(ReadU16(eonGift + MYSTERY_GIFT_CARD_ICON_SPECIES_OFFSET)));
    WriteU16(eonGift + MYSTERY_GIFT_CARD_METADATA_ICON_SPECIES_OFFSET,
             MapSpeciesToEon(ReadU16(eonGift + MYSTERY_GIFT_CARD_METADATA_ICON_SPECIES_OFFSET)));
    for (i = 0; i < 7; i++)
    {
        u8 *stamp = eonGift + MYSTERY_GIFT_CARD_METADATA_STAMP_DATA_OFFSET + i * 2;
        WriteU16(stamp, MapSpeciesToEon(ReadU16(stamp)));
    }
    eonGift[MYSTERY_GIFT_NEWS_METADATA_BERRY_OFFSET] =
        Legacy3BerryFromVanilla(eonGift[MYSTERY_GIFT_NEWS_METADATA_BERRY_OFFSET]);
    Legacy3_MysteryGiftFixCrcs((struct MysteryGiftSave *)eonGift);
}

static void BuildVanillaFlags(const u8 *eonFlags, u8 *vanillaFlags)
{
    u32 i;

    memset(vanillaFlags, 0, 300);
    for (i = 0; i < 0x860; i++)
        CopyBit(eonFlags, i, vanillaFlags, i);
    for (i = 0; i < 0xC0; i++)
        CopyBit(eonFlags, EON_FLAG_SYSTEM_BASE + i, vanillaFlags, FLAG_SYSTEM_BASE + i);
    for (i = 0; i < 0x40; i++)
        CopyBit(eonFlags, EON_FLAG_DAILY_BASE + i, vanillaFlags, 0x920 + i);
}

static void BuildVanillaSaveBlock1(const u8 *eonSb1, u8 *vanillaSb1)
{
    u32 i;
    u8 count;
    u8 outCount = 0;

    memset(vanillaSb1, 0, LEGACY3_VANILLA_SB1_SIZE);

    memcpy(vanillaSb1, eonSb1, E_SB1_PARTY_COUNT);
    count = eonSb1[E_SB1_PARTY_COUNT];
    if (count > BRIDGE_PARTY_SIZE)
        count = BRIDGE_PARTY_SIZE;

    for (i = 0; i < count; i++)
    {
        const u8 *eonMon = eonSb1 + E_SB1_PARTY + i * STORAGE_PARTY_MON_SIZE;
        struct Pokemon tmp;
        struct Legacy3Pokemon vanillaMon;

        if (EonPartyMonIsEmpty(eonMon))
            continue;
        memcpy(&tmp, eonMon, sizeof(tmp));
        if (Legacy3Mon_ToVanilla(&tmp, &vanillaMon))
        {
            memcpy(vanillaSb1 + V_SB1_PARTY + outCount * STORAGE_PARTY_MON_SIZE, &vanillaMon, sizeof(vanillaMon));
            outCount++;
        }
    }
    vanillaSb1[V_SB1_PARTY_COUNT] = outCount;

    memcpy(vanillaSb1 + V_SB1_MONEY, eonSb1 + E_SB1_MONEY, 6);
    WriteU16(vanillaSb1 + V_SB1_REGISTERED_ITEM, MapItemToVanilla(ReadU16(eonSb1 + E_SB1_REGISTERED_ITEM)));

    memcpy(vanillaSb1 + V_SB1_PC_ITEMS, eonSb1 + E_SB1_PC_ITEMS, 0xC8);
    for (i = 0; i < 50; i++)
        ConvertItemSlotToVanilla(vanillaSb1 + V_SB1_PC_ITEMS + i * 4);

    memcpy(vanillaSb1 + V_SB1_BAG_ITEMS, eonSb1 + E_SB1_BAG_ITEMS, 0x2E8);
    ConvertBagToVanilla(vanillaSb1 + V_SB1_BAG_ITEMS);

    memcpy(vanillaSb1 + V_SB1_POKEBLOCKS, eonSb1 + E_SB1_POKEBLOCKS, 0x140);
    // V_SB1_SEEN1 is filled by BuildVanillaDexFlags.
    memcpy(vanillaSb1 + V_SB1_BERRY_BLENDER_RECORDS, eonSb1 + E_SB1_BERRY_BLENDER_RECORDS, 6);
    memcpy(vanillaSb1 + V_SB1_TRAINER_REMATCH, eonSb1 + E_SB1_TRAINER_REMATCH, E_SB1_FLAGS - E_SB1_TRAINER_REMATCH);

    BuildVanillaFlags(eonSb1 + E_SB1_FLAGS, vanillaSb1 + V_SB1_FLAGS);

    for (i = 0; i < 0x200; i += 2)
        WriteU16(vanillaSb1 + V_SB1_VARS + i,
                 ReadU16(eonSb1 + E_SB1_VARS + i));
    memcpy(vanillaSb1 + V_SB1_GAME_STATS, eonSb1 + E_SB1_GAME_STATS, 0x100);

    {
        const struct BerryTree *eonTrees = (const struct BerryTree *)(eonSb1 + E_SB1_BERRY_TREES);
        struct BerryTree *vanTrees = (struct BerryTree *)(vanillaSb1 + V_SB1_BERRY_TREES);
        u32 remapped;

        for (i = 0; i < BERRY_TREES_COUNT; i++)
        {
            if (eonTrees[i].berry == BERRY_ID_NONE)
            {
                vanTrees[i] = eonTrees[i];
                continue;
            }
            remapped = Legacy3BerryToVanilla(eonTrees[i].berry);
            if (remapped == 0)
            {
                // Eon-only berries have no vanilla ID: present an empty tree.
                memset(&vanTrees[i], 0, sizeof(vanTrees[i]));
            }
            else
            {
                vanTrees[i] = eonTrees[i];
                vanTrees[i].berry = remapped;
            }
        }
    }
    ConvertSecretBasesToVanilla(vanillaSb1);

    // TV shows and PokeNews use lots of internal enum unions. The Eon data is
    // kept in the backup; the vanilla view clears them safely.
    memset(vanillaSb1 + V_SB1_TV_SHOWS, 0, V_SB1_MAIL - V_SB1_TV_SHOWS);

    memcpy(vanillaSb1 + V_SB1_OUTBREAK, eonSb1 + E_SB1_OUTBREAK, 0x50);
    WriteU16(vanillaSb1 + V_SB1_OUTBREAK, MapSpeciesToVanilla(ReadU16(eonSb1 + E_SB1_OUTBREAK)));
    for (i = 0; i < MAX_MON_MOVES; i++)
        WriteU16(vanillaSb1 + V_SB1_OUTBREAK + 8 + i * 2,
                 MapMoveToVanilla(ReadU16(eonSb1 + E_SB1_OUTBREAK + 8 + i * 2)));

    for (i = 0; i < MAIL_COUNT; i++)
        ConvertMailToVanilla(eonSb1 + E_SB1_MAIL + i * MAIL_RECORD_SIZE,
                             vanillaSb1 + V_SB1_MAIL + i * MAIL_RECORD_SIZE);

    memcpy(vanillaSb1 + V_SB1_UNLOCKED_TRENDY, eonSb1 + E_SB1_UNLOCKED_TRENDY,
           E_SB1_CONTEST_WINNERS - E_SB1_UNLOCKED_TRENDY);

    memcpy(vanillaSb1 + V_SB1_CONTEST_WINNERS, eonSb1 + E_SB1_CONTEST_WINNERS,
           CONTEST_WINNERS_COUNT * CONTEST_WINNER_SIZE);
    for (i = 0; i < CONTEST_WINNERS_COUNT; i++)
    {
        u8 *species = vanillaSb1 + V_SB1_CONTEST_WINNERS + i * CONTEST_WINNER_SIZE + 8;
        WriteU16(species, MapSpeciesToVanilla(ReadU16(species)));
    }

    memcpy(vanillaSb1 + V_SB1_DAYCARE, eonSb1 + E_SB1_DAYCARE, E_SB1_LINK_BATTLE_RECORDS - E_SB1_DAYCARE);
    ConvertDaycareToVanilla(eonSb1, vanillaSb1);

    memcpy(vanillaSb1 + V_SB1_LINK_BATTLE_RECORDS, eonSb1 + E_SB1_LINK_BATTLE_RECORDS, 0x58);
    Legacy3_GiftRibbonsToVanilla(vanillaSb1 + V_SB1_GIFT_RIBBONS, eonSb1 + E_SB1_GIFT_RIBBONS);
    memcpy(vanillaSb1 + LEGACY3_VANILLA_SB1_EXTERNAL_EVENT_DATA_OFFSET,
           eonSb1 + LEGACY3_EON_SB1_EXTERNAL_EVENT_DATA_OFFSET, 20);
    memcpy(vanillaSb1 + LEGACY3_VANILLA_SB1_EXTERNAL_EVENT_FLAGS_OFFSET,
           eonSb1 + LEGACY3_EON_SB1_EXTERNAL_EVENT_FLAGS_OFFSET, 21);
    vanillaSb1[LEGACY3_VANILLA_SB1_RECEIVED_JIRACHI_OFFSET] =
        eonSb1[LEGACY3_EON_SB1_RECEIVED_JIRACHI_OFFSET];

    memcpy(vanillaSb1 + V_SB1_ROAMER, eonSb1 + E_SB1_ROAMER, 28);
    WriteU16(vanillaSb1 + V_SB1_ROAMER + 8, MapSpeciesToVanilla(ReadU16(eonSb1 + E_SB1_ROAMER + 8)));

    memcpy(vanillaSb1 + V_SB1_ENIGMA_BERRY, eonSb1 + E_SB1_ENIGMA_BERRY, 0x34);
    ConvertMysteryGiftToVanilla(eonSb1 + E_SB1_MYSTERY_GIFT, vanillaSb1 + V_SB1_MYSTERY_GIFT);

    memcpy(vanillaSb1 + V_SB1_TRAINER_HILL_TIMES, eonSb1 + E_SB1_TRAINER_HILL_TIMES, 16);
    memcpy(vanillaSb1 + V_SB1_RAM_SCRIPT, eonSb1 + E_SB1_RAM_SCRIPT, 0x3EC);
    memcpy(vanillaSb1 + V_SB1_RECORD_MIXING_GIFT, eonSb1 + E_SB1_RECORD_MIXING_GIFT, 16);
    Legacy3_RecordMixingGiftToVanilla((struct RecordMixingGift *)(vanillaSb1 + V_SB1_RECORD_MIXING_GIFT));
    memcpy(vanillaSb1 + V_SB1_LILYCOVE_LADY, eonSb1 + E_SB1_LILYCOVE_LADY, 0x40);
    memcpy(vanillaSb1 + V_SB1_TRAINER_NAME_RECORDS, eonSb1 + E_SB1_TRAINER_NAME_RECORDS, 0xF0);
    memcpy(vanillaSb1 + V_SB1_REGISTERED_TEXTS, eonSb1 + E_SB1_REGISTERED_TEXTS, 0xD2);
    memcpy(vanillaSb1 + V_SB1_TRAINER_HILL, eonSb1 + E_SB1_TRAINER_HILL, 12);
    memcpy(vanillaSb1 + V_SB1_WALDA_PHRASE, eonSb1 + E_SB1_WALDA_PHRASE, 24);
}

static void BuildVanillaStorage(const u8 *eonStorage, u8 *vanillaStorage)
{
    u32 i;

    memset(vanillaStorage, 0, LEGACY3_VANILLA_STORAGE_SIZE);
    memcpy(vanillaStorage, eonStorage, 4);

    for (i = 0; i < BRIDGE_BOX_MON_COUNT; i++)
    {
        const u8 *src = eonStorage + STORAGE_BOXES_OFFSET + i * STORAGE_BOX_MON_SIZE;
        u8 *dst = vanillaStorage + STORAGE_BOXES_OFFSET + i * STORAGE_BOX_MON_SIZE;

        ConvertEonBoxMonToVanilla(src, dst);
    }

    memcpy(vanillaStorage + STORAGE_BOX_NAMES_OFFSET, eonStorage + STORAGE_BOX_NAMES_OFFSET,
           LEGACY3_VANILLA_STORAGE_SIZE - STORAGE_BOX_NAMES_OFFSET);
}

void Legacy3GcnBridge_BuildVanilla(const u8 *eonSb2, const u8 *eonSb1, const u8 *eonStorage, const u8 *eonSb3, u8 *vanillaRawOut)
{
    u8 *vanillaSb2 = vanillaRawOut + LEGACY3_VANILLA_RAW_SB2_OFFSET;
    u8 *vanillaSb1 = vanillaRawOut + LEGACY3_VANILLA_RAW_SB1_OFFSET;
    u8 *vanillaStorage = vanillaRawOut + LEGACY3_VANILLA_RAW_STORAGE_OFFSET;

    (void)eonSb3;
    memset(vanillaRawOut, 0, LEGACY3_VANILLA_RAW_SIZE);
    ConvertSaveBlock2ToVanilla(eonSb2, eonSb1, vanillaSb2);
    BuildVanillaSaveBlock1(eonSb1, vanillaSb1);
    BuildVanillaStorage(eonStorage, vanillaStorage);
    BuildVanillaDexFlags(eonSb1, vanillaSb2, vanillaSb1);
}

void Legacy3GcnBridge_BuildVanillaFromRaw(const u8 *eonRaw, u8 *vanillaRawOut)
{
    Legacy3GcnBridge_BuildVanilla(
        eonRaw + LEGACY3_EON_RAW_SB2_OFFSET,
        eonRaw + LEGACY3_EON_RAW_SB1_OFFSET,
        eonRaw + LEGACY3_EON_RAW_STORAGE_OFFSET,
        eonRaw + LEGACY3_EON_RAW_SB3_OFFSET,
        vanillaRawOut);
}

// ---------------------------------------------------------------------------
// Vanilla -> Eon merge
// ---------------------------------------------------------------------------

enum
{
    BRIDGE_OUT_EMPTY,
    BRIDGE_OUT_NEW,
    BRIDGE_OUT_MATCHED,
    BRIDGE_OUT_INCOMPATIBLE,
};

static const u8 *GetBaselineMonPtr(const u8 *eonRaw, u16 slot)
{
    if (slot < BRIDGE_PARTY_SIZE)
        return eonRaw + LEGACY3_EON_RAW_SB1_OFFSET + E_SB1_PARTY + slot * STORAGE_PARTY_MON_SIZE;
    return eonRaw + LEGACY3_EON_RAW_STORAGE_OFFSET + STORAGE_BOXES_OFFSET
         + (slot - BRIDGE_PARTY_SIZE) * STORAGE_BOX_MON_SIZE;
}

static const u8 *GetVanillaMonPtr(const u8 *vanillaRaw, u16 slot)
{
    if (slot < BRIDGE_PARTY_SIZE)
        return vanillaRaw + LEGACY3_VANILLA_RAW_SB1_OFFSET + V_SB1_PARTY + slot * STORAGE_PARTY_MON_SIZE;
    return vanillaRaw + LEGACY3_VANILLA_RAW_STORAGE_OFFSET + STORAGE_BOXES_OFFSET
         + (slot - BRIDGE_PARTY_SIZE) * STORAGE_BOX_MON_SIZE;
}

static u8 *GetOutputMonPtr(u8 *eonRaw, u16 slot)
{
    if (slot < BRIDGE_PARTY_SIZE)
        return eonRaw + LEGACY3_EON_RAW_SB1_OFFSET + E_SB1_PARTY + slot * STORAGE_PARTY_MON_SIZE;
    return eonRaw + LEGACY3_EON_RAW_STORAGE_OFFSET + STORAGE_BOXES_OFFSET
         + (slot - BRIDGE_PARTY_SIZE) * STORAGE_BOX_MON_SIZE;
}

static void LoadBaselineMon(const u8 *eonRaw, u16 slot, u8 *dst)
{
    u32 size = slot < BRIDGE_PARTY_SIZE ? STORAGE_PARTY_MON_SIZE : STORAGE_BOX_MON_SIZE;
    memcpy(dst, GetBaselineMonPtr(eonRaw, slot), size);
}

static void StoreOutputMon(u8 *eonRaw, u16 slot, const u8 *src)
{
    u32 size = slot < BRIDGE_PARTY_SIZE ? STORAGE_PARTY_MON_SIZE : STORAGE_BOX_MON_SIZE;
    memcpy(GetOutputMonPtr(eonRaw, slot), src, size);
}

static void RestoreEonBoxExtras(struct BoxPokemon *dst, const struct BoxPokemon *base, bool8 isParty)
{
    struct BoxPokemon d = *dst;
    struct BoxPokemon b = *base;
    u32 dKey = d.personality ^ d.otId;
    u32 bKey = b.personality ^ b.otId;
    struct PokemonSubstruct0 *d0, *b0;
    struct PokemonSubstruct1 *d1, *b1;
    struct PokemonSubstruct3 *d3, *b3;
    u16 *words;
    u32 checksum = 0;
    s32 i;

    for (i = 0; i < 12; i++)
    {
        d.secure.raw[i] ^= dKey;
        b.secure.raw[i] ^= bKey;
    }

    d0 = &d.secure.substructs[sBridgeSubstructOrder[SUBSTRUCT_TYPE_0][d.personality % 24]].type0;
    b0 = &b.secure.substructs[sBridgeSubstructOrder[SUBSTRUCT_TYPE_0][b.personality % 24]].type0;
    d1 = &d.secure.substructs[sBridgeSubstructOrder[SUBSTRUCT_TYPE_1][d.personality % 24]].type1;
    b1 = &b.secure.substructs[sBridgeSubstructOrder[SUBSTRUCT_TYPE_1][b.personality % 24]].type1;
    d3 = &d.secure.substructs[sBridgeSubstructOrder[SUBSTRUCT_TYPE_3][d.personality % 24]].type3;
    b3 = &b.secure.substructs[sBridgeSubstructOrder[SUBSTRUCT_TYPE_3][b.personality % 24]].type3;

    d.hiddenNatureModifier = b.hiddenNatureModifier;
    d.daysSinceFormChange = b.daysSinceFormChange;
    d.unused_13 = b.unused_13;
    d.shinyModifier = b.shinyModifier;
    d.unused_1E = b.unused_1E;
    if (!isParty)
    {
        d.compressedStatus = b.compressedStatus;
        d.hpLost = b.hpLost;
    }

    d0->teraType = b0->teraType;
    d0->nickname11 = b0->nickname11;
    d0->nickname12 = b0->nickname12;
    d0->unused_02 = b0->unused_02;
    d0->unused_04 = b0->unused_04;
    d0->unused_0A = b0->unused_0A;

    d1->evolutionTracker1 = b1->evolutionTracker1;
    d1->evolutionTracker2 = b1->evolutionTracker2;
    d1->unused_04 = b1->unused_04;
    d1->unused_06 = b1->unused_06;
    d1->hyperTrainedHP = b1->hyperTrainedHP;
    d1->hyperTrainedAttack = b1->hyperTrainedAttack;
    d1->hyperTrainedDefense = b1->hyperTrainedDefense;
    d1->hyperTrainedSpeed = b1->hyperTrainedSpeed;
    d1->hyperTrainedSpAttack = b1->hyperTrainedSpAttack;
    d1->hyperTrainedSpDefense = b1->hyperTrainedSpDefense;

    d3->dynamaxLevel = b3->dynamaxLevel;
    d3->gigantamaxFactor = b3->gigantamaxFactor;
    d3->isShadow = b3->isShadow;
    d3->unused_0B = b3->unused_0B;
    d3->abilityNum = (d3->abilityNum & 1) | (b3->abilityNum & 2);

    words = (u16 *)d.secure.raw;
    for (i = 0; i < 24; i++)
        checksum += words[i];
    d.checksum = checksum;
    for (i = 0; i < 12; i++)
        d.secure.raw[i] ^= dKey;
    *dst = d;
}

static void ComposeOutputMon(const u8 *eonBaseline, const u8 *vanillaRaw, const struct Legacy3GcnMergeScratch *scratch,
                             u16 outSlot, const u8 *savedBaseline, u16 savedBaselineSlot, u8 *eonOut)
{
    u8 kind = scratch->outKind[outSlot];
    u16 src = scratch->outSource[outSlot];
    u16 van = scratch->outVanilla[outSlot];
    u8 baseData[sizeof(struct Pokemon)];
    u8 outData[sizeof(struct Pokemon)];
    u32 outSize = outSlot < BRIDGE_PARTY_SIZE ? STORAGE_PARTY_MON_SIZE : STORAGE_BOX_MON_SIZE;

    if (kind == BRIDGE_OUT_EMPTY)
    {
        memset(outData, 0, outSize);
        StoreOutputMon(eonOut, outSlot, outData);
        return;
    }

    if (kind == BRIDGE_OUT_NEW)
    {
        const u8 *vanPtr = GetVanillaMonPtr(vanillaRaw, van);
        if (outSlot < BRIDGE_PARTY_SIZE)
        {
            if (van < BRIDGE_PARTY_SIZE)
                ConvertVanillaPartyMonToEon(vanPtr, outData);
            else
            {
                ConvertVanillaBoxMonToEon(vanPtr, outData);
                memset(outData + STORAGE_BOX_MON_SIZE, 0, STORAGE_PARTY_MON_SIZE - STORAGE_BOX_MON_SIZE);
            }
        }
        else
        {
            if (van < BRIDGE_PARTY_SIZE)
            {
                u8 partyData[STORAGE_PARTY_MON_SIZE];
                ConvertVanillaPartyMonToEon(vanPtr, partyData);
                memcpy(outData, partyData, STORAGE_BOX_MON_SIZE);
            }
            else
                ConvertVanillaBoxMonToEon(vanPtr, outData);
        }
        StoreOutputMon(eonOut, outSlot, outData);
        return;
    }

    if (savedBaseline != NULL && src == savedBaselineSlot)
        memcpy(baseData, savedBaseline, src < BRIDGE_PARTY_SIZE ? STORAGE_PARTY_MON_SIZE : STORAGE_BOX_MON_SIZE);
    else
        LoadBaselineMon(eonBaseline, src, baseData);

    if (kind == BRIDGE_OUT_INCOMPATIBLE)
    {
        if (outSlot < BRIDGE_PARTY_SIZE)
        {
            if (src < BRIDGE_PARTY_SIZE)
                memcpy(outData, baseData, STORAGE_PARTY_MON_SIZE);
            else
            {
                memset(outData, 0, STORAGE_PARTY_MON_SIZE);
                memcpy(outData, baseData, STORAGE_BOX_MON_SIZE);
            }
        }
        else
        {
            if (src < BRIDGE_PARTY_SIZE)
                memcpy(outData, baseData, STORAGE_BOX_MON_SIZE);
            else
                memcpy(outData, baseData, STORAGE_BOX_MON_SIZE);
        }
        StoreOutputMon(eonOut, outSlot, outData);
        return;
    }

    // Matched compatible mon: take common fields from the GCN-modified vanilla
    // view and restore the Eon-only metadata from the baseline backup.
    {
        const u8 *vanPtr = GetVanillaMonPtr(vanillaRaw, van);
        struct BoxPokemon baseBox;

        if (src < BRIDGE_PARTY_SIZE)
        {
            struct Pokemon tmp;
            memcpy(&tmp, baseData, sizeof(tmp));
            baseBox = tmp.box;
        }
        else
        {
            memcpy(&baseBox, baseData, sizeof(baseBox));
        }

        if (outSlot < BRIDGE_PARTY_SIZE)
        {
            struct Legacy3Pokemon vanillaMon;

            memset(outData, 0, STORAGE_PARTY_MON_SIZE);
            if (van < BRIDGE_PARTY_SIZE)
                memcpy(&vanillaMon, vanPtr, sizeof(vanillaMon));
            else
            {
                struct Legacy3BoxPokemon box;
                memcpy(&box, vanPtr, sizeof(box));
                memset(&vanillaMon, 0, sizeof(vanillaMon));
                vanillaMon.box = box;
            }
            if (!Legacy3Mon_FromVanilla(&vanillaMon, (struct Pokemon *)outData))
                memset(outData, 0, STORAGE_PARTY_MON_SIZE);
            else
            {
                struct Pokemon *eonMon = (struct Pokemon *)outData;
                RestoreEonBoxExtras(&eonMon->box, &baseBox, TRUE);
            }
        }
        else
        {
            struct Legacy3BoxPokemon vanillaBox;
            bool8 converted = TRUE;

            memset(outData, 0, STORAGE_BOX_MON_SIZE);
            if (van < BRIDGE_PARTY_SIZE)
            {
                struct Legacy3Pokemon vanillaParty;
                struct Pokemon eonParty;
                memcpy(&vanillaParty, vanPtr, sizeof(vanillaParty));
                if (Legacy3Mon_FromVanilla(&vanillaParty, &eonParty))
                    memcpy(outData, &eonParty.box, STORAGE_BOX_MON_SIZE);
                else
                    converted = FALSE;
            }
            else
            {
                memcpy(&vanillaBox, vanPtr, sizeof(vanillaBox));
                if (!Legacy3BoxMon_FromVanilla(&vanillaBox, (struct BoxPokemon *)outData))
                {
                    memset(outData, 0, STORAGE_BOX_MON_SIZE);
                    converted = FALSE;
                }
            }
            if (converted)
            {
                struct BoxPokemon *eonBox = (struct BoxPokemon *)outData;
                RestoreEonBoxExtras(eonBox, &baseBox, FALSE);
            }
        }
        StoreOutputMon(eonOut, outSlot, outData);
    }
}

static bool8 FindBaselineMatchReturn(const u8 *eonRaw, struct Legacy3GcnMergeScratch *scratch, u32 personality, u32 otId, u16 *matchOut)
{
    u16 i;

    for (i = 0; i < BRIDGE_MON_COUNT; i++)
    {
        const u8 *ptr;

        if (!TestBit(scratch->nonEmpty, i)
         || !TestBit(scratch->compatible, i)
         || TestBit(scratch->claimed, i))
            continue;
        ptr = GetBaselineMonPtr(eonRaw, i);
        if (ReadU32(ptr) == personality && ReadU32(ptr + 4) == otId)
        {
            SetBit(scratch->claimed, i, TRUE);
            *matchOut = i;
            return TRUE;
        }
    }
    return FALSE;
}

static void ScanBaselineMons(const u8 *eonRaw, struct Legacy3GcnMergeScratch *scratch)
{
    u16 i;

    memset(scratch, 0, sizeof(*scratch));
    for (i = 0; i < BRIDGE_MON_COUNT; i++)
    {
        const u8 *ptr = GetBaselineMonPtr(eonRaw, i);
        u16 species;
        bool8 compatible;

        if (i < BRIDGE_PARTY_SIZE)
        {
            struct Pokemon mon;
            memcpy(&mon, ptr, sizeof(mon));
            species = GetEonBoxSpecies(&mon.box);
        }
        else
        {
            struct BoxPokemon box;
            memcpy(&box, ptr, sizeof(box));
            species = GetEonBoxSpecies(&box);
        }
        if (species == 0)
            continue;
        SetBit(scratch->nonEmpty, i, TRUE);

        if (i < BRIDGE_PARTY_SIZE)
        {
            struct Pokemon mon;
            struct Legacy3BoxPokemon vanilla;
            memcpy(&mon, ptr, sizeof(mon));
            compatible = Legacy3BoxMon_ToVanilla(&mon.box, &vanilla);
        }
        else
        {
            struct BoxPokemon box;
            struct Legacy3BoxPokemon vanilla;
            memcpy(&box, ptr, sizeof(box));
            compatible = Legacy3BoxMon_ToVanilla(&box, &vanilla);
        }
        if (compatible)
            SetBit(scratch->compatible, i, TRUE);
    }
}

static void ShiftPartyDescriptors(struct Legacy3GcnMergeScratch *scratch, u8 from, u8 count)
{
    s32 i;

    for (i = (s32)count; i > (s32)from; i--)
    {
        scratch->outKind[i] = scratch->outKind[i - 1];
        scratch->outSource[i] = scratch->outSource[i - 1];
        scratch->outVanilla[i] = scratch->outVanilla[i - 1];
    }
}

static s16 FindFirstEmptyBoxSlot(const struct Legacy3GcnMergeScratch *scratch)
{
    s16 i;

    for (i = BRIDGE_PARTY_SIZE; i < BRIDGE_MON_COUNT; i++)
    {
        if (scratch->outKind[i] == BRIDGE_OUT_EMPTY)
            return i;
    }
    return -1;
}

static bool8 PlanMergedMons(const u8 *eonBackup, const u8 *vanillaRaw, struct Legacy3GcnMergeScratch *scratch, u8 *partyCountOut)
{
    u32 i;
    u8 partyCount = 0;
    u8 vanPartyCount;
    bool8 isMatched;

    ScanBaselineMons(eonBackup, scratch);

    for (i = 0; i < BRIDGE_MON_COUNT; i++)
    {
        scratch->outKind[i] = BRIDGE_OUT_EMPTY;
        scratch->outSource[i] = -1;
        scratch->outVanilla[i] = -1;
        scratch->destOfBaseline[i] = -1;
    }

    // Import party from the vanilla view (already compacted by export).
    vanPartyCount = vanillaRaw[LEGACY3_VANILLA_RAW_SB1_OFFSET + V_SB1_PARTY_COUNT];
    if (vanPartyCount > BRIDGE_PARTY_SIZE)
        vanPartyCount = BRIDGE_PARTY_SIZE;

    for (i = 0; i < vanPartyCount; i++)
    {
        const u8 *vanPtr = vanillaRaw + LEGACY3_VANILLA_RAW_SB1_OFFSET + V_SB1_PARTY + i * STORAGE_PARTY_MON_SIZE;
        u16 match;
        u32 personality, otId;

        if (VanillaPartyMonIsEmpty(vanPtr))
            continue;
        personality = ReadU32(vanPtr);
        otId = ReadU32(vanPtr + 4);
        isMatched = FindBaselineMatchReturn(eonBackup, scratch, personality, otId, &match);
        if (partyCount < BRIDGE_PARTY_SIZE)
        {
            scratch->outKind[partyCount] = isMatched ? BRIDGE_OUT_MATCHED : BRIDGE_OUT_NEW;
            scratch->outSource[partyCount] = isMatched ? (s16)match : -1;
            scratch->outVanilla[partyCount] = i;
            partyCount++;
        }
    }

    // Import boxes from the vanilla view.
    for (i = 0; i < BRIDGE_BOX_MON_COUNT; i++)
    {
        const u8 *vanPtr = vanillaRaw + LEGACY3_VANILLA_RAW_STORAGE_OFFSET + STORAGE_BOXES_OFFSET + i * STORAGE_BOX_MON_SIZE;
        u16 outSlot = BRIDGE_PARTY_SIZE + i;
        u16 match;
        u32 personality, otId;

        if (VanillaBoxMonIsEmpty(vanPtr))
            continue;
        personality = ReadU32(vanPtr);
        otId = ReadU32(vanPtr + 4);
        isMatched = FindBaselineMatchReturn(eonBackup, scratch, personality, otId, &match);
        scratch->outKind[outSlot] = isMatched ? BRIDGE_OUT_MATCHED : BRIDGE_OUT_NEW;
        scratch->outSource[outSlot] = isMatched ? (s16)match : -1;
        scratch->outVanilla[outSlot] = BRIDGE_PARTY_SIZE + i;
    }

    // Restore baseline mons that cannot be represented in vanilla at all.
    for (i = 0; i < BRIDGE_MON_COUNT; i++)
    {
        if (!TestBit(scratch->nonEmpty, i) || TestBit(scratch->compatible, i))
            continue;

        if (i < BRIDGE_PARTY_SIZE)
        {
            if (partyCount < BRIDGE_PARTY_SIZE)
            {
                u8 pos = i < partyCount ? i : partyCount;
                ShiftPartyDescriptors(scratch, pos, partyCount);
                scratch->outKind[pos] = BRIDGE_OUT_INCOMPATIBLE;
                scratch->outSource[pos] = i;
                scratch->outVanilla[pos] = -1;
                partyCount++;
            }
            else
            {
                s16 freeSlot = FindFirstEmptyBoxSlot(scratch);
                if (freeSlot < 0)
                    return FALSE;
                scratch->outKind[freeSlot] = BRIDGE_OUT_INCOMPATIBLE;
                scratch->outSource[freeSlot] = i;
                scratch->outVanilla[freeSlot] = -1;
            }
        }
        else
        {
            s16 target = i;
            if (scratch->outKind[target] != BRIDGE_OUT_EMPTY)
                target = FindFirstEmptyBoxSlot(scratch);
            if (target < 0)
                return FALSE;
            scratch->outKind[target] = BRIDGE_OUT_INCOMPATIBLE;
            scratch->outSource[target] = i;
            scratch->outVanilla[target] = -1;
        }
    }

    *partyCountOut = partyCount;
    return TRUE;
}

static bool8 IsFinalized(const struct Legacy3GcnMergeScratch *scratch, u16 slot)
{
    return TestBit(scratch->finalized, slot);
}

static void MarkFinalized(struct Legacy3GcnMergeScratch *scratch, u16 slot)
{
    SetBit(scratch->finalized, slot, TRUE);
}

static bool8 MergeMonStorage(const u8 *eonBackup, const u8 *vanillaRaw, u8 *eonMerged, struct Legacy3GcnMergeScratch *scratch, u8 *partyCountOut)
{
    u16 i;
    u16 remaining = BRIDGE_MON_COUNT;
    u8 tempBase[sizeof(struct Pokemon)];
    u8 tempNext[sizeof(struct Pokemon)];

    if (!PlanMergedMons(eonBackup, vanillaRaw, scratch, partyCountOut))
        return FALSE;

    memset(scratch->finalized, 0, sizeof(scratch->finalized));
    for (i = 0; i < BRIDGE_MON_COUNT; i++)
    {
        if (scratch->outSource[i] >= 0)
            scratch->destOfBaseline[scratch->outSource[i]] = i;
    }

    while (remaining > 0)
    {
        bool8 progress = FALSE;

        for (i = 0; i < BRIDGE_MON_COUNT; i++)
        {
            s16 dest;
            if (IsFinalized(scratch, i))
                continue;
            dest = scratch->destOfBaseline[i];
            if (dest == -1 || dest == (s16)i || IsFinalized(scratch, (u16)dest))
            {
                ComposeOutputMon(eonBackup, vanillaRaw, scratch, i, NULL, 0xFFFF, eonMerged);
                MarkFinalized(scratch, i);
                remaining--;
                progress = TRUE;
            }
        }
        if (progress)
            continue;

        // Remaining slots form one or more cycles. Break each cycle with a
        // saved copy of the baseline mon being overwritten.
        for (i = 0; i < BRIDGE_MON_COUNT; i++)
        {
            u16 start = i;
            u16 currSrc;
            s16 nextOut;

            if (IsFinalized(scratch, start))
                continue;

            LoadBaselineMon(eonBackup, start, tempBase);
            currSrc = start;
            nextOut = scratch->destOfBaseline[start];
            if (nextOut < 0)
                return FALSE;

            while (nextOut != (s16)start)
            {
                LoadBaselineMon(eonBackup, (u16)nextOut, tempNext);
                ComposeOutputMon(eonBackup, vanillaRaw, scratch, (u16)nextOut, tempBase, currSrc, eonMerged);
                MarkFinalized(scratch, (u16)nextOut);
                remaining--;
                memcpy(tempBase, tempNext, sizeof(tempBase));
                currSrc = (u16)nextOut;
                nextOut = scratch->destOfBaseline[currSrc];
                if (nextOut < 0)
                    return FALSE;
            }
            ComposeOutputMon(eonBackup, vanillaRaw, scratch, start, tempBase, currSrc, eonMerged);
            MarkFinalized(scratch, start);
            remaining--;
        }
    }
    return TRUE;
}

static void MergeSaveBlock2(const u8 *baseSb2, const u8 *vanSb2, u8 *outSb2)
{
    // Player/options and Pokedex configuration are shared layouts.
    memcpy(outSb2, vanSb2, 0x18);
    memcpy(outSb2 + E_SB2_POKEDEX, vanSb2 + E_SB2_POKEDEX, 0x10);
    // filler_90, local time, berry tree update, gcnLinkFlags, encryptionKey.
    memcpy(outSb2 + 0x90, vanSb2 + 0x90, 0x20);
    memcpy(outSb2 + LEGACY3_EON_SB2_GCN_LINK_FLAGS_OFFSET,
           vanSb2 + LEGACY3_VANILLA_SB2_GCN_LINK_FLAGS_OFFSET, 4);
    // Berry powder is encrypted with the save key; take the view's current
    // ciphertext so it remains valid under its key.
    memcpy(outSb2 + E_SB2_BERRY_POWDER, vanSb2 + E_SB2_BERRY_POWDER, 4);
    (void)baseSb2;
}

static void MergeDexFlags(const u8 *vanVanillaRaw, const u8 *baseEonRaw, u8 *outEonRaw)
{
    const u8 *vanSb2 = vanVanillaRaw + LEGACY3_VANILLA_RAW_SB2_OFFSET;
    const u8 *vanSb1 = vanVanillaRaw + LEGACY3_VANILLA_RAW_SB1_OFFSET;
    u8 *outSb1 = outEonRaw + LEGACY3_EON_RAW_SB1_OFFSET;
    const u8 *owned = vanSb2 + E_SB2_POKEDEX + POKEDEX_OWNED_OFFSET;
    const u8 *seenDex = vanSb2 + E_SB2_POKEDEX + POKEDEX_SEEN_OFFSET;
    const u8 *seen1 = vanSb1 + V_SB1_SEEN1;
    const u8 *seen2 = vanSb1 + V_SB1_SEEN2;
    u16 i;

    (void)baseEonRaw;
    for (i = 0; i < BRIDGE_DEX_VALID_BITS; i++)
    {
        bool8 seen = TestBit(seenDex, i) && TestBit(seen1, i) && TestBit(seen2, i);
        bool8 caught = seen && TestBit(owned, i);

        SetBit(outSb1 + E_SB1_DEX_SEEN, i, seen);
        SetBit(outSb1 + E_SB1_DEX_CAUGHT, i, caught);
    }
}

static void MergeFlags(const u8 *baseFlags, const u8 *vanFlags, u8 *outFlags)
{
    u32 i;

    // outFlags already contains the baseline Eon flags (copy or alias), which
    // preserves Eon's 8 extra flag bits.
    for (i = 0; i < 0x860; i++)
        CopyBit(vanFlags, i, outFlags, i);
    for (i = 0; i < 0xC0; i++)
        CopyBit(vanFlags, FLAG_SYSTEM_BASE + i, outFlags, EON_FLAG_SYSTEM_BASE + i);
    for (i = 0; i < 0x40; i++)
        CopyBit(vanFlags, 0x920 + i, outFlags, EON_FLAG_DAILY_BASE + i);
    (void)baseFlags;
}

static void MergeBag(const u8 *baseSb1, const u8 *vanSb1, u8 *outSb1, u32 oldKey, u32 newKey)
{
    static const struct
    {
        u16 eonOffset;
        u16 vanOffset;
        u8 count;
    } pockets[] =
    {
        { E_SB1_BAG_ITEMS, V_SB1_BAG_ITEMS, 30 },
        { E_SB1_BAG_KEY_ITEMS, V_SB1_BAG_KEY_ITEMS, 30 },
        { E_SB1_BAG_POKE_BALLS, V_SB1_BAG_POKE_BALLS, 16 },
        { E_SB1_BAG_TMHM, V_SB1_BAG_TMHM, 64 },
        { E_SB1_BAG_BERRIES, V_SB1_BAG_BERRIES, 46 },
    };
    u32 p, i;

    for (p = 0; p < ARRAY_COUNT(pockets); p++)
    {
        for (i = 0; i < pockets[p].count; i++)
        {
            u16 eOff = pockets[p].eonOffset + i * 4;
            u16 vOff = pockets[p].vanOffset + i * 4;
            u16 baseItem = ReadU16(baseSb1 + eOff);
            u16 vanItem = ReadU16(vanSb1 + vOff);
            u16 eonItem;

            if (baseItem != 0 && Legacy3ItemToVanilla(baseItem) == LEGACY3_INVALID_ID)
            {
                u16 quantity = ReadU16(baseSb1 + eOff + 2) ^ (u16)oldKey ^ (u16)newKey;
                WriteU16(outSb1 + eOff, baseItem);
                WriteU16(outSb1 + eOff + 2, quantity);
                continue;
            }

            eonItem = MapItemToEon(vanItem);
            WriteU16(outSb1 + eOff, eonItem);
            if (eonItem == 0)
                WriteU16(outSb1 + eOff + 2, 0);
            else
                memcpy(outSb1 + eOff + 2, vanSb1 + vOff + 2, 2);
        }
    }
}

static void MergeMysteryGift(const u8 *baseSb1, const u8 *vanSb1, u8 *outSb1)
{
    u16 baseCardIcon = ReadU16(baseSb1 + E_SB1_MYSTERY_GIFT + MYSTERY_GIFT_CARD_ICON_SPECIES_OFFSET);
    u16 baseMetaIcon = ReadU16(baseSb1 + E_SB1_MYSTERY_GIFT + MYSTERY_GIFT_CARD_METADATA_ICON_SPECIES_OFFSET);
    u16 baseStamps[7];
    u8 baseBerry = baseSb1[E_SB1_MYSTERY_GIFT + MYSTERY_GIFT_NEWS_METADATA_BERRY_OFFSET];
    u32 i;
    u8 *outGift = outSb1 + E_SB1_MYSTERY_GIFT;
    const u8 *vanGift = vanSb1 + V_SB1_MYSTERY_GIFT;

    for (i = 0; i < 7; i++)
        baseStamps[i] = ReadU16(baseSb1 + E_SB1_MYSTERY_GIFT + MYSTERY_GIFT_CARD_METADATA_STAMP_DATA_OFFSET + i * 2);

    ConvertMysteryGiftToEon(vanGift, outGift);

    if (ReadU16(vanGift + MYSTERY_GIFT_CARD_ICON_SPECIES_OFFSET) == 0)
        WriteU16(outGift + MYSTERY_GIFT_CARD_ICON_SPECIES_OFFSET, baseCardIcon);
    if (ReadU16(vanGift + MYSTERY_GIFT_CARD_METADATA_ICON_SPECIES_OFFSET) == 0)
        WriteU16(outGift + MYSTERY_GIFT_CARD_METADATA_ICON_SPECIES_OFFSET, baseMetaIcon);
    for (i = 0; i < 7; i++)
    {
        u16 vanStamp = ReadU16(vanGift + MYSTERY_GIFT_CARD_METADATA_STAMP_DATA_OFFSET + i * 2);
        if (vanStamp == 0)
            WriteU16(outGift + MYSTERY_GIFT_CARD_METADATA_STAMP_DATA_OFFSET + i * 2, baseStamps[i]);
    }
    if (vanGift[MYSTERY_GIFT_NEWS_METADATA_BERRY_OFFSET] == 0)
        outGift[MYSTERY_GIFT_NEWS_METADATA_BERRY_OFFSET] = baseBerry;
    Legacy3_MysteryGiftFixCrcs((struct MysteryGiftSave *)outGift);
}

static void MergeSaveBlock1(const u8 *baseSb1, const u8 *vanSb1, u8 *outSb1, u32 oldKey, u32 newKey)
{
    u32 i;

    // Header/warps/map view.
    memcpy(outSb1, vanSb1, E_SB1_PARTY_COUNT);

    // Money and coins are encrypted with the view's key.
    memcpy(outSb1 + E_SB1_MONEY, vanSb1 + V_SB1_MONEY, 6);

    {
        u16 baseItem = ReadU16(baseSb1 + E_SB1_REGISTERED_ITEM);
        u16 vanItem = ReadU16(vanSb1 + V_SB1_REGISTERED_ITEM);
        if (baseItem != 0 && Legacy3ItemToVanilla(baseItem) == LEGACY3_INVALID_ID && vanItem == 0)
            WriteU16(outSb1 + E_SB1_REGISTERED_ITEM, baseItem);
        else
            WriteU16(outSb1 + E_SB1_REGISTERED_ITEM, MapItemToEon(vanItem));
    }

    for (i = 0; i < 50; i++)
    {
        u16 eOff = E_SB1_PC_ITEMS + i * 4;
        u16 vOff = V_SB1_PC_ITEMS + i * 4;
        u16 baseItem = ReadU16(baseSb1 + eOff);
        u16 vanItem = ReadU16(vanSb1 + vOff);
        u16 eonItem;

        if (baseItem != 0 && Legacy3ItemToVanilla(baseItem) == LEGACY3_INVALID_ID)
            continue;
        eonItem = MapItemToEon(vanItem);
        WriteU16(outSb1 + eOff, eonItem);
        memcpy(outSb1 + eOff + 2, vanSb1 + vOff + 2, 2);
    }

    MergeBag(baseSb1, vanSb1, outSb1, oldKey, newKey);
    memcpy(outSb1 + E_SB1_POKEBLOCKS, vanSb1 + V_SB1_POKEBLOCKS, 0x140);

    // filler1 at 0x988 (unused in Eon) is kept from baseline.
    memcpy(outSb1 + E_SB1_BERRY_BLENDER_RECORDS, vanSb1 + V_SB1_BERRY_BLENDER_RECORDS, 6);
    // Eon-only registeredLongItem/dailySeed at 0x9C2..0x9C8 stay untouched.
    memcpy(outSb1 + E_SB1_TRAINER_REMATCH, vanSb1 + V_SB1_TRAINER_REMATCH, E_SB1_FLAGS - E_SB1_TRAINER_REMATCH);

    MergeFlags(baseSb1 + E_SB1_FLAGS, vanSb1 + V_SB1_FLAGS, outSb1 + E_SB1_FLAGS);
    memcpy(outSb1 + E_SB1_VARS, vanSb1 + V_SB1_VARS, 0x200);
    memcpy(outSb1 + E_SB1_GAME_STATS, vanSb1 + V_SB1_GAME_STATS, 0x100);

    Legacy3_GiftRibbonsFromVanilla(outSb1 + E_SB1_GIFT_RIBBONS, vanSb1 + V_SB1_GIFT_RIBBONS);
    memcpy(outSb1 + LEGACY3_EON_SB1_EXTERNAL_EVENT_DATA_OFFSET,
           vanSb1 + LEGACY3_VANILLA_SB1_EXTERNAL_EVENT_DATA_OFFSET, 20);
    memcpy(outSb1 + LEGACY3_EON_SB1_EXTERNAL_EVENT_FLAGS_OFFSET,
           vanSb1 + LEGACY3_VANILLA_SB1_EXTERNAL_EVENT_FLAGS_OFFSET, 21);
    outSb1[LEGACY3_EON_SB1_RECEIVED_JIRACHI_OFFSET] =
        vanSb1[LEGACY3_VANILLA_SB1_RECEIVED_JIRACHI_OFFSET];

    // Roamer: update shared fields and preserve Eon's extended status/shiny tail.
    memcpy(outSb1 + E_SB1_ROAMER, vanSb1 + V_SB1_ROAMER, 0x14);
    WriteU16(outSb1 + E_SB1_ROAMER + 8, MapSpeciesToEon(ReadU16(vanSb1 + V_SB1_ROAMER + 8)));

    MergeMysteryGift(baseSb1, vanSb1, outSb1);
}

bool8 Legacy3GcnBridge_MergeVanilla(const u8 *eonBackupRaw, const u8 *vanillaRaw, u8 *eonMergedRaw, struct Legacy3GcnMergeScratch *scratch)
{
    const u8 *baseSb2;
    const u8 *baseSb1;
    const u8 *vanSb2;
    const u8 *vanSb1;
    u8 *outSb2;
    u8 *outSb1;
    u32 oldKey, newKey;
    u8 partyCount = 0;

    if (eonBackupRaw == NULL || vanillaRaw == NULL || eonMergedRaw == NULL || scratch == NULL)
        return FALSE;

    if (eonMergedRaw != eonBackupRaw)
    {
        // SaveBlock2/SaveBlock3 and all preserved fields start as baseline.
        memcpy(eonMergedRaw, eonBackupRaw, LEGACY3_EON_RAW_SIZE);
    }

    baseSb2 = eonBackupRaw + LEGACY3_EON_RAW_SB2_OFFSET;
    baseSb1 = eonBackupRaw + LEGACY3_EON_RAW_SB1_OFFSET;
    vanSb2 = vanillaRaw + LEGACY3_VANILLA_RAW_SB2_OFFSET;
    vanSb1 = vanillaRaw + LEGACY3_VANILLA_RAW_SB1_OFFSET;
    outSb2 = eonMergedRaw + LEGACY3_EON_RAW_SB2_OFFSET;
    outSb1 = eonMergedRaw + LEGACY3_EON_RAW_SB1_OFFSET;

    oldKey = ReadU32(baseSb2 + 0xAC);
    newKey = ReadU32(vanSb2 + 0xAC);

    MergeSaveBlock2(baseSb2, vanSb2, outSb2);
    MergeSaveBlock1(baseSb1, vanSb1, outSb1, oldKey, newKey);
    MergeDexFlags(vanillaRaw, eonBackupRaw, eonMergedRaw);
    if (!MergeMonStorage(eonBackupRaw, vanillaRaw, eonMergedRaw, scratch, &partyCount))
        return FALSE;
    outSb1[E_SB1_PARTY_COUNT] = partyCount;

    return TRUE;
}
