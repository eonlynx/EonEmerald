#include "global.h"
#include "legacy3_link_compat.h"
#include "trainer_hill.h"
#include "util.h"

#include "vanilla_save_tables.h"
#include "legacy3_link_tables.h"

STATIC_ASSERT(sizeof(struct Legacy3BoxPokemon) == 0x50, Legacy3BoxPokemonSize);
STATIC_ASSERT(sizeof(struct Legacy3Pokemon) == 0x64, Legacy3PokemonSize);
STATIC_ASSERT(sizeof(union Legacy3Substruct) == 0x0C, Legacy3SubstructSize);
STATIC_ASSERT(sizeof(struct Legacy3BoxPokemon) == sizeof(struct BoxPokemon), Legacy3BoxPokemonMatchesEonSize);
STATIC_ASSERT(sizeof(struct Legacy3Pokemon) == sizeof(struct Pokemon), Legacy3PokemonMatchesEonSize);
STATIC_ASSERT(sizeof(struct Legacy3Mail) == LEGACY3_MAIL_SIZE, Legacy3MailSize);
STATIC_ASSERT(offsetof(struct Legacy3Mail, species) == 0x1E, Legacy3MailSpeciesOffset);
STATIC_ASSERT(offsetof(struct Legacy3Mail, itemId) == 0x20, Legacy3MailItemOffset);
STATIC_ASSERT(offsetof(struct WonderCard, iconSpecies) == 2, Legacy3WonderCardIconOffset);
STATIC_ASSERT(offsetof(struct WonderCardMetadata, iconSpecies) == 6, Legacy3WonderCardMetadataIconOffset);
STATIC_ASSERT(sizeof(struct WonderCardMetadata) == 36, Legacy3WonderCardMetadataSize);
STATIC_ASSERT(NUM_GIFT_RIBBONS <= LEGACY3_GIFT_RIBBONS_COUNT, Legacy3GiftRibbonCount);

// Same storage order as GetSubstruct in src/pokemon.c and vanilla Gen 3.
static const u8 sLegacy3SubstructOrder[4][24] =
{
    {0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 2, 3, 1, 1, 2, 3, 2, 3, 1, 1, 2, 3, 2, 3},
    {1, 1, 2, 3, 2, 3, 0, 0, 0, 0, 0, 0, 2, 3, 1, 1, 3, 2, 2, 3, 1, 1, 3, 2},
    {2, 3, 1, 1, 3, 2, 2, 3, 1, 1, 3, 2, 0, 0, 0, 0, 0, 0, 3, 2, 3, 2, 1, 1},
    {3, 2, 3, 2, 1, 1, 3, 2, 3, 2, 1, 1, 3, 2, 3, 2, 1, 1, 0, 0, 0, 0, 0, 0},
};

u16 Legacy3SpeciesToVanilla(u16 eonSpecies)
{
    if (eonSpecies < ARRAY_COUNT(sEonSpeciesToVanilla))
        return sEonSpeciesToVanilla[eonSpecies];
    return LEGACY3_INVALID_ID;
}

u16 Legacy3SpeciesFromVanilla(u16 vanillaSpecies)
{
    if (vanillaSpecies < VANILLA_SPECIES_COUNT)
        return sVanillaSpeciesToEon[vanillaSpecies];
    return SPECIES_NONE;
}

u16 Legacy3ItemToVanilla(u16 eonItem)
{
    if (eonItem < ARRAY_COUNT(sEonItemToVanilla))
        return sEonItemToVanilla[eonItem];
    return LEGACY3_INVALID_ID;
}

u16 Legacy3ItemFromVanilla(u16 vanillaItem)
{
    if (vanillaItem < VANILLA_ITEMS_COUNT)
        return sVanillaItemToEon[vanillaItem];
    return ITEM_NONE;
}

u16 Legacy3MoveToVanilla(u16 eonMove)
{
    if (eonMove < ARRAY_COUNT(sEonMoveToVanilla))
        return sEonMoveToVanilla[eonMove];
    return LEGACY3_INVALID_ID;
}

u16 Legacy3MoveFromVanilla(u16 vanillaMove)
{
    if (vanillaMove < VANILLA_MOVES_COUNT)
        return sVanillaMoveToEon[vanillaMove];
    return MOVE_NONE;
}

bool8 Legacy3_SpeciesCanTradeToVanilla(enum Species species)
{
    return Legacy3SpeciesToVanilla(species) != LEGACY3_INVALID_ID;
}

