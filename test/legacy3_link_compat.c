#include "global.h"
#include "link.h"
#include "link_rfu.h"
#include "legacy3_link_compat.h"
#include "trainer_card.h"
#include "pokemon.h"
#include "test/test.h"
#include "constants/items.h"
#include "constants/mystery_gift.h"

#include "legacy3_ref_mons.h"

STATIC_ASSERT(sizeof(struct Legacy3BoxPokemon) == 0x50, Legacy3TestBoxSize);
STATIC_ASSERT(sizeof(struct Legacy3Pokemon) == 0x64, Legacy3TestMonSize);
STATIC_ASSERT(sizeof(struct Legacy3Mail) == LEGACY3_MAIL_SIZE, Legacy3TestMailSize);
STATIC_ASSERT(sizeof(struct Mail) == LEGACY3_MAIL_SIZE, EonMailTestSize);
STATIC_ASSERT(offsetof(struct Legacy3Mail, species) == 0x1E, Legacy3TestMailSpeciesOffset);
STATIC_ASSERT(offsetof(struct Legacy3Mail, itemId) == 0x20, Legacy3TestMailItemOffset);
STATIC_ASSERT(offsetof(struct WonderCard, iconSpecies) == 2, TestWonderCardIconOffset);
STATIC_ASSERT(offsetof(struct WonderCardMetadata, iconSpecies) == 6, TestWonderCardMetadataIconOffset);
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
    EXPECT_EQ(Legacy3_CheckMon(&mon, &arg1, &arg2), LEGACY3_CHECK_ERR_BALL);
    EXPECT_EQ(arg1, ITEM_BEAST_BALL);

    CreateMon(&mon, SPECIES_GROOKEY, 50, 0x12345678, OTID_STRUCT_PRESET(0x87654321));
    EXPECT_EQ(Legacy3_CheckMon(&mon, &arg1, &arg2), LEGACY3_CHECK_ERR_SPECIES);
    EXPECT_EQ(arg1, SPECIES_GROOKEY);
}

TEST("Mail converts between Eon and vanilla layouts")
{
    struct Mail eonMail, roundtrip;
    struct Legacy3Mail vanillaMail;
    u32 i;

    memset(&eonMail, 0, sizeof(eonMail));
    for (i = 0; i < MAIL_WORDS_COUNT; i++)
        eonMail.words[i] = 0x1100 + i;
    memcpy(eonMail.playerName, "PLAYER", 7);
    memcpy(eonMail.trainerId, "\x01\x02\x03\x04", 4);
    eonMail.species = SPECIES_TREECKO;
    eonMail.itemId = ITEM_ORANGE_MAIL;

    EXPECT(Legacy3Mail_ToVanilla(&eonMail, &vanillaMail));
    EXPECT_EQ(vanillaMail.species, 277);
    EXPECT_EQ(vanillaMail.itemId, Legacy3ItemToVanilla(ITEM_ORANGE_MAIL));
    EXPECT_EQ(memcmp(vanillaMail.words, eonMail.words, sizeof(eonMail.words)), 0);
    EXPECT_EQ(memcmp(vanillaMail.playerName, eonMail.playerName, sizeof(eonMail.playerName)), 0);
    EXPECT_EQ(memcmp(vanillaMail.trainerId, eonMail.trainerId, sizeof(eonMail.trainerId)), 0);

    memset(&roundtrip, 0, sizeof(roundtrip));
    Legacy3Mail_FromVanilla(&vanillaMail, &roundtrip);
    EXPECT_EQ(roundtrip.species, SPECIES_TREECKO);
    EXPECT_EQ(roundtrip.itemId, ITEM_ORANGE_MAIL);
    EXPECT_EQ(memcmp(roundtrip.words, eonMail.words, sizeof(eonMail.words)), 0);
    EXPECT_EQ(memcmp(roundtrip.playerName, eonMail.playerName, sizeof(eonMail.playerName)), 0);
    EXPECT_EQ(memcmp(roundtrip.trainerId, eonMail.trainerId, sizeof(eonMail.trainerId)), 0);

    eonMail.species = SPECIES_GROOKEY;
    EXPECT(!Legacy3Mail_ToVanilla(&eonMail, &vanillaMail));
}

