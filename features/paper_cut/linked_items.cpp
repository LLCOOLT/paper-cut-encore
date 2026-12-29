// What the linked Paper Mario 64 ROM adds to the bag: Rowf's badges and Tayce T.'s dishes with their ingredients
// (port/pm64_media.h has the lists, the ROM the words and the numbers). They are rows of the game's own item table, as
// Paper Cut's other new items are (new_items/items.h): sold, cooked, worn and eaten in the game's own menus.
// Zess T. cooks by her script's lists, so Tayce T.'s recipes are put into them. Rowf stands in Rogueport's plaza, drawn as
// that game draws him, sells what the settings switch on and hands over the parcel of the badges of the player's own save
// of that game (port/pm64_gift.h).
#include "linked_items.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "../add_on/scriptarray/scriptarray.h"
#include "angelscript.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/script.h"
#include "as/string.h"
#include "encore/items.h"
#include "field_numbers.h"
#include "encore/steady.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "linked_members.h"
#include "linked_sprite.h"
#include "new_items/items.h"
#include "new_items/own_icons.h"
#include "pages/pages.h"
#include "port/battlex.h"
#include "port/gc_numbers.h"
#include "port/pm64.h"
#include "port/pm64_gift.h"
#include "port/pm64_media.h"
#include "port/pm64_save.h"
#include "port/pm64_text.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "star_haven/haven.h"
#include "star_haven/room_files.h"
#include "text_tags.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace linked {

using namespace pce;
typedef wld::fld::data::ItemData ItemData;
typedef wld::btl::data::WEAPON Weapon;

std::string GetBadgeId(int badge) { return "PCE_PM64_BADGE_" + std::to_string(badge); }
std::string GetFoodId(int food) { return "PCE_PM64_FOOD_" + std::to_string(food); }

int CountWornBadge(int badge) {
    // The setting is Rowf and his stock. Who wears one of the Attack FX hears it without that too.
    const bool isSound = badge >= BADGE_ATTACK_FX && badge < BADGE_DIZZY_STOMP;
    if (pouch::g_PouchData == nullptr || (isSound ? portPm64Linked() == PM64_NONE || portStateSyncOn() : !portPm64BadgesActive())) {
        return 0;
    }
    const std::string id = GetBadgeId(badge);
    return static_cast<int>(std::count(std::begin(pouch::g_PouchData->equipBadges), std::end(pouch::g_PouchData->equipBadges), id));
}

