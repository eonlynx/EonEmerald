#ifndef GUARD_LEGACY3_LINK_COMPAT_H
#define GUARD_LEGACY3_LINK_COMPAT_H

#include "global.h"
#include "link.h"
#include "link_rfu.h"
#include "pokemon.h"

#define LEGACY3_INVALID_ID 0xFFFF

enum Legacy3CheckResult
{
    LEGACY3_CHECK_OK = 0,
    LEGACY3_CHECK_ERR_SPECIES,
    LEGACY3_CHECK_ERR_MOVE,
    LEGACY3_CHECK_ERR_ITEM,
    LEGACY3_CHECK_ERR_BALL,
};

// Vanilla Gen 3 (pret/pokeemerald) party Pokemon wire layout.
struct Legacy3Substruct0
{
    u16 species;
    u16 heldItem;
    u32 experience;
    u8 ppBonuses;
    u8 friendship;
    u16 filler;
};

struct Legacy3Substruct1
{
    u16 moves[MAX_MON_MOVES];
    u8 pp[MAX_MON_MOVES];
};

struct Legacy3Substruct2
{
    u8 hpEV, attackEV, defenseEV, speedEV, spAttackEV, spDefenseEV;
    u8 cool, beauty, cute, smart, tough, sheen;
};

struct Legacy3Substruct3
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

union Legacy3Substruct
{
    struct Legacy3Substruct0 s0;
    struct Legacy3Substruct1 s1;
    struct Legacy3Substruct2 s2;
    struct Legacy3Substruct3 s3;
    u32 raw[3];
};

struct Legacy3BoxPokemon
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
        union Legacy3Substruct substructs[4];
    } secure;
};

struct Legacy3Pokemon
{
    struct Legacy3BoxPokemon box;
    u32 status;
    u8 level;
    u8 mail;
    u16 hp;
    u16 maxHP;
    u16 attack;
    u16 defense;
    u16 speed;
    u16 spAttack;
    u16 spDefense;
};

// Vanilla Gen 3 (pret/pokeemerald) Mail wire layout. Both Eon and vanilla
// use 36-byte records (34 bytes of fields + APCS trailing padding); only
// the species/item IDs differ.
struct __attribute__((aligned(4))) Legacy3Mail
{
    u16 words[MAIL_WORDS_COUNT];
    u8 playerName[PLAYER_NAME_LENGTH + 1];
    u8 trainerId[TRAINER_ID_LENGTH];
    u16 species;
    u16 itemId;
};

#define LEGACY3_MAIL_SIZE 36
#define LEGACY3_MAIL_BLOCK_SIZE (PARTY_SIZE * LEGACY3_MAIL_SIZE)
#define LEGACY3_MAIL_BLOCK_TRANSFER_SIZE (LEGACY3_MAIL_BLOCK_SIZE + 4)
#define LEGACY3_GIFT_RIBBONS_COUNT 11

// ID conversion between Eon's internal enums and vanilla Gen 3 IDs.
u16 Legacy3SpeciesToVanilla(u16 eonSpecies);
u16 Legacy3SpeciesFromVanilla(u16 vanillaSpecies);
u16 Legacy3MoveToVanilla(u16 eonMove);
u16 Legacy3MoveFromVanilla(u16 vanillaMove);
u16 Legacy3ItemToVanilla(u16 eonItem);
u16 Legacy3ItemFromVanilla(u16 vanillaItem);
bool8 Legacy3_SpeciesCanTradeToVanilla(enum Species species);

// Pokemon conversion and validation.
u8 Legacy3_CheckMon(const struct Pokemon *mon, u16 *arg1, u16 *arg2);
bool8 Legacy3BoxMon_ToVanilla(const struct BoxPokemon *src, struct Legacy3BoxPokemon *dst);
bool8 Legacy3BoxMon_FromVanilla(const struct Legacy3BoxPokemon *src, struct BoxPokemon *dst);
bool8 Legacy3Mon_ToVanilla(const struct Pokemon *src, struct Legacy3Pokemon *dst);
bool8 Legacy3Mon_FromVanilla(const struct Legacy3Pokemon *src, struct Pokemon *dst);