static void DecryptEonBox(struct BoxPokemon *box)
{
    u32 key = box->personality ^ box->otId;
    s32 i;

    for (i = 0; i < 12; i++)
        box->secure.raw[i] ^= key;
}

static void EncryptVanillaBox(struct Legacy3BoxPokemon *box)
{
    u32 key = box->personality ^ box->otId;
    s32 i;

    for (i = 0; i < 12; i++)
        box->secure.raw[i] ^= key;
}

static void EncryptEonBox(struct BoxPokemon *box)
{
    u32 key = box->personality ^ box->otId;
    s32 i;

    for (i = 0; i < 12; i++)
        box->secure.raw[i] ^= key;
}

static u16 CalculateSubstructChecksum(const void *substructs)
{
    const u16 *words = substructs;
    u16 checksum = 0;
    s32 i;

    for (i = 0; i < 24; i++)
        checksum += words[i];
    return checksum;
}

static const struct PokemonSubstruct0 *GetEonSub0(const struct BoxPokemon *box)
{
    return &box->secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_0][box->personality % 24]].type0;
}

static const struct PokemonSubstruct1 *GetEonSub1(const struct BoxPokemon *box)
{
    return &box->secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_1][box->personality % 24]].type1;
}

static const struct PokemonSubstruct2 *GetEonSub2(const struct BoxPokemon *box)
{
    return &box->secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_2][box->personality % 24]].type2;
}

static const struct PokemonSubstruct3 *GetEonSub3(const struct BoxPokemon *box)
{
    return &box->secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_3][box->personality % 24]].type3;
}

u8 Legacy3_CheckMon(const struct Pokemon *mon, u16 *arg1, u16 *arg2)
{
    struct BoxPokemon box = mon->box;
    const struct PokemonSubstruct0 *s0;
    const struct PokemonSubstruct1 *s1;
    u16 ball;

    if (arg1 != NULL)
        *arg1 = 0;
    if (arg2 != NULL)
        *arg2 = 0;

    DecryptEonBox(&box);
    s0 = GetEonSub0(&box);
    s1 = GetEonSub1(&box);

    if (s0->species == SPECIES_NONE)
        return LEGACY3_CHECK_OK;

    if (Legacy3SpeciesToVanilla(s0->species) == LEGACY3_INVALID_ID)
    {
        if (arg1 != NULL)
            *arg1 = s0->species;
        return LEGACY3_CHECK_ERR_SPECIES;
    }

    if (Legacy3ItemToVanilla(s0->heldItem) == LEGACY3_INVALID_ID)
    {
        if (arg1 != NULL)
            *arg1 = s0->heldItem;
        return LEGACY3_CHECK_ERR_ITEM;
    }

    ball = Legacy3ItemToVanilla(s0->pokeball);
    if (ball == LEGACY3_INVALID_ID || ball > 0xF)
    {
        if (arg1 != NULL)
            *arg1 = s0->pokeball;
        return LEGACY3_CHECK_ERR_BALL;
    }

    if (Legacy3MoveToVanilla(s1->move1) == LEGACY3_INVALID_ID)
    {
        if (arg1 != NULL)
            *arg1 = s1->move1;
        return LEGACY3_CHECK_ERR_MOVE;
    }
    if (Legacy3MoveToVanilla(s1->move2) == LEGACY3_INVALID_ID)
    {
        if (arg1 != NULL)
            *arg1 = s1->move2;
        return LEGACY3_CHECK_ERR_MOVE;
    }
    if (Legacy3MoveToVanilla(s1->move3) == LEGACY3_INVALID_ID)
    {
        if (arg1 != NULL)
            *arg1 = s1->move3;
        return LEGACY3_CHECK_ERR_MOVE;
    }
    if (Legacy3MoveToVanilla(s1->move4) == LEGACY3_INVALID_ID)
    {
        if (arg1 != NULL)
            *arg1 = s1->move4;
        return LEGACY3_CHECK_ERR_MOVE;
    }

    return LEGACY3_CHECK_OK;
}