namespace {

/** This game's name of an item of the GameCube game or of Paper Mario 64's; "" for one that isn't here. */
std::string GetItem(int number) {
    if (portPm64FoodIs(number)) {
        return GetFoodId(number - PORT_PM64_FOOD_MIN);
    }
    const char* const name = number > 0 ? field::GetItemName(number) : nullptr;
    return name != nullptr ? name : "";
}

// ---- The rows ----

/** The ROM's picture at this place of its icons: 32 by 32 with 16 colours, as a sticker of this game. */
bool ReadPicture(unsigned at, u8* rgba) {
    const int SIDE = 32;
    size_t size = 0;
    const uint8_t* const icons = portPm64Segment(PM64_SEG_ICONS, &size);
    if (icons == nullptr || at + SIDE * SIDE / 2 + 32 > size) {
        return false;
    }
    const uint8_t* const pixels = icons + at;
    const uint8_t* const colours = pixels + SIDE * SIDE / 2;
    // Each pixel twice as large, with its corners cut by its neighbours, so that the picture has no steps at this size.
    const auto get = [&](int x, int y, float* to) {
        x = std::clamp(x, 0, SIDE - 1);
        y = std::clamp(y, 0, SIDE - 1);
        const int c = pixels[(y * SIDE + x) / 2] >> (x & 1 ? 0 : 4) & 15;
        const unsigned v = static_cast<unsigned>(colours[c * 2]) << 8 | colours[c * 2 + 1];
        to[3] = v & 1 ? 1.0f : 0.0f;
        for (int k = 0; k < 3; k++) {
            to[k] = static_cast<float>(v >> (11 - 5 * k) & 31) * 255.0f / 31.0f * to[3];
        }
    };
    const int FINE = 4, WIDE = SIDE * FINE;
    std::vector<uint8_t> fine(static_cast<size_t>(WIDE) * WIDE * 4);
    int left = WIDE, right = -1, top = WIDE, bottom = -1;
    for (int y = 0; y < WIDE; y++) {
        for (int x = 0; x < WIDE; x++) {
            const float sx = (x + 0.5f) / FINE - 0.5f, sy = (y + 0.5f) / FINE - 0.5f;
            const int ix = static_cast<int>(floorf(sx)), iy = static_cast<int>(floorf(sy));
            float sum[4] = {};
            for (int k = 0; k < 4; k++) {
                float one[4];
                get(ix + (k & 1), iy + (k >> 1), one);
                const float share = (k & 1 ? sx - ix : 1.0f - (sx - ix)) * (k >> 1 ? sy - iy : 1.0f - (sy - iy));
                for (int c = 0; c < 4; c++) {
                    sum[c] += one[c] * share;
                }
            }
            if (sum[3] < 0.5f) {
                continue;
            }
            uint8_t* const to = &fine[static_cast<size_t>(y * WIDE + x) * 4];
            for (int c = 0; c < 3; c++) {
                to[c] = static_cast<uint8_t>(sum[c] / sum[3] + 0.5f);
            }
            to[3] = 255;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
    }
    if (right < left) {
        return false;
    }
    const int width = right - left + 1, height = bottom - top + 1;
    std::vector<uint8_t> cut(static_cast<size_t>(width) * height * 4);
    for (int y = 0; y < height; y++) {
        memcpy(&cut[static_cast<size_t>(y) * width * 4], &fine[static_cast<size_t>((top + y) * WIDE + left) * 4], static_cast<size_t>(width) * 4);
    }
    return portStickerFromPictureFill(cut.data(), width, height, new_items::ICON_SIZE, 0.84f, rgba) != 0;
}

/** The item shows the ROM's own picture; `like`: the game's, for while there is none. */
void PutPicture(const std::string& id, const char* like, unsigned at) {
    if (ItemData* const row = const_cast<ItemData*>(new_items::GetRow(id)); row != nullptr && like != nullptr) {
        row->icon = new_items::PutIcon("ICON_" + id, like, [at](u8* rgba) { return ReadPicture(at, rgba); });
    }
}

void PutBadges() {
    char name[96], text[640];
    for (int i = 0; i < portPm64BadgeCount(); i++) {
        const Pm64Badge& known = *portPm64BadgeInfo(i);
        new_items::Badge badge;
        badge.id = GetBadgeId(i);
        badge.look = GetItem(known.looks);
        badge.label = "LINKED_BADGE_" + std::to_string(i);
        for (int k = 0; k < PORT_PM64_BADGE_GRANTS && known.grants[k] != 0; k++) {
            badge.grants.push_back(GetItem(known.grants[k]));
        }
        const ItemData* const look = new_items::GetRow(badge.look);
        Pm64Move move;
        badge.bp = portPm64Move(gPortPm64BadgeMoves[i], &move) && move.costBP > 0 ? move.costBP : look != nullptr ? look->needBp : 1;
        badge.price = new_items::GetPrice(badge.bp);
        portPm64BadgeText(portPm64BadgeId(i), name, sizeof(name), text, sizeof(text));
        features::SetText(badge.label, paper_cut::ToGameText(name));
        features::SetText(badge.label + "_ABOUT", paper_cut::ToGameText(text));
        if (!new_items::PutBadge(badge)) {
            fprintf(stderr, "[linked items] no place for the badge %s (%s)\n", known.english, badge.look.c_str());
        } else if (look != nullptr) {
            PutPicture(badge.id, look->icon, known.icon);
        }
    }
}

void PutFood() {
    char name[96], text[640];
    for (int i = 0; i < portPm64FoodCount(); i++) {
        const Pm64Food& food = *portPm64FoodInfo(i);
        int hp, fp;
        portPm64FoodRestores(PORT_PM64_FOOD_MIN + i, &hp, &fp);
        Pm64Item item;
        const int sell = portPm64Item(food.pm64, &item) && item.sellValue > 0 ? item.sellValue : food.sell;
        const std::string id = GetFoodId(i), look = GetItem(food.looks), label = "LINKED_FOOD_" + std::to_string(i);
        portPm64FoodText(PORT_PM64_FOOD_MIN + i, name, sizeof(name), text, sizeof(text));
        features::SetText(label, paper_cut::ToGameText(name));
        features::SetText(label + "_ABOUT", paper_cut::ToGameText(text));
        const bool isThrown = food.kind == PM64_FOOD_THROWN;
        // (as Rowf has it: three times what that game's shops pay, 4 at least)
        if (!new_items::PutDish(id.c_str(), look.c_str(), label, isThrown ? 0 : hp, fp, std::max(sell * 3, 4))) {
            fprintf(stderr, "[linked items] no place for %s (%s)\n", food.english, look.c_str());
            continue;
        }
        ItemData* const row = const_cast<ItemData*>(new_items::GetRow(id));
        row->tradePrice = static_cast<u16>(sell);
        row->statField = food.field != 0;
        unsigned at = 0;
        int frame = 0;
        if (portPm64FoodIcon(PORT_ICON_PM64_BASE + PORT_PM64_BADGE_COUNT + i, &at, &frame)) {
            PutPicture(id, row->icon, at);
        }
        if (isThrown) {
            const ItemData* const like = new_items::GetRow(look);
            row->kind = like->kind;
        }
    }
}

/** The rows and their words, as often as the game reads its items anew and as another ROM or language comes. */
void PutRows() {
    static const ItemData* s_Table = nullptr;
    static unsigned s_Words = ~0u;
    const ItemData* const table = wld::fld::data::GetItemTable();
    const unsigned words = portPm64WordsKey();
    if (table == nullptr || table->id == nullptr || new_items::GetRow("ITEM_BADGE_MUSIC_CHANGE") == nullptr || (table == s_Table && words == s_Words)) {
        return;
    }
    if (table != s_Table || words != s_Words) {
        s_Table = table;
        s_Words = words;
        PutBadges();
        PutFood();
        new_items::Refresh();
    }
}

// ---- What they do in a battle ----

const int RANDOM_FOODS[] = {PORT_PM64_DISHES - 2, PORT_PM64_DISHES - 1};  // the Kooky Cookie and the Strange Cake
enum { SHOCKING, HIDDEN, ASLEEP };

Weapon& GetFoodWeapon(int food) {
    static Weapon s_Weapons[PORT_PM64_FOODS];  // (battles keep pointers to them)
    return s_Weapons[food];
}

void SetRandomEffect(Weapon* weapon, int effect) {
    const int turns = 3;
    weapon->m_BiribiriRate = effect == SHOCKING ? 100 : 0;
    weapon->m_BiribiriTurn = effect == SHOCKING ? turns : 0;
    weapon->m_TransRate = effect == HIDDEN ? 100 : 0;
    weapon->m_TransTurn = effect == HIDDEN ? turns : 0;
    weapon->m_SleepRate = effect == ASLEEP ? 100 : 0;
    weapon->m_SleepTurn = effect == ASLEEP ? turns : 0;
}

void PutWeapons() {
    const Weapon* const dish = wld::btl::data::GetWeapon("ITEM_WEAPON_KARARINA_PASTA");  // (restores HP and FP and does more)
    if (dish == nullptr || wld::btl::data::GetWeapon(GetFoodId(0).c_str()) != nullptr) {
        return;
    }
    const auto getWeapon = [](int item) {
        const ItemData* const row = new_items::GetRow(GetItem(item));
        return row != nullptr && row->weapon != nullptr ? wld::btl::data::GetWeapon(row->weapon) : nullptr;
    };
    for (int i = 0; i < portPm64FoodCount(); i++) {
        const Pm64Food& food = *portPm64FoodInfo(i);
        const ItemData* const row = new_items::GetRow(GetFoodId(i));
        if (row == nullptr) {
            continue;
        }
        const Weapon* const look = getWeapon(food.looks);
        Weapon& weapon = GetFoodWeapon(i);
        weapon = food.kind == PM64_FOOD_THROWN && look != nullptr ? *look : *dish;
        weapon.m_ItemId = row->id;
        if (food.kind != PM64_FOOD_THROWN) {
            SetRandomEffect(&weapon, -1);
            weapon.m_AttackChangeRate = weapon.m_AttackChangeTurn = weapon.m_AttackChangeStrength = 0;
            weapon.m_DefenceChangeRate = weapon.m_DefenceChangeTurn = weapon.m_DefenceChangeStrength = 0;
            weapon.m_RegenerationHpTurn = weapon.m_RegenerationFpTurn = weapon.m_ChargeTurn = 0;
            weapon.m_QuickRate = weapon.m_YokeyokeRate = weapon.m_CounterTurn = 0;
        }
        if (food.kind == PM64_FOOD_SODA && look != nullptr) {  // it cures what a Tasty Tonic does
            memcpy(&weapon.m_CureSleepRate, &look->m_CureSleepRate, offsetof(Weapon, m_WakeupRate) - offsetof(Weapon, m_CureSleepRate));
        } else if (food.kind == PM64_FOOD_RANDOM) {
            SetRandomEffect(&weapon, SHOCKING);
        }
        wld::btl::data::AddWeapon(row->weapon, &weapon);
    }
}

/** What the Kooky Cookie and the Strange Cake do is picked again in every turn. Only for who has one. */
void PickEffects() {
    static int s_Turn = -1;
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    const int turn = work != nullptr && work->m_Active ? work->m_Turn : -1;
    if (turn == s_Turn) {
        return;
    }
    s_Turn = turn;
    for (const int food : RANDOM_FOODS) {
        const auto& bag = pouch::g_PouchData->haveItems;
        if (turn < 0 || std::find(std::begin(bag), std::end(bag), GetFoodId(food)) == std::end(bag)) {
            continue;
        }
        const int roll = static_cast<int>(pce_GetSeed(static_cast<u32>(rand())) % 100);
        SetRandomEffect(&GetFoodWeapon(food), roll < 40 ? SHOCKING : roll < 80 ? HIDDEN : ASLEEP);
    }
}

/** Dizzy Stomp is the Sleepy Stomp that it stands for, but the enemy gets dizzy. With both badges on it is asleep, as ever. */
void SetDizzyStomp(bool isInBattle) {
    static Weapon* s_Weapon = nullptr;
    static Weapon s_Game;
    const auto& worn = pouch::g_PouchData->equipBadges;
    const std::string sleepy = GetItem(GC_ITEM_SLEEPY_STOMP);
    const bool isOn = isInBattle && CountWornBadge(BADGE_DIZZY_STOMP) > 0 && std::find(std::begin(worn), std::end(worn), sleepy) == std::end(worn);
    if (isOn == (s_Weapon != nullptr)) {
        return;
    }
    if (!isOn) {
        s_Weapon->m_MsgName = s_Game.m_MsgName;
        s_Weapon->m_MsgExplain = s_Game.m_MsgExplain;
        s_Weapon->m_GuruguruRate = s_Game.m_GuruguruRate;
        s_Weapon->m_GuruguruTurn = s_Game.m_GuruguruTurn;
        s_Weapon->m_SleepRate = s_Game.m_SleepRate;
        s_Weapon->m_SleepTurn = s_Game.m_SleepTurn;
        s_Weapon = nullptr;
        return;
    }
    const ItemData* const row = new_items::GetRow(sleepy);
    s_Weapon = row != nullptr && row->weapon != nullptr ? const_cast<Weapon*>(wld::btl::data::GetWeapon(row->weapon)) : nullptr;
    if (s_Weapon == nullptr) {
        return;
    }
    s_Game = *s_Weapon;
    char name[96], text[640];
    portPm64DizzyStompText(name, sizeof(name), text, sizeof(text));
    features::SetText("LINKED_DIZZY_STOMP", paper_cut::ToGameText(name));
    features::SetText("LINKED_DIZZY_STOMP_ABOUT", paper_cut::ToGameText(text));
    s_Weapon->m_MsgName = "LINKED_DIZZY_STOMP";
    s_Weapon->m_MsgExplain = "LINKED_DIZZY_STOMP_ABOUT";
    s_Weapon->m_GuruguruRate = s_Game.m_SleepRate > 0 ? s_Game.m_SleepRate : 100;
    s_Weapon->m_GuruguruTurn = s_Game.m_SleepTurn > 0 ? s_Game.m_SleepTurn : 2;
    s_Weapon->m_SleepRate = s_Weapon->m_SleepTurn = 0;
}

/** What the badges do that do none of this game's things (Peekaboo: enemy_hp/enemy_hp.cpp, the sounds: linked_sounds.cpp). */
void UpdateBadges() {
    static bool s_WasBattle = false;
    static int s_Taken = 0, s_Worn = 0;
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    const bool isBattle = work != nullptr && work->m_Active;
    SetDizzyStomp(isBattle);
    if (isBattle) {
        s_Taken = static_cast<int>(work->m_MarioDamageTaken);
        s_Worn = CountWornBadge(BADGE_PAY_OFF);
    } else if (s_WasBattle && s_Worn > 0 && s_Taken > 0 && pouch::g_PouchData->encount.battleInfo.m_Result == wld::btl::BATTLERESULT_WIN) {
        // Pay-Off: a coin for each point of damage Mario took, for every one he wears.
        // (a purse that holds more than 999 already keeps what it has)
        const int coins = pouch::g_PouchData->coin;
        pouch::g_PouchData->coin = static_cast<s16>(std::min(coins + s_Taken * s_Worn, std::max(coins, 999)));
        fprintf(stderr, "[linked items] Pay-Off: %d coins\n", s_Taken * s_Worn);
    }
    s_WasBattle = isBattle;
}

// ---- Tayce T.'s recipes in Zess T.'s script ----

CScriptArray* FindRecipes(const char* list) {
    for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        if (!script->m_Built || script->m_Module == nullptr || strstr(script->m_Path, "gor_01_Cooking") == nullptr) {
            continue;
        }
        for (asUINT i = 0; i < script->m_Module->GetGlobalVarCount(); i++) {
            const char* name = nullptr;
            int type = 0;
            if (script->m_Module->GetGlobalVar(i, &name, nullptr, &type) < 0 || name == nullptr || strcmp(name, list) != 0) {
                continue;
            }
            const asITypeInfo* const info = script->m_Module->GetEngine()->GetTypeInfoById(type);
            void* const address = script->m_Module->GetAddressOfGlobalVar(i);
            if (info != nullptr && strcmp(info->GetName(), "array") == 0 && address != nullptr) {
                return (type & asTYPEID_OBJHANDLE) != 0 ? *static_cast<CScriptArray**>(address) : static_cast<CScriptArray*>(address);
            }
        }
    }
    return nullptr;
}

asIScriptObject* GetRecipe(CScriptArray* recipes, asUINT index) {
    void* const element = recipes->At(index);
    return element != nullptr && (recipes->GetElementTypeId() & asTYPEID_OBJHANDLE) != 0 ? *static_cast<asIScriptObject**>(element)
                                                                                         : static_cast<asIScriptObject*>(element);
}

as::string* GetProperty(asIScriptObject* recipe, const char* name) {
    for (asUINT i = 0; recipe != nullptr && i < recipe->GetPropertyCount(); i++) {
        if (strcmp(recipe->GetPropertyName(i), name) == 0) {
            return static_cast<as::string*>(recipe->GetAddressOfProperty(i));
        }
    }
    return nullptr;
}

/** A recipe before the others: that way ours for a pair wins, and the end of the list stays with who else adds to it. */
asIScriptObject* AddRecipe(CScriptArray* recipes) {
    asIScriptEngine* const engine = recipes->GetArrayObjectType()->GetEngine();
    asITypeInfo* const type = recipes->GetArrayObjectType()->GetSubType();
    void* recipe = type != nullptr ? engine->CreateScriptObject(type) : nullptr;
    if (recipe == nullptr) {
        return nullptr;
    }
    recipes->InsertAt(0, (recipes->GetElementTypeId() & asTYPEID_OBJHANDLE) != 0 ? static_cast<void*>(&recipe) : recipe);
    engine->ReleaseScriptObject(recipe, type);
    return GetRecipe(recipes, 0);
}

struct Entry {
    std::string first, second, dish;
};
std::vector<Entry> GetEntries(bool isPair) {
    std::vector<Entry> entries;
    int a, b, out;
    for (int i = 0; portPm64RecipeAt(i, &a, &b, &out) >= 0; i++) {
        const Entry entry = {GetItem(a), GetItem(b), GetItem(out)};
        if ((b != 0) == isPair && !entry.first.empty() && !entry.dish.empty() && (b == 0 || !entry.second.empty())) {
            entries.push_back(entry);
        }
    }
    return entries;
}

void UpdateRecipes() {
    static bool s_HasFailed = false;
    static int s_Wait = 0;
    if (s_HasFailed || !(pouch::g_PouchData->mapName == "gor_01") || !features::IsFieldFree() || --s_Wait > 0) {
        return;
    }
    s_Wait = 20;
    for (const bool isPair : {false, true}) {
        CScriptArray* const recipes = FindRecipes(isPair ? "cooking_x2" : "cooking_x1");
        if (recipes == nullptr || recipes->GetSize() == 0) {
            continue;
        }
        const char* const FIRST = isPair ? "item1" : "item";
        const std::vector<Entry> entries = GetEntries(isPair);
        const as::string* const first = GetProperty(GetRecipe(recipes, 0), FIRST);
        const as::string* const dish = GetProperty(GetRecipe(recipes, 0), isPair ? "cook" : "cook_lv1");
        const bool isIn = !entries.empty() && first != nullptr && dish != nullptr && entries.back().first == first->c_str() && entries.back().dish == dish->c_str();
        if (isIn == (portPm64FoodActive() != 0) || entries.empty()) {
            continue;
        }
        if (isIn) {
            recipes->RemoveRange(0, static_cast<asUINT>(entries.size()));
            continue;
        }
        for (const Entry& entry : entries) {
            asIScriptObject* const recipe = AddRecipe(recipes);
            bool isSet = false;
            const auto set = [recipe](const char* property, const std::string& value) {
                as::string* const text = GetProperty(recipe, property);
                if (text != nullptr) {
                    *text = value.c_str();
                }
                return text != nullptr;
            };
            if (isPair) {
                isSet = set("item1", entry.first) && set("item2", entry.second) && set("cook", entry.dish);
            } else {
                isSet = set("item", entry.first) && set("cook_lv1", entry.dish) && set("cook_lv2", entry.dish);
            }
            if (!isSet) {
                if (recipe != nullptr) {
                    recipes->RemoveAt(0);
                }
                s_HasFailed = true;
                fprintf(stderr, "[linked items] Zess T.'s recipes are not what they were thought to be: none of Tayce T.'s\n");
                return;
            }
        }
        fprintf(stderr, "[linked items] %d of Tayce T.'s recipes%s, %d in all\n", static_cast<int>(entries.size()), isPair ? " for two" : "",
                static_cast<int>(recipes->GetSize()));
    }
}

// ---- Rowf ----

const char ROWF[] = "linked_rowf";
const char PLACE[] = "gor_01";

/** Badges first, then the ingredients. */
std::vector<std::string> GetStock() {
    std::vector<std::string> stock;
    for (int i = 0; portPm64BadgesActive() != 0 && i < portPm64BadgeCount(); i++) {
        const int id = portPm64BadgeId(i);
        const bool isSpin = id == PORT_PM64_BADGE_SPEEDY_SPIN || id == PORT_PM64_BADGE_SPIN_ATTACK || id == PORT_PM64_BADGE_DIZZY_ATTACK;
        if (!isSpin || GetSetting("pm64_spin", 0, 0, 1) != 0) {
            stock.push_back(GetBadgeId(i));
        }
    }
    for (int i = PORT_PM64_DISHES; portPm64FoodActive() != 0 && i < portPm64FoodCount(); i++) {
        stock.push_back(GetFoodId(i));
    }
    return stock;
}

std::u16string GetLine(const char* english) { return paper_cut::ToGameText(portTrMessage(english)); }

void Buy(const std::string& id) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const int price = new_items::GetRow(id)->price;
    const char* answer = "Thank you! Anything else?";
    if (pouch.coin < price) {
        answer = "Oh, you don't have\nenough coins.";
    } else if (!pouch::AddItem(id.c_str())) {
        answer = id.find("FOOD") != std::string::npos ? "You can't carry\nany more items!" : "You can't carry\nany more badges!";
    } else {
        pouch.coin -= static_cast<s16>(price);
    }
    pages::Close();
    pages::OpenText(GetLine(answer));
}

