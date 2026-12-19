#include "global.h"
#include "link.h"
#include "link_rfu.h"
#include "legacy3_link_compat.h"
#include "trainer_card.h"
#include "pokemon.h"
#include "test/test.h"

#include "legacy3_ref_mons.h"

STATIC_ASSERT(sizeof(struct Legacy3BoxPokemon) == 0x50, Legacy3TestBoxSize);
STATIC_ASSERT(sizeof(struct Legacy3Pokemon) == 0x64, Legacy3TestMonSize);
STATIC_ASSERT(sizeof(struct TrainerCard) == 100, TrainerCardTestSize);
STATIC_ASSERT(offsetof(struct TrainerCard, unionRoomNum) == 0x40, TrainerCardTestUnionRoomNum);
STATIC_ASSERT(offsetof(struct TrainerCard, shouldDrawStickers) == 0x4C, TrainerCardTestStickers);
STATIC_ASSERT(offsetof(struct TrainerCard, unionRoomClass) == 0x4F, TrainerCardTestClass);
STATIC_ASSERT(offsetof(struct TrainerCard, stickers) == 0x50, TrainerCardTestStickerArray);
STATIC_ASSERT(offsetof(struct TrainerCard, monSpecies) == 0x54, TrainerCardTestMonSpecies);
STATIC_ASSERT(offsetof(struct TrainerCard, hasAllFrontierSymbols) == 0x60, TrainerCardTestSymbols);
STATIC_ASSERT(offsetof(struct TrainerCard, frontierBP) == 0x62, TrainerCardTestBP);
STATIC_ASSERT(sizeof(struct RfuGameData) == 14, RfuGameDataTestSize);

TEST("TrainerCard matches vanilla Gen 3 link layout")
{
    EXPECT_EQ(sizeof(struct TrainerCard), 100);
    EXPECT_EQ(offsetof(struct TrainerCard, shouldDrawStickers), 0x4C);
    EXPECT_EQ(offsetof(struct TrainerCard, unionRoomClass), 0x4F);
    EXPECT_EQ(offsetof(struct TrainerCard, stickers), 0x50);
    EXPECT_EQ(offsetof(struct TrainerCard, monSpecies), 0x54);
    EXPECT_EQ(offsetof(struct TrainerCard, hasAllFrontierSymbols), 0x60);
    EXPECT_EQ(offsetof(struct TrainerCard, frontierBP), 0x62);
}

TEST("RfuGameData matches vanilla Gen 3 wire layout")
{
    struct RfuGameData data;

    memset(&data, 0, sizeof(data));
    data.tradeSpecies = 0x2AA;
    data.tradeType = 0x15;
    data.activity = 0x2A;
    data.startedActivity = TRUE;
    data.tradeLevel = 37;

    EXPECT_EQ(sizeof(data), 14);
    // Vanilla packs tradeSpecies:10 and tradeType:6 into the u16 at offset 8.
    EXPECT_EQ(((const u8 *)&data)[8], 0xAA);
    EXPECT_EQ(((const u8 *)&data)[9], 0x56);
    EXPECT_EQ(((const u8 *)&data)[10] & 0x7F, 0x2A);
    EXPECT_EQ(((const u8 *)&data)[10] >> 7, 1);
    EXPECT_EQ(((const u8 *)&data)[11] & 0x7F, 37);
    EXPECT_EQ(((const u8 *)&data)[12], 0);
}

TEST("Eon capability marker distinguishes Eon and vanilla peers")
{
    struct LinkPlayer eonPlayer, vanillaPlayer;
    struct RfuGameData eonRfu, vanillaRfu;

    memset(&eonPlayer, 0, sizeof(eonPlayer));
    memset(&vanillaPlayer, 0, sizeof(vanillaPlayer));
    eonPlayer.neverRead = EON_LINK_CAPABILITY_MARKER;
    vanillaPlayer.neverRead = 0;
    EXPECT(Legacy3_IsEonLinkPlayer(&eonPlayer));
    EXPECT(!Legacy3_IsEonLinkPlayer(&vanillaPlayer));

    memset(&eonRfu, 0, sizeof(eonRfu));
    memset(&vanillaRfu, 0, sizeof(vanillaRfu));
    eonRfu.compatibility.unknown = TRUE;
    vanillaRfu.compatibility.unknown = FALSE;
    EXPECT(Legacy3_IsEonRfuGameData(&eonRfu));
    EXPECT(!Legacy3_IsEonRfuGameData(&vanillaRfu));

    EXPECT(Legacy3_IsGcnConnectionBlocked());
}

