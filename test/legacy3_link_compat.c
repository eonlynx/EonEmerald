#include "global.h"
#include "link.h"
#include "link_rfu.h"
#include "legacy3_link_compat.h"
#include "legacy3_gcn_bridge.h"
#include "malloc.h"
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

    EXPECT(!Legacy3_IsGcnConnectionBlocked());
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

static void BridgeTest_Write16(u8 *p, u16 v)
{
    p[0] = v;
    p[1] = v >> 8;
}

static void BridgeTest_Write32(u8 *p, u32 v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

static u16 BridgeTest_Read16(const u8 *p)
{
    return p[0] | (p[1] << 8);
}

static u32 BridgeTest_Read32(const u8 *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

static void BridgeTest_SetBit(u8 *p, u16 bit, bool8 value)
{
    if (value)
        p[bit >> 3] |= 1 << (bit & 7);
    else
        p[bit >> 3] &= ~(1 << (bit & 7));
}

static bool8 BridgeTest_GetBit(const u8 *p, u16 bit)
{
    return (p[bit >> 3] & (1 << (bit & 7))) != 0;
}

static u16 BridgeTest_EonSpecies(const struct BoxPokemon *box)
{
    struct BoxPokemon tmp = *box;
    u32 key = tmp.personality ^ tmp.otId;
    u32 i;

    for (i = 0; i < 12; i++)
        tmp.secure.raw[i] ^= key;
    return tmp.secure.substructs[0].type0.species;
}

static u16 BridgeTest_VanillaBoxSpecies(const u8 *ptr)
{
    struct Legacy3BoxPokemon tmp;
    u32 key;
    u32 i;

    memcpy(&tmp, ptr, sizeof(tmp));
    key = tmp.personality ^ tmp.otId;
    for (i = 0; i < 12; i++)
        tmp.secure.raw[i] ^= key;
    return tmp.secure.substructs[0].s0.species;
}

static void BridgeTest_MakeBox(struct BoxPokemon *box, enum Species species, u32 pid, enum Type teraType)
{
    struct PokemonSubstruct0 *s0;
    struct PokemonSubstruct1 *s1;
    struct PokemonSubstruct2 *s2;
    struct PokemonSubstruct3 *s3;
    u16 *words;
    u16 checksum = 0;
    u32 key;
    u32 i;

    memset(box, 0, sizeof(*box));
    box->personality = pid; // every test PID is a multiple of 24 -> slots 0..3
    box->otId = 0x12345678;
    memcpy(box->nickname, "BRIDGEMON", 9);
    box->language = 2;
    box->hiddenNatureModifier = 5;
    box->hasSpecies = 1;
    box->daysSinceFormChange = 3;
    memcpy(box->otName, "OTNAME", 6);
    box->markings = 5;
    box->compressedStatus = 4;
    box->hpLost = 1234;
    box->shinyModifier = 1;

    s0 = &box->secure.substructs[0].type0;
    s1 = &box->secure.substructs[1].type1;
    s2 = &box->secure.substructs[2].type2;
    s3 = &box->secure.substructs[3].type3;

    s0->species = species;
    s0->teraType = teraType;
    s0->heldItem = (enum Item)Legacy3ItemFromVanilla(13);
    s0->experience = 100000;
    s0->nickname11 = 'A';
    s0->nickname12 = 'B';
    s0->ppBonuses = 0x55;
    s0->friendship = 70;
    s0->pokeball = (enum Item)Legacy3ItemFromVanilla(4);

    s1->move1 = (enum Move)Legacy3MoveFromVanilla(1);
    s1->move2 = (enum Move)Legacy3MoveFromVanilla(2);
    s1->move3 = (enum Move)Legacy3MoveFromVanilla(3);
    s1->move4 = (enum Move)Legacy3MoveFromVanilla(4);
    s1->pp1 = 10; s1->pp2 = 11; s1->pp3 = 12; s1->pp4 = 13;
    s1->evolutionTracker1 = 7;
    s1->evolutionTracker2 = 9;
    s1->hyperTrainedHP = 1;
    s1->hyperTrainedAttack = 1;
    s1->hyperTrainedSpeed = 1;

    s2->hpEV = 1; s2->attackEV = 2; s2->defenseEV = 3;
    s2->speedEV = 4; s2->spAttackEV = 5; s2->spDefenseEV = 6;
    s2->cool = 7; s2->beauty = 8; s2->cute = 9;
    s2->smart = 10; s2->tough = 11; s2->sheen = 12;

    s3->pokerus = 1;
    s3->metLocation = 5;
    s3->metLevel = 10;
    s3->metGame = 3;
    s3->dynamaxLevel = 7;
    s3->otGender = 1;
    s3->hpIV = 31; s3->attackIV = 30; s3->defenseIV = 29;
    s3->speedIV = 28; s3->spAttackIV = 27; s3->spDefenseIV = 26;
    s3->gigantamaxFactor = 1;
    s3->championRibbon = 1;
    s3->nationalRibbon = 1;
    s3->earthRibbon = 1;
    s3->worldRibbon = 1;
    s3->isShadow = 1;
    s3->abilityNum = 2;
    s3->modernFatefulEncounter = 1;

    words = (u16 *)box->secure.raw;
    for (i = 0; i < 24; i++)
        checksum += words[i];
    box->checksum = checksum;
    key = box->personality ^ box->otId;
    for (i = 0; i < 12; i++)
        box->secure.raw[i] ^= key;
}

static void BridgeTest_MakeParty(struct Pokemon *mon, enum Species species, u32 pid, enum Type teraType)
{
    memset(mon, 0, sizeof(*mon));
    BridgeTest_MakeBox(&mon->box, species, pid, teraType);
    mon->level = 50;
    mon->hp = 100;
    mon->maxHP = 120;
}

TEST("GCN bridge exports a vanilla save and merges GCN changes back into Eon")
{
    static struct Legacy3GcnMergeScratch sScratch;
    const u32 key = 0x11223344;
    u8 *eonRaw = Alloc(LEGACY3_EON_RAW_SIZE);
    u8 *vanRaw = Alloc(LEGACY3_VANILLA_RAW_SIZE);
    u8 *eSb2;
    u8 *eSb1;
    u8 *eSto;
    u8 *eSb3;
    u8 *vSb2;
    u8 *vSb1;
    u8 *vSto;
    struct Pokemon monA, monB, monX, monJ;
    struct BoxPokemon boxC, boxY;
    struct Pokemon baseX;
    struct BoxPokemon baseY;
    struct Legacy3Pokemon vanJ;
    u32 i;

    EXPECT(eonRaw != NULL);
    EXPECT(vanRaw != NULL);
    if (eonRaw == NULL || vanRaw == NULL)
    {
        if (eonRaw != NULL)
            Free(eonRaw);
        if (vanRaw != NULL)
            Free(vanRaw);
        return;
    }
    memset(eonRaw, 0, LEGACY3_EON_RAW_SIZE);
    memset(vanRaw, 0, LEGACY3_VANILLA_RAW_SIZE);

    eSb2 = eonRaw + LEGACY3_EON_RAW_SB2_OFFSET;
    eSb1 = eonRaw + LEGACY3_EON_RAW_SB1_OFFSET;
    eSto = eonRaw + LEGACY3_EON_RAW_STORAGE_OFFSET;
    eSb3 = eonRaw + LEGACY3_EON_RAW_SB3_OFFSET;
    vSb2 = vanRaw + LEGACY3_VANILLA_RAW_SB2_OFFSET;
    vSb1 = vanRaw + LEGACY3_VANILLA_RAW_SB1_OFFSET;
    vSto = vanRaw + LEGACY3_VANILLA_RAW_STORAGE_OFFSET;

    BridgeTest_Write32(eSb2 + 0xAC, key);
    memcpy(eSb2, "PLAYER", 7);
    eSb2[0x0A] = 1; eSb2[0x0B] = 2; eSb2[0x0C] = 3; eSb2[0x0D] = 4;

    BridgeTest_MakeParty(&monA, SPECIES_TREECKO, 24, (enum Type)2);
    BridgeTest_MakeParty(&monX, SPECIES_GROOKEY, 72, (enum Type)2);
    BridgeTest_MakeParty(&monB, SPECIES_WOBBUFFET, 48, (enum Type)2);
    BridgeTest_MakeBox(&boxC, SPECIES_TREECKO, 96, (enum Type)3);
    BridgeTest_MakeBox(&boxY, SPECIES_GROOKEY, 120, (enum Type)2);

    eSb1[0x234] = 3;
    memcpy(eSb1 + 0x238 + 0 * 100, &monA, 100);
    memcpy(eSb1 + 0x238 + 1 * 100, &monX, 100);
    memcpy(eSb1 + 0x238 + 2 * 100, &monB, 100);
    memcpy(eSto + 4 + 0 * 80, &boxC, 80);
    memcpy(eSto + 4 + 1 * 80, &boxY, 80);
    baseX = monX;
    baseY = boxY;

    BridgeTest_Write32(eSb1 + 0x490, 5000u ^ key);
    BridgeTest_Write16(eSb1 + 0x494, (u16)(123u ^ (key & 0xFFFF)));
    BridgeTest_Write32(eSb1 + 0x15A0, 7u ^ key);
    BridgeTest_Write16(eSb1 + 0x560, (u16)Legacy3ItemFromVanilla(13));
    BridgeTest_Write16(eSb1 + 0x562, (u16)(10u ^ key));
    BridgeTest_Write16(eSb1 + 0x498, (u16)Legacy3ItemFromVanilla(13));
    BridgeTest_Write16(eSb1 + 0x49A, 5);

    BridgeTest_SetBit(eSb1 + 0x1270, 5, TRUE);
    BridgeTest_SetBit(eSb1 + 0x1270, 0x860, TRUE);
    BridgeTest_SetBit(eSb1 + 0x1270, 0x861, TRUE);
    BridgeTest_SetBit(eSb1 + 0x1270, 0x862 + 1, TRUE);
    BridgeTest_SetBit(eSb1 + 0x1270, 0x923, TRUE);
    BridgeTest_SetBit(eSb1 + 0x1270, 0x928 + 1, TRUE);

    BridgeTest_Write16(eSb1 + 0x139E, 0x1111);
    BridgeTest_Write16(eSb1 + 0x139E + 10, 0x5555);

    BridgeTest_SetBit(eSb1 + 0x359C, 251, TRUE);
    BridgeTest_SetBit(eSb1 + 0x361D, 251, TRUE);
    BridgeTest_SetBit(eSb1 + 0x359C, 999, TRUE);

    memset(eSb1 + 0x27D0, 0xAB, 32);
    memset(eSb1 + 0x3D8C, 0x5A, 8);
    memset(eSb1 + 0x3CB0, 0x3C, 196);
    memset(eSb1 + 0x9C2, 0x77, 6);
    for (i = 0; i < LEGACY3_EON_SB3_SIZE; i++)
        eSb3[i] = (u8)(0x40 + i);
    BridgeTest_Write32(eSb3, 0x454F4E33);

    Legacy3GcnBridge_BuildVanillaFromRaw(eonRaw, vanRaw);

    EXPECT_EQ(vSb1[0x234], 2);
    EXPECT_EQ(vSb1[0x238], 0x18);
    EXPECT_EQ(BridgeTest_Read32(vSb1 + 0x238 + 100), 0x30);
    EXPECT_EQ(vSb1[0x238 + 200], 0);
    EXPECT_EQ(BridgeTest_VanillaBoxSpecies(vSto + 4), 277);
    EXPECT_EQ(vSto[4 + 80], 0);
    EXPECT(BridgeTest_GetBit(vSb1 + 0x1270, 0x860 + 1));
    EXPECT(!BridgeTest_GetBit(vSb1 + 0x1270, 0x860));
    EXPECT(BridgeTest_GetBit(vSb2 + 0x18 + 0x10, 251));
    EXPECT(BridgeTest_GetBit(vSb1 + 0x988, 251));
    EXPECT(BridgeTest_GetBit(vSb1 + 0x3B24, 251));
    EXPECT_EQ(BridgeTest_Read32(vSb2 + 0xA8), 0);
    EXPECT_EQ(vSb1[0x31C7 + 2], 0);

    // Simulate GCN session: Jirachi event flags, coupons, flag/var changes and party/box moves.
    BridgeTest_Write32(vSb2 + 0xA8, 0x12345678);
    for (i = 0; i < 20; i++)
        vSb1[0x31B3 + i] = (u8)(0x30 + i);
    vSb1[0x31C7 + 0] = 0x05;
    vSb1[0x31C7 + 2] = 1;
    BridgeTest_SetBit(vSb1 + 0x1270, 6, TRUE);
    BridgeTest_SetBit(vSb1 + 0x1270, 0x860 + 2, TRUE);
    BridgeTest_SetBit(vSb1 + 0x1270, 0x920 + 3, TRUE);
    BridgeTest_Write16(vSb1 + 0x139C, 0x7777);
    BridgeTest_Write32(vSb1 + 0x490, 77777u ^ key);
    BridgeTest_Write16(vSb1 + 0x494, (u16)(321u ^ (key & 0xFFFF)));
    BridgeTest_Write32(vSb1 + 0x159C, 9u ^ key);
    BridgeTest_Write16(vSb1 + 0x562, (u16)(5u ^ key));
    BridgeTest_Write16(vSb1 + 0x49A, 7);

    BridgeTest_SetBit(vSb2 + 0x18 + 0x10, 385, TRUE);
    BridgeTest_SetBit(vSb2 + 0x18 + 0x44, 385, TRUE);
    BridgeTest_SetBit(vSb1 + 0x988, 385, TRUE);
    BridgeTest_SetBit(vSb1 + 0x3B24, 385, TRUE);
    BridgeTest_SetBit(vSb2 + 0x18 + 0x44, 99, TRUE);
    BridgeTest_SetBit(vSb1 + 0x988, 99, TRUE);
    BridgeTest_SetBit(vSb1 + 0x3B24, 99, TRUE);
    for (i = 0; i < 11; i++)
        vSb1[0x31A8 + i] = (u8)(0x20 + i);

    memcpy(vSto + 4 + 2 * 80, vSto + 4 + 0 * 80, 80);
    memset(vSto + 4 + 0 * 80, 0, 80);
    memset(vSto + 4 + 2 * 80 + 8, 0, 10);
    memcpy(vSto + 4 + 2 * 80 + 8, "GCNSWAP", 7);

    memcpy(vSto + 4 + 3 * 80, vSb1 + 0x238 + 100, 80);
    memset(vSb1 + 0x238 + 100, 0, 100);
    vSb1[0x234] = 1;

    BridgeTest_MakeParty(&monJ, SPECIES_JIRACHI, 168, (enum Type)2);
    Legacy3Mon_ToVanilla(&monJ, &vanJ);
    memcpy(vSb1 + 0x238 + 100, &vanJ, 100);
    vSb1[0x234] = 2;

    EXPECT(Legacy3GcnBridge_MergeVanilla(eonRaw, vanRaw, eonRaw, &sScratch));

    EXPECT_EQ(BridgeTest_Read32(eSb2 + 0xA8), 0x12345678);
    EXPECT_EQ(BridgeTest_Read32(eSb2 + 0xAC), key);
    EXPECT_EQ(memcmp(eSb1 + 0x31B7, vSb1 + 0x31B3, 20), 0);
    EXPECT_EQ(eSb1[0x31CB], 0x05);
    EXPECT_EQ(eSb1[0x31CB + 2], 1);
    EXPECT(BridgeTest_GetBit(eSb1 + 0x1270, 6));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x1270, 0x860));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x1270, 0x861));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x1270, 0x923));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x1270, 0x862 + 2));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x1270, 0x928 + 3));
    EXPECT_EQ(BridgeTest_Read16(eSb1 + 0x139E), 0x7777);
    EXPECT_EQ(BridgeTest_Read32(eSb1 + 0x490) ^ key, 77777u);
    EXPECT_EQ(BridgeTest_Read16(eSb1 + 0x494) ^ (u16)key, 321u);
    EXPECT_EQ(BridgeTest_Read32(eSb1 + 0x15A0) ^ key, 9u);
    EXPECT_EQ(BridgeTest_Read16(eSb1 + 0x562), (u16)(5u ^ key));
    EXPECT_EQ(BridgeTest_Read16(eSb1 + 0x49A), 7);

    EXPECT(BridgeTest_GetBit(eSb1 + 0x359C, 251));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x361D, 251));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x359C, 999));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x359C, 385));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x361D, 385));
    EXPECT(BridgeTest_GetBit(eSb1 + 0x359C, 99));
    EXPECT(!BridgeTest_GetBit(eSb1 + 0x361D, 99));

    for (i = 0; i < 32; i++)
        EXPECT_EQ(eSb1[0x27D0 + i], 0xAB);
    for (i = 0; i < 8; i++)
        EXPECT_EQ(eSb1[0x3D8C + i], 0x5A);
    for (i = 0; i < 196; i++)
        EXPECT_EQ(eSb1[0x3CB0 + i], 0x3C);
    for (i = 0; i < 6; i++)
        EXPECT_EQ(eSb1[0x9C2 + i], 0x77);
    for (i = 0; i < LEGACY3_EON_SB3_SIZE; i++)
        EXPECT_EQ(eSb3[i], (u8)(0x40 + i));
    for (i = 0; i < 7; i++)
        EXPECT_EQ(eSb1[0x31AC + i], vSb1[0x31A8 + i]);

    EXPECT_EQ(eSb1[0x234], 3);
    EXPECT_EQ(eSb1[0x238], 0x18);
    EXPECT_EQ(BridgeTest_Read32(eSb1 + 0x238 + 100), 0x48);
    EXPECT_EQ(memcmp(eSb1 + 0x238 + 100, &baseX, 100), 0);
    EXPECT_EQ(BridgeTest_Read32(eSb1 + 0x238 + 200), 0xA8);

    EXPECT_EQ(BridgeTest_Read32(eSto + 4 + 2 * 80), 0x60);
    EXPECT_EQ(memcmp(eSto + 4 + 2 * 80 + 8, "GCNSWAP", 7), 0);
    EXPECT_EQ(memcmp(eSto + 4 + 1 * 80, &baseY, 80), 0);
    {
        struct BoxPokemon boxC2;

        memcpy(&boxC2, eSto + 4 + 2 * 80, 80);
        EXPECT_EQ((u32)boxC2.hiddenNatureModifier, 5);
        EXPECT_EQ((u32)boxC2.shinyModifier, 1);
        EXPECT_EQ((u32)boxC2.daysSinceFormChange, 3);
        {
            struct BoxPokemon tmp = boxC2;
            u32 k = tmp.personality ^ tmp.otId;
            u32 j;
            for (j = 0; j < 12; j++)
                tmp.secure.raw[j] ^= k;
            EXPECT_EQ((u32)tmp.secure.substructs[0].type0.teraType, 3);
            EXPECT_EQ((u32)tmp.secure.substructs[0].type0.nickname11, 'A');
            EXPECT_EQ((u32)tmp.secure.substructs[0].type0.nickname12, 'B');
            EXPECT_EQ((u32)tmp.secure.substructs[1].type1.evolutionTracker1, 7);
            EXPECT_EQ((u32)tmp.secure.substructs[1].type1.evolutionTracker2, 9);
            EXPECT_EQ((u32)tmp.secure.substructs[1].type1.hyperTrainedHP, 1);
            EXPECT_EQ((u32)tmp.secure.substructs[3].type3.dynamaxLevel, 7);
            EXPECT_EQ((u32)tmp.secure.substructs[3].type3.gigantamaxFactor, 1);
            EXPECT_EQ((u32)tmp.secure.substructs[3].type3.isShadow, 1);
            EXPECT_EQ((u32)tmp.secure.substructs[3].type3.abilityNum, 2);
        }
        EXPECT_EQ(BridgeTest_EonSpecies(&boxC2), SPECIES_TREECKO);
        // Deposited party B is matched by key and keeps its Eon extras.
        memcpy(&boxC2, eSto + 4 + 3 * 80, 80);
        EXPECT_EQ(BridgeTest_Read32(eSto + 4 + 3 * 80), 0x30);
        EXPECT_EQ((u32)boxC2.hiddenNatureModifier, 5);
        EXPECT_EQ((u32)boxC2.shinyModifier, 1);
        {
            struct BoxPokemon tmp = boxC2;
            u32 k = tmp.personality ^ tmp.otId;
            u32 j;
            for (j = 0; j < 12; j++)
                tmp.secure.raw[j] ^= k;
            EXPECT_EQ((u32)tmp.secure.substructs[0].type0.teraType, 2);
            EXPECT_EQ((u32)tmp.secure.substructs[0].type0.nickname11, 'A');
            EXPECT_EQ((u32)tmp.secure.substructs[3].type3.dynamaxLevel, 7);
        }
    }

    Free(eonRaw);
    Free(vanRaw);
}