/** The badges of the player's own save of that game, one of each, once for each file of this one. How many. */
int GiveParcel() {
    (void)portPm64SaveFound();  // (one that was picked is read here)
    if (portPm64GiftOn() == 0 || portPm64GiftOwned() == 0 || portPm64BadgesActive() == 0) {
        return 0;
    }
    const std::vector<std::string> stock = GetStock();
    int given = GetKept("pm64_gift");
    std::vector<std::string> names;
    for (int i = 0; i < portPm64BadgeCount() && i < PORT_PM64_GIFT_BADGES; i++) {
        const std::string id = GetBadgeId(i);
        if ((portPm64GiftOwned() >> i & 1) == 0 || (given >> i & 1) != 0 || std::find(stock.begin(), stock.end(), id) == stock.end()) {
            continue;
        }
        if (!pouch::AddItem(id.c_str())) {
            break;  // (the rest waits for the next talk)
        }
        given |= 1 << i;
        names.push_back(id);
    }
    if (!names.empty()) {
        Keep("pm64_gift", given);
        char text[128];
        if (names.size() == 1) {
            snprintf(text, sizeof(text), "%s", portTrMessage("You got a badge from the parcel!"));
        } else {
            snprintf(text, sizeof(text), portTrMessage("You got %d badges\nfrom the parcel!"), static_cast<int>(names.size()));
        }
        std::u16string said = paper_cut::ToGameText(text);
        for (size_t i = 0; i < names.size(); i++) {
            said += (i % 3 == 0 ? paper_cut::ToGameText("\n<k>\n<p>\n") : u"\n") + new_items::GetName(names[i]);
        }
        features::SetText("LINKED_ROWF_PARCEL", said + paper_cut::ToGameText("<k>"));
    }
    fprintf(stderr, "[linked items] Rowf's parcel: %d badges\n", static_cast<int>(names.size()));
    return static_cast<int>(names.size());
}