TEST("Eon and vanilla Gen 3 ID mappings roundtrip")
{
    EXPECT_EQ(Legacy3SpeciesToVanilla(SPECIES_TREECKO), 277);
    EXPECT_EQ(Legacy3SpeciesFromVanilla(277), SPECIES_TREECKO);
    EXPECT_EQ(Legacy3SpeciesToVanilla(SPECIES_UNOWN), 201);
    EXPECT_EQ(Legacy3SpeciesFromVanilla(201), SPECIES_UNOWN);
    EXPECT_EQ(Legacy3SpeciesToVanilla(SPECIES_EGG), 412);
    EXPECT_EQ(Legacy3SpeciesFromVanilla(412), SPECIES_EGG);
    EXPECT_EQ(Legacy3SpeciesToVanilla(9999), LEGACY3_INVALID_ID);

    EXPECT_EQ(Legacy3_RfuTradeSpeciesToVanilla(SPECIES_TREECKO), 277);
    EXPECT_EQ(Legacy3_RfuTradeSpeciesToVanilla(SPECIES_NONE), 0);
    EXPECT_EQ(Legacy3_RfuTradeSpeciesToVanilla(SPECIES_EGG), 412);
    EXPECT_EQ(Legacy3_RfuTradeSpeciesToVanilla(SPECIES_GROOKEY), 0);

    EXPECT(Legacy3_SpeciesCanTradeToVanilla(SPECIES_WOBBUFFET));
    EXPECT(!Legacy3_SpeciesCanTradeToVanilla(SPECIES_GROOKEY));
}

TEST("Reference vanilla save party Pokemon roundtrips Eon -> Vanilla -> Eon")
{
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sRefPartyMons); i++)
    {
        struct Legacy3Pokemon vanillaRef, vanillaOut;
        struct Pokemon eon1, eon2;
        u16 arg1 = 0, arg2 = 0;

        memcpy(&vanillaRef, sRefPartyMons[i], sizeof(vanillaRef));
        EXPECT(Legacy3Mon_FromVanilla(&vanillaRef, &eon1));
        EXPECT_EQ(Legacy3_CheckMon(&eon1, &arg1, &arg2), LEGACY3_CHECK_OK);
        EXPECT(Legacy3Mon_ToVanilla(&eon1, &vanillaOut));
        EXPECT_EQ(memcmp(&vanillaOut, &vanillaRef, sizeof(vanillaRef)), 0);
        EXPECT(Legacy3Mon_FromVanilla(&vanillaOut, &eon2));
        EXPECT_EQ(memcmp(&eon2, &eon1, sizeof(eon1)), 0);
    }
}

TEST("Reference vanilla save boxed Pokemon roundtrips Eon -> Vanilla -> Eon")
{
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sRefBoxMons); i++)
    {
        struct Legacy3BoxPokemon vanillaRef, vanillaOut;
        struct BoxPokemon eon1, eon2;

        memcpy(&vanillaRef, sRefBoxMons[i], sizeof(vanillaRef));
        EXPECT(Legacy3BoxMon_FromVanilla(&vanillaRef, &eon1));
        EXPECT(Legacy3BoxMon_ToVanilla(&eon1, &vanillaOut));
        EXPECT_EQ(memcmp(&vanillaOut, &vanillaRef, sizeof(vanillaRef)), 0);
        EXPECT(Legacy3BoxMon_FromVanilla(&vanillaOut, &eon2));
        EXPECT_EQ(memcmp(&eon2, &eon1, sizeof(eon1)), 0);
    }
}

TEST("Legacy3_CheckMon rejects unrepresentable species, moves and items")
{
    struct Pokemon mon;
    u16 arg1 = 0, arg2 = 0;
    enum Move badMove = MOVE_HONE_CLAWS;
    enum Item badItem = ITEM_OVAL_CHARM;
    enum Item badBall = ITEM_BEAST_BALL;

    CreateMon(&mon, SPECIES_WOBBUFFET, 50, 0x12345678, OTID_STRUCT_PRESET(0x87654321));
    EXPECT_EQ(Legacy3_CheckMon(&mon, &arg1, &arg2), LEGACY3_CHECK_OK);

    SetMonData(&mon, MON_DATA_MOVE1, &badMove);
    EXPECT_EQ(Legacy3_CheckMon(&mon, &arg1, &arg2), LEGACY3_CHECK_ERR_MOVE);
    EXPECT_EQ(arg1, MOVE_HONE_CLAWS);

    CreateMon(&mon, SPECIES_WOBBUFFET, 50, 0x12345678, OTID_STRUCT_PRESET(0x87654321));
    SetMonData(&mon, MON_DATA_HELD_ITEM, &badItem);
    EXPECT_EQ(Legacy3_CheckMon(&mon, &arg1, &arg2), LEGACY3_CHECK_ERR_ITEM);
    EXPECT_EQ(arg1, ITEM_OVAL_CHARM);

    CreateMon(&mon, SPECIES_WOBBUFFET, 50, 0x12345678, OTID_STRUCT_PRESET(0x87654321));
    SetMonData(&mon, MON_DATA_POKEBALL, &badBall);
    EXPECT_EQ(Legacy3_CheckMon(&mon, &arg1, &arg2), LEGACY3_CHECK_ERR_ITEM);
    EXPECT_EQ(arg1, ITEM_BEAST_BALL);

    CreateMon(&mon, SPECIES_GROOKEY, 50, 0x12345678, OTID_STRUCT_PRESET(0x87654321));
    EXPECT_EQ(Legacy3_CheckMon(&mon, &arg1, &arg2), LEGACY3_CHECK_ERR_SPECIES);
    EXPECT_EQ(arg1, SPECIES_GROOKEY);
}
