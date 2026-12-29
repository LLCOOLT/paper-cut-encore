#pragma once
// The places of Paper Cut's seeds that this game keeps in another way than by a flag of the same name: what stands for each of
// them here. The names of the places are those of archipelago/ttyd_ap_data.h.

#include "randomizer/places.h"

namespace pce {
namespace paper_cut {

/** A record of the room's data, whatever lies in it: another item than in the GameCube game, or one without a flag. */
struct PlaceSpot {
    const char *place, *room, *name;
    randomizer::Spot::Table table;
};

const randomizer::Spot::Table PLANT = randomizer::Spot::TABLE_OBJECTS;     // bushes, trees, rocks, lockers
const randomizer::Spot::Table BLOCK = randomizer::Spot::TABLE_ANIMATED;    // blocks and chests
const randomizer::Spot::Table GROUND = randomizer::Spot::TABLE_ITEMS;      // things on the ground, or that a scene brings out

const PlaceSpot PLACE_SPOTS[] = {
    // Bushes and trees give their thing again and again here; the seed's comes out once.
    {"Petal Meadows Entrance: Mushroom 1", "hei_00", "Mobj_TreeA_2", PLANT},
    {"Petal Meadows Entrance: Mushroom 2", "hei_00", "mobj_hatenablk", BLOCK},
    {"Petal Meadows Bridge Room: Mystery", "hei_01", "Mobj_BushA2", PLANT},
    {"Petal Meadows First Fort Exterior: Coin", "hei_02", "Mobj_TreeB_2", PLANT},
    {"Petal Meadows Second Fort Exterior: Coin 1", "hei_04", "Mobj_TreeA_3", PLANT},
    {"Petal Meadows Second Fort Exterior: Coin 2", "hei_04", "Mobj_BushA1_2", PLANT},
    {"Petal Meadows Second Fort Exterior: POW Block", "hei_04", "Mobj_BushA2_4", PLANT},
    {"Petal Meadows Third Fort Exterior: Coin", "hei_06", "Mobj_BushA1_5", PLANT},
    {"Petal Meadows Field: Horsetail", "hei_13", "Mobj_CandyBarD_1", PLANT},
    {"Petalburg Eastside: Turtley Leaf", "nok_01", "Mobj_PlantKamekame1_1", PLANT},
    {"Boggly Woods Shadow Sirens Room: Honey Syrup", "win_00", "i", GROUND},
    {"Boggly Woods Shadow Sirens Room: Sleepy Sheep", "win_00", "Mobj_TreeC1_1", PLANT},
    {"Boggly Woods Tree View: Coin", "win_01", "Mobj_TreeC2_2", PLANT},
    {"Boggly Woods Outside Flurrie's House: Volt Shroom", "win_03", "i", GROUND},
    {"Glitzville Major-League Room: Ice Storm", "tou_08", "Mobj_LockerPtn2_3", PLANT},
    {"Twilight Town Leftside: Coin", "usu_00", "Mobj_BushC1_6", PLANT},
    {"Twilight Town Leftside: Superbombomb", "usu_00", "イチコロバクダン（草）", GROUND},
    {"Creepy Steeple North Hall: Golden Leaf", "jin_01", "Mobj_TreeH1", PLANT},
    {"Moon Landing Site: Stopwatch", "moo_00", "Mobj_RockC1_01", PLANT},
    {"Moon East Room 1: Volt Shroom", "moo_01", "Mobj_RockC2", PLANT},
    {"Moon Fortress View: Power Punch", "moo_02", "Mobj_RockC3", PLANT},
    {"Moon West Room 2: Ruin Powder", "moo_06", "Mobj_RockC2", PLANT},
    {"Moon West Room 1: Courage Shell", "moo_07", "Mobj_RockC3", PLANT},
    // Blocks that hold something else here, or ten coins (see GetPlainBlock).
    {"Twilight Trail Entrance: 10 Coins", "gra_00", "blk02", BLOCK},
    {"Twilight Trail Hyper Goomba Room: Super Shroom", "gra_01", "blk03", BLOCK},
    {"Twilight Trail Dark Woods First Room: 10 Coins", "gra_03", "blk00", BLOCK},
    {"Twilight Trail Dark Woods Third Room: 10 Coins", "gra_05", "blk00", BLOCK},
    {"Pirate's Grotto Staircase: Coin", "dou_05", "mobj_hidden1", BLOCK},
    {"Pirate's Grotto Barrel Room: 10 Coins", "dou_09", "hblk1", BLOCK},
    {"Palace of Shadow Large Open Room: Coin", "las_07", "mobj01", BLOCK},
    // (one block fewer in that room here, and a hidden one with the same jelly at the tower just behind it)
    {"Palace of Shadow Large Open Room: Jammin' Jelly", "las_09", "mobj_block_L", BLOCK},
    {"Palace of Shadow Gloomtail Room: Jammin' Jelly", "las_26", "mobj_01", BLOCK},
    {"Palace of Shadow Gloomtail Room: Ultra Shroom", "las_26", "mobj_02", BLOCK},
    // The keys of the fortress's four locks have other numbers here; each lock takes any of them.
    {"X-Naut Fortress Card Key Room B: Card Key 3", "aji_12", "box", BLOCK},
    {"X-Naut Fortress Crane Room: Feeling Fine", "aji_03", "keihin04", GROUND},
    {"X-Naut Fortress Crane Room: Feeling Fine P", "aji_03", "keihin06", GROUND},
    {"X-Naut Fortress Crane Room: Star Piece", "aji_03", "keihin08", GROUND},
    {"X-Naut Fortress Factory: Ultra Shroom", "aji_13", "item00", GROUND},
    // The Crystal Stars, as the scene at a chapter's end shows them (and gives them: SCENE_FINDS).
    {"Hooktail's Castle Hooktail's Room: Diamond Star", "gon_11", "stone", GROUND},
    {"Great Tree Entrance: Emerald Star", "mri_01", "stone", GROUND},
    {"Glitzville Arena: Gold Star", "tou_03", "stone", GROUND},
    {"Creepy Steeple Upper Room: Ruby Star", "jin_04", "rubystar", GROUND},
    {"Pirate's Grotto Cortez' Hoard: Sapphire Star", "muj_12", "stone", GROUND},
    {"Poshley Heights Sanctum Altar: Garnet Star", "pik_03", "star", GROUND},
    {"X-Naut Fortress Boss Room: Crystal Star", "aji_14", "dummy", GROUND},
    // What somebody hands over.
    {"Keelhaul Key Grotto Entrance: Skull Gem", "muj_05", "jewel", GROUND},
    {"Excess Express Middle Passenger Car: Briefcase", "rsh_02", "kaban", GROUND},
    {"Excess Express Back Passenger Car: Mushroom", "rsh_04", "orei_mofu", GROUND},
    {"Petalburg Eastside: Kroop's Trouble Reward", "nok_01", "item_irai", GROUND},
    {"Rogueport Center: Zess T.'s Trouble Reward", "gor_01", "iri_18", GROUND},
    {"Rogueport Center: Ms. Mowz's Trouble Reward", "gor_01", "iri_16", GROUND},
};

/** The storage room's twenty Battle Trunks, "pants00" to "pants19" of tou_06. */
const char TRUNKS[] = "Glitzville Storage Room: Battle Trunks ";
const int TRUNK_COUNT = 20;

/** What a script hands over: the item its text names, in this room. */
struct SceneFind {
    const char *place, *room, *item;
    const char* function;  // only from there, or null
    int trouble;           // only as the reward of the Trouble with this number; 0: no matter
    bool isSold;           // the same scene gives its own thing again and again after that
};

const char COINS_GIVEN[] = "ITEM_USE_COIN_EVT";  // how a script shows coins that somebody hands over

const SceneFind SCENE_FINDS[] = {
    {"Rogueport Center: Ultra Hammer", "gor_01", "ITEM_KEY_HAMMER_LV3"},
    {"Great Tree Super Boots Room: Super Boots", "mri_10", "ITEM_KEY_BOOTS_LV2"},
    {"Glitzville Main Square: Super Hammer", "tou_01", "ITEM_KEY_KAITEN_HAMMER"},
    {"Riverside Station Ultra Boots Room: Ultra Boots", "eki_05", "ITEM_KEY_BELLOWS"},
    {"Hooktail's Castle Prison Entrance: Paper Mode", "gon_06", "ITEM_KEY_SLIT"},
    {"Twilight Town Rightside: Tube Mode", "usu_01", "ITEM_KEY_ROLL"},
    {"Rogueport Sewers Black Chest Room: Plane Mode", "tik_19", "ITEM_KEY_PLANE"},
    {"Pirate's Grotto Chest Boat: Boat Mode", "dou_07", "ITEM_KEY_SHIP"},
    {"Keelhaul Key Jungle Bridge: Coconut 1", "muj_04", "ITEM_USE_COCONUTS"},
    {"Keelhaul Key Jungle Bridge: Coconut 2", "muj_04", "ITEM_USE_COCONUTS"},
    {"Glitzville Main Square: Hot Dog", "tou_01", "ITEM_USE_HOTDOG", nullptr, 0, true},
    {"Keelhaul Key Landing Site: Whacka Bump 1", "muj_00", "ITEM_USE_TANKOBU", nullptr, 0, true},
    {"Keelhaul Key Landing Site: Whacka Bump 2", "muj_00", "ITEM_USE_TANKOBU", nullptr, 0, true},
    {"Keelhaul Key Landing Site: Whacka Bump 3", "muj_00", "ITEM_USE_TANKOBU", nullptr, 0, true},
    {"Keelhaul Key Landing Site: Whacka Bump 4", "muj_00", "ITEM_USE_TANKOBU", nullptr, 0, true},
    {"Keelhaul Key Landing Site: Whacka Bump 5", "muj_00", "ITEM_USE_TANKOBU", nullptr, 0, true},
    {"Keelhaul Key Landing Site: Whacka Bump 6", "muj_00", "ITEM_USE_TANKOBU", nullptr, 0, true},
    {"Keelhaul Key Landing Site: Whacka Bump 7", "muj_00", "ITEM_USE_TANKOBU", nullptr, 0, true},
    {"Keelhaul Key Landing Site: Whacka Bump 8", "muj_00", "ITEM_USE_TANKOBU", nullptr, 0, true},
    // The inns' breakfasts and the souvenir stand.
    {"Twilight Town Leftside: Peachy Peach", "usu_00", "ITEM_USE_PICHI_PEACH", nullptr, 0, true},
    {"Poshley Heights Downtown: Omelette Meal", "pik_04", "ITEM_USE_SEASONAL_OMELET", nullptr, 0, true},
    {"Fahr Outpost Town: Space Food", "bom_02", "ITEM_USE_SPACE_FOOD", nullptr, 0, true},
    {"Poshley Heights Downtown: Fresh Pasta", "pik_04", "ITEM_USE_RAW_PASTA", nullptr, 0, true},
    {"Excess Express Front Passenger Car: 30 Coins", "rsh_01", COINS_GIVEN, "talk_madam_ring_return"},
    {"Hooktail's Castle Hooktail's Room: Diamond Star", "gon_11", "ITEM_KEY_DIAMOND_STAR", "evt_sub_starstone"},
    {"Great Tree Entrance: Emerald Star", "mri_01", "ITEM_KEY_EMERALDSTAR", "evt_sub_starstone"},
    {"Glitzville Arena: Gold Star", "tou_03", "ITEM_KEY_GOLD_STAR", "evt_sub_starstone"},
    {"Creepy Steeple Upper Room: Ruby Star", "jin_04", "ITEM_KEY_RUBYSTAR", "evt_sub_starstone"},
    {"Pirate's Grotto Cortez' Hoard: Sapphire Star", "muj_12", "ITEM_KEY_SAPPHIRESTAR", "evt_sub_starstone"},
    {"Poshley Heights Sanctum Altar: Garnet Star", "pik_03", "ITEM_KEY_GARNETSTAR", "evt_sub_starstone"},
    {"X-Naut Fortress Boss Room: Crystal Star", "aji_14", "ITEM_KEY_CRYSTAL_STAR", "evt_sub_starstone"},
    // The Troubles' rewards.
    {"Rogueport Eastside: Garf's Trouble Reward", "gor_02", COINS_GIVEN, nullptr, 1},
    {"Rogueport Center: McGoomba's Trouble Reward", "gor_01", COINS_GIVEN, nullptr, 2},
    {"Rogueport Westside: Arfur's Trouble Reward", "gor_02", COINS_GIVEN, nullptr, 3},
    {"Rogueport Westside: Goomther's Trouble Reward", "gor_01", COINS_GIVEN, nullptr, 4},
    // (he only says thanks: world_gifts.cpp)
    {"Rogueport Center: Mousimilian's Trouble Reward", "gor_01", ""},
    {"Rogueport Docks: Bomberto's Trouble Reward", "gor_00", COINS_GIVEN, nullptr, 6},
    {"Rogueport Westside: Lahla's Trouble Reward", "gor_03", "ITEM_USE_MONTE", "bteresa_table_talk"},
    {"Rogueport Sewers Pit Entrance: Pine T. Jr's Trouble Reward", "tik_06", "ITEM_KEY_MINIGAME4CARD"},
    {"Rogueport Sewers Merlee's House: Merlee's Trouble Reward", "tik_12", COINS_GIVEN, nullptr, 14},
    {"Petalburg Westside: Bub-ulber's Trouble Reward", "nok_00", "ITEM_USE_DRIED_FLOWER"},
    {"Rogueport Center: Ms. Mowz's Trouble Reward", "gor_01", "ITEM_BADGE_PIKKYORO_B"},
    {"Twilight Town Leftside: Mayor Dour's Trouble Reward", "usu_00", COINS_GIVEN, nullptr, 17},
    {"Excess Express Dining Car: Chef Shimi's Trouble Reward", "rsh_03", COINS_GIVEN, nullptr, 22},
    {"Poshley Heights Downtown: Goldbob's Trouble Reward", "pik_00", COINS_GIVEN, nullptr, 25},
    {"Fahr Outpost Town: Gob's Trouble Reward", "bom_02", COINS_GIVEN, nullptr, 26},
    {"Boggly Woods Shadow Sirens Room: Doe T.'s Trouble Reward", "win_00", COINS_GIVEN, nullptr, 28},
    {"Poshley Heights Station: Bub's Trouble Reward", "pik_01", COINS_GIVEN, nullptr, 29},
};

/** Whole tables of places by their own item: a dish of Zess T.'s cooked for the first time, a badge of Dazzle's. */
const struct {
    const char *start, *room, *function;
} SCENE_TABLES[] = {
    {"Rogueport Center: Cook ", "gor_01", "cooking_result"},
    {"Rogueport Sewers Town: Dazzle Item ", "tik_00", "trade_badge"},
};

/** Where each partner joins, by his number (pouch::PARTY_...). */
const char* const PARTNER_PLACES[] = {
    "",
    "Rogueport Center: Goombella",
    "Petal Meadows Bridge Room: Koops",
    "Keelhaul Key Grotto Entrance: Bobbery",
    "Glitzville Minor-League Room: Yoshi",
    "Boggly Woods Flurrie's House: Flurrie",
    "Twilight Town Leftside: Vivian",
    "Rogueport Center: Ms. Mowz",
};

}  // namespace paper_cut
}  // namespace pce