void OpenBadge(const std::string& id) {
    pages::Page page;
    page.text = [id] {
        const ItemData* const row = new_items::GetRow(id);
        const std::u16string about = pages::GetText(row->contentsLabel);
        return row->needBp > 0 ? pages::Format("NEW_ITEMS_SHOP_BADGE", {new_items::GetName(id), pages::Number(row->needBp), about, pages::Number(row->price)})
                               : pages::Format("NEW_ITEMS_SHOP_ROW", {new_items::GetName(id), pages::Number(row->price)}) + u"\n" + about;
    };
    page.rows = [id] { return std::vector<pages::Row>{{pages::GetText("NEW_ITEMS_SHOP_BUY"), [id] { Buy(id); }}}; };
    pages::Open(page);
}

/** Says what he says first; the stall itself opens after it. True: he has a parcel. */
bool Greet() {
    as::Context::current()->done();
    features::SetText("LINKED_ROWF_HELLO", GetLine("Hello there! I'm Rowf. I've come\nall the way from Toad Town\nwith my badges.<p>"
                                                    "Badges like these you won't\nfind anywhere around here!\nHave a look!<k>"));
    features::SetText("LINKED_ROWF_BYE", GetLine("Come again!<k>"));
    features::SetText("LINKED_ROWF_GIFT", GetLine("Oh, and a parcel came for you\nfrom Toad Town: the badges\nyou had back home!<p>"
                                                   "I've put them with your\nbadges. One of each, on me!<k>"));
    return GiveParcel() > 0;
}