bool8 Legacy3BoxMon_ToVanilla(const struct BoxPokemon *src, struct Legacy3BoxPokemon *dst)
{
    struct BoxPokemon box = *src;
    union Legacy3Substruct vanillaSubs[4];
    struct Legacy3Substruct0 *v0;
    struct Legacy3Substruct1 *v1;
    struct Legacy3Substruct2 *v2;
    struct Legacy3Substruct3 *v3;
    const struct PokemonSubstruct0 *s0;
    const struct PokemonSubstruct1 *s1;
    const struct PokemonSubstruct2 *s2;
    const struct PokemonSubstruct3 *s3;
    u16 vanillaSpecies, vanillaItem, vanillaBall;
    u16 vanillaMoves[MAX_MON_MOVES];
    s32 i;

    DecryptEonBox(&box);
    s0 = GetEonSub0(&box);

    if (s0->species == SPECIES_NONE)
    {
        memset(dst, 0, sizeof(*dst));
        return TRUE;
    }

    s1 = GetEonSub1(&box);
    s2 = GetEonSub2(&box);
    s3 = GetEonSub3(&box);

    vanillaSpecies = Legacy3SpeciesToVanilla(s0->species);
    vanillaItem = Legacy3ItemToVanilla(s0->heldItem);
    vanillaBall = Legacy3ItemToVanilla(s0->pokeball);
    if (vanillaSpecies == LEGACY3_INVALID_ID
     || vanillaItem == LEGACY3_INVALID_ID
     || vanillaBall == LEGACY3_INVALID_ID
     || vanillaBall > 0xF)
        return FALSE;

    vanillaMoves[0] = Legacy3MoveToVanilla(s1->move1);
    vanillaMoves[1] = Legacy3MoveToVanilla(s1->move2);
    vanillaMoves[2] = Legacy3MoveToVanilla(s1->move3);
    vanillaMoves[3] = Legacy3MoveToVanilla(s1->move4);
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        if (vanillaMoves[i] == LEGACY3_INVALID_ID)
            return FALSE;
    }

    memset(vanillaSubs, 0, sizeof(vanillaSubs));
    v0 = &vanillaSubs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_0][box.personality % 24]].s0;
    v1 = &vanillaSubs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_1][box.personality % 24]].s1;
    v2 = &vanillaSubs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_2][box.personality % 24]].s2;
    v3 = &vanillaSubs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_3][box.personality % 24]].s3;

    v0->species = vanillaSpecies;
    v0->heldItem = vanillaItem;
    v0->experience = s0->experience;
    v0->ppBonuses = s0->ppBonuses;
    v0->friendship = s0->friendship;
    v0->filler = 0;

    for (i = 0; i < MAX_MON_MOVES; i++)
        v1->moves[i] = vanillaMoves[i];
    v1->pp[0] = s1->pp1 & 0x7F;
    v1->pp[1] = s1->pp2 & 0x7F;
    v1->pp[2] = s1->pp3 & 0x7F;
    v1->pp[3] = s1->pp4 & 0x7F;

    v2->hpEV = s2->hpEV;
    v2->attackEV = s2->attackEV;
    v2->defenseEV = s2->defenseEV;
    v2->speedEV = s2->speedEV;
    v2->spAttackEV = s2->spAttackEV;
    v2->spDefenseEV = s2->spDefenseEV;
    v2->cool = s2->cool;
    v2->beauty = s2->beauty;
    v2->cute = s2->cute;
    v2->smart = s2->smart;
    v2->tough = s2->tough;
    v2->sheen = s2->sheen;

    v3->pokerus = s3->pokerus;
    v3->metLocation = s3->metLocation;
    v3->metLevel = s3->metLevel;
    v3->metGame = s3->metGame;
    v3->pokeball = vanillaBall;
    v3->otGender = s3->otGender;
    v3->hpIV = s3->hpIV;
    v3->attackIV = s3->attackIV;
    v3->defenseIV = s3->defenseIV;
    v3->speedIV = s3->speedIV;
    v3->spAttackIV = s3->spAttackIV;
    v3->spDefenseIV = s3->spDefenseIV;
    v3->isEgg = s3->isEgg;
    v3->abilityNum = s3->abilityNum & 1;
    v3->coolRibbon = s3->coolRibbon;
    v3->beautyRibbon = s3->beautyRibbon;
    v3->cuteRibbon = s3->cuteRibbon;
    v3->smartRibbon = s3->smartRibbon;
    v3->toughRibbon = s3->toughRibbon;
    v3->championRibbon = s3->championRibbon;
    v3->winningRibbon = s3->winningRibbon;
    v3->victoryRibbon = s3->victoryRibbon;
    v3->artistRibbon = s3->artistRibbon;
    v3->effortRibbon = s3->effortRibbon;
    v3->marineRibbon = s3->marineRibbon;
    v3->landRibbon = s3->landRibbon;
    v3->skyRibbon = s3->skyRibbon;
    v3->countryRibbon = s3->countryRibbon;
    v3->nationalRibbon = s3->nationalRibbon;
    v3->earthRibbon = s3->earthRibbon;
    v3->worldRibbon = s3->worldRibbon;
    v3->unusedRibbons = 0;
    v3->modernFatefulEncounter = s3->modernFatefulEncounter;

    memset(dst, 0, sizeof(*dst));
    dst->personality = box.personality;
    dst->otId = box.otId;
    memcpy(dst->nickname, box.nickname, sizeof(dst->nickname));
    dst->language = box.language;
    dst->flags = (box.isBadEgg << 0)
               | (box.hasSpecies << 1)
               | (box.isEgg << 2)
               | (box.blockBoxRS << 3);
    memcpy(dst->otName, box.otName, sizeof(dst->otName));
    dst->markings = box.markings & 0xF;
    dst->unknown = 0;
    dst->checksum = CalculateSubstructChecksum(vanillaSubs);
    memcpy(dst->secure.substructs, vanillaSubs, sizeof(vanillaSubs));

    EncryptVanillaBox(dst);
    return TRUE;
}

