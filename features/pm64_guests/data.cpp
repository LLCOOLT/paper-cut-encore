#include "data.h"

#include <ctype.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "pouch/pouch.h"

namespace pce {
namespace pm64_guests {
namespace {

// 8 playable PM64 partners (Sushie & Bow share Vivian's host slot; roster switches between them).
const PartnerInfo kPartners[PARTNER_COUNT] = {
    {1, pouch::PARTY_CHRISTINE, 0, 8, -1, "PM64_GUESTS_PARTNER_GOOMBARIO", "Goombario", "PM64_GUESTS_REUNION_GOOMBARIO", "Goombella",
     "PM64_GUESTS_ABILITY_GOOMBARIO"},
    {2, pouch::PARTY_NOKOTARO, 1, 9, 1, "PM64_GUESTS_PARTNER_KOOPER", "Kooper", "PM64_GUESTS_REUNION_KOOPER", "Koops",
     "PM64_GUESTS_MV_SHELL_TOSS"},
    {3, pouch::PARTY_BARREL, 2, 10, 1, "PM64_GUESTS_PARTNER_BOMBETTE", "Bombette", "PM64_GUESTS_REUNION_BOMBETTE", "Bobbery",
     "PM64_GUESTS_MV_BOMB"},
    {4, pouch::PARTY_YOSHI, 3, 11, 2, "PM64_GUESTS_PARTNER_PARAKARRY", "Parakarry", "PM64_GUESTS_REUNION_PARAKARRY", "Yoshi",
     "PM64_GUESTS_ABILITY_PARAKARRY"},
    {5, pouch::PARTY_CHUCHULINA, 5, 13, 4, "PM64_GUESTS_PARTNER_WATT", "Watt", "PM64_GUESTS_REUNION_WATT", "Ms. Mowz",
     "PM64_GUESTS_ABILITY_WATT"},
    {6, pouch::PARTY_VIVIAN, 6, 14, 5, "PM64_GUESTS_PARTNER_SUSHIE", "Sushie", "PM64_GUESTS_REUNION_SUSHIE", "Vivian",
     "PM64_GUESTS_ABILITY_SUSHIE"},
    {7, pouch::PARTY_CLOUD, 7, 15, 6, "PM64_GUESTS_PARTNER_LAKILESTER", "Lakilester", "PM64_GUESTS_REUNION_LAKILESTER", "Flurrie",
     "PM64_GUESTS_ABILITY_LAKILESTER"},
    {8, pouch::PARTY_VIVIAN, 4, 12, 3, "PM64_GUESTS_PARTNER_BOW", "Bow", "PM64_GUESTS_REUNION_BOW", "Vivian",
     "PM64_GUESTS_MV_OUTTA_SIGHT"},
};

const SpiritInfo kSpirits[SPIRIT_COUNT] = {
    {0, "Eldstar", "PM64_GUESTS_SP_REFRESH", "PM64_GUESTS_SP_REFRESH_ABOUT", 24, 1, 0xffe070ffu},
    {1, "Mamar", "PM64_GUESTS_SP_LULLABY", "PM64_GUESTS_SP_LULLABY_ABOUT", 25, 2, 0xff9ad0ffu},
    {2, "Skolar", "PM64_GUESTS_SP_STAR_STORM", "PM64_GUESTS_SP_STAR_STORM_ABOUT", 26, 3, 0xc8a8ffffu},
    {3, "Muskular", "PM64_GUESTS_SP_CHILL_OUT", "PM64_GUESTS_SP_CHILL_OUT_ABOUT", 27, 2, 0x9ae8ffffu},
    {4, "Misstar", "PM64_GUESTS_SP_SMOOCH", "PM64_GUESTS_SP_SMOOCH_ABOUT", 28, 3, 0xffa0c8ffu},
    {5, "Klevar", "PM64_GUESTS_SP_TIME_OUT", "PM64_GUESTS_SP_TIME_OUT_ABOUT", 29, 2, 0xffe860ffu},
    {6, "Kalmar", "PM64_GUESTS_SP_UP_AND_AWAY", "PM64_GUESTS_SP_UP_AND_AWAY_ABOUT", 30, 3, 0xb0ff9affu},
};

const BossInfo kBosses[BOSS_COUNT] = {
    {"Jr. Troopa", 0x62, 0x6b, 137, 0, 1, 60, 8, 2, 7, 0, 0, "tik_gesso", true, 5},
    {"Koopa Bros.", 0x61, 0x6a, 94, 0, 1, 20, 4, 1, 1, 2, 3, "hei_10_01_off_1", false, 0},
    {"Tutankoopa", 0x63, 0x6c, 140, 0, 1, 30, 4, 0, 2, 4, 0, "gon_11_01_off_1", false, 0},
    {"Tubba Blubba", 0x64, 0x6d, 143, 0, 1, 10, 4, 0, 3, 8, 0, "win_00_04_off_1", false, 0},
    {"General Guy", 0x65, 0x6e, 146, 0, 1, 30, 4, 2, 4, 5, 0, "mri_mb", false, 0},
    {"Lava Piranha", 0x66, 0x6f, 150, 0, 1, 40, 5, 0, 5, 6, 0, "tou_boss", false, 0},
    {"Huff N. Puff", 0x67, 0x70, 153, 0, 1, 60, 7, 0, 6, 7, 0, "jin_01_faker_mario", false, 0},
    {"Crystal King", 0x6b, 0x71, 156, 0, 1, 70, 6, 2, 7, 0, 0, "muj_cortez", false, 0},
    {"Kammy Koopa", 0x6c, -1, 159, 0, 1, 45, 5, 0, 8, 0, 0, "rsh_06_01_off_1", false, 0},
    {"Bowser", 0x6d, 0x72, 160, 0, 1, 99, 8, 2, 8, 0, 0, "las_bunbaba", false, 0},
    {"Koopa Bros. (Rematch)", 0x61, 0x6a, 94, 0, 1, 40, 6, 2, 6, 0, 0, "aji_mbmkII", false, 0},
    {"Kent C. Koopa", 0x6e, 0x79, 138, 0, 1, 70, 10, 6, 6, 0, 0, "jon_100_01_off_1", false, 0},
};

const DojoInfo kDojo[DOJO_COUNT] = {
    {"Chan", 0x69, 0x77, 162, -1, 1, 15, 2, "hei_05", "PM64_GUESTS_DOJO_RANK_1"},
    {"Lee", 0x6a, 0x78, 163, -1, 2, 20, 0, "gon_02", "PM64_GUESTS_DOJO_RANK_2"},
    {"The Master (Round 1)", 0x68, 0x74, 161, -1, 2, 50, 0, "tou_boss", "PM64_GUESTS_DOJO_RANK_3"},
    {"The Master (Round 2)", 0x68, 0x75, 161, -1, 3, 75, 0, "muj_cortez", "PM64_GUESTS_DOJO_RANK_4"},
    {"The Master (Final)", 0x68, 0x76, 161, -1, 3, 99, 1, "las_bunbaba", "PM64_GUESTS_DOJO_RANK_5"},
};

// All 43 PM64 enemy cousins with exact ROM sprite/palette/anim/msg/stat metadata.
const EnemyInfo kEnemies[ENEMY_COUNT] = {
    {"Goomba", "kuriboo", 0x00, 0x00, 37, 0, 1, 2, 5, 2, 1, 0, 1, false, 0},
    {"Spiked Goomba", "toge_kuri", 0x01, 0x01, 38, 0, 1, 2, 6, 2, 2, 0, 1, false, 2},
    {"Paragoomba", "patakuri", 0x02, 0x02, 39, 0, 1, 3, 6, 2, 1, 0, 1, true, 0},
    {"Koopa Troopa", "nokonoko", 0x07, 0x07, 40, 1, 1, 3, 11, 4, 1, 1, 1, false, 0},
    {"Paratroopa", "patapata", 0x08, 0x08, 41, 1, 1, 2, 7, 4, 1, 1, 1, true, 0},
    {"Fuzzy", "chorobon", 0x09, 0x09, 42, 0, 1, 2, 8, 3, 1, 0, 1, false, 0},
    {"Bob-omb", "bomhei", 0x0a, 0x0a, 43, 0, 2, 4, 14, 3, 1, 0, 1, false, 0},
    {"Bullet Bill", "killer", 0x0b, 0x0b, 44, 0, 1, 1, 5, 2, 2, 0, 1, true, 0},
    {"Bill Blaster", "taiho", 0x0c, 0x0c, 45, 0, 1, 1, 3, 5, 0, 1, 1, false, 0},
    {"Monty Mole", "choropu", 0x14, 0x14, 46, 0, 1, 2, 5, 3, 2, 0, 2, false, 0},
    {"Cleft", "sinnosuke", 0x15, 0x15, 47, 0, 2, 6, 8, 2, 2, 2, 2, false, 2},
    {"Pokey", "sanbo", 0x16, 0x16, 48, 0, 4, 8, 12, 4, 2, 0, 2, false, 2},
    {"Bandit", "badge_dorobo", 0x17, 0x17, 49, 0, 1, 5, 9, 5, 2, 0, 2, false, 0},
    {"Pokey Mummy", "doku_sanbo", 0x18, 0x18, 48, 1, 4, 8, 12, 4, 2, 0, 2, false, 2},
    {"Buzzy Beetle", "met", 0x19, 0x19, 50, 0, 1, 3, 7, 3, 2, 2, 2, false, 0},
    {"Swooper", "basabasa", 0x1a, 0x1a, 51, 0, 2, 6, 21, 4, 3, 0, 2, false, 0},
    {"Stone Chomp", "wanwan", 0x1e, 0x1e, 52, 0, 1, 1, 6, 4, 3, 1, 2, false, 0},
    {"Forest Fuzzy", "midori_choro", 0x20, 0x20, 42, 1, 1, 2, 8, 6, 1, 0, 3, false, 0},
    {"Hyper Goomba", "hyper_kuri", 0x21, 0x21, 37, 2, 1, 2, 5, 7, 1, 0, 3, false, 0},
    {"Hyper Paragoomba", "hyper_pata", 0x22, 0x22, 39, 2, 1, 3, 6, 7, 1, 0, 3, true, 0},
    {"Hyper Cleft", "hyper_sinno", 0x23, 0x23, 47, 1, 2, 6, 8, 4, 3, 3, 3, false, 2},
    {"Shy Guy", "heyho", 0x27, 0x29, 58, 0, 1, 2, 12, 7, 2, 0, 4, false, 0},
    {"Jungle Fuzzy", "flower_choro", 0x35, 0x37, 42, 3, 1, 2, 8, 7, 2, 0, 5, false, 0},
    {"Putrid Piranha", "doku_pakkun", 0x37, 0x39, 53, 0, 1, 2, 14, 12, 3, 0, 5, false, 0},
    {"Lava Bubble", "baburu", 0x38, 0x3a, 69, 0, 1, 2, 7, 9, 4, 0, 5, true, 1},
    {"Spike Top", "togemet", 0x39, 0x3b, 76, 0, 3, 6, 19, 4, 3, 4, 5, false, 2},
    {"Lakitu", "jugemu", 0x3d, 0x42, 72, 0, 1, 2, 7, 12, 2, 0, 6, true, 0},
    {"Spiny", "togezo", 0x3e, 0x43, 73, 0, 1, 3, 9, 5, 3, 3, 6, false, 2},
    {"Crazee Dayzee", "pansy", 0x40, 0x45, 71, 0, 1, 2, 8, 8, 2, 0, 6, false, 0},
    {"Amazy Dayzee", "kira_pansy", 0x41, 0x46, 71, 1, 1, 2, 8, 20, 4, 1, 6, false, 0},
    {"Ruff Puff", "kumo", 0x44, 0x49, 124, 0, 1, 3, 6, 10, 4, 0, 6, true, 0},
    {"Frost Piranha", "ice_pakkun", 0x4a, 0x50, 53, 1, 1, 2, 14, 10, 4, 0, 7, false, 0},
    {"Ember", "fan_baburu", 0x59, 0x60, 69, 1, 1, 2, 7, 8, 4, 0, 8, true, 1},
    {"Dry Bones", "karon", 0x5a, 0x61, 82, 0, 2, 3, 7, 8, 4, 2, 8, false, 0},
    {"Bony Beetle", "hone_met", 0x5b, 0x62, 84, 0, 4, 12, 24, 8, 3, 4, 8, false, 2},
    {"Magikoopa", "kameck", 0x5c, 0x63, 85, 0, 1, 1, 4, 11, 3, 0, 8, false, 0},
    {"Koopatrol", "togenoko", 0x5d, 0x67, 88, 0, 1, 3, 11, 8, 4, 3, 8, false, 2},
    {"Hammer Bro", "hanma", 0x5e, 0x68, 89, 0, 2, 4, 14, 10, 4, 1, 8, false, 0},
    {"Gloomba", "yami_kuri", 0x6b, 0x79, 37, 4, 1, 2, 5, 7, 2, 0, 5, false, 0},
    {"Paragloomba", "yami_pata", 0x6c, 0x7a, 39, 3, 1, 3, 6, 7, 2, 0, 5, true, 0},
    {"Spiked Gloomba", "yami_toge", 0x6d, 0x7b, 38, 1, 1, 2, 6, 7, 3, 0, 5, false, 2},
    {"Dark Koopa", "yami_noko", 0x6e, 0x7c, 40, 0, 1, 3, 11, 8, 3, 2, 5, false, 0},
    {"Dark Paratroopa", "yami_ppata", 0x6f, 0x7d, 41, 0, 1, 2, 7, 8, 3, 2, 5, true, 0},
};

const NewcomerInfo kNewcomers[NEWCOMER_COUNT] = {
    {"Groove Guy", 0x28, 59, 0, 1, 7, 4,
     "A dancing Shy Guy with dazzling spins that strike the whole party at once. Stop it before it hits its groove!"},
    {"Spy Guy", 0x29, 60, 0, 1, 7, 4,
     "A sneaky camouflaged Shy Guy. Watch its gear: slingshot from afar, mallet up close."},
    {"Pyro Guy", 0x2a, 61, 0, 1, 7, 5,
     "A blazing Shy Guy engulfed in flames. Its fiery tackle burns hard, so cool it off fast!"},
    {"Medi Guy", 0x2c, 62, 0, 1, 7, 4,
     "A flying doctor Shy Guy that patches up hurt allies. Focus it down in one turn."},
    {"Clubba", 0x24, 56, 0, 1, 8, 3,
     "A burly guard swinging a spiked club. Hits hard, yet easy to topple before a second swing."},
    {"Duplighost", 0x4c, 77, 0, 1, 15, 7,
     "A trickster ghost famous for copying Mario's partners and leaping with a heavy flying tackle."},
    {"Spear Guy", 0x36, 57, 0, 1, 7, 5,
     "A masked jungle Shy Guy with a long spear. Keep your guard up when it charges forward."},
};

const BadgeInfo kBadges[BADGE_COUNT] = {
    {"attack_fx_a", "Attack FX A", 84, 0x18a80, 0, 20, 0, "Changes hit sound to Life Shroom chime.", "LIFE_SHROOM_CHIME"},
    {"attack_fx_b", "Attack FX B", 86, 0x21a80, 0, 20, 0, "Changes hit sound to slide whistle.", "SLIDE_WHISTLE"},
    {"attack_fx_c", "Attack FX C", 88, 0x21f00, 0, 20, 0, "Changes hit sound to bonked Whacka.", "HIT_WHACKA"},
    {"attack_fx_d", "Attack FX D", 85, 0x21840, 0, 20, 0, "Changes hit sound to Bellbell Plant ring.", "PLANTS_BELL"},
    {"attack_fx_e", "Attack FX E", 87, 0x21cc0, 0, 20, 0, "Changes hit sound to Yoshi call.", "YOSHI_CALL"},
    {"dizzy_stomp", "Dizzy Stomp", 34, 0x17f40, 1, 50, 2, "Jump that can leave an enemy dizzy (2 FP).", nullptr},
    {"mega_jump", "Mega Jump", 45, 0x1be40, 2, 100, 6, "Mighty stomp with massive jump power (6 FP).", nullptr},
    {"mega_smash", "Mega Smash", 23, 0x1c500, 2, 100, 6, "Mighty hammer strike (6 FP).", nullptr},
    {"power_quake", "Power Quake", 20, 0x16440, 2, 90, 4, "Shakes all ground and ceiling foes (4 FP).", nullptr},
    {"mega_quake", "Mega Quake", 14, 0x16680, 3, 140, 7, "Rocks every grounded and ceiling foe (7 FP).", nullptr},
    {"triple_dip", "Triple Dip", 54, 0x1b540, 3, 150, 6, "Allows using up to three items in one turn (6 FP).", nullptr},
    {"damage_dodge", "Damage Dodge", 51, 0x1f680, 2, 80, 0, "Timed guards block 1 extra damage.", nullptr},
    {"peekaboo", "Peekaboo", 118, 0x213c0, 2, 75, 0, "Shows every enemy's HP in battle.", nullptr},
    {"pay_off", "Pay-Off", 99, 0x19ec0, 2, 60, 0, "Awards bonus coins for damage taken after victory.", nullptr},
    {"speedy_spin", "Speedy Spin", 109, 0x1d940, 1, 50, 0, "Extends Spin Dash distance.", nullptr},
    {"spin_attack", "Spin Attack", 106, 0x1db80, 3, 120, 0, "Spin Dash defeats weaker enemies on contact.", nullptr},
    {"dizzy_attack", "Dizzy Attack", 107, 0x1d700, 2, 80, 0, "Spin Dash dizzies foes on first strike.", nullptr},
};

const FoodInfo kFood[FOOD_COUNT] = {
    // 21 Dishes
    {"Fried Shroom", 0xb6, 0x031a0, 6, 2, 5, 10, true, true},
    {"Nutty Cake", 0xd6, 0x079a0, 0, 10, 6, 12, true, true},
    {"Big Cookie", 0xc0, 0x04820, 0, 20, 10, 20, true, true},
    {"Boiled Egg", 0xd8, 0x07e20, 8, 8, 10, 20, true, true},
    {"Super Soda", 0x9b, 0x24540, 0, 5, 3, 8, true, true},
    {"Yoshi Cookie", 0xd9, 0x08060, 15, 15, 20, 40, true, true},
    {"Deluxe Feast", 0xbe, 0x043a0, 40, 40, 60, 100, true, true},
    {"Frozen Fries", 0xd4, 0x07520, 15, 0, 15, 30, true, true},
    {"Potato Salad", 0xd5, 0x07760, 10, 0, 6, 14, true, true},
    {"Hot Shroom", 0xb9, 0x03860, 15, 5, 15, 30, true, true},
    {"Bland Meal", 0xbd, 0x03f20, 10, 10, 10, 22, true, true},
    {"Yummy Meal", 0xbb, 0x04160, 20, 20, 15, 35, true, true},
    {"Sweet Shroom", 0xba, 0x03aa0, 30, 20, 50, 85, true, true},
    {"Egg Missile", 0xc8, 0x05a20, 6, 0, 10, 20, true, false},
    {"Special Shake", 0xbf, 0x045e0, 0, 20, 10, 22, true, true},
    {"Healthy Juice", 0xbc, 0x03ce0, 0, 40, 25, 50, true, true},
    {"Lime Candy", 0xce, 0x067a0, 0, 20, 15, 28, true, true},
    {"Lemon Candy", 0xd0, 0x06c20, 5, 15, 15, 28, true, true},
    {"Apple Pie", 0xb1, 0x02660, 5, 15, 10, 20, true, true},
    {"Kooky Cookie", 0xd3, 0x072e0, 0, 15, 12, 24, true, true},
    {"Strange Cake", 0xd2, 0x070a0, 0, 0, 10, 20, true, false},
    // 8 Ingredients
    {"Iced Potato", 0xaf, 0x26b80, 5, 0, 3, 6, false, true},
    {"Goomnut", 0xa5, 0x25080, 0, 3, 2, 5, false, true},
    {"Melon", 0xad, 0x26700, 15, 0, 7, 15, false, true},
    {"Lime", 0x9d, 0x25740, 0, 3, 1, 4, false, true},
    {"Lemon", 0x9c, 0x25980, 1, 2, 1, 4, false, true},
    {"Apple", 0x94, 0x276c0, 5, 0, 2, 5, false, true},
    {"Strange Leaf", 0xa9, 0x25e00, 0, 5, 2, 5, false, true},
    {"Stinky Herb", 0xae, 0x26940, 0, 5, 1, 4, false, true},
};

const RecipeInfo kRecipes[RECIPE_COUNT] = {
    {"ITEM_USE_KINOKO", "ITEM_USE_SINABITA_KINOKO", 0},      // Fried Shroom
    {"Goomnut", nullptr, 1},                                  // Nutty Cake
    {"Goomnut", "ITEM_USE_BASE_OF_SWEETS", 2},                // Big Cookie
    {"Strange Leaf", "ITEM_USE_WONDERFUL_EGG", 3},            // Boiled Egg
    {"Apple", nullptr, 4},                                    // Super Soda
    {"Lime", "Lemon", 4},                                     // Super Soda
    {"Melon", "ITEM_USE_BASE_OF_SWEETS", 5},                  // Yoshi Cookie
    {"Potato Salad", "ITEM_USE_KINOKO_STEAK", 6},             // Deluxe Feast
    {"Strange Leaf", "ITEM_USE_TANKOBU", 6},              // Deluxe Feast
    {"ITEM_USE_FIRE_FLOWER", "Iced Potato", 7},               // Frozen Fries
    {"Iced Potato", nullptr, 8},                              // Potato Salad
    {"ITEM_USE_SUPER_KINOKO", "ITEM_USE_SINABITA_KINOKO", 9}, // Hot Shroom
    {"ITEM_USE_KINOKO", "Iced Potato", 10},                   // Bland Meal
    {"ITEM_USE_SUPER_KINOKO", "Iced Potato", 10},             // Bland Meal
    {"ITEM_USE_ULTRA_KINOKO", "Iced Potato", 11},             // Yummy Meal
    {"Potato Salad", "ITEM_USE_SPAGHETTI", 11},               // Yummy Meal
    {"ITEM_USE_KINKYUU_KINOKO", "ITEM_USE_BASE_OF_SWEETS", 12},  // Sweet Shroom
    {"ITEM_USE_FIRE_FLOWER", "ITEM_USE_WONDERFUL_EGG", 13},   // Egg Missile
    {"Melon", nullptr, 14},                                   // Special Shake
    {"Special Shake", "Strange Leaf", 15},                    // Healthy Juice
    {"Special Shake", "Stinky Herb", 15},                     // Healthy Juice
    {"Lime", "ITEM_USE_BASE_OF_SWEETS", 16},                  // Lime Candy
    {"Lemon", "ITEM_USE_BASE_OF_SWEETS", 17},                 // Lemon Candy
    {"Apple", "ITEM_USE_BASE_OF_SWEETS", 18},                 // Apple Pie
    {"ITEM_USE_KAMEKAME_HAPPA", "ITEM_USE_BASE_OF_SWEETS", 19},  // Kooky Cookie
    {"Stinky Herb", "ITEM_USE_BASE_OF_SWEETS", 19},           // Kooky Cookie
    {"Strange Leaf", "ITEM_USE_BASE_OF_SWEETS", 20},          // Strange Cake
    {"Potato Salad", "Fried Shroom", 10},
    {"Potato Salad", "Hot Shroom", 11},
    {"ITEM_USE_WONDERFUL_EGG", "Stinky Herb", 3},
    {"ITEM_USE_WONDERFUL_EGG", "Iced Potato", 10},
    {"Goomnut", "ITEM_USE_KAMEKAME_HAPPA", 10},
    {"Goomnut", "ITEM_USE_RAW_PASTA", 10},
    {"Strange Leaf", "ITEM_USE_RAW_PASTA", 10},
    {"Strange Leaf", "Iced Potato", 11},
    {"ITEM_USE_COCONUTS", "ITEM_USE_MAPLE_SYRUP", 4},
    {"ITEM_USE_COCONUTS", "ITEM_USE_ROYAL_JELLY", 14},
    {"ITEM_USE_COCONUTS", "Apple", 4},
    {"ITEM_USE_COCONUTS", "Melon", 4},
    {"Lime", "ITEM_USE_ROYAL_JELLY", 14},
    {"Lemon", "ITEM_USE_ROYAL_JELLY", 14},
    {"Apple", "Melon", 14},
};

// Key PM64 sound IDs from pm64_sound_ids.h.
const SoundEntry kSounds[SOUND_ENTRY_COUNT] = {
    {"mario_jump", "LONG_PLAYER_JUMP", 0x0160, true, true, false},
    {"mario_jump_8bit", "JUMP_8BIT_MARIO", 0x2082, true, true, false},
    {"hammer_swing", "HAMMER_SWING_1", 0x2115, true, false, true},
    {"hammer_strike", "HAMMER_STRIKE_1", 0x2118, true, false, true},
    {"hammer_quake", "HAMMER_QUAKE_1", 0x211b, true, false, true},
    {"goombario_bonk", "GOOMBARIO_HEADBONK", 0x0281, false, false, false},
    {"kooper_shell", "KOOPER_SHELL_KICK", 0x0283, false, false, false},
    {"bombette_blast", "BOMBETTE_BLAST_LV1", 0x2016, false, false, false},
    {"parakarry_dive", "PARAKARRY_DIVE", 0x2005, false, false, false},
    {"bow_smack", "BOW_SMACK", 0x2019, false, false, false},
    {"lakilester_cloud", "LAKILESTER_MAKE_CLOUD_NINE", 0x201d, false, false, false},
    {"star_beam", "LOOP_USE_STAR_BEAM", 0x0248, false, false, false},
    {"peach_beam", "LOOP_USE_PEACH_BEAM", 0x0249, false, false, false},
    {"coin_pickup", "COIN_PICKUP", 0x0211, true, false, false},
    {"menu_move", "MENU_CHANGE_SELECTION", 0x00c7, true, false, false},
    {"attack_fx_a", "LIFE_SHROOM_CHIME", 0x0372, false, false, false},
};

const float kTtydHp[9] = {2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 12.0f};
const float kTtydAtk[9] = {1.0f, 1.2f, 1.8f, 2.4f, 3.0f, 3.4f, 3.8f, 4.4f, 5.2f};
const float kPm64Hp[9] = {3.0f, 3.0f, 4.0f, 6.0f, 7.0f, 9.0f, 8.0f, 11.0f, 10.0f};
const float kPm64Atk[9] = {1.0f, 1.0f, 2.0f, 2.0f, 3.0f, 3.0f, 3.0f, 4.0f, 5.0f};

std::string ToLowerAscii(const char* text) {
    std::string out;
    if (text == nullptr) {
        return out;
    }
    for (const char* p = text; *p != '\0'; p++) {
        out.push_back(static_cast<char>(tolower(static_cast<unsigned char>(*p))));
    }
    return out;
}

}  // namespace

const PartnerInfo* GetPartnerTable(int* count) {
    if (count != nullptr) {
        *count = PARTNER_COUNT;
    }
    return kPartners;
}

const PartnerInfo* GetPartnerInfo(int partnerId) {
    if (partnerId < 1 || partnerId > PARTNER_COUNT) {
        return nullptr;
    }
    return &kPartners[partnerId - 1];
}

const SpiritInfo* GetSpiritTable(int* count) {
    if (count != nullptr) {
        *count = SPIRIT_COUNT;
    }
    return kSpirits;
}

const BossInfo* GetBossTable(int* count) {
    if (count != nullptr) {
        *count = BOSS_COUNT;
    }
    return kBosses;
}

const DojoInfo* GetDojoTable(int* count) {
    if (count != nullptr) {
        *count = DOJO_COUNT;
    }
    return kDojo;
}

const EnemyInfo* GetEnemyTable(int* count) {
    if (count != nullptr) {
        *count = ENEMY_COUNT;
    }
    return kEnemies;
}

const NewcomerInfo* GetNewcomerTable(int* count) {
    if (count != nullptr) {
        *count = NEWCOMER_COUNT;
    }
    return kNewcomers;
}

const BadgeInfo* GetBadgeTable(int* count) {
    if (count != nullptr) {
        *count = BADGE_COUNT;
    }
    return kBadges;
}

const FoodInfo* GetFoodTable(int* count) {
    if (count != nullptr) {
        *count = FOOD_COUNT;
    }
    return kFood;
}

const RecipeInfo* GetRecipeTable(int* count) {
    if (count != nullptr) {
        *count = RECIPE_COUNT;
    }
    return kRecipes;
}

const SoundEntry* GetSoundTable(int* count) {
    if (count != nullptr) {
        *count = SOUND_ENTRY_COUNT;
    }
    return kSounds;
}

int ScaleStat(int value, int homeChapter, int targetChapter, bool isAttack) {
    if (value <= 0) {
        return 0;
    }
    homeChapter = std::min(std::max(homeChapter, 0), 8);
    targetChapter = std::min(std::max(targetChapter, 0), 8);
    const float ratio = isAttack ? (kTtydAtk[targetChapter] / kPm64Atk[homeChapter]) : (kTtydHp[targetChapter] / kPm64Hp[homeChapter]);
    int result = static_cast<int>(value * ratio + 0.5f);
    if (isAttack) {
        const int cap = static_cast<int>(kTtydAtk[targetChapter] * 1.3f + 0.5f);
        result = std::min(result, std::max(cap, 1));
    }
    return std::max(result, 1);
}

int DepthOfLevel(int level) {
    if (level <= 1) {
        return 0;
    }
    return std::min(std::max(level / 3, 0), 8);
}

int FindEnemyCousin(const char* unitName, const char* englishName, uint32_t pickSeed) {
    const std::string unitLow = ToLowerAscii(unitName);
    const std::string engLow = ToLowerAscii(englishName);
    std::vector<int> matches;
    for (int i = 0; i < ENEMY_COUNT; i++) {
        const std::string candEng = ToLowerAscii(kEnemies[i].english);
        const std::string candTok = kEnemies[i].unitToken;
        if ((!engLow.empty() && engLow == candEng) || (!unitLow.empty() && unitLow == candTok)) {
            matches.push_back(i);
        }
    }
    if (!matches.empty()) {
        return matches[pickSeed % matches.size()];
    }
    // Secondary substring match on localized enemy name or unit token.
    for (int i = 0; i < ENEMY_COUNT; i++) {
        const std::string candEng = ToLowerAscii(kEnemies[i].english);
        if (!engLow.empty() && engLow.find(candEng) != std::string::npos) {
            matches.push_back(i);
        } else if (!unitLow.empty() && unitLow.find(kEnemies[i].unitToken) != std::string::npos) {
            matches.push_back(i);
        }
    }
    return matches.empty() ? -1 : matches[pickSeed % matches.size()];
}

}  // namespace pm64_guests
}  // namespace pce