void OpenStall() {
    as::Context::current()->done();
    pages::CloseAll();
    pages::Page page;
    page.text = [] { return pages::Format("NEW_ITEMS_SHOP_TEXT", {pages::Number(pouch::g_PouchData->coin)}); };
    page.rows = [] {
        std::vector<pages::Row> rows;
        for (const std::string& id : GetStock()) {
            rows.push_back({pages::Format("NEW_ITEMS_SHOP_ROW", {new_items::GetName(id), pages::Number(new_items::GetRow(id)->price)}), [id] { OpenBadge(id); }});
        }
        return rows;
    };
    pages::Open(page);
}

as::RegisterNamespace s_Namespace("linked_items");
as::RegisterGlobalFunction s_Greet("linked_items", asFUNCTION(Greet), "bool Greet()");
as::RegisterGlobalFunction s_OpenStall("linked_items", asFUNCTION(OpenStall), "void OpenStall()");

/** Where he has his stall: in Star Haven once it is open. */
const char* GetStallMap() { return star_haven::IsOpen() ? star_haven::ROOM : PLACE; }
f32 GetStallZ() {
    as::Context::current()->done();
    return star_haven::IsHere() ? 10.0f : -21.0f;
}
as::RegisterGlobalFunction s_StallZ("linked_items", asFUNCTION(GetStallZ), "as_f32 GetStallZ()");