bool8 Legacy3BoxMon_FromVanilla(const struct Legacy3BoxPokemon *src, struct BoxPokemon *dst)
{
    struct Legacy3BoxPokemon v = *src;
    struct BoxPokemon eon;
    struct PokemonSubstruct0 *e0;
    struct PokemonSubstruct1 *e1;
    struct PokemonSubstruct2 *e2;
    struct PokemonSubstruct3 *e3;
    const struct Legacy3Substruct0 *v0;
    const struct Legacy3Substruct1 *v1;
    const struct Legacy3Substruct2 *v2;
    const struct Legacy3Substruct3 *v3;
    u16 species;

    EncryptVanillaBox(&v); // decrypt vanilla secure data
    v0 = &v.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_0][v.personality % 24]].s0;
    v1 = &v.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_1][v.personality % 24]].s1;
    v2 = &v.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_2][v.personality % 24]].s2;
    v3 = &v.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_3][v.personality % 24]].s3;

    memset(&eon, 0, sizeof(eon));
    e0 = &eon.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_0][v.personality % 24]].type0;
    e1 = &eon.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_1][v.personality % 24]].type1;
    e2 = &eon.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_2][v.personality % 24]].type2;
    e3 = &eon.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_3][v.personality % 24]].type3;

    species = Legacy3SpeciesFromVanilla(v0->species);
    e0->species = (enum Species)species;
    e0->teraType = TYPE_NONE;
    e0->heldItem = (enum Item)Legacy3ItemFromVanilla(v0->heldItem);
    e0->experience = v0->experience & 0x1FFFFF;
    e0->ppBonuses = v0->ppBonuses;
    e0->friendship = v0->friendship;
    e0->pokeball = Legacy3ItemFromVanilla(v3->pokeball) & 0x3F;

    e1->move1 = (enum Move)Legacy3MoveFromVanilla(v1->moves[0]);
    e1->move2 = (enum Move)Legacy3MoveFromVanilla(v1->moves[1]);
    e1->move3 = (enum Move)Legacy3MoveFromVanilla(v1->moves[2]);
    e1->move4 = (enum Move)Legacy3MoveFromVanilla(v1->moves[3]);
    e1->pp1 = v1->pp[0] & 0x7F;
    e1->pp2 = v1->pp[1] & 0x7F;
    e1->pp3 = v1->pp[2] & 0x7F;
    e1->pp4 = v1->pp[3] & 0x7F;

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
    e3->otGender = v3->otGender;
    e3->hpIV = v3->hpIV;
    e3->attackIV = v3->attackIV;
    e3->defenseIV = v3->defenseIV;
    e3->speedIV = v3->speedIV;
    e3->spAttackIV = v3->spAttackIV;
    e3->spDefenseIV = v3->spDefenseIV;
    e3->isEgg = v3->isEgg;
    e3->abilityNum = v3->abilityNum;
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
    e3->modernFatefulEncounter = v3->modernFatefulEncounter;

    eon.personality = v.personality;
    eon.otId = v.otId;
    memcpy(eon.nickname, v.nickname, sizeof(eon.nickname));
    eon.language = v.language & 7;
    eon.hiddenNatureModifier = 0;
    eon.isBadEgg = (v.flags >> 0) & 1;
    eon.hasSpecies = (v.flags >> 1) & 1;
    eon.isEgg = (v.flags >> 2) & 1;
    eon.blockBoxRS = (v.flags >> 3) & 1;
    eon.daysSinceFormChange = 0;
    eon.unused_13 = 0;
    memcpy(eon.otName, v.otName, sizeof(eon.otName));
    eon.markings = v.markings & 0xF;
    eon.compressedStatus = 0;
    eon.checksum = CalculateSubstructChecksum(eon.secure.substructs);
    eon.hpLost = 0;
    eon.shinyModifier = 0;
    eon.unused_1E = 0;

    EncryptEonBox(&eon);
    *dst = eon;
    return TRUE;
}