TEST("Trade mail blocks and gift ribbons convert in legacy mode")
{
    struct Mail nativeMails[PARTY_SIZE];
    struct Mail decoded[PARTY_SIZE];
    u8 legacyBlock[LEGACY3_MAIL_BLOCK_TRANSFER_SIZE + 8];
    u8 nativeBlock[PARTY_SIZE * sizeof(struct Mail) + 4];
    static const u16 speciesCycle[] = { SPECIES_TREECKO, SPECIES_UNOWN, SPECIES_WOBBUFFET, SPECIES_EGG };
    u8 eonRibbons[NUM_GIFT_RIBBONS];
    u8 vanillaRibbons[LEGACY3_GIFT_RIBBONS_COUNT];
    u8 roundtripRibbons[NUM_GIFT_RIBBONS];
    u32 i;

    memset(nativeMails, 0, sizeof(nativeMails));
    for (i = 0; i < PARTY_SIZE; i++)
    {
        nativeMails[i].words[0] = 0x2000 + i;
        nativeMails[i].words[MAIL_WORDS_COUNT - 1] = 0x3000 + i;
        memcpy(nativeMails[i].playerName, "TRAINER", 7);
        memcpy(nativeMails[i].trainerId, "\x10\x20\x30\x40", 4);
        nativeMails[i].species = speciesCycle[i % ARRAY_COUNT(speciesCycle)];
        nativeMails[i].itemId = ITEM_ORANGE_MAIL;
    }

    memset(legacyBlock, 0xA5, sizeof(legacyBlock));
    Legacy3_MailBlockToVanilla(legacyBlock, nativeMails);
    EXPECT_EQ(legacyBlock[LEGACY3_MAIL_BLOCK_TRANSFER_SIZE], 0xA5);
    for (i = 0; i < 4; i++)
        EXPECT_EQ(legacyBlock[LEGACY3_MAIL_BLOCK_SIZE + i], 0);

    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Legacy3Mail vanillaMail;

        memcpy(&vanillaMail, legacyBlock + i * sizeof(struct Legacy3Mail), sizeof(vanillaMail));
        EXPECT_EQ(vanillaMail.species, Legacy3SpeciesToVanilla(nativeMails[i].species));
        EXPECT_EQ(vanillaMail.itemId, Legacy3ItemToVanilla(nativeMails[i].itemId));
        EXPECT_EQ(vanillaMail.words[0], nativeMails[i].words[0]);
        EXPECT_EQ(vanillaMail.words[MAIL_WORDS_COUNT - 1], nativeMails[i].words[MAIL_WORDS_COUNT - 1]);
    }

    memset(nativeBlock, 0, sizeof(nativeBlock));
    memcpy(nativeBlock, nativeMails, PARTY_SIZE * sizeof(struct Mail));
    EXPECT_EQ(memcmp(nativeBlock, nativeMails, PARTY_SIZE * sizeof(struct Mail)), 0);
    EXPECT(memcmp(nativeBlock, legacyBlock, PARTY_SIZE * sizeof(struct Mail)) != 0);

    memset(decoded, 0, sizeof(decoded));
    Legacy3_MailBlockFromVanilla(decoded, legacyBlock);
    for (i = 0; i < PARTY_SIZE; i++)
    {
        EXPECT_EQ(decoded[i].species, nativeMails[i].species);
        EXPECT_EQ(decoded[i].itemId, nativeMails[i].itemId);
        EXPECT_EQ(decoded[i].words[0], nativeMails[i].words[0]);
        EXPECT_EQ(decoded[i].words[MAIL_WORDS_COUNT - 1], nativeMails[i].words[MAIL_WORDS_COUNT - 1]);
        EXPECT_EQ(memcmp(decoded[i].playerName, nativeMails[i].playerName, sizeof(nativeMails[i].playerName)), 0);
        EXPECT_EQ(memcmp(decoded[i].trainerId, nativeMails[i].trainerId, sizeof(nativeMails[i].trainerId)), 0);
    }

    memset(eonRibbons, 0, sizeof(eonRibbons));
    for (i = 0; i < NUM_GIFT_RIBBONS; i++)
        eonRibbons[i] = i + 1;
    memset(vanillaRibbons, 0xAA, sizeof(vanillaRibbons));
    Legacy3_GiftRibbonsToVanilla(vanillaRibbons, eonRibbons);
    for (i = 0; i < NUM_GIFT_RIBBONS; i++)
        EXPECT_EQ(vanillaRibbons[i], i + 1);
    for (i = NUM_GIFT_RIBBONS; i < LEGACY3_GIFT_RIBBONS_COUNT; i++)
        EXPECT_EQ(vanillaRibbons[i], 0);

    memset(roundtripRibbons, 0, sizeof(roundtripRibbons));
    Legacy3_GiftRibbonsFromVanilla(roundtripRibbons, vanillaRibbons);
    EXPECT_EQ(memcmp(roundtripRibbons, eonRibbons, sizeof(eonRibbons)), 0);
}