// Trade buffers. Native Eon links copy the raw Eon structures; legacy links
// use the vanilla layouts/conversions above.
void Legacy3_BufferPartyMons(u8 *dst, const struct Pokemon *src, u32 count, bool32 legacyPartner);
void Legacy3_UnbufferPartyMons(struct Pokemon *dst, const u8 *src, u32 count, bool32 legacyPartner);
bool8 Legacy3Mail_ToVanilla(const struct Mail *src, struct Legacy3Mail *dst);
void Legacy3Mail_FromVanilla(const struct Legacy3Mail *src, struct Mail *dst);
void Legacy3_MailBlockToVanilla(u8 *dst, const struct Mail *src);
void Legacy3_MailBlockFromVanilla(struct Mail *dst, const u8 *src);
void Legacy3_GiftRibbonsToVanilla(u8 *dst, const u8 *src);
void Legacy3_GiftRibbonsFromVanilla(u8 *dst, const u8 *src);

// Mystery Gift conversions. Layouts are identical between Eon and vanilla;
// only species/berry IDs need mapping. The helpers convert in place.
u8 Legacy3BerryToVanilla(u8 eonBerry);
u8 Legacy3BerryFromVanilla(u8 vanillaBerry);
void Legacy3WonderCardToVanilla(struct WonderCard *card);
void Legacy3WonderCardFromVanilla(struct WonderCard *card);
void Legacy3WonderCardMetadataToVanilla(struct WonderCardMetadata *metadata);
void Legacy3WonderCardMetadataFromVanilla(struct WonderCardMetadata *metadata);
void Legacy3WonderNewsMetadataToVanilla(struct WonderNewsMetadata *metadata);
void Legacy3WonderNewsMetadataFromVanilla(struct WonderNewsMetadata *metadata);
void Legacy3StampToVanilla(u16 *stamp);
void Legacy3StampFromVanilla(u16 *stamp);

// Mystery Gift / legacy save structures.
void Legacy3_MysteryGiftFixCrcs(struct MysteryGiftSave *save);
void Legacy3_RecordMixingGiftFromVanilla(struct RecordMixingGift *gift);
void Legacy3_RecordMixingGiftToVanilla(struct RecordMixingGift *gift);

// Battle Tower / Trainer Hill / e-Reader records. Only
// BattleTowerPokemon.species, heldItem and moves carry Gen 3 IDs.
struct TrainerHillTrainer;
void Legacy3_BattleTowerPokemonFromVanilla(struct BattleTowerPokemon *mon);
void Legacy3_BattleTowerPokemonToVanilla(struct BattleTowerPokemon *mon);
void Legacy3_TrainerHillTrainerFromVanilla(struct TrainerHillTrainer *trainer);
void Legacy3_TrainerHillTrainerToVanilla(struct TrainerHillTrainer *trainer);
bool8 Legacy3_BattleTowerEReaderTrainerFromVanilla(struct BattleTowerEReaderTrainer *trainer);
void Legacy3_BattleTowerEReaderTrainerToVanilla(struct BattleTowerEReaderTrainer *trainer);

// Eon capability marker and peer detection.
bool8 Legacy3_IsEonLinkPlayer(const struct LinkPlayer *player);
bool8 Legacy3_IsEonRfuCompatibility(const struct RfuGameCompatibilityData *compat);
bool8 Legacy3_IsEonRfuGameData(const struct RfuGameData *data);
bool8 Legacy3_HasLegacyLinkPartner(void);
enum Species Legacy3_GetRfuTradeSpeciesEon(const struct RfuGameData *data);
u16 Legacy3_RfuTradeSpeciesToVanilla(u16 eonSpecies);

// GCN connectivity is enabled by the vanilla-view/backup bridge; kept as a
// feature check for callers.
bool8 Legacy3_IsGcnConnectionBlocked(void);

#endif // GUARD_LEGACY3_LINK_COMPAT_H