static bool8 EonBoxMon_IsEmpty(const struct BoxPokemon *src)
{
    struct BoxPokemon box = *src;

    DecryptEonBox(&box);
    return GetEonSub0(&box)->species == SPECIES_NONE;
}

static bool8 VanillaBoxMon_IsEmpty(const struct Legacy3BoxPokemon *src)
{
    struct Legacy3BoxPokemon v = *src;
    const struct Legacy3Substruct0 *v0;

    EncryptVanillaBox(&v); // decrypt secure data
    v0 = &v.secure.substructs[sLegacy3SubstructOrder[SUBSTRUCT_TYPE_0][v.personality % 24]].s0;
    return v0->species == 0;
}

bool8 Legacy3Mon_ToVanilla(const struct Pokemon *src, struct Legacy3Pokemon *dst)
{
    if (EonBoxMon_IsEmpty(&src->box))
    {
        memset(dst, 0, sizeof(*dst));
        return TRUE;
    }

    if (!Legacy3BoxMon_ToVanilla(&src->box, &dst->box))
        return FALSE;

    dst->status = src->status;
    dst->level = src->level;
    dst->mail = src->mail;
    dst->hp = src->hp;
    dst->maxHP = src->maxHP;
    dst->attack = src->attack;
    dst->defense = src->defense;
    dst->speed = src->speed;
    dst->spAttack = src->spAttack;
    dst->spDefense = src->spDefense;
    return TRUE;
}

bool8 Legacy3Mon_FromVanilla(const struct Legacy3Pokemon *src, struct Pokemon *dst)
{
    u32 status;
    u16 hp;

    if (VanillaBoxMon_IsEmpty(&src->box))
    {
        memset(dst, 0, sizeof(*dst));
        return TRUE;
    }

    if (!Legacy3BoxMon_FromVanilla(&src->box, &dst->box))
        return FALSE;

    dst->status = src->status;
    dst->level = src->level;
    dst->mail = src->mail;
    dst->hp = src->hp;
    dst->maxHP = src->maxHP;
    dst->attack = src->attack;
    dst->defense = src->defense;
    dst->speed = src->speed;
    dst->spAttack = src->spAttack;
    dst->spDefense = src->spDefense;

    // Keep Eon's compressed status and hpLost in sync with the party fields.
    status = src->status;
    hp = src->hp;
    SetMonData(dst, MON_DATA_STATUS, &status);
    SetMonData(dst, MON_DATA_HP, &hp);
    return TRUE;
}

void Legacy3_BufferPartyMons(u8 *dst, const struct Pokemon *src, u32 count, bool32 legacyPartner)
{
    u32 i;

    if (!legacyPartner)
    {
        memcpy(dst, src, count * sizeof(struct Pokemon));
        return;
    }

    for (i = 0; i < count; i++)
    {
        struct Legacy3Pokemon vanillaMon;

        if (!Legacy3Mon_ToVanilla(&src[i], &vanillaMon))
            memset(&vanillaMon, 0, sizeof(vanillaMon));
        memcpy(dst + i * sizeof(vanillaMon), &vanillaMon, sizeof(vanillaMon));
    }
}