static void LoadEonPartyFromVanillaRefs(struct Pokemon *party)
{
    u32 i;

    memset(party, 0, sizeof(struct Pokemon) * PARTY_SIZE);
    for (i = 0; i < ARRAY_COUNT(sRefPartyMons); i++)
    {
        struct Legacy3Pokemon vanillaRef;

        memcpy(&vanillaRef, sRefPartyMons[i], sizeof(vanillaRef));
        Legacy3Mon_FromVanilla(&vanillaRef, &party[i]);
    }
}

TEST("Trade party buffers convert in legacy mode and stay raw in native mode")
{
    struct Pokemon eonParty[PARTY_SIZE];
    struct Pokemon receivedPair[2];
    struct Pokemon receivedNative[2];
    struct Pokemon singleRecv;
    struct Pokemon eonSingle;
    struct Legacy3Pokemon vanillaSingle;
    u8 legacyPair[2 * sizeof(struct Legacy3Pokemon)];
    u8 nativePair[2 * sizeof(struct Pokemon)];
    u8 vanillaIncoming[2 * sizeof(struct Legacy3Pokemon)];
    u8 legacyPayload[sizeof(struct Legacy3Pokemon)];
    u8 nativePayload[sizeof(struct Pokemon)];
    u8 emptyPayload[sizeof(struct Legacy3Pokemon)];
    struct Pokemon emptyMon;

    LoadEonPartyFromVanillaRefs(eonParty);

    // BufferTradeParties: pair sent to a legacy partner uses vanilla layout.
    Legacy3_BufferPartyMons(legacyPair, &eonParty[0], 2, TRUE);
    EXPECT_EQ(memcmp(legacyPair, sRefPartyMons[0], sizeof(struct Legacy3Pokemon)), 0);
    EXPECT_EQ(memcmp(legacyPair + sizeof(struct Legacy3Pokemon), sRefPartyMons[1], sizeof(struct Legacy3Pokemon)), 0);

    // Native pair remains the raw Eon party payload.
    Legacy3_BufferPartyMons(nativePair, &eonParty[0], 2, FALSE);
    EXPECT_EQ(memcmp(nativePair, &eonParty[0], 2 * sizeof(struct Pokemon)), 0);
    EXPECT(memcmp(nativePair, legacyPair, 2 * sizeof(struct Pokemon)) != 0);

    // Receiving a pair from a legacy partner converts it back to Eon format.
    memcpy(vanillaIncoming, sRefPartyMons[0], sizeof(struct Legacy3Pokemon));
    memcpy(vanillaIncoming + sizeof(struct Legacy3Pokemon), sRefPartyMons[1], sizeof(struct Legacy3Pokemon));
    Legacy3_UnbufferPartyMons(receivedPair, vanillaIncoming, 2, TRUE);
    EXPECT_EQ(memcmp(&receivedPair[0], &eonParty[0], sizeof(struct Pokemon)), 0);
    EXPECT_EQ(memcmp(&receivedPair[1], &eonParty[1], sizeof(struct Pokemon)), 0);

    Legacy3_UnbufferPartyMons(receivedNative, nativePair, 2, FALSE);
    EXPECT_EQ(memcmp(receivedNative, &eonParty[0], 2 * sizeof(struct Pokemon)), 0);

    // Union Room direct-trade payload: one Pokemon at a time.
    memcpy(&vanillaSingle, sRefPartyMons[2], sizeof(vanillaSingle));
    Legacy3Mon_FromVanilla(&vanillaSingle, &eonSingle);
    Legacy3_BufferPartyMons(legacyPayload, &eonSingle, 1, TRUE);
    EXPECT_EQ(memcmp(legacyPayload, sRefPartyMons[2], sizeof(struct Legacy3Pokemon)), 0);
    memset(&singleRecv, 0, sizeof(singleRecv));
    Legacy3_UnbufferPartyMons(&singleRecv, legacyPayload, 1, TRUE);
    EXPECT_EQ(memcmp(&singleRecv, &eonSingle, sizeof(struct Pokemon)), 0);

    Legacy3_BufferPartyMons(nativePayload, &eonSingle, 1, FALSE);
    EXPECT_EQ(memcmp(nativePayload, &eonSingle, sizeof(struct Pokemon)), 0);

    // Empty party slots are sanitized to zeroed vanilla records.
    memset(&emptyMon, 0, sizeof(emptyMon));
    memset(emptyPayload, 0x55, sizeof(emptyPayload));
    Legacy3_BufferPartyMons(emptyPayload, &emptyMon, 1, TRUE);
    for (u32 i = 0; i < sizeof(emptyPayload); i++)
        EXPECT_EQ(emptyPayload[i], 0);
}

