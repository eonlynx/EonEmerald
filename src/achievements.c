#include "global.h"
#include "achievements.h"
#include "battle_frontier.h"
#include "battle_setup.h"
#include "event_data.h"
#include "item.h"
#include "overworld.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "pokedex.h"
#include "string_util.h"
#include "constants/battle_frontier.h"
#include "constants/flags.h"
#include "constants/game_stat.h"
#include "constants/items.h"
#include "constants/opponents.h"
#include "constants/species.h"
#include "constants/trainer_hill.h"
#include "trainer_hill.h"

#define ACHIEVEMENT_PREDICATE(sym) static bool32 sym(void)

static const struct Achievement sAchievements[];

static bool32 Achievement_PredicateCaughtSpecies(enum Species species)
{
    return GetSetPokedexFlag(SpeciesToNationalPokedexNum(species), FLAG_GET_CAUGHT);
}

static bool32 Achievement_PredicateNativeRange(u16 first, u16 last)
{
    u16 i;

    for (i = first; i <= last; i++)
    {
        if (GetSetPokedexFlag((enum NationalDexOrder)i, FLAG_GET_CAUGHT))
            return TRUE;
    }
    return FALSE;
}

static bool32 Pred_ACH_ZIGZAGONE(void);
static bool32 Pred_ACH_LOYALTY_PROGRAM(void);
static bool32 Pred_ACH_LET_S_HAVE_A_QUICK_BATTLE(void);
static bool32 Pred_ACH_LITTLE_BROTHER(void);
static bool32 Pred_ACH_WOODY_RUMBLE(void);
static bool32 Pred_ACH_GARDENING_PRO(void);
static bool32 Pred_ACH_GOOD_STUDENT(void);
static bool32 Pred_ACH_EVEN_THE_MIGHTIEST_OAK(void);
static bool32 Pred_ACH_ROCKIN_WHIZ(void);
static bool32 Pred_ACH_AMAZING_TECH_IN_THE_PALM_OF_YOUR_HAND(void);
static bool32 Pred_ACH_HOW_ABOUT_A_LITTLE_BATTLE(void);
static bool32 Pred_ACH_EVERYONE_KNOWS(void);
static bool32 Pred_ACH_FISHING_TRAINEE(void);
static bool32 Pred_ACH_THE_BIG_HIT(void);
static bool32 Pred_ACH_ROCKY_COURIER(void);
static bool32 Pred_ACH_DEVON_DELIVERY(void);
static bool32 Pred_ACH_DRINKS_ON_THE_HOUSE(void);
static bool32 Pred_ACH_CRUSH_THOSE_BERRIES(void);
static bool32 Pred_ACH_FRIENDSHIP_IS_AMAZING(void);
static bool32 Pred_ACH_FIGHT_AT_THE_MUSEUM(void);
static bool32 Pred_ACH_LONG_TIME_NO_SEE(void);
static bool32 Pred_ACH_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL(void);
static bool32 Pred_ACH_AW_DANG_IT(void);
static bool32 Pred_ACH_STILL_A_NOVICE(void);
static bool32 Pred_ACH_SWELL_SHOCK(void);
static bool32 Pred_ACH_DIDN_T_SEE_IT_COMING(void);
static bool32 Pred_ACH_WHOLE_WINSTRATE_WON(void);
static bool32 Pred_ACH_LOTAD_TOWER(void);
static bool32 Pred_ACH_FREE_FALLING(void);
static bool32 Pred_ACH_GEOTHERMAL_POWER(void);
static bool32 Pred_ACH_I_FOUND_THIS_ROCK_AND_THOUGHT_ABOUT_YOU(void);
static bool32 Pred_ACH_AMOONGUSS_WOULD_DEBUT_6_YEARS_LATER(void);
static bool32 Pred_ACH_WHY_NOT(void);
static bool32 Pred_ACH_PASSION_BURN(void);
static bool32 Pred_ACH_RELIABLE_ONE(void);
static bool32 Pred_ACH_GROWING_STRONGER_EVERY_DAY(void);
static bool32 Pred_ACH_NEW_MAUVILLE_MAINTENANCE(void);
static bool32 Pred_ACH_FISHING_ENTHUSIAST(void);
static bool32 Pred_ACH_ONE_TILE_AWAY_FROM_BEAUTY(void);
static bool32 Pred_ACH_METEOROLOGICAL_INTEREST(void);
static bool32 Pred_ACH_HOW_MUCH_STRONGER_HAVE_YOU_GOTTEN(void);
static bool32 Pred_ACH_POSITIVELY_CHARGED(void);
static bool32 Pred_ACH_RIGHT_OR_LEFT(void);
static bool32 Pred_ACH_SKY_TAMER(void);
static bool32 Pred_ACH_I_LL_BATTLE_WITH_YOU(void);
static bool32 Pred_ACH_ORBS_OF_POWER(void);
static bool32 Pred_ACH_EXPANDING_THE_EARTH(void);
static bool32 Pred_ACH_EXPANDING_THE_SEAS(void);
static bool32 Pred_ACH_FISHING_MASTER(void);
static bool32 Pred_ACH_WINGULL_POSTAL_SERVICE(void);
static bool32 Pred_ACH_MYSTIC_DUO(void);
static bool32 Pred_ACH_THE_PLANET_FROM_ABOVE(void);
static bool32 Pred_ACH_SUBMARINE_SHOWDOWN(void);
static bool32 Pred_ACH_OZONE_PEACEKEEPER(void);
static bool32 Pred_ACH_SALVAGING_MISSION(void);
static bool32 Pred_ACH_DANDY_CHARM(void);
static bool32 Pred_ACH_DRAGON_CHARITY(void);
static bool32 Pred_ACH_UN_UN_UN(void);
static bool32 Pred_ACH_ZERO_TO_HERO(void);
static bool32 Pred_ACH_LEAGUE_CHAMPION(void);
static bool32 Pred_ACH_INTRODUCTION_TO_MINERALOGY(void);
static bool32 Pred_ACH_ROCK_SOLID_TRAINER(void);
static bool32 Pred_ACH_TOMBOYISH_MERMAID(void);
static bool32 Pred_ACH_LIGHTNING_AMERICAN(void);
static bool32 Pred_ACH_NATURE_LOVING_PRINCESS(void);
static bool32 Pred_ACH_POISONOUS_NINJA_MASTER(void);
static bool32 Pred_ACH_RESORT_GORGEOUS(void);
static bool32 Pred_ACH_PSYCHIC_MISTRESS(void);
static bool32 Pred_ACH_HOTHEADED_QUIZ_MASTER(void);
static bool32 Pred_ACH_SELF_PROCLAIMED_STRONGEST(void);
static bool32 Pred_ACH_LUCKY_EGG(void);
static bool32 Pred_ACH_KANTO_NATIVE(void);
static bool32 Pred_ACH_JOHTO_NATIVE(void);
static bool32 Pred_ACH_HOENN_NATIVE(void);
static bool32 Pred_ACH_PEAK_OF_POWER(void);
static bool32 Pred_ACH_OEUVRE_D_ART(void);
static bool32 Pred_ACH_BREAKING_NEWS(void);
static bool32 Pred_ACH_CAT_EXCHANGE_PROGRAM(void);
static bool32 Pred_ACH_IT_MOVED(void);
static bool32 Pred_ACH_TEST_OF_ABILITY(void);
static bool32 Pred_ACH_ULTIMATE_TEST_OF_ABILITY(void);
static bool32 Pred_ACH_TEST_OF_TACTICS(void);
static bool32 Pred_ACH_ULTIMATE_TEST_OF_TACTICS(void);
static bool32 Pred_ACH_TEST_OF_SPIRIT(void);
static bool32 Pred_ACH_ULTIMATE_TEST_OF_SPIRIT(void);
static bool32 Pred_ACH_TEST_OF_GUTS(void);
static bool32 Pred_ACH_ULTIMATE_TEST_OF_GUTS(void);
static bool32 Pred_ACH_TEST_OF_KNOWLEDGE(void);
static bool32 Pred_ACH_ULTIMATE_TEST_OF_KNOWLEDGE(void);
static bool32 Pred_ACH_TEST_OF_LUCK(void);
static bool32 Pred_ACH_ULTIMATE_TEST_OF_LUCK(void);
static bool32 Pred_ACH_TEST_OF_BRAVERY(void);
static bool32 Pred_ACH_ULTIMATE_TEST_OF_BRAVERY(void);
static bool32 Pred_ACH_ULTIMATE_TRAINER(void);
static bool32 Pred_ACH_CATCH_ARTICUNO(void);
static bool32 Pred_ACH_CATCH_ZAPDOS(void);
static bool32 Pred_ACH_CATCH_MOLTRES(void);
static bool32 Pred_ACH_CATCH_MEWTWO(void);
static bool32 Pred_ACH_CATCH_MEW(void);
static bool32 Pred_ACH_CATCH_RAIKOU(void);
static bool32 Pred_ACH_CATCH_ENTEI(void);
static bool32 Pred_ACH_CATCH_SUICUNE(void);
static bool32 Pred_ACH_CATCH_LUGIA(void);
static bool32 Pred_ACH_CATCH_HO_OH(void);
static bool32 Pred_ACH_CATCH_CELEBI(void);
static bool32 Pred_ACH_ROCK_SOLID_GOLEM(void);
static bool32 Pred_ACH_CRYSTAL_CLEAR_GOLEM(void);
static bool32 Pred_ACH_ADVANCED_ALLOY_GOLEM(void);
static bool32 Pred_ACH_FLYING_THROUGH_THE_EONS(void);
static bool32 Pred_ACH_ENDLESS_SEA_BASIN(void);
static bool32 Pred_ACH_CONTINENTAL_DROUGHT(void);
static bool32 Pred_ACH_SKY_HIGH_PEACEMAKER(void);
static bool32 Pred_ACH_OBTAIN_JIRACHI(void);
static bool32 Pred_ACH_CATCH_DEOXYS(void);
static bool32 Pred_ACH_MASTER_OF_HOENN(void);
static bool32 Pred_ACH_TEST_OF_AGILITY(void);
static bool32 Pred_ACH_ULTIMATE_AGILITY(void);
static bool32 Pred_ACH_HILL_CHALLENGER(void);
static bool32 Pred_ACH_HILL_EXPERT(void);
static bool32 Pred_ACH_HILL_MASTER(void);
static bool32 Pred_ACH_EIGHT_SHINING_SYMBOLS(void);
static bool32 Pred_ACH_SEVII_EXPLORER(void);
static bool32 Pred_ACH_INDIGO_PLATEAU(void);
static bool32 Pred_ACH_THE_REAL_CHAMP_II(void);
static bool32 Pred_ACH_MAGMA_LAST_STAND(void);
static bool32 Pred_ACH_AQUA_LAST_STAND(void);
static bool32 Pred_ACH_GREATEST_TRAINER(void);
static bool32 Pred_ACH_LEAF_FINAL_TEST(void);
static bool32 Pred_ACH_JOHTO_HEROINE(void);
static bool32 Pred_ACH_JOHTO_CHAMPION(void);
static bool32 Pred_ACH_RIVAL_RETURN(void);
static bool32 Pred_ACH_MEET_MAKER(void);
static bool32 Pred_ACH_EON_PROTOTYPES(void);
static bool32 Pred_ACH_TIDAL_REMATCH(void);
static bool32 Pred_ACH_TIME_TRAVELER(void);
static bool32 Pred_ACH_SECRET_CHEF(void);
static bool32 Pred_ACH_MIRAGE_ISLAND(void);
static bool32 Pred_ACH_LURE_MASTER(void);
static bool32 Pred_ACH_LORD_OR_RETAINER(void);
static bool32 Pred_ACH_EXTINCT_FLYING_TYPE(void);
static bool32 Pred_ACH_DEXNAV_DEVOTEE(void);
static bool32 Pred_ACH_CHAIN_REACTION(void);
static bool32 Pred_ACH_JUMP_FOR_JOY(void);
static bool32 Pred_ACH_BERRY_PICKER(void);
static bool32 Pred_ACH_CRUSHING_IT(void);