void Legacy3_UnbufferPartyMons(struct Pokemon *dst, const u8 *src, u32 count, bool32 legacyPartner)
{
    u32 i;

    if (!legacyPartner)
    {
        memcpy(dst, src, count * sizeof(struct Pokemon));
        return;
    }

    for (i = 0; i < count; i++)
    {
        struct Legacy3Pokemon vanillaMon;

        memcpy(&vanillaMon, src + i * sizeof(vanillaMon), sizeof(vanillaMon));
        if (!Legacy3Mon_FromVanilla(&vanillaMon, &dst[i]))
            memset(&dst[i], 0, sizeof(struct Pokemon));
    }
}

bool8 Legacy3Mail_ToVanilla(const struct Mail *src, struct Legacy3Mail *dst)
{
    u16 species = Legacy3SpeciesToVanilla(src->species);
    u16 itemId = Legacy3ItemToVanilla(src->itemId);

    memset(dst, 0, sizeof(*dst));
    if (species == LEGACY3_INVALID_ID || itemId == LEGACY3_INVALID_ID)
        return FALSE;

    memcpy(dst->words, src->words, sizeof(dst->words));
    memcpy(dst->playerName, src->playerName, sizeof(dst->playerName));
    memcpy(dst->trainerId, src->trainerId, sizeof(dst->trainerId));
    dst->species = species;
    dst->itemId = itemId;
    return TRUE;
}

void Legacy3Mail_FromVanilla(const struct Legacy3Mail *src, struct Mail *dst)
{
    memset(dst, 0, sizeof(*dst));
    memcpy(dst->words, src->words, sizeof(dst->words));
    memcpy(dst->playerName, src->playerName, sizeof(dst->playerName));
    memcpy(dst->trainerId, src->trainerId, sizeof(dst->trainerId));
    dst->species = (enum Species)Legacy3SpeciesFromVanilla(src->species);
    dst->itemId = (enum Item)Legacy3ItemFromVanilla(src->itemId);
}

void Legacy3_MailBlockToVanilla(u8 *dst, const struct Mail *src)
{
    u32 i;

    memset(dst, 0, LEGACY3_MAIL_BLOCK_TRANSFER_SIZE);
    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Legacy3Mail vanillaMail;

        Legacy3Mail_ToVanilla(&src[i], &vanillaMail);
        memcpy(dst + i * sizeof(vanillaMail), &vanillaMail, sizeof(vanillaMail));
    }
}

void Legacy3_MailBlockFromVanilla(struct Mail *dst, const u8 *src)
{
    u32 i;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Legacy3Mail vanillaMail;

        memcpy(&vanillaMail, src + i * sizeof(vanillaMail), sizeof(vanillaMail));
        Legacy3Mail_FromVanilla(&vanillaMail, &dst[i]);
    }
}

void Legacy3_GiftRibbonsToVanilla(u8 *dst, const u8 *src)
{
    memset(dst, 0, LEGACY3_GIFT_RIBBONS_COUNT);
    memcpy(dst, src, NUM_GIFT_RIBBONS);
}

void Legacy3_GiftRibbonsFromVanilla(u8 *dst, const u8 *src)
{
    memcpy(dst, src, NUM_GIFT_RIBBONS);
}

u8 Legacy3BerryToVanilla(u8 eonBerry)
{
    if (eonBerry < ARRAY_COUNT(sEonBerryToVanilla))
        return sEonBerryToVanilla[eonBerry];
    return 0;
}

u8 Legacy3BerryFromVanilla(u8 vanillaBerry)
{
    if (vanillaBerry < ARRAY_COUNT(sVanillaBerryToEon))
        return sVanillaBerryToEon[vanillaBerry];
    return 0;
}

static enum Species Legacy3SafeSpeciesToVanilla(enum Species species)
{
    u16 vanilla = Legacy3SpeciesToVanilla(species);

    if (vanilla == LEGACY3_INVALID_ID)
        return SPECIES_NONE;
    return (enum Species)vanilla;
}

static u16 Legacy3SafeSpeciesFromVanilla(u16 vanillaSpecies)
{
    return Legacy3SpeciesFromVanilla(vanillaSpecies);
}

void Legacy3WonderCardToVanilla(struct WonderCard *card)
{
    card->iconSpecies = Legacy3SafeSpeciesToVanilla(card->iconSpecies);
}

void Legacy3WonderCardFromVanilla(struct WonderCard *card)
{
    card->iconSpecies = (enum Species)Legacy3SafeSpeciesFromVanilla(card->iconSpecies);
}