TEST("Mystery Gift species, stamp and berry IDs convert between Eon and vanilla")
{
    struct WonderCard card;
    struct WonderCardMetadata metadata;
    struct WonderNewsMetadata news;
    u16 stamp[2];

    memset(&card, 0, sizeof(card));
    card.flagId = 1234;
    card.iconSpecies = SPECIES_TREECKO;
    card.idNumber = 0x12345678;
    Legacy3WonderCardToVanilla(&card);
    EXPECT_EQ((u16)card.iconSpecies, 277);
    EXPECT_EQ(card.flagId, 1234);
    EXPECT_EQ(card.idNumber, 0x12345678);
    Legacy3WonderCardFromVanilla(&card);
    EXPECT_EQ(card.iconSpecies, SPECIES_TREECKO);

    memset(&metadata, 0, sizeof(metadata));
    metadata.iconSpecies = SPECIES_TREECKO;
    metadata.stampData[STAMP_SPECIES][0] = SPECIES_TREECKO;
    metadata.stampData[STAMP_ID][0] = 77;
    Legacy3WonderCardMetadataToVanilla(&metadata);
    EXPECT_EQ((u16)metadata.iconSpecies, 277);
    EXPECT_EQ(metadata.stampData[STAMP_SPECIES][0], 277);
    EXPECT_EQ(metadata.stampData[STAMP_ID][0], 77);
    Legacy3WonderCardMetadataFromVanilla(&metadata);
    EXPECT_EQ(metadata.iconSpecies, SPECIES_TREECKO);
    EXPECT_EQ(metadata.stampData[STAMP_SPECIES][0], SPECIES_TREECKO);
    EXPECT_EQ(metadata.stampData[STAMP_ID][0], 77);

    EXPECT_EQ(Legacy3BerryToVanilla(BERRY_ID_NONE), 0);
    EXPECT_EQ(Legacy3BerryToVanilla(BERRY_ID_CHERI), 1);
    EXPECT_EQ(Legacy3BerryToVanilla(BERRY_ID_LIECHI), 36);
    EXPECT_EQ(Legacy3BerryToVanilla(BERRY_ID_OCCA), 0);
    EXPECT_EQ(Legacy3BerryFromVanilla(0), 0);
    EXPECT_EQ(Legacy3BerryFromVanilla(1), BERRY_ID_CHERI);
    EXPECT_EQ(Legacy3BerryFromVanilla(36), BERRY_ID_LIECHI);
    EXPECT_EQ(Legacy3BerryFromVanilla(44), 0);

    memset(&news, 0, sizeof(news));
    news.berry = BERRY_ID_LIECHI;
    Legacy3WonderNewsMetadataToVanilla(&news);
    EXPECT_EQ(news.berry, 36);
    Legacy3WonderNewsMetadataFromVanilla(&news);
    EXPECT_EQ(news.berry, BERRY_ID_LIECHI);

    stamp[0] = SPECIES_TREECKO;
    stamp[1] = 0x55AA;
    Legacy3StampToVanilla(stamp);
    EXPECT_EQ(stamp[0], 277);
    EXPECT_EQ(stamp[1], 0x55AA);
    Legacy3StampFromVanilla(stamp);
    EXPECT_EQ(stamp[0], SPECIES_TREECKO);
    EXPECT_EQ(stamp[1], 0x55AA);
}