static const struct Achievement sAchievements[] =
{
    {ACH_ZIGZAGONE, COMPOUND_STRING("Zigzagone"), COMPOUND_STRING("Help out Professor Birch with the help\nof your new little friend"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_ZIGZAGONE},
    {ACH_FIRST_CAPTURE, COMPOUND_STRING("First Catch"), COMPOUND_STRING("Catch your first Pokémon with a Ball."), ACH_TIER_BRONZE, ACH_COUNTER_CAPTURED_MONS, 1u, NULL},
    {ACH_FIRST_CRITICAL, COMPOUND_STRING("Lucky Strike"), COMPOUND_STRING("Land your first critical hit."), ACH_TIER_BRONZE, ACH_COUNTER_CRITICAL_HITS, 1u, NULL},
    {ACH_LOYALTY_PROGRAM, COMPOUND_STRING("Loyalty Program"), COMPOUND_STRING("Receive a free Potion sample in Oldale\nTown"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_LOYALTY_PROGRAM},
    {ACH_LET_S_HAVE_A_QUICK_BATTLE, COMPOUND_STRING("Rival: Route 103"), COMPOUND_STRING("Defeat your Rival on Route 103"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_LET_S_HAVE_A_QUICK_BATTLE},
    {ACH_LITTLE_BROTHER, COMPOUND_STRING("Little Brother"), COMPOUND_STRING("Assist Wally in catching his first\nPokémon"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_LITTLE_BROTHER},
    {ACH_WOODY_RUMBLE, COMPOUND_STRING("Woody Rumble"), COMPOUND_STRING("Save the Devon employee from the\nsuspicious grunt."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_WOODY_RUMBLE},
    {ACH_GARDENING_PRO, COMPOUND_STRING("Gardening Pro"), COMPOUND_STRING("Receive a Wailmer Pail at the Pretty\nPetal flower shop on Route 104"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_GARDENING_PRO},
    {ACH_GOOD_STUDENT, COMPOUND_STRING("Good Student"), COMPOUND_STRING("Receive a Quick Claw for attending the\nTrainer School"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_GOOD_STUDENT},
    {ACH_EVEN_THE_MIGHTIEST_OAK, COMPOUND_STRING("Deceiver's Trade"), COMPOUND_STRING("Trade a Ralts for a Mawile in\nRustboro City"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_EVEN_THE_MIGHTIEST_OAK},
    {ACH_ROCKIN_WHIZ, COMPOUND_STRING("Rockin' Whiz"), COMPOUND_STRING("Defeat Roxanne to earn the Stone Badge"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_ROCKIN_WHIZ},
    {ACH_AMAZING_TECH_IN_THE_PALM_OF_YOUR_HAND, COMPOUND_STRING("Amazing Tech"), COMPOUND_STRING("Receive the PokéNav from the Devon\nCorporation president"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_AMAZING_TECH_IN_THE_PALM_OF_YOUR_HAND},
    {ACH_HOW_ABOUT_A_LITTLE_BATTLE, COMPOUND_STRING("Rival: Rustboro"), COMPOUND_STRING("Defeat your rival at Rustboro City or\nRoute 104"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_HOW_ABOUT_A_LITTLE_BATTLE},
    {ACH_EVERYONE_KNOWS, COMPOUND_STRING("Everyone Knows"), COMPOUND_STRING("Set a new trendy phrase"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_EVERYONE_KNOWS},
    {ACH_FISHING_TRAINEE, COMPOUND_STRING("Fishing Trainee"), COMPOUND_STRING("Receive the Old Rod in Dewford Town"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_FISHING_TRAINEE},
    {ACH_THE_BIG_HIT, COMPOUND_STRING("The Big Hit"), COMPOUND_STRING("Defeat Brawly to earn the Knuckle\nBadge"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_THE_BIG_HIT},
    {ACH_ROCKY_COURIER, COMPOUND_STRING("Rocky Courier"), COMPOUND_STRING("Deliver the Letter to Steven"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_ROCKY_COURIER},
    {ACH_DEVON_DELIVERY, COMPOUND_STRING("Devon Delivery"), COMPOUND_STRING("Receive the Exp. Share"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_DEVON_DELIVERY},
    {ACH_DRINKS_ON_THE_HOUSE, COMPOUND_STRING("Drinks on the House"), COMPOUND_STRING("Complete the Seashore House challenge\nand receive a prize"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_DRINKS_ON_THE_HOUSE},
    {ACH_CRUSH_THOSE_BERRIES, COMPOUND_STRING("Crush Those Berries"), COMPOUND_STRING("Receive a Powder Jar in Slateport's\nMarket"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_CRUSH_THOSE_BERRIES},
    {ACH_FRIENDSHIP_IS_AMAZING, COMPOUND_STRING("Friendship Is Amazing!"), COMPOUND_STRING("Receive the Soothe Bell for showing a\nfriendly Pokémon."), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_FRIENDSHIP_IS_AMAZING},
    {ACH_FIGHT_AT_THE_MUSEUM, COMPOUND_STRING("Fight at the Museum"), COMPOUND_STRING("Defeat Team Aqua at the Oceanic Museum"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_FIGHT_AT_THE_MUSEUM},
    {ACH_LONG_TIME_NO_SEE, COMPOUND_STRING("Long Time No See!"), COMPOUND_STRING("Defeat your Rival on Route 110"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_LONG_TIME_NO_SEE},
    {ACH_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL, COMPOUND_STRING("Rydel's Bike"), COMPOUND_STRING("Receive a bike of your choice at\nRydel's Cycles"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL},
    {ACH_AW_DANG_IT, COMPOUND_STRING("Aw Dang It"), COMPOUND_STRING("Exchange a Harbor Mail for a Coin Case"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_AW_DANG_IT},
    {ACH_STILL_A_NOVICE, COMPOUND_STRING("Still a Novice"), COMPOUND_STRING("Defeat Wally at the entrance to the\nMauville Gym"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_STILL_A_NOVICE},
    {ACH_SWELL_SHOCK, COMPOUND_STRING("Swell Shock"), COMPOUND_STRING("Defeat Wattson to earn the Dynamo\nBadge"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_SWELL_SHOCK},
    {ACH_DIDN_T_SEE_IT_COMING, COMPOUND_STRING("Didn't See It Coming"), COMPOUND_STRING("Attempt to return some lost glasses"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_DIDN_T_SEE_IT_COMING},
    {ACH_WHOLE_WINSTRATE_WON, COMPOUND_STRING("Whole Winstrate Won"), COMPOUND_STRING("Receive a reward for beating the\nWinstrate family on Route 111"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_WHOLE_WINSTRATE_WON},
    {ACH_LOTAD_TOWER, COMPOUND_STRING("Lotad Tower"), COMPOUND_STRING("Receive a Lotad Doll from Lanette"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_LOTAD_TOWER},
    {ACH_FREE_FALLING, COMPOUND_STRING("Free Falling"), COMPOUND_STRING("Help out Professor Cozmo at Meteor\nFalls"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_FREE_FALLING},
    {ACH_GEOTHERMAL_POWER, COMPOUND_STRING("Geothermal Power"), COMPOUND_STRING("Interfere with Team Magma on Mt.\nChimney"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_GEOTHERMAL_POWER},
    {ACH_I_FOUND_THIS_ROCK_AND_THOUGHT_ABOUT_YOU, COMPOUND_STRING("Return the Meteor"), COMPOUND_STRING("Return the stolen meteor to Professor\nCozmo"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_I_FOUND_THIS_ROCK_AND_THOUGHT_ABOUT_YOU},
    {ACH_AMOONGUSS_WOULD_DEBUT_6_YEARS_LATER, COMPOUND_STRING("Jagged Pass Grunt"), COMPOUND_STRING("Defeat the suspicious Magma grunt on\nJagged Pass"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_AMOONGUSS_WOULD_DEBUT_6_YEARS_LATER},
    {ACH_WHY_NOT, COMPOUND_STRING("Why Not?"), COMPOUND_STRING("Receive an Egg from the old lady at\nthe Lavaridge Springs"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_WHY_NOT},
    {ACH_PASSION_BURN, COMPOUND_STRING("Passion Burn"), COMPOUND_STRING("Defeat Flannery to earn the Heat Badge"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_PASSION_BURN},
    {ACH_RELIABLE_ONE, COMPOUND_STRING("Reliable One"), COMPOUND_STRING("Defeat Norman to earn the Balance\nBadge"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_RELIABLE_ONE},
    {ACH_GROWING_STRONGER_EVERY_DAY, COMPOUND_STRING("Special Prize"), COMPOUND_STRING("Receive a special prize from your Mom\nfor defeating your Dad"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_GROWING_STRONGER_EVERY_DAY},
    {ACH_NEW_MAUVILLE_MAINTENANCE, COMPOUND_STRING("New Mauville"), COMPOUND_STRING("Disable the generator in New Mauville\nand obtain your reward"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_NEW_MAUVILLE_MAINTENANCE},
    {ACH_FISHING_ENTHUSIAST, COMPOUND_STRING("Fishing Enthusiast"), COMPOUND_STRING("Receive the Good Rod on Route 118"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_FISHING_ENTHUSIAST},
    {ACH_ONE_TILE_AWAY_FROM_BEAUTY, COMPOUND_STRING("One Tile Away"), COMPOUND_STRING("Catch a wild Feebas"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ONE_TILE_AWAY_FROM_BEAUTY},
    {ACH_METEOROLOGICAL_INTEREST, COMPOUND_STRING("Meteorological Interest"), COMPOUND_STRING("Deal with Team Aqua at the Weather\nInstitute"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_METEOROLOGICAL_INTEREST},
    {ACH_HOW_MUCH_STRONGER_HAVE_YOU_GOTTEN, COMPOUND_STRING("Rival: Route 119"), COMPOUND_STRING("Defeat your Rival on Route 119"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_HOW_MUCH_STRONGER_HAVE_YOU_GOTTEN},
    {ACH_POSITIVELY_CHARGED, COMPOUND_STRING("Chilly Reception"), COMPOUND_STRING("Trade a Volbeat for a Snorunt in\nFortree City"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_POSITIVELY_CHARGED},
    {ACH_RIGHT_OR_LEFT, COMPOUND_STRING("Right or Left?"), COMPOUND_STRING("Receive TM10 Hidden Power by winning a\nguessing game."), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_RIGHT_OR_LEFT},
    {ACH_SKY_TAMER, COMPOUND_STRING("Sky Tamer"), COMPOUND_STRING("Defeat Winona to earn the Feather\nBadge"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_SKY_TAMER},
    {ACH_I_LL_BATTLE_WITH_YOU, COMPOUND_STRING("I'll Battle with You"), COMPOUND_STRING("Defeat your Rival in Lilycove City"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_I_LL_BATTLE_WITH_YOU},
    {ACH_ORBS_OF_POWER, COMPOUND_STRING("Orbs of Power"), COMPOUND_STRING("Witness the events on Mt. Pyre's\nsummit"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_ORBS_OF_POWER},
    {ACH_EXPANDING_THE_EARTH, COMPOUND_STRING("Expanding the Earth"), COMPOUND_STRING("Defeat Maxie in Team Magma's hideout"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_EXPANDING_THE_EARTH},
    {ACH_EXPANDING_THE_SEAS, COMPOUND_STRING("Expanding the Seas"), COMPOUND_STRING("Defeat the Admin in Team Aqua's\nhideout"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_EXPANDING_THE_SEAS},
    {ACH_FISHING_MASTER, COMPOUND_STRING("Fishing Master"), COMPOUND_STRING("Receive the Super Rod in Mossdeep City"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_FISHING_MASTER},
    {ACH_WINGULL_POSTAL_SERVICE, COMPOUND_STRING("Wingull Postal Service"), COMPOUND_STRING("Receive a Mental Herb for checking on\nthe successful return of Wingull"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_WINGULL_POSTAL_SERVICE},
    {ACH_MYSTIC_DUO, COMPOUND_STRING("Mystic Duo"), COMPOUND_STRING("Defeat Tate and Liza to earn the Mind\nBadge"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_MYSTIC_DUO},
    {ACH_THE_PLANET_FROM_ABOVE, COMPOUND_STRING("The Planet from Above"), COMPOUND_STRING("Help Steven Stone in the Mossdeep\nSpace Center"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_THE_PLANET_FROM_ABOVE},
    {ACH_SUBMARINE_SHOWDOWN, COMPOUND_STRING("Submarine Showdown"), COMPOUND_STRING("Defeat Archie in the Seafloor Cavern"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_SUBMARINE_SHOWDOWN},
    {ACH_OZONE_PEACEKEEPER, COMPOUND_STRING("Ozone Peacekeeper"), COMPOUND_STRING("Watch Rayquaza put an end to the\nlegendary showdown in Sootopolis City"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_OZONE_PEACEKEEPER},
    {ACH_SALVAGING_MISSION, COMPOUND_STRING("Salvaging Mission"), COMPOUND_STRING("Retrieve the Scanner and deliver it to\nCaptain Stern."), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_SALVAGING_MISSION},
    {ACH_DANDY_CHARM, COMPOUND_STRING("Dandy Charm"), COMPOUND_STRING("Defeat Juan to earn the Rain Badge"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_DANDY_CHARM},
    {ACH_DRAGON_CHARITY, COMPOUND_STRING("Dragon Charity"), COMPOUND_STRING("Trade a Corsola for a Dratini in\nPacifidlog Town"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_DRAGON_CHARITY},
    {ACH_UN_UN_UN, COMPOUND_STRING("Un Un Un"), COMPOUND_STRING("Unlock the Sealed Chamber"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_UN_UN_UN},
    {ACH_ZERO_TO_HERO, COMPOUND_STRING("Zero to Hero"), COMPOUND_STRING("Defeat Wally on Victory Road"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_ZERO_TO_HERO},
    {ACH_LEAGUE_CHAMPION, COMPOUND_STRING("League Champion"), COMPOUND_STRING("Defeat the current champion and become\nthe Pokémon League Champion."), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_LEAGUE_CHAMPION},
    {ACH_INTRODUCTION_TO_MINERALOGY, COMPOUND_STRING("Mineralogy"), COMPOUND_STRING("Receive a Beldum at Steven's House in\nMossdeep City"), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_INTRODUCTION_TO_MINERALOGY},
    {ACH_ROCK_SOLID_TRAINER, COMPOUND_STRING("The Rock-Solid Trainer!"), COMPOUND_STRING("Defeat Brock on Mt. Ember."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_ROCK_SOLID_TRAINER},
    {ACH_TOMBOYISH_MERMAID, COMPOUND_STRING("The Tomboyish Mermaid!"), COMPOUND_STRING("Defeat Misty at Cape Brink."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TOMBOYISH_MERMAID},
    {ACH_LIGHTNING_AMERICAN, COMPOUND_STRING("The Lightning American!"), COMPOUND_STRING("Defeat Lt. Surge on Bond Bridge."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_LIGHTNING_AMERICAN},
    {ACH_NATURE_LOVING_PRINCESS, COMPOUND_STRING("Nature-Loving Princess!"), COMPOUND_STRING("Defeat Erika on Four Island."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_NATURE_LOVING_PRINCESS},
    {ACH_POISONOUS_NINJA_MASTER, COMPOUND_STRING("Poisonous Ninja Master!"), COMPOUND_STRING("Defeat Koga on Five Island."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_POISONOUS_NINJA_MASTER},
    {ACH_RESORT_GORGEOUS, COMPOUND_STRING("Resort Gorgeous"), COMPOUND_STRING("Receive an Egg from Selphy at Resort\nGorgeous."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_RESORT_GORGEOUS},
    {ACH_PSYCHIC_MISTRESS, COMPOUND_STRING("The Psychic Mistress!"), COMPOUND_STRING("Defeat Sabrina in Ruin Valley."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_PSYCHIC_MISTRESS},
    {ACH_HOTHEADED_QUIZ_MASTER, COMPOUND_STRING("Hotheaded Quiz Master!"), COMPOUND_STRING("Defeat Blaine in Tanoby Chambers."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_HOTHEADED_QUIZ_MASTER},
    {ACH_SELF_PROCLAIMED_STRONGEST, COMPOUND_STRING("The Strongest Trainer!"), COMPOUND_STRING("Defeat Giovanni in Cerulean Cave."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_SELF_PROCLAIMED_STRONGEST},
    {ACH_SEVII_EXPLORER, COMPOUND_STRING("Sevii Explorer"), COMPOUND_STRING("Visit all seven Sevii Islands."), ACH_TIER_SILVER, ACH_COUNTER_SEVII_ISLANDS, 7u, Pred_ACH_SEVII_EXPLORER},
    {ACH_INDIGO_PLATEAU, COMPOUND_STRING("Indigo Plateau"), COMPOUND_STRING("Visit the Indigo Plateau north of\nSeven Island."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_INDIGO_PLATEAU},
    {ACH_THE_REAL_CHAMP_II, COMPOUND_STRING("The Indigo Champion"), COMPOUND_STRING("Defeat Champion Blue at Indigo\nPlateau."), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_THE_REAL_CHAMP_II},
    {ACH_MAGMA_LAST_STAND, COMPOUND_STRING("Magma's Last Stand"), COMPOUND_STRING("Defeat Maxie, Tabitha and Courtney\nin the Magma Hideout."), ACH_TIER_GOLD, ACH_COUNTER_MAGMA_BOSSES, 3u, Pred_ACH_MAGMA_LAST_STAND},
    {ACH_AQUA_LAST_STAND, COMPOUND_STRING("Aqua's Last Stand"), COMPOUND_STRING("Defeat Archie, Matt and Shelly in\nthe Aqua Hideout."), ACH_TIER_GOLD, ACH_COUNTER_AQUA_BOSSES, 3u, Pred_ACH_AQUA_LAST_STAND},
    {ACH_GREATEST_TRAINER, COMPOUND_STRING("The Greatest Trainer"), COMPOUND_STRING("Defeat Red in the Cave of Origin."), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_GREATEST_TRAINER},
    {ACH_LEAF_FINAL_TEST, COMPOUND_STRING("Leaf's Final Test"), COMPOUND_STRING("Defeat Leaf at Faraway Island."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_LEAF_FINAL_TEST},
    {ACH_JOHTO_HEROINE, COMPOUND_STRING("The Johto Heroine"), COMPOUND_STRING("Defeat Kris in Icefall Cave."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_JOHTO_HEROINE},
    {ACH_JOHTO_CHAMPION, COMPOUND_STRING("The Johto Champion"), COMPOUND_STRING("Defeat Gold at Navel Rock."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_JOHTO_CHAMPION},
    {ACH_RIVAL_RETURN, COMPOUND_STRING("Rival's Return"), COMPOUND_STRING("Defeat your rival on Route 125."), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_RIVAL_RETURN},
    {ACH_MEET_MAKER, COMPOUND_STRING("Meet the Maker"), COMPOUND_STRING("Defeat Michael on Southern Island."), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_MEET_MAKER},
    {ACH_EON_PROTOTYPES, COMPOUND_STRING("Eon's Dream Team"), COMPOUND_STRING("Defeat all eight Eon trainers on\nSouthern Island."), ACH_TIER_GOLD, ACH_COUNTER_EON_TRAINERS, 8u, Pred_ACH_EON_PROTOTYPES},
    {ACH_TIDAL_REMATCH, COMPOUND_STRING("Tidal Rematch"), COMPOUND_STRING("Defeat every Hoenn Gym Leader in\nthe S.S. Tidal rematches."), ACH_TIER_GOLD, ACH_COUNTER_TIDAL_REMATCHES, 8u, Pred_ACH_TIDAL_REMATCH},
    {ACH_TIME_TRAVELER, COMPOUND_STRING("Time Traveler"), COMPOUND_STRING("Complete a Time Capsule trade with\na Gen 1 or Gen 2 game."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TIME_TRAVELER},
    {ACH_SECRET_CHEF, COMPOUND_STRING("Secret Chef"), COMPOUND_STRING("Find the Secret Chef on Southern\nIsland."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_SECRET_CHEF},
    {ACH_MIRAGE_ISLAND, COMPOUND_STRING("Mirage Island"), COMPOUND_STRING("Visit Mirage Island with the\nWish Charm."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_MIRAGE_ISLAND},
    {ACH_LURE_MASTER, COMPOUND_STRING("Lure Master"), COMPOUND_STRING("Use all six Altering Cave Lures."), ACH_TIER_GOLD, ACH_COUNTER_LURES_USED, 6u, Pred_ACH_LURE_MASTER},
    {ACH_LORD_OR_RETAINER, COMPOUND_STRING("Lord or Retainer"), COMPOUND_STRING("Revive a Helix or Dome Fossil at\nDevon Corporation."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_LORD_OR_RETAINER},
    {ACH_EXTINCT_FLYING_TYPE, COMPOUND_STRING("An Extinct Flying Type"), COMPOUND_STRING("Revive the Old Amber at Devon\nCorporation."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_EXTINCT_FLYING_TYPE},
    {ACH_CRITICAL_100, COMPOUND_STRING("Critical Thinker"), COMPOUND_STRING("Land 100 critical hits."), ACH_TIER_SILVER, ACH_COUNTER_CRITICAL_HITS, 100u, NULL},
    {ACH_CAPTURE_100, COMPOUND_STRING("Collector"), COMPOUND_STRING("Catch 100 Pokémon."), ACH_TIER_SILVER, ACH_COUNTER_CAPTURED_MONS, 100u, NULL},
    {ACH_CAPTURE_SHINY, COMPOUND_STRING("Rare Spark"), COMPOUND_STRING("Catch a shiny Pokémon."), ACH_TIER_GOLD, ACH_COUNTER_SHINY_CAPTURES, 1u, NULL},
    {ACH_DEXNAV_DEVOTEE, COMPOUND_STRING("DexNav Devotee"), COMPOUND_STRING("Scan 100 Pokémon with DexNav."), ACH_TIER_SILVER, ACH_COUNTER_DEXNAV_SCANNED, 100u, Pred_ACH_DEXNAV_DEVOTEE},
    {ACH_CHAIN_REACTION, COMPOUND_STRING("Chain Reaction"), COMPOUND_STRING("Reach a DexNav chain of 50."), ACH_TIER_GOLD, ACH_COUNTER_DEXNAV_CHAIN, 50u, Pred_ACH_CHAIN_REACTION},
    {ACH_LUCKY_EGG, COMPOUND_STRING("Lucky Egg"), COMPOUND_STRING("Catch a Chansey."), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_LUCKY_EGG},
    {ACH_DAYCARE_EGG_1, COMPOUND_STRING("New Life"), COMPOUND_STRING("Receive an Egg from the Day Care."), ACH_TIER_BRONZE, ACH_COUNTER_DAYCARE_EGGS, 1u, NULL},
    {ACH_DAYCARE_EGGS_30, COMPOUND_STRING("Day Care Regular"), COMPOUND_STRING("Receive 30 Day Care Eggs."), ACH_TIER_GOLD, ACH_COUNTER_DAYCARE_EGGS, 30u, NULL},
    {ACH_HATCH_EGGS_30, COMPOUND_STRING("Shell Breaker"), COMPOUND_STRING("Hatch 30 Eggs."), ACH_TIER_GOLD, ACH_COUNTER_HATCHED_EGGS, 30u, NULL},
    {ACH_TM_1, COMPOUND_STRING("TM Student"), COMPOUND_STRING("Collect your first TM."), ACH_TIER_BRONZE, ACH_COUNTER_TMS_COLLECTED, 1u, NULL},
    {ACH_TM_10, COMPOUND_STRING("TM Seeker"), COMPOUND_STRING("Collect 10 TMs."), ACH_TIER_SILVER, ACH_COUNTER_TMS_COLLECTED, 10u, NULL},
    {ACH_TM_25, COMPOUND_STRING("TM Expert"), COMPOUND_STRING("Collect 25 TMs."), ACH_TIER_GOLD, ACH_COUNTER_TMS_COLLECTED, 25u, NULL},
    {ACH_TM_50, COMPOUND_STRING("TM Master"), COMPOUND_STRING("Collect all 50 TMs."), ACH_TIER_PLATINUM, ACH_COUNTER_TMS_COLLECTED, 50u, NULL},
    {ACH_DEX_150, COMPOUND_STRING("Field Researcher"), COMPOUND_STRING("Register 150 caught Pokémon in the\nPokédex."), ACH_TIER_SILVER, ACH_COUNTER_POKEDEX_CAUGHT, 150u, NULL},
    {ACH_DEX_250, COMPOUND_STRING("Dex Specialist"), COMPOUND_STRING("Register 250 caught Pokémon in the\nPokédex."), ACH_TIER_GOLD, ACH_COUNTER_POKEDEX_CAUGHT, 250u, NULL},
    {ACH_KANTO_NATIVE, COMPOUND_STRING("Kanto Native"), COMPOUND_STRING("Catch a wild Pokémon from Kanto."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_KANTO_NATIVE},
    {ACH_JOHTO_NATIVE, COMPOUND_STRING("Johto Native"), COMPOUND_STRING("Catch a wild Pokémon from Johto."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_JOHTO_NATIVE},
    {ACH_HOENN_NATIVE, COMPOUND_STRING("Hoenn Native"), COMPOUND_STRING("Catch a wild Pokémon from Hoenn."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_HOENN_NATIVE},
    {ACH_PLANT_BERRIES_10, COMPOUND_STRING("Green Thumb"), COMPOUND_STRING("Plant 10 Berries."), ACH_TIER_BRONZE, ACH_COUNTER_PLANTED_BERRIES, 10u, NULL},
    {ACH_GAINING_POWER, COMPOUND_STRING("Gaining Power"), COMPOUND_STRING("Evolve 25 Pokémon."), ACH_TIER_SILVER, ACH_COUNTER_EVOLVED_POKEMON, 25u, NULL},
    {ACH_PEAK_OF_POWER, COMPOUND_STRING("Peak of Power"), COMPOUND_STRING("Raise a Pokémon to Lv. 100."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_PEAK_OF_POWER},
    {ACH_MILLIONAIRE, COMPOUND_STRING("Millionaire"), COMPOUND_STRING("Earn 1,000,000 in total."), ACH_TIER_GOLD, ACH_COUNTER_MONEY_EARNED, 1000000u, NULL},
    {ACH_SPENDTHRIFT, COMPOUND_STRING("Spendthrift"), COMPOUND_STRING("Spend 1,000,000 in total."), ACH_TIER_GOLD, ACH_COUNTER_MONEY_SPENT, 1000000u, NULL},
    {ACH_CONTEST_STAR, COMPOUND_STRING("Contest Star"), COMPOUND_STRING("Win 10 Pokémon Contests."), ACH_TIER_GOLD, ACH_COUNTER_CONTEST_WINS, 10u, NULL},
    {ACH_JUMP_FOR_JOY, COMPOUND_STRING("Jump for Joy"), COMPOUND_STRING("Play Pokémon Jump at the Mossdeep\nGame Corner."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_JUMP_FOR_JOY},
    {ACH_BERRY_PICKER, COMPOUND_STRING("Berry Picker"), COMPOUND_STRING("Play Dodrio Berry Picking at the\nMossdeep Game Corner."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_BERRY_PICKER},
    {ACH_CRUSHING_IT, COMPOUND_STRING("Crushing It"), COMPOUND_STRING("Play Berry Crush at the Mossdeep\nGame Corner."), ACH_TIER_BRONZE, ACH_COUNTER_NONE, 0, Pred_ACH_CRUSHING_IT},
    {ACH_MASTER_ANGLER, COMPOUND_STRING("Master Angler"), COMPOUND_STRING("Encounter 50 Pokémon while fishing."), ACH_TIER_SILVER, ACH_COUNTER_FISHING_ENCOUNTERS, 50u, NULL},
    {ACH_GOTTA_CATCH_EM_ALL, COMPOUND_STRING("Gotta Catch 'Em All"), COMPOUND_STRING("Catch all 386 Pokémon."), ACH_TIER_PLATINUM, ACH_COUNTER_POKEDEX_CAUGHT, 386u, NULL},
    {ACH_OEUVRE_D_ART, COMPOUND_STRING("Oeuvre D'Art"), COMPOUND_STRING("Fill the Lilycove Museum's new\nexposition with paintings."), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_OEUVRE_D_ART},
    {ACH_BATTLE_CONNOISSEUR, COMPOUND_STRING("Battle Connoisseur"), COMPOUND_STRING("Earn 100 Battle Points in total."), ACH_TIER_SILVER, ACH_COUNTER_BATTLE_POINTS_EARNED, 100u, NULL},
    {ACH_BATTLE_TOWER_25, COMPOUND_STRING("Tower Challenger"), COMPOUND_STRING("Win 25 Battle Tower battles in total."), ACH_TIER_SILVER, ACH_COUNTER_BATTLE_TOWER_WINS, 25u, NULL},
    {ACH_BATTLE_TOWER_50, COMPOUND_STRING("Tower Expert"), COMPOUND_STRING("Win 50 Battle Tower battles in total."), ACH_TIER_GOLD, ACH_COUNTER_BATTLE_TOWER_WINS, 50u, NULL},
    {ACH_BATTLE_TOWER_100, COMPOUND_STRING("Tower Master"), COMPOUND_STRING("Win 100 Battle Tower battles in total."), ACH_TIER_PLATINUM, ACH_COUNTER_BATTLE_TOWER_WINS, 100u, NULL},
    {ACH_BATTLE_FACTORY_25, COMPOUND_STRING("Factory Challenger"), COMPOUND_STRING("Win 25 Battle Factory battles in\ntotal."), ACH_TIER_SILVER, ACH_COUNTER_BATTLE_FACTORY_WINS, 25u, NULL},
    {ACH_BATTLE_FACTORY_50, COMPOUND_STRING("Factory Expert"), COMPOUND_STRING("Win 50 Battle Factory battles in\ntotal."), ACH_TIER_GOLD, ACH_COUNTER_BATTLE_FACTORY_WINS, 50u, NULL},
    {ACH_BATTLE_FACTORY_100, COMPOUND_STRING("Factory Master"), COMPOUND_STRING("Win 100 Battle Factory battles in\ntotal."), ACH_TIER_PLATINUM, ACH_COUNTER_BATTLE_FACTORY_WINS, 100u, NULL},
    {ACH_BATTLE_PYRAMID_3, COMPOUND_STRING("Pyramid Explorer"), COMPOUND_STRING("Clear 3 Battle Pyramid rounds."), ACH_TIER_SILVER, ACH_COUNTER_BATTLE_PYRAMID_ROUNDS, 3u, NULL},
    {ACH_BATTLE_PYRAMID_6, COMPOUND_STRING("Pyramid Expert"), COMPOUND_STRING("Clear 6 Battle Pyramid rounds."), ACH_TIER_GOLD, ACH_COUNTER_BATTLE_PYRAMID_ROUNDS, 6u, NULL},
    {ACH_BATTLE_PYRAMID_10, COMPOUND_STRING("Pyramid Master"), COMPOUND_STRING("Clear 10 Battle Pyramid rounds."), ACH_TIER_PLATINUM, ACH_COUNTER_BATTLE_PYRAMID_ROUNDS, 10u, NULL},
    {ACH_HILL_CHALLENGER, COMPOUND_STRING("Hill Challenger"), COMPOUND_STRING("Explore 25 different Battle Hill\nlayouts."), ACH_TIER_SILVER, ACH_COUNTER_HILL_LAYOUTS, 25u, Pred_ACH_HILL_CHALLENGER},
    {ACH_HILL_EXPERT, COMPOUND_STRING("Hill Expert"), COMPOUND_STRING("Explore 50 different Battle Hill\nlayouts."), ACH_TIER_GOLD, ACH_COUNTER_HILL_LAYOUTS, 50u, Pred_ACH_HILL_EXPERT},
    {ACH_HILL_MASTER, COMPOUND_STRING("Hill Master"), COMPOUND_STRING("Visit all 68 Battle Hill layouts."), ACH_TIER_PLATINUM, ACH_COUNTER_HILL_LAYOUTS, 68u, Pred_ACH_HILL_MASTER},
    {ACH_BREAKING_NEWS, COMPOUND_STRING("Breaking News!"), COMPOUND_STRING("Defeat Reporters Gabby & Ty at their\nstrongest"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_BREAKING_NEWS},
    {ACH_CAT_EXCHANGE_PROGRAM, COMPOUND_STRING("Cat Exchange Program"), COMPOUND_STRING("Trade a Skitty for a Meowth at the\nBattle Frontier"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_CAT_EXCHANGE_PROGRAM},
    {ACH_IT_MOVED, COMPOUND_STRING("It Moved!"), COMPOUND_STRING("Catch the weird tree at the Battle\nFrontier"), ACH_TIER_SILVER, ACH_COUNTER_NONE, 0, Pred_ACH_IT_MOVED},
    {ACH_TEST_OF_ABILITY, COMPOUND_STRING("Test of Ability"), COMPOUND_STRING("Defeat Salon Maiden Anabel to earn the\nSilver Ability Symbol"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TEST_OF_ABILITY},
    {ACH_ULTIMATE_TEST_OF_ABILITY, COMPOUND_STRING("Ultimate Ability"), COMPOUND_STRING("Rematch and defeat Salon Maiden Anabel\nto earn the Gold Ability Symbol"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_TEST_OF_ABILITY},
    {ACH_TEST_OF_TACTICS, COMPOUND_STRING("Test of Tactics"), COMPOUND_STRING("Defeat Dome Superstar Tucker to earn\nthe Silver Tactics Symbol"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TEST_OF_TACTICS},
    {ACH_ULTIMATE_TEST_OF_TACTICS, COMPOUND_STRING("Ultimate Tactics"), COMPOUND_STRING("Rematch and defeat Dome Ace Tucker to\nearn the Gold Tactics Symbol"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_TEST_OF_TACTICS},
    {ACH_TEST_OF_SPIRIT, COMPOUND_STRING("Test of Spirit"), COMPOUND_STRING("Defeat Palace Maven Spenser to earn\nthe Silver Spirits Symbol"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TEST_OF_SPIRIT},
    {ACH_ULTIMATE_TEST_OF_SPIRIT, COMPOUND_STRING("Ultimate Spirit"), COMPOUND_STRING("Rematch and defeat Spenser to earn the\nGold Spirits Symbol."), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_TEST_OF_SPIRIT},
    {ACH_TEST_OF_GUTS, COMPOUND_STRING("Test of Guts"), COMPOUND_STRING("Defeat Arena Tycoon Greta to earn the\nSilver Guts Symbol"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TEST_OF_GUTS},
    {ACH_ULTIMATE_TEST_OF_GUTS, COMPOUND_STRING("Ultimate Guts"), COMPOUND_STRING("Rematch and defeat Arena Tycoon Greta\nto earn the Gold Guts Symbol"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_TEST_OF_GUTS},
    {ACH_TEST_OF_KNOWLEDGE, COMPOUND_STRING("Test of Knowledge"), COMPOUND_STRING("Defeat Factory Head Noland to earn the\nSilver Knowledge Symbol"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TEST_OF_KNOWLEDGE},
    {ACH_ULTIMATE_TEST_OF_KNOWLEDGE, COMPOUND_STRING("Ultimate Knowledge"), COMPOUND_STRING("Rematch and defeat Factory Head Noland\nto earn the Gold Knowledge Symbol"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_TEST_OF_KNOWLEDGE},
    {ACH_TEST_OF_LUCK, COMPOUND_STRING("Test of Luck"), COMPOUND_STRING("Defeat Pike Queen Lucy to earn the\nSilver Luck Symbol"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TEST_OF_LUCK},
    {ACH_ULTIMATE_TEST_OF_LUCK, COMPOUND_STRING("Ultimate Luck"), COMPOUND_STRING("Rematch and defeat Pike Queen Lucy to\nearn the Gold Luck Symbol"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_TEST_OF_LUCK},
    {ACH_TEST_OF_BRAVERY, COMPOUND_STRING("Test of Bravery"), COMPOUND_STRING("Defeat Pyramid King Brandon to earn\nthe Silver Brave Symbol"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TEST_OF_BRAVERY},
    {ACH_ULTIMATE_TEST_OF_BRAVERY, COMPOUND_STRING("Ultimate Bravery"), COMPOUND_STRING("Rematch and defeat Pyramid King\nBrandon to earn the Gold Brave Symbol"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_TEST_OF_BRAVERY},
    {ACH_ULTIMATE_TRAINER, COMPOUND_STRING("Ultimate Trainer"), COMPOUND_STRING("Defeat Steven Stone at the Meteor\nFalls"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_TRAINER},
    {ACH_TEST_OF_AGILITY, COMPOUND_STRING("Test of Agility"), COMPOUND_STRING("Defeat Hill Prodigy Wally to earn\nthe Silver Agility Symbol."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_TEST_OF_AGILITY},
    {ACH_ULTIMATE_AGILITY, COMPOUND_STRING("Ultimate Agility"), COMPOUND_STRING("Rematch and defeat Hill Prodigy Wally\nto earn the Gold Agility Symbol."), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_ULTIMATE_AGILITY},
    {ACH_EIGHT_SHINING_SYMBOLS, COMPOUND_STRING("Eight Shining Symbols"), COMPOUND_STRING("Solve the Artisan Cave braille wall\npuzzle."), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_EIGHT_SHINING_SYMBOLS},
    {ACH_CATCH_ARTICUNO, COMPOUND_STRING("Frozen Legend"), COMPOUND_STRING("Catch Articuno."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_ARTICUNO},
    {ACH_CATCH_ZAPDOS, COMPOUND_STRING("Storm Legend"), COMPOUND_STRING("Catch Zapdos."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_ZAPDOS},
    {ACH_CATCH_MOLTRES, COMPOUND_STRING("Flame Legend"), COMPOUND_STRING("Catch Moltres."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_MOLTRES},
    {ACH_CATCH_MEWTWO, COMPOUND_STRING("The Experiment"), COMPOUND_STRING("Catch Mewtwo."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_MEWTWO},
    {ACH_CATCH_MEW, COMPOUND_STRING("The Original"), COMPOUND_STRING("Catch Mew."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_MEW},
    {ACH_CATCH_RAIKOU, COMPOUND_STRING("Roaming Surge"), COMPOUND_STRING("Catch Raikou."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_RAIKOU},
    {ACH_CATCH_ENTEI, COMPOUND_STRING("Roaming Howl"), COMPOUND_STRING("Catch Entei."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_ENTEI},
    {ACH_CATCH_SUICUNE, COMPOUND_STRING("Roaming Gale"), COMPOUND_STRING("Catch Suicune."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_SUICUNE},
    {ACH_CATCH_LUGIA, COMPOUND_STRING("Sea Guardian"), COMPOUND_STRING("Catch Lugia."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_LUGIA},
    {ACH_CATCH_HO_OH, COMPOUND_STRING("Rainbow Guardian"), COMPOUND_STRING("Catch Ho-Oh."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_HO_OH},
    {ACH_CATCH_CELEBI, COMPOUND_STRING("Forest Guardian"), COMPOUND_STRING("Catch Celebi."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_CELEBI},
    {ACH_ROCK_SOLID_GOLEM, COMPOUND_STRING("Rock Solid Golem"), COMPOUND_STRING("Catch Regirock in the Desert Ruins"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_ROCK_SOLID_GOLEM},
    {ACH_CRYSTAL_CLEAR_GOLEM, COMPOUND_STRING("Crystal Clear Golem"), COMPOUND_STRING("Catch Regice in the Island Cave"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CRYSTAL_CLEAR_GOLEM},
    {ACH_ADVANCED_ALLOY_GOLEM, COMPOUND_STRING("Advanced Alloy Golem"), COMPOUND_STRING("Catch Registeel in the Ancient Tomb"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_ADVANCED_ALLOY_GOLEM},
    {ACH_FLYING_THROUGH_THE_EONS, COMPOUND_STRING("Flying Through the Eons"), COMPOUND_STRING("Catch either Latias or Latios"), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_FLYING_THROUGH_THE_EONS},
    {ACH_ENDLESS_SEA_BASIN, COMPOUND_STRING("Endless Sea Basin"), COMPOUND_STRING("Catch Kyogre in Marine Cave"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_ENDLESS_SEA_BASIN},
    {ACH_CONTINENTAL_DROUGHT, COMPOUND_STRING("Continental Drought"), COMPOUND_STRING("Catch Groudon in Terra Cave"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CONTINENTAL_DROUGHT},
    {ACH_SKY_HIGH_PEACEMAKER, COMPOUND_STRING("Sky-High Peacemaker"), COMPOUND_STRING("Catch Rayquaza at the top of the Sky\nPillar"), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_SKY_HIGH_PEACEMAKER},
    {ACH_OBTAIN_JIRACHI, COMPOUND_STRING("Wish on a Star"), COMPOUND_STRING("Obtain Jirachi."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_OBTAIN_JIRACHI},
    {ACH_CATCH_DEOXYS, COMPOUND_STRING("Sky-Splitting Visitor"), COMPOUND_STRING("Catch Deoxys."), ACH_TIER_GOLD, ACH_COUNTER_NONE, 0, Pred_ACH_CATCH_DEOXYS},
    {ACH_MASTER_OF_HOENN, COMPOUND_STRING("Master of Hoenn"), COMPOUND_STRING("Earn every other trophy."), ACH_TIER_PLATINUM, ACH_COUNTER_NONE, 0, Pred_ACH_MASTER_OF_HOENN},
};

STATIC_ASSERT(ARRAY_COUNT(sAchievements) == ACH_COUNT, AchievementTableMatchesIdCount);
STATIC_ASSERT(ACH_ID_COUNT <= ACHIEVEMENTS_MAX, AchievementIdsWithinSaveBitmap);

static const u8 *const sTierLabels[] =
{
    [ACH_TIER_BRONZE] = COMPOUND_STRING("POKE BALL"),
    [ACH_TIER_SILVER] = COMPOUND_STRING("GREAT BALL"),
    [ACH_TIER_GOLD] = COMPOUND_STRING("ULTRA BALL"),
    [ACH_TIER_PLATINUM] = COMPOUND_STRING("MASTER BALL"),
};

static const u16 sTierBallItems[] =
{
    [ACH_TIER_BRONZE] = ITEM_POKE_BALL,
    [ACH_TIER_SILVER] = ITEM_GREAT_BALL,
    [ACH_TIER_GOLD] = ITEM_ULTRA_BALL,
    [ACH_TIER_PLATINUM] = ITEM_MASTER_BALL,
};

static bool32 Pred_ACH_ZIGZAGONE(void)
{
    return !FlagGet(FLAG_HIDE_ROUTE_101_BOY);
}

static bool32 Pred_ACH_LOYALTY_PROGRAM(void)
{
    return FlagGet(FLAG_RECEIVED_POTION_OLDALE);
}

static bool32 Pred_ACH_LET_S_HAVE_A_QUICK_BATTLE(void)
{
    return HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_103_MUDKIP) || HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_103_TREECKO) || HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_103_TORCHIC) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_103_MUDKIP) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_103_TREECKO) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_103_TORCHIC);
}

static bool32 Pred_ACH_LITTLE_BROTHER(void)
{
    return FlagGet(FLAG_HIDE_PETALBURG_GYM_WALLY);
}

static bool32 Pred_ACH_WOODY_RUMBLE(void)
{
    return HasTrainerBeenFought(TRAINER_GRUNT_PETALBURG_WOODS);
}

static bool32 Pred_ACH_GARDENING_PRO(void)
{
    return FlagGet(FLAG_RECEIVED_WAILMER_PAIL);
}

static bool32 Pred_ACH_GOOD_STUDENT(void)
{
    return FlagGet(FLAG_RECEIVED_QUICK_CLAW);
}

static bool32 Pred_ACH_EVEN_THE_MIGHTIEST_OAK(void)
{
    return FlagGet(FLAG_RUSTBORO_NPC_TRADE_COMPLETED);
}

static bool32 Pred_ACH_ROCKIN_WHIZ(void)
{
    return FlagGet(FLAG_BADGE01_GET);
}

static bool32 Pred_ACH_AMAZING_TECH_IN_THE_PALM_OF_YOUR_HAND(void)
{
    return FlagGet(FLAG_SYS_POKENAV_GET);
}

static bool32 Pred_ACH_HOW_ABOUT_A_LITTLE_BATTLE(void)
{
    return HasTrainerBeenFought(TRAINER_BRENDAN_RUSTBORO_TREECKO) || HasTrainerBeenFought(TRAINER_BRENDAN_RUSTBORO_TORCHIC) || HasTrainerBeenFought(TRAINER_BRENDAN_RUSTBORO_MUDKIP) || HasTrainerBeenFought(TRAINER_MAY_RUSTBORO_MUDKIP) || HasTrainerBeenFought(TRAINER_MAY_RUSTBORO_TREECKO) || HasTrainerBeenFought(TRAINER_MAY_RUSTBORO_TORCHIC);
}

static bool32 Pred_ACH_EVERYONE_KNOWS(void)
{
    return FlagGet(FLAG_SYS_CHANGED_DEWFORD_TREND);
}

static bool32 Pred_ACH_FISHING_TRAINEE(void)
{
    return FlagGet(FLAG_RECEIVED_OLD_ROD);
}

static bool32 Pred_ACH_THE_BIG_HIT(void)
{
    return FlagGet(FLAG_BADGE02_GET);
}

static bool32 Pred_ACH_ROCKY_COURIER(void)
{
    return FlagGet(FLAG_DELIVERED_STEVEN_LETTER);
}

static bool32 Pred_ACH_DEVON_DELIVERY(void)
{
    return FlagGet(FLAG_RECEIVED_EXP_SHARE);
}

static bool32 Pred_ACH_DRINKS_ON_THE_HOUSE(void)
{
    return FlagGet(FLAG_RECEIVED_6_SODA_POP);
}

static bool32 Pred_ACH_CRUSH_THOSE_BERRIES(void)
{
    return FlagGet(FLAG_RECEIVED_POWDER_JAR);
}

static bool32 Pred_ACH_FRIENDSHIP_IS_AMAZING(void)
{
    return FlagGet(FLAG_RECEIVED_SOOTHE_BELL);
}

static bool32 Pred_ACH_FIGHT_AT_THE_MUSEUM(void)
{
    return FlagGet(FLAG_HIDE_SLATEPORT_CITY_OCEANIC_MUSEUM_AQUA_GRUNTS);
}

static bool32 Pred_ACH_LONG_TIME_NO_SEE(void)
{
    return HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_110_MUDKIP) || HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_110_TREECKO) || HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_110_TORCHIC) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_110_MUDKIP) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_110_TREECKO) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_110_TORCHIC);
}

static bool32 Pred_ACH_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL_RYDEL(void)
{
    return FlagGet(FLAG_RECEIVED_BIKE);
}

static bool32 Pred_ACH_AW_DANG_IT(void)
{
    return FlagGet(FLAG_RECEIVED_COIN_CASE);
}

static bool32 Pred_ACH_STILL_A_NOVICE(void)
{
    return FlagGet(FLAG_DEFEATED_WALLY_MAUVILLE);
}

static bool32 Pred_ACH_SWELL_SHOCK(void)
{
    return FlagGet(FLAG_BADGE03_GET);
}

static bool32 Pred_ACH_DIDN_T_SEE_IT_COMING(void)
{
    return FlagGet(FLAG_HIDE_ROUTE_116_DROPPED_GLASSES_MAN);
}

static bool32 Pred_ACH_WHOLE_WINSTRATE_WON(void)
{
    return FlagGet(FLAG_RECEIVED_MACHO_BRACE);
}

static bool32 Pred_ACH_LOTAD_TOWER(void)
{
    return FlagGet(FLAG_RECEIVED_DOLL_LANETTE);
}

static bool32 Pred_ACH_FREE_FALLING(void)
{
    return FlagGet(FLAG_MET_ARCHIE_METEOR_FALLS);
}

static bool32 Pred_ACH_GEOTHERMAL_POWER(void)
{
    return FlagGet(FLAG_DEFEATED_EVIL_TEAM_MT_CHIMNEY);
}

static bool32 Pred_ACH_I_FOUND_THIS_ROCK_AND_THOUGHT_ABOUT_YOU(void)
{
    return FlagGet(FLAG_RECEIVED_TM_RETURN);
}

static bool32 Pred_ACH_AMOONGUSS_WOULD_DEBUT_6_YEARS_LATER(void)
{
    return HasTrainerBeenFought(TRAINER_GRUNT_JAGGED_PASS);
}

static bool32 Pred_ACH_WHY_NOT(void)
{
    return FlagGet(FLAG_RECEIVED_LAVARIDGE_EGG);
}

static bool32 Pred_ACH_PASSION_BURN(void)
{
    return FlagGet(FLAG_BADGE04_GET);
}

static bool32 Pred_ACH_RELIABLE_ONE(void)
{
    return FlagGet(FLAG_BADGE05_GET);
}

static bool32 Pred_ACH_GROWING_STRONGER_EVERY_DAY(void)
{
    return FlagGet(FLAG_RECEIVED_AMULET_COIN);
}

static bool32 Pred_ACH_NEW_MAUVILLE_MAINTENANCE(void)
{
    return FlagGet(FLAG_GOT_TM_THUNDERBOLT_FROM_WATTSON);
}

static bool32 Pred_ACH_FISHING_ENTHUSIAST(void)
{
    return FlagGet(FLAG_RECEIVED_GOOD_ROD);
}

static bool32 Pred_ACH_ONE_TILE_AWAY_FROM_BEAUTY(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_FEEBAS);
}

static bool32 Pred_ACH_METEOROLOGICAL_INTEREST(void)
{
    return FlagGet(FLAG_RECEIVED_CASTFORM);
}

static bool32 Pred_ACH_HOW_MUCH_STRONGER_HAVE_YOU_GOTTEN(void)
{
    return HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_119_MUDKIP) || HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_119_TREECKO) || HasTrainerBeenFought(TRAINER_BRENDAN_ROUTE_119_TORCHIC) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_119_MUDKIP) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_119_TREECKO) || HasTrainerBeenFought(TRAINER_MAY_ROUTE_119_TORCHIC);
}

static bool32 Pred_ACH_POSITIVELY_CHARGED(void)
{
    return FlagGet(FLAG_FORTREE_NPC_TRADE_COMPLETED);
}

static bool32 Pred_ACH_RIGHT_OR_LEFT(void)
{
    return FlagGet(FLAG_RECEIVED_TM_HIDDEN_POWER);
}

static bool32 Pred_ACH_SKY_TAMER(void)
{
    return FlagGet(FLAG_BADGE06_GET);
}

static bool32 Pred_ACH_I_LL_BATTLE_WITH_YOU(void)
{
    return HasTrainerBeenFought(TRAINER_BRENDAN_LILYCOVE_MUDKIP) || HasTrainerBeenFought(TRAINER_BRENDAN_LILYCOVE_TREECKO) || HasTrainerBeenFought(TRAINER_BRENDAN_LILYCOVE_TORCHIC) || HasTrainerBeenFought(TRAINER_MAY_LILYCOVE_MUDKIP) || HasTrainerBeenFought(TRAINER_MAY_LILYCOVE_TREECKO) || HasTrainerBeenFought(TRAINER_MAY_LILYCOVE_TORCHIC);
}

static bool32 Pred_ACH_ORBS_OF_POWER(void)
{
    return FlagGet(FLAG_RECEIVED_RED_OR_BLUE_ORB);
}

static bool32 Pred_ACH_EXPANDING_THE_EARTH(void)
{
    return FlagGet(FLAG_HIDE_MAGMA_HIDEOUT_GRUNTS);
}

static bool32 Pred_ACH_EXPANDING_THE_SEAS(void)
{
    return FlagGet(FLAG_TEAM_AQUA_ESCAPED_IN_SUBMARINE);
}

static bool32 Pred_ACH_FISHING_MASTER(void)
{
    return FlagGet(FLAG_RECEIVED_SUPER_ROD);
}

static bool32 Pred_ACH_WINGULL_POSTAL_SERVICE(void)
{
    return FlagGet(FLAG_RECEIVED_MENTAL_HERB);
}

static bool32 Pred_ACH_MYSTIC_DUO(void)
{
    return FlagGet(FLAG_BADGE07_GET);
}

static bool32 Pred_ACH_THE_PLANET_FROM_ABOVE(void)
{
    return FlagGet(FLAG_DEFEATED_MAGMA_SPACE_CENTER);
}

static bool32 Pred_ACH_SUBMARINE_SHOWDOWN(void)
{
    return FlagGet(FLAG_HIDE_SEAFLOOR_CAVERN_AQUA_GRUNTS);
}

static bool32 Pred_ACH_OZONE_PEACEKEEPER(void)
{
    return FlagGet(FLAG_HIDE_SOOTOPOLIS_CITY_KYOGRE);
}

static bool32 Pred_ACH_SALVAGING_MISSION(void)
{
    return FlagGet(FLAG_EXCHANGED_SCANNER);
}

static bool32 Pred_ACH_DANDY_CHARM(void)
{
    return FlagGet(FLAG_BADGE08_GET);
}

static bool32 Pred_ACH_DRAGON_CHARITY(void)
{
    return FlagGet(FLAG_PACIFIDLOG_NPC_TRADE_COMPLETED);
}

static bool32 Pred_ACH_UN_UN_UN(void)
{
    return FlagGet(FLAG_REGI_DOORS_OPENED);
}

static bool32 Pred_ACH_ZERO_TO_HERO(void)
{
    return FlagGet(FLAG_DEFEATED_WALLY_VICTORY_ROAD);
}

static bool32 Pred_ACH_LEAGUE_CHAMPION(void)
{
    return FlagGet(FLAG_SYS_GAME_CLEAR) || GetGameStat(GAME_STAT_ENTERED_HOF) > 0;
}

static bool32 Pred_ACH_INTRODUCTION_TO_MINERALOGY(void)
{
    return FlagGet(FLAG_RECEIVED_BELDUM);
}

static bool32 Pred_ACH_ROCK_SOLID_TRAINER(void)
{
    return FlagGet(FLAG_DEFEATED_BROCK);
}

static bool32 Pred_ACH_TOMBOYISH_MERMAID(void)
{
    return FlagGet(FLAG_DEFEATED_MISTY);
}

static bool32 Pred_ACH_LIGHTNING_AMERICAN(void)
{
    return FlagGet(FLAG_DEFEATED_SURGE);
}

static bool32 Pred_ACH_NATURE_LOVING_PRINCESS(void)
{
    return FlagGet(FLAG_DEFEATED_ERIKA);
}

static bool32 Pred_ACH_POISONOUS_NINJA_MASTER(void)
{
    return FlagGet(FLAG_DEFEATED_KOGA);
}

static bool32 Pred_ACH_RESORT_GORGEOUS(void)
{
    return FlagGet(FLAG_RECEIVED_SELPHY_EGG);
}

static bool32 Pred_ACH_PSYCHIC_MISTRESS(void)
{
    return FlagGet(FLAG_DEFEATED_SABRINA);
}

static bool32 Pred_ACH_HOTHEADED_QUIZ_MASTER(void)
{
    return FlagGet(FLAG_DEFEATED_BLAINE);
}

static bool32 Pred_ACH_SELF_PROCLAIMED_STRONGEST(void)
{
    return FlagGet(FLAG_DEFEATED_GIOVANNI);
}

static bool32 Pred_ACH_LUCKY_EGG(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_CHANSEY);
}

static bool32 Pred_ACH_KANTO_NATIVE(void)
{
    return Achievement_PredicateNativeRange(1, 151);
}

static bool32 Pred_ACH_JOHTO_NATIVE(void)
{
    return Achievement_PredicateNativeRange(152, 251);
}

static bool32 Pred_ACH_HOENN_NATIVE(void)
{
    return Achievement_PredicateNativeRange(252, 386);
}

static bool32 Pred_ACH_PEAK_OF_POWER(void)
{
    u8 boxId;
    u8 boxPosition;
    u16 i;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES_OR_EGG) != SPECIES_NONE
         && GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES_OR_EGG) != SPECIES_EGG
         && GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_LEVEL) >= MAX_LEVEL)
            return TRUE;
    }

    if (gPokemonStoragePtr == NULL)
        return FALSE;

    for (boxId = 0; boxId < TOTAL_BOXES_COUNT; boxId++)
    {
        for (boxPosition = 0; boxPosition < IN_BOX_COUNT; boxPosition++)
        {
            if (GetBoxMonDataAt(boxId, boxPosition, MON_DATA_SPECIES_OR_EGG) != SPECIES_NONE
             && GetBoxMonDataAt(boxId, boxPosition, MON_DATA_SPECIES_OR_EGG) != SPECIES_EGG
             && GetBoxMonDataAt(boxId, boxPosition, MON_DATA_LEVEL) >= MAX_LEVEL)
                return TRUE;
        }
    }

    return FALSE;
}

static bool32 Pred_ACH_OEUVRE_D_ART(void)
{
    return FlagGet(FLAG_RECEIVED_GLASS_ORNAMENT);
}

static bool32 Pred_ACH_BREAKING_NEWS(void)
{
    return HasTrainerBeenFought(TRAINER_GABBY_AND_TY_6);
}

static bool32 Pred_ACH_CAT_EXCHANGE_PROGRAM(void)
{
    return FlagGet(FLAG_BATTLE_FRONTIER_TRADE_DONE);
}

static bool32 Pred_ACH_IT_MOVED(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_SUDOWOODO);
}

static bool32 Pred_ACH_TEST_OF_ABILITY(void)
{
    return FlagGet(FLAG_SYS_TOWER_SILVER);
}

static bool32 Pred_ACH_ULTIMATE_TEST_OF_ABILITY(void)
{
    return FlagGet(FLAG_SYS_TOWER_GOLD);
}

static bool32 Pred_ACH_TEST_OF_TACTICS(void)
{
    return FlagGet(FLAG_SYS_DOME_SILVER);
}

static bool32 Pred_ACH_ULTIMATE_TEST_OF_TACTICS(void)
{
    return FlagGet(FLAG_SYS_DOME_GOLD);
}

static bool32 Pred_ACH_TEST_OF_SPIRIT(void)
{
    return FlagGet(FLAG_SYS_PALACE_SILVER);
}

static bool32 Pred_ACH_ULTIMATE_TEST_OF_SPIRIT(void)
{
    return FlagGet(FLAG_SYS_PALACE_GOLD);
}

static bool32 Pred_ACH_TEST_OF_GUTS(void)
{
    return FlagGet(FLAG_SYS_ARENA_SILVER);
}

static bool32 Pred_ACH_ULTIMATE_TEST_OF_GUTS(void)
{
    return FlagGet(FLAG_SYS_ARENA_GOLD);
}

static bool32 Pred_ACH_TEST_OF_KNOWLEDGE(void)
{
    return FlagGet(FLAG_SYS_FACTORY_SILVER);
}

static bool32 Pred_ACH_ULTIMATE_TEST_OF_KNOWLEDGE(void)
{
    return FlagGet(FLAG_SYS_FACTORY_GOLD);
}

static bool32 Pred_ACH_TEST_OF_LUCK(void)
{
    return FlagGet(FLAG_SYS_PIKE_SILVER);
}

static bool32 Pred_ACH_ULTIMATE_TEST_OF_LUCK(void)
{
    return FlagGet(FLAG_SYS_PIKE_GOLD);
}

static bool32 Pred_ACH_TEST_OF_BRAVERY(void)
{
    return FlagGet(FLAG_SYS_PYRAMID_SILVER);
}

static bool32 Pred_ACH_ULTIMATE_TEST_OF_BRAVERY(void)
{
    return FlagGet(FLAG_SYS_PYRAMID_GOLD);
}

static bool32 Pred_ACH_ULTIMATE_TRAINER(void)
{
    return FlagGet(FLAG_DEFEATED_METEOR_FALLS_STEVEN);
}

static bool32 Pred_ACH_CATCH_ARTICUNO(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_ARTICUNO);
}

static bool32 Pred_ACH_CATCH_ZAPDOS(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_ZAPDOS);
}

static bool32 Pred_ACH_CATCH_MOLTRES(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_MOLTRES);
}

static bool32 Pred_ACH_CATCH_MEWTWO(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_MEWTWO);
}

static bool32 Pred_ACH_CATCH_MEW(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_MEW);
}

static bool32 Pred_ACH_CATCH_RAIKOU(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_RAIKOU);
}

static bool32 Pred_ACH_CATCH_ENTEI(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_ENTEI);
}

static bool32 Pred_ACH_CATCH_SUICUNE(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_SUICUNE);
}

static bool32 Pred_ACH_CATCH_LUGIA(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_LUGIA);
}

static bool32 Pred_ACH_CATCH_HO_OH(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_HO_OH);
}

static bool32 Pred_ACH_CATCH_CELEBI(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_CELEBI);
}

static bool32 Pred_ACH_ROCK_SOLID_GOLEM(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_REGIROCK);
}

static bool32 Pred_ACH_CRYSTAL_CLEAR_GOLEM(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_REGICE);
}

static bool32 Pred_ACH_ADVANCED_ALLOY_GOLEM(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_REGISTEEL);
}

static bool32 Pred_ACH_FLYING_THROUGH_THE_EONS(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_LATIAS) || Achievement_PredicateCaughtSpecies(SPECIES_LATIOS);
}

static bool32 Pred_ACH_ENDLESS_SEA_BASIN(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_KYOGRE);
}

static bool32 Pred_ACH_CONTINENTAL_DROUGHT(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_GROUDON);
}

static bool32 Pred_ACH_SKY_HIGH_PEACEMAKER(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_RAYQUAZA);
}

static bool32 Pred_ACH_OBTAIN_JIRACHI(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_JIRACHI);
}

static bool32 Pred_ACH_CATCH_DEOXYS(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_DEOXYS);
}

static bool32 Pred_ACH_MASTER_OF_HOENN(void)
{
    u16 i;

    for (i = 0; i < ARRAY_COUNT(sAchievements); i++)
    {
        enum AchievementId id = sAchievements[i].id;

        if (id != ACH_MASTER_OF_HOENN && !Achievement_IsUnlocked(id))
            return FALSE;
    }
    return TRUE;
}

static bool32 Pred_ACH_TEST_OF_AGILITY(void)
{
    return FlagGet(FLAG_SYS_HILL_SILVER);
}

static bool32 Pred_ACH_ULTIMATE_AGILITY(void)
{
    return FlagGet(FLAG_SYS_HILL_GOLD);
}

static bool32 Pred_ACH_HILL_CHALLENGER(void)
{
    return TrainerHill_CountVisitedLayouts() >= 25;
}

static bool32 Pred_ACH_HILL_EXPERT(void)
{
    return TrainerHill_CountVisitedLayouts() >= 50;
}

static bool32 Pred_ACH_HILL_MASTER(void)
{
    return TrainerHill_CountVisitedLayouts() >= NUM_TRAINER_HILL_LAYOUTS;
}

static bool32 Pred_ACH_EIGHT_SHINING_SYMBOLS(void)
{
    return FlagGet(FLAG_SYS_ARTISAN_CAVE_PUZZLE_COMPLETED);
}

static bool32 Pred_ACH_SEVII_EXPLORER(void)
{
    return FlagGet(FLAG_VISITED_ONE_ISLAND)
        && FlagGet(FLAG_VISITED_TWO_ISLAND)
        && FlagGet(FLAG_VISITED_THREE_ISLAND)
        && FlagGet(FLAG_VISITED_FOUR_ISLAND)
        && FlagGet(FLAG_VISITED_FIVE_ISLAND)
        && FlagGet(FLAG_VISITED_SIX_ISLAND)
        && FlagGet(FLAG_VISITED_SEVEN_ISLAND);
}

static bool32 Pred_ACH_INDIGO_PLATEAU(void)
{
    return FlagGet(FLAG_VISITED_INDIGO_PLATEAU);
}

static bool32 Pred_ACH_THE_REAL_CHAMP_II(void)
{
    return FlagGet(FLAG_DEFEATED_BLUE);
}

static bool32 Pred_ACH_MAGMA_LAST_STAND(void)
{
    return FlagGet(FLAG_DEFEATED_MAXIE_SB)
        && FlagGet(FLAG_DEFEATED_TABITHA_SB)
        && FlagGet(FLAG_DEFEATED_COURTNEY_SB);
}

static bool32 Pred_ACH_AQUA_LAST_STAND(void)
{
    return FlagGet(FLAG_DEFEATED_ARCHIE_SB)
        && FlagGet(FLAG_DEFEATED_MATT_SB)
        && FlagGet(FLAG_DEFEATED_SHELLY_SB);
}

static bool32 Pred_ACH_GREATEST_TRAINER(void)
{
    return FlagGet(FLAG_DEFEATED_RED);
}

static bool32 Pred_ACH_LEAF_FINAL_TEST(void)
{
    return FlagGet(FLAG_DEFEATED_LEAF);
}

static bool32 Pred_ACH_JOHTO_HEROINE(void)
{
    return FlagGet(FLAG_KRIS_POSTGAME);
}

static bool32 Pred_ACH_JOHTO_CHAMPION(void)
{
    return FlagGet(FLAG_DEFEATED_RIVAL_SB);
}

static bool32 Pred_ACH_RIVAL_RETURN(void)
{
    return FlagGet(FLAG_DEFEATED_RIVAL_POSTGAME);
}

static bool32 Pred_ACH_MEET_MAKER(void)
{
    return HasTrainerBeenFought(TRAINER_DUSTY_2);
}

static bool32 Pred_ACH_EON_PROTOTYPES(void)
{
    return HasTrainerBeenFought(TRAINER_DUSTY_2)
        && HasTrainerBeenFought(TRAINER_DUSTY_3)
        && HasTrainerBeenFought(TRAINER_DUSTY_4)
        && HasTrainerBeenFought(TRAINER_DUSTY_5)
        && HasTrainerBeenFought(TRAINER_CORY_2)
        && HasTrainerBeenFought(TRAINER_CORY_3)
        && HasTrainerBeenFought(TRAINER_CORY_4)
        && HasTrainerBeenFought(TRAINER_CORY_5);
}

static bool32 Pred_ACH_TIDAL_REMATCH(void)
{
    return HasTrainerBeenFought(TRAINER_ROXANNE_5)
        && HasTrainerBeenFought(TRAINER_BRAWLY_5)
        && HasTrainerBeenFought(TRAINER_WATTSON_5)
        && HasTrainerBeenFought(TRAINER_FLANNERY_5)
        && HasTrainerBeenFought(TRAINER_NORMAN_5)
        && HasTrainerBeenFought(TRAINER_WINONA_5)
        && HasTrainerBeenFought(TRAINER_TATE_AND_LIZA_5)
        && HasTrainerBeenFought(TRAINER_JUAN_5);
}

static bool32 Pred_ACH_TIME_TRAVELER(void)
{
    return FlagGet(FLAG_ACH_TIME_CAPSULE_TRADED);
}

static bool32 Pred_ACH_SECRET_CHEF(void)
{
    return FlagGet(FLAG_ACH_SECRET_CHEF_MET);
}

static bool32 Pred_ACH_MIRAGE_ISLAND(void)
{
    return FlagGet(FLAG_WISH_CHARM_VISITED);
}

static bool32 Pred_ACH_LURE_MASTER(void)
{
    return FlagGet(FLAG_ACH_LURE_NORMAL)
        && FlagGet(FLAG_ACH_LURE_WATER)
        && FlagGet(FLAG_ACH_LURE_BUG)
        && FlagGet(FLAG_ACH_LURE_ROCK)
        && FlagGet(FLAG_ACH_LURE_SPECIAL)
        && FlagGet(FLAG_ACH_LURE_RARE);
}

static bool32 Pred_ACH_LORD_OR_RETAINER(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_OMANYTE) || Achievement_PredicateCaughtSpecies(SPECIES_KABUTO);
}

static bool32 Pred_ACH_EXTINCT_FLYING_TYPE(void)
{
    return Achievement_PredicateCaughtSpecies(SPECIES_AERODACTYL);
}

static bool32 Pred_ACH_DEXNAV_DEVOTEE(void)
{
    return GetGameStat(GAME_STAT_DEXNAV_SCANNED) >= 100;
}

static bool32 Pred_ACH_CHAIN_REACTION(void)
{
    return gSaveBlock3Ptr != NULL && gSaveBlock3Ptr->dexNavChain >= 50;
}

static bool32 Pred_ACH_JUMP_FOR_JOY(void)
{
    return gSaveBlock2Ptr->pokeJump.bestJumpScore > 0;
}

static bool32 Pred_ACH_BERRY_PICKER(void)
{
    return gSaveBlock2Ptr->berryPick.bestScore > 0;
}

static bool32 Pred_ACH_CRUSHING_IT(void)
{
    return gSaveBlock2Ptr->berryPick.berryCrush.bestPowder > 0;
}

static u32 Achievement_CountCollectedTMs(void)
{
    u32 i;
    u32 count = 0;

    for (i = 0; i < gBagPockets[POCKET_TM_HM].capacity; i++)
    {
        enum TMHMIndex index = GetItemTMHMIndex(GetBagItemId(POCKET_TM_HM, i));

        if (index > 0 && index <= NUM_TECHNICAL_MACHINES)
            count++;
    }
    return count;
}

void Achievement_EnsureSaveInitialized(void)
{
    if (gSaveBlock3Ptr == NULL)
        return;

    if (gSaveBlock3Ptr->achievements.magic != ACHIEVEMENT_SAVE_MAGIC)
    {
        memset(&gSaveBlock3Ptr->achievements, 0, sizeof(gSaveBlock3Ptr->achievements));
        gSaveBlock3Ptr->achievements.magic = ACHIEVEMENT_SAVE_MAGIC;
    }
}

static void Achievement_AddToGameStat(u8 stat, u32 amount)
{
    u32 value = GetGameStat(stat);

    if (UINT_MAX - value < amount)
        value = UINT_MAX;
    else
        value += amount;
    SetGameStat(stat, value);
}

u16 Achievement_GetCount(void)
{
    return ARRAY_COUNT(sAchievements);
}

const struct Achievement *Achievement_GetByIndex(u16 index)
{
    if (index >= ARRAY_COUNT(sAchievements))
        return NULL;
    return &sAchievements[index];
}

const struct Achievement *Achievement_GetById(enum AchievementId id)
{
    u16 i;

    for (i = 0; i < ARRAY_COUNT(sAchievements); i++)
    {
        if (sAchievements[i].id == id)
            return &sAchievements[i];
    }
    return NULL;
}

const u8 *Achievement_GetTierLabel(enum AchievementTier tier)
{
    if (tier >= ARRAY_COUNT(sTierLabels))
        return sTierLabels[ACH_TIER_BRONZE];
    return sTierLabels[tier];
}

u16 Achievement_GetTierBallItem(enum AchievementTier tier)
{
    if (tier >= ARRAY_COUNT(sTierBallItems))
        return sTierBallItems[ACH_TIER_BRONZE];
    return sTierBallItems[tier];
}

bool32 Achievement_IsUnlocked(enum AchievementId id)
{
    if ((u32)id >= ACHIEVEMENTS_MAX)
        return FALSE;
    Achievement_EnsureSaveInitialized();
    if (gSaveBlock3Ptr == NULL)
        return FALSE;
    return (gSaveBlock3Ptr->achievements.unlocked[id / 8] & (1 << (id % 8))) != 0;
}

u16 Achievement_CountUnlocked(void)
{
    u16 i, count = 0;

    Achievement_EnsureSaveInitialized();
    if (gSaveBlock3Ptr == NULL)
        return 0;
    for (i = 0; i < ARRAY_COUNT(sAchievements); i++)
    {
        enum AchievementId id = sAchievements[i].id;

        if (gSaveBlock3Ptr->achievements.unlocked[id / 8] & (1 << (id % 8)))
            count++;
    }
    return count;
}

static u32 Achievement_CountLuresUsed(void)
{
    u32 count = 0;

    if (FlagGet(FLAG_ACH_LURE_NORMAL))
        count++;
    if (FlagGet(FLAG_ACH_LURE_WATER))
        count++;
    if (FlagGet(FLAG_ACH_LURE_BUG))
        count++;
    if (FlagGet(FLAG_ACH_LURE_ROCK))
        count++;
    if (FlagGet(FLAG_ACH_LURE_SPECIAL))
        count++;
    if (FlagGet(FLAG_ACH_LURE_RARE))
        count++;
    return count;
}

static u32 Achievement_CountEonTrainers(void)
{
    u32 count = 0;

    if (HasTrainerBeenFought(TRAINER_DUSTY_2))
        count++;
    if (HasTrainerBeenFought(TRAINER_DUSTY_3))
        count++;
    if (HasTrainerBeenFought(TRAINER_DUSTY_4))
        count++;
    if (HasTrainerBeenFought(TRAINER_DUSTY_5))
        count++;
    if (HasTrainerBeenFought(TRAINER_CORY_2))
        count++;
    if (HasTrainerBeenFought(TRAINER_CORY_3))
        count++;
    if (HasTrainerBeenFought(TRAINER_CORY_4))
        count++;
    if (HasTrainerBeenFought(TRAINER_CORY_5))
        count++;
    return count;
}

static u32 Achievement_CountTidalRematches(void)
{
    u32 count = 0;

    if (HasTrainerBeenFought(TRAINER_ROXANNE_5))
        count++;
    if (HasTrainerBeenFought(TRAINER_BRAWLY_5))
        count++;
    if (HasTrainerBeenFought(TRAINER_WATTSON_5))
        count++;
    if (HasTrainerBeenFought(TRAINER_FLANNERY_5))
        count++;
    if (HasTrainerBeenFought(TRAINER_NORMAN_5))
        count++;
    if (HasTrainerBeenFought(TRAINER_WINONA_5))
        count++;
    if (HasTrainerBeenFought(TRAINER_TATE_AND_LIZA_5))
        count++;
    if (HasTrainerBeenFought(TRAINER_JUAN_5))
        count++;
    return count;
}

static u32 Achievement_CountSeviiIslands(void)
{
    u32 count = 0;

    if (FlagGet(FLAG_VISITED_ONE_ISLAND))
        count++;
    if (FlagGet(FLAG_VISITED_TWO_ISLAND))
        count++;
    if (FlagGet(FLAG_VISITED_THREE_ISLAND))
        count++;
    if (FlagGet(FLAG_VISITED_FOUR_ISLAND))
        count++;
    if (FlagGet(FLAG_VISITED_FIVE_ISLAND))
        count++;
    if (FlagGet(FLAG_VISITED_SIX_ISLAND))
        count++;
    if (FlagGet(FLAG_VISITED_SEVEN_ISLAND))
        count++;
    return count;
}

static u32 Achievement_CountMagmaBosses(void)
{
    u32 count = 0;

    if (FlagGet(FLAG_DEFEATED_MAXIE_SB))
        count++;
    if (FlagGet(FLAG_DEFEATED_TABITHA_SB))
        count++;
    if (FlagGet(FLAG_DEFEATED_COURTNEY_SB))
        count++;
    return count;
}

static u32 Achievement_CountAquaBosses(void)
{
    u32 count = 0;

    if (FlagGet(FLAG_DEFEATED_ARCHIE_SB))
        count++;
    if (FlagGet(FLAG_DEFEATED_MATT_SB))
        count++;
    if (FlagGet(FLAG_DEFEATED_SHELLY_SB))
        count++;
    return count;
}

u32 Achievement_GetCounter(enum AchievementCounter counter)
{
    switch (counter)
    {
    case ACH_COUNTER_PLANTED_BERRIES:
        return GetGameStat(GAME_STAT_PLANTED_BERRIES);
    case ACH_COUNTER_BATTLE_TOWER_WINS:
        return gSaveBlock2Ptr->frontier.towerNumWins;
    case ACH_COUNTER_EVOLVED_POKEMON:
        return GetGameStat(GAME_STAT_EVOLVED_POKEMON);
    case ACH_COUNTER_BATTLE_POINTS_EARNED:
        return gSaveBlock2Ptr->frontier.cardBattlePoints;
    case ACH_COUNTER_MONEY_SPENT:
        return GetGameStat(GAME_STAT_MONEY_SPENT);
    case ACH_COUNTER_MONEY_EARNED:
        return GetGameStat(GAME_STAT_MONEY_EARNED);
    case ACH_COUNTER_BATTLE_PYRAMID_ROUNDS:
        return GetGameStat(GAME_STAT_BATTLE_PYRAMID_FLOORS) / FRONTIER_STAGES_PER_CHALLENGE;
    case ACH_COUNTER_CONTEST_WINS:
        return GetGameStat(GAME_STAT_WON_CONTEST);
    case ACH_COUNTER_FISHING_ENCOUNTERS:
        return GetGameStat(GAME_STAT_FISHING_ENCOUNTERS);
    case ACH_COUNTER_TMS_COLLECTED:
        return Achievement_CountCollectedTMs();
    case ACH_COUNTER_POKEDEX_CAUGHT:
        return GetNationalPokedexCount(FLAG_GET_CAUGHT);
    case ACH_COUNTER_HILL_LAYOUTS:
        return TrainerHill_CountVisitedLayouts();
    case ACH_COUNTER_DEXNAV_SCANNED:
        return GetGameStat(GAME_STAT_DEXNAV_SCANNED);
    case ACH_COUNTER_DEXNAV_CHAIN:
        return gSaveBlock3Ptr != NULL ? gSaveBlock3Ptr->dexNavChain : 0;
    case ACH_COUNTER_LURES_USED:
        return Achievement_CountLuresUsed();
    case ACH_COUNTER_EON_TRAINERS:
        return Achievement_CountEonTrainers();
    case ACH_COUNTER_TIDAL_REMATCHES:
        return Achievement_CountTidalRematches();
    case ACH_COUNTER_SEVII_ISLANDS:
        return Achievement_CountSeviiIslands();
    case ACH_COUNTER_MAGMA_BOSSES:
        return Achievement_CountMagmaBosses();
    case ACH_COUNTER_AQUA_BOSSES:
        return Achievement_CountAquaBosses();
    default:
        break;
    }

    if (counter >= ACH_COUNTER_COUNT)
        return 0;
    Achievement_EnsureSaveInitialized();
    if (gSaveBlock3Ptr == NULL)
        return 0;
    return gSaveBlock3Ptr->achievements.counters[counter];
}

u32 Achievement_GetProgress(const struct Achievement *achievement)
{
    if (achievement == NULL)
        return 0;
    if (achievement->counter != ACH_COUNTER_NONE)
        return Achievement_GetCounter(achievement->counter);
    if (achievement->predicate != NULL && achievement->predicate())
        return 1;
    return Achievement_IsUnlocked(achievement->id) ? 1 : 0;
}

u32 Achievement_GetTarget(const struct Achievement *achievement)
{
    if (achievement == NULL)
        return 0;
    if (achievement->counter != ACH_COUNTER_NONE)
        return achievement->targetValue;
    return 1;
}

static void Achievement_QueuePopup(enum AchievementId id)
{
    u8 i;

    Achievement_EnsureSaveInitialized();
    if (gSaveBlock3Ptr == NULL || id >= 254)
        return;
    for (i = 0; i < ACHIEVEMENT_POPUP_QUEUE_SIZE; i++)
    {
        if (gSaveBlock3Ptr->achievements.popupQueue[i] == 0)
        {
            gSaveBlock3Ptr->achievements.popupQueue[i] = id + 1;
            return;
        }
    }
}

bool32 Achievement_Unlock(enum AchievementId id)
{
    if ((u32)id >= ACHIEVEMENTS_MAX || Achievement_GetById(id) == NULL || Achievement_IsUnlocked(id))
        return FALSE;

    Achievement_EnsureSaveInitialized();
    if (gSaveBlock3Ptr == NULL)
        return FALSE;
    gSaveBlock3Ptr->achievements.unlocked[id / 8] |= (1 << (id % 8));
    Achievement_QueuePopup(id);

    if (id != ACH_MASTER_OF_HOENN && Pred_ACH_MASTER_OF_HOENN())
        Achievement_Unlock(ACH_MASTER_OF_HOENN);
    return TRUE;
}

void Achievement_CheckAll(void)
{
    u16 i;

    if (gSaveBlock1Ptr == NULL || gSaveBlock2Ptr == NULL || gSaveBlock3Ptr == NULL)
        return;
    Achievement_EnsureSaveInitialized();
    for (i = 0; i < ARRAY_COUNT(sAchievements); i++)
    {
        const struct Achievement *achievement = &sAchievements[i];

        if (Achievement_IsUnlocked(achievement->id))
            continue;
        if (achievement->counter != ACH_COUNTER_NONE
         && Achievement_GetCounter(achievement->counter) >= achievement->targetValue)
            Achievement_Unlock(achievement->id);
        else if (achievement->predicate != NULL && achievement->predicate())
            Achievement_Unlock(achievement->id);
    }
}

void Achievement_CheckCounter(enum AchievementCounter counter)
{
    u16 i;

    if (counter == ACH_COUNTER_NONE)
        return;
    if (gSaveBlock1Ptr == NULL || gSaveBlock2Ptr == NULL || gSaveBlock3Ptr == NULL)
        return;
    Achievement_EnsureSaveInitialized();
    for (i = 0; i < ARRAY_COUNT(sAchievements); i++)
    {
        const struct Achievement *achievement = &sAchievements[i];

        if (achievement->counter == counter
         && !Achievement_IsUnlocked(achievement->id)
         && Achievement_GetCounter(counter) >= achievement->targetValue)
            Achievement_Unlock(achievement->id);
    }
}

void Achievement_IncrementCounter(enum AchievementCounter counter, u32 amount)
{
    switch (counter)
    {
    case ACH_COUNTER_MONEY_SPENT:
        Achievement_AddToGameStat(GAME_STAT_MONEY_SPENT, amount);
        Achievement_CheckCounter(counter);
        return;
    case ACH_COUNTER_MONEY_EARNED:
        Achievement_AddToGameStat(GAME_STAT_MONEY_EARNED, amount);
        Achievement_CheckCounter(counter);
        return;
    default:
        break;
    }

    if (counter >= ACH_COUNTER_COUNT)
        return;
    Achievement_EnsureSaveInitialized();
    if (gSaveBlock3Ptr == NULL)
        return;
    if (UINT_MAX - gSaveBlock3Ptr->achievements.counters[counter] < amount)
        gSaveBlock3Ptr->achievements.counters[counter] = UINT_MAX;
    else
        gSaveBlock3Ptr->achievements.counters[counter] += amount;
    Achievement_CheckCounter(counter);
}

void Achievement_SetCounterMax(enum AchievementCounter counter, u32 value)
{
    if (counter >= ACH_COUNTER_COUNT)
        return;
    Achievement_EnsureSaveInitialized();
    if (gSaveBlock3Ptr == NULL)
        return;
    if (gSaveBlock3Ptr->achievements.counters[counter] < value)
    {
        gSaveBlock3Ptr->achievements.counters[counter] = value;
        Achievement_CheckCounter(counter);
    }
}

void Achievement_AddBattlePointsEarned(u32 amount)
{
    u32 total = gSaveBlock2Ptr->frontier.cardBattlePoints + amount;

    if (total > 0xFFFF)
        total = 0xFFFF;
    gSaveBlock2Ptr->frontier.cardBattlePoints = total;
    Achievement_CheckCounter(ACH_COUNTER_BATTLE_POINTS_EARNED);
}

void GetCompletedAchievementsCount(void)
{
    Achievement_CheckAll();
    gSpecialVar_Result = Achievement_CountUnlocked();
}

void Debug_UnlockNextAchievement(void)
{
    u16 i;

    Achievement_EnsureSaveInitialized();
    for (i = 0; i < ARRAY_COUNT(sAchievements); i++)
    {
        enum AchievementId id = sAchievements[i].id;

        if (!Achievement_IsUnlocked(id))
        {
            Achievement_Unlock(id);
            gSpecialVar_Result = id;
            return;
        }
    }
    gSpecialVar_Result = 0xFFFF;
}

void Achievement_OnTrainerDefeated(u16 trainerId)
{
    (void)trainerId;
    Achievement_CheckAll();
}