void Legacy3WonderCardMetadataToVanilla(struct WonderCardMetadata *metadata)
{
    s32 i;

    metadata->iconSpecies = Legacy3SafeSpeciesToVanilla(metadata->iconSpecies);
    for (i = 0; i < MAX_STAMP_CARD_STAMPS; i++)
        metadata->stampData[0][i] = Legacy3SafeSpeciesToVanilla(metadata->stampData[0][i]);
}

void Legacy3WonderCardMetadataFromVanilla(struct WonderCardMetadata *metadata)
{
    s32 i;

    metadata->iconSpecies = (enum Species)Legacy3SafeSpeciesFromVanilla(metadata->iconSpecies);
    for (i = 0; i < MAX_STAMP_CARD_STAMPS; i++)
        metadata->stampData[0][i] = Legacy3SafeSpeciesFromVanilla(metadata->stampData[0][i]);
}

void Legacy3WonderNewsMetadataToVanilla(struct WonderNewsMetadata *metadata)
{
    metadata->berry = Legacy3BerryToVanilla(metadata->berry);
}

void Legacy3WonderNewsMetadataFromVanilla(struct WonderNewsMetadata *metadata)
{
    metadata->berry = Legacy3BerryFromVanilla(metadata->berry);
}

void Legacy3StampToVanilla(u16 *stamp)
{
    stamp[0] = Legacy3SpeciesToVanilla(stamp[0]);
    if (stamp[0] == LEGACY3_INVALID_ID)
        stamp[0] = 0;
}

void Legacy3StampFromVanilla(u16 *stamp)
{
    stamp[0] = Legacy3SpeciesFromVanilla(stamp[0]);
}

void Legacy3_MysteryGiftFixCrcs(struct MysteryGiftSave *save)
{
    save->newsCrc = CalcCRC16WithTable((const u8 *)&save->news, sizeof(save->news));
    save->cardCrc = CalcCRC16WithTable((const u8 *)&save->card, sizeof(save->card));
    save->cardMetadataCrc = CalcCRC16WithTable((const u8 *)&save->cardMetadata, sizeof(save->cardMetadata));
}

static s32 RecordMixingGiftChecksum(const struct RecordMixingGift *gift)
{
    const u8 *data = (const u8 *)&gift->data;
    s32 checksum = 0;
    u32 i;

    for (i = 0; i < sizeof(gift->data); i++)
        checksum += data[i];
    return checksum;
}

void Legacy3_RecordMixingGiftFromVanilla(struct RecordMixingGift *gift)
{
    u16 itemId;

    if (gift->data.itemId == ITEM_NONE)
        return;
    itemId = Legacy3ItemFromVanilla(gift->data.itemId);
    if (itemId == ITEM_NONE)
    {
        memset(gift, 0, sizeof(*gift));
        return;
    }
    gift->data.itemId = (enum Item)itemId;
    gift->checksum = RecordMixingGiftChecksum(gift);
}

void Legacy3_RecordMixingGiftToVanilla(struct RecordMixingGift *gift)
{
    u16 itemId;

    if (gift->data.itemId == ITEM_NONE)
        return;
    itemId = Legacy3ItemToVanilla(gift->data.itemId);
    if (itemId == LEGACY3_INVALID_ID)
    {
        memset(gift, 0, sizeof(*gift));
        return;
    }
    gift->data.itemId = (enum Item)itemId;
    gift->checksum = RecordMixingGiftChecksum(gift);
}

void Legacy3_BattleTowerPokemonFromVanilla(struct BattleTowerPokemon *mon)
{
    u32 i;

    mon->species = (enum Species)Legacy3SpeciesFromVanilla(mon->species);
    mon->heldItem = (enum Item)Legacy3ItemFromVanilla(mon->heldItem);
    for (i = 0; i < MAX_MON_MOVES; i++)
        mon->moves[i] = (enum Move)Legacy3MoveFromVanilla(mon->moves[i]);
}

void Legacy3_BattleTowerPokemonToVanilla(struct BattleTowerPokemon *mon)
{
    u16 mapped;
    u32 i;

    mapped = Legacy3SpeciesToVanilla(mon->species);
    mon->species = (enum Species)(mapped == LEGACY3_INVALID_ID ? SPECIES_NONE : mapped);
    mapped = Legacy3ItemToVanilla(mon->heldItem);
    mon->heldItem = (enum Item)(mapped == LEGACY3_INVALID_ID ? ITEM_NONE : mapped);
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        mapped = Legacy3MoveToVanilla(mon->moves[i]);
        mon->moves[i] = (enum Move)(mapped == LEGACY3_INVALID_ID ? MOVE_NONE : mapped);
    }
}