wld::fld::npc::Npc* GetRowf() {
    const auto* const field = wld::fld::g_Manager;
    return field != nullptr && field->m_NpcManager != nullptr ? field->m_NpcManager->find(ROWF) : nullptr;
}

/** He comes with chapter 1, while he has something to sell. */
void UpdateRowf() {
    if (features::IsModeOn() || !(pouch::g_PouchData->mapName == GetStallMap()) || !features::IsFieldFree() || GetRowf() != nullptr || GetStock().empty() ||
        !pouch::GswEvent().CompareLE(as::string("STG1_00"))) {
        return;  // (once he has come he stays until the player leaves the place)
    }
    static as::ScriptHandle s_Script;
    static bool s_IsTried = false;
    if (s_Script.get() == nullptr && !s_IsTried) {
        s_IsTried = true;
        s_Script = features::LoadScript("paper_cut/linked_rowf.as");
    }
    static as::ContextHandle s_Context;
    const as::Context* const context = s_Context.get();
    if (s_Script.get() != nullptr && (context == nullptr || context->m_State != as::Context::STATE_RUNNING)) {
        s_Context = as::g_Manager->createNamedContext("linked_rowf", s_Script, "void linked_items::Enter()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

void DrawRowf() {
    static Sprite s_Sprite(false);
    static bool s_IsShown = false;
    wld::fld::npc::Npc* const rowf = features::IsInGame() && pouch::g_PouchData != nullptr && pouch::g_PouchData->mapName == GetStallMap() ? GetRowf() : nullptr;
    wld::base::Model* const model = rowf != nullptr ? rowf->m_ModelLoads.m_Model.get() : nullptr;
    if (model == nullptr) {
        if (s_IsShown) {
            s_Sprite.Update(nullptr, -1, 0);
            s_IsShown = false;
        }
        return;
    }
    s_IsShown = true;
    const Doing doing = GetDoing(model);
    s_Sprite.Update(model, PM64_SPR_ROWF, doing == DOING_TALK ? 4 : doing == DOING_WALK || doing == DOING_RUN ? 2 : 1);
}
AfterWorld s_Drawn(DrawRowf);

/** The dishes that Mario has had, a bit each: they come only from Zess T. */
void UpdateCooked() {
    static int s_Wait = 0;
    if (--s_Wait > 0 || !(pouch::g_PouchData->mapName == "gor_01") || portPm64Linked() == PM64_NONE) {
        return;
    }
    s_Wait = 30;
    const int before = GetKept("pm64_cooked");
    int cooked = before;
    for (const std::string& item : pouch::g_PouchData->haveItems) {
        for (int i = 0; i < PORT_PM64_DISHES; i++) {
            cooked |= item == GetFoodId(i) ? 1 << i : 0;
        }
    }
    if (cooked != before) {
        Keep("pm64_cooked", cooked);
    }
}

features::EachFrame s_Frame([] {
    PutRows();
    PutWeapons();
    if (!features::IsInGame() || pouch::g_PouchData == nullptr) {
        return;
    }
    PickEffects();
    UpdateBadges();
    UpdateRecipes();
    UpdateCooked();
    UpdateRowf();
});

}  // namespace
}  // namespace linked

extern "C" {

// (the rows of this game's table are written above, as the game has read it)
void portPm64FoodFill(void) {}

int portPm64FoodCooked(int id) {
    const int dish = id - PORT_PM64_FOOD_MIN;
    return dish >= 0 && dish < PORT_PM64_DISHES && pouch::g_PouchData != nullptr && (linked::GetKept("pm64_cooked") >> dish & 1) != 0;
}

}  // extern "C"

/** The dish's number, -1: another item. */
static int GetDish(const char* id) {
    static const char PREFIX[] = "PCE_PM64_FOOD_";
    if (id == nullptr || strncmp(id, PREFIX, sizeof(PREFIX) - 1) != 0) {
        return -1;
    }
    const int dish = atoi(id + sizeof(PREFIX) - 1);
    return dish < PORT_PM64_DISHES ? dish : -1;
}
bool pce_IsLinkedDish(const char* id) { return GetDish(id) >= 0 && portPm64FoodActive() != 0; }
bool pce_IsLinkedDishCooked(const char* id) { return portPm64FoodCooked(PORT_PM64_FOOD_MIN + GetDish(id)) != 0; }

s32 pce_TakeLinkedBadgeFp(const char* id, bool isTripleDip, s32* count) {
    using namespace linked;
    const std::string DOUBLE_DIP = "ITEM_BADGE_2KAI_ITEM";
    if (!portPm64BadgesActive() || (!isTripleDip && id == DOUBLE_DIP)) {
        return 0;
    }
    s32 taken = 0, fp = 0, own = 0;
    for (const auto& worn : pouch::g_PouchData->equipBadges) {
        own += worn == DOUBLE_DIP;
        for (int i = 0; i < portPm64BadgeCount(); i++) {
            if (worn != GetBadgeId(i)) {
                continue;
            }
            s32 copies = 0;
            for (int k = 0; k < PORT_PM64_BADGE_GRANTS && portPm64BadgeInfo(i)->grants[k] != 0; k++) {
                copies += GetItem(portPm64BadgeInfo(i)->grants[k]) == id;
            }
            const bool isOwn = isTripleDip ? portPm64BadgeId(i) == PORT_PM64_BADGE_TRIPLE_DIP : copies > 0;
            if (isOwn && (!isTripleDip || fp == 0)) {
                fp += portPm64BadgeMoveFp(portPm64BadgeId(i));
            }
            taken += copies;
        }
    }
    if (isTripleDip && own >= 2) {
        return 0;  // the game's own two give it
    }
    if (fp > 0) {
        *count = isTripleDip ? 0 : *count - taken;
    }
    return fp;
}