void Legacy3_TrainerHillTrainerFromVanilla(struct TrainerHillTrainer *trainer)
{
    u32 i;

    for (i = 0; i < ARRAY_COUNT(trainer->mons); i++)
        Legacy3_BattleTowerPokemonFromVanilla(&trainer->mons[i]);
}

void Legacy3_TrainerHillTrainerToVanilla(struct TrainerHillTrainer *trainer)
{
    u32 i;

    for (i = 0; i < ARRAY_COUNT(trainer->mons); i++)
        Legacy3_BattleTowerPokemonToVanilla(&trainer->mons[i]);
}

STATIC_ASSERT(offsetof(struct BattleTowerEReaderTrainer, checksum) + sizeof(u32)
              == sizeof(struct BattleTowerEReaderTrainer), Legacy3EReaderChecksumLast);

static bool8 BattleTowerEReaderTrainerChecksumWords(const struct BattleTowerEReaderTrainer *trainer,
                                                    u32 *sum, u32 *any)
{
    const u32 *words = (const u32 *)trainer;
    u32 i;

    *sum = 0;
    *any = 0;
    for (i = 0; i < (sizeof(*trainer) - sizeof(trainer->checksum)) / sizeof(u32); i++)
    {
        *sum += words[i];
        *any |= words[i];
    }
    return TRUE;
}

bool8 Legacy3_BattleTowerEReaderTrainerFromVanilla(struct BattleTowerEReaderTrainer *trainer)
{
    u32 sum, any, i;

    BattleTowerEReaderTrainerChecksumWords(trainer, &sum, &any);
    if (any == 0 || trainer->checksum != sum)
        return FALSE;

    for (i = 0; i < ARRAY_COUNT(trainer->party); i++)
        Legacy3_BattleTowerPokemonFromVanilla(&trainer->party[i]);
    trainer->checksum = 0;
    BattleTowerEReaderTrainerChecksumWords(trainer, &sum, &any);
    trainer->checksum = sum;
    return TRUE;
}

void Legacy3_BattleTowerEReaderTrainerToVanilla(struct BattleTowerEReaderTrainer *trainer)
{
    u32 sum, any, i;

    for (i = 0; i < ARRAY_COUNT(trainer->party); i++)
        Legacy3_BattleTowerPokemonToVanilla(&trainer->party[i]);
    trainer->checksum = 0;
    BattleTowerEReaderTrainerChecksumWords(trainer, &sum, &any);
    trainer->checksum = sum;
}

bool8 Legacy3_IsEonLinkPlayer(const struct LinkPlayer *player)
{
    return player->neverRead == EON_LINK_CAPABILITY_MARKER;
}

bool8 Legacy3_IsEonRfuCompatibility(const struct RfuGameCompatibilityData *compat)
{
    return compat->unknown == TRUE;
}

bool8 Legacy3_IsEonRfuGameData(const struct RfuGameData *data)
{
    return data->compatibility.unknown == TRUE;
}

bool8 Legacy3_HasLegacyLinkPartner(void)
{
    u8 count = GetLinkPlayerCount();
    u8 mpId = GetMultiplayerId();
    u8 i;

    if (count <= 1)
        return FALSE;

    for (i = 0; i < count && i < MAX_RFU_PLAYERS; i++)
    {
        if (i != mpId && !Legacy3_IsEonLinkPlayer(&gLinkPlayers[i]))
            return TRUE;
    }
    return FALSE;
}

enum Species Legacy3_GetRfuTradeSpeciesEon(const struct RfuGameData *data)
{
    return (enum Species)Legacy3SpeciesFromVanilla(data->tradeSpecies);
}

u16 Legacy3_RfuTradeSpeciesToVanilla(u16 eonSpecies)
{
    u16 vanillaSpecies = Legacy3SpeciesToVanilla(eonSpecies);

    if (vanillaSpecies == LEGACY3_INVALID_ID)
        return 0;
    return vanillaSpecies;
}

bool8 Legacy3_IsGcnConnectionBlocked(void)
{
    // The GCN save-view bridge exports a vanilla view and a temporary Eon
    // backup before running multiboot payloads, then merges the result on the
    // next boot. GCN connectivity is therefore enabled.
    return FALSE;
}
