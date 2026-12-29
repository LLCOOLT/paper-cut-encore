// Zess T.'s new dishes: rows in the item table, a weapon for each (what eating it does in a battle), and their pairs in
// the list of recipes of her script.
#include <stdio.h>
#include <string.h>

#include <new>
#include <vector>

#include "../add_on/scriptarray/scriptarray.h"
#include "angelscript.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/script.h"
#include "as/string.h"
#include "encore/features.h"
#include "encore/items.h"
#include "items.h"
#include "pages/pages.h"
#include "pouch/pouch.h"
#include "wld/btl/data/unit_data.h"

namespace pce {
namespace new_items {
namespace {

typedef wld::btl::data::WEAPON Weapon;

/** What a dish does for some turns, besides the HP and FP. */
struct Effects {
    s32 attack = 0, attackTurns = 0;
    s32 defence = 0, defenceTurns = 0;
    s32 regenHp = 0, regenFp = 0, regenTurns = 0;
    s32 charge = 0;
    s32 dodgyTurns = 0, fastTurns = 0, invisibleTurns = 0, paybackTurns = 0;
};
struct Dish {
    const char* id;  // behind "PCE_DISH_", and behind "NEW_ITEMS_" the label of the name
    const char* first;
    const char* second;
    const char* look;
    s32 hp, fp;
    Effects effects;
};

Effects Attack(s32 value, s32 turns, s32 defence = 0) {
    Effects effects;
    effects.attack = value;
    effects.defence = defence;
    effects.attackTurns = turns;
    effects.defenceTurns = defence != 0 ? turns : 0;
    return effects;
}
Effects Defence(s32 value, s32 turns) {
    Effects effects;
    effects.defence = value;
    effects.defenceTurns = turns;
    return effects;
}
Effects Regen(s32 hp, s32 fp, s32 turns) {
    Effects effects;
    effects.regenHp = hp;
    effects.regenFp = fp;
    effects.regenTurns = turns;
    return effects;
}
Effects Only(s32 Effects::*effect, s32 value) {
    Effects effects;
    effects.*effect = value;
    return effects;
}

const std::vector<Dish>& GetDishes() {
    static const std::vector<Dish> s_Dishes = {
        {"CANNON_CAKE", "ITEM_USE_DEKADEKA_DRINK", "ITEM_USE_BASE_OF_SWEETS", "ITEM_USE_MOUSSE_CAKE", 5, 0, Attack(2, 3, -1)},
        {"ARMOR_STEW", "ITEM_USE_KATIKATI_KOURA", "ITEM_USE_SINABITA_KINOKO", "ITEM_USE_TEA_KINOKO", 5, 0, Defence(2, 3)},
        {"WIND_TEA", "ITEM_USE_KAMEKAME_HAPPA", "ITEM_USE_SUKKIRI_DRINK", "ITEM_USE_KAMEKAME_TEA", 0, 0, Regen(2, 2, 5)},
        {"CHARMED_CREPE", "ITEM_USE_BASE_OF_SWEETS", "ITEM_USE_GURUGURU_MEMAWASHI", "ITEM_USE_KINOKO_CRAPE", 5, 0, Only(&Effects::dodgyTurns, 3)},
        {"LEECH_LINGUINE", "ITEM_USE_RAW_PASTA", "ITEM_USE_SUITOORU", "ITEM_USE_SPAGHETTI", 10, 5, Regen(1, 0, 4)},
        {"ENCORE_PARFAIT", "ITEM_USE_PICHI_PEACH", "ITEM_USE_STOP_WATCH", "ITEM_USE_FRUIT_PARFAIT", 0, 5, Only(&Effects::fastTurns, 2)},
        {"RUSH_CURRY", "ITEM_USE_RED_KARARING", "ITEM_USE_DEKADEKA_DRINK", "ITEM_USE_HOT_SOUP", 3, 0, Attack(3, 2)},
        {"CHARGE_COOKIES", "ITEM_USE_BASE_OF_SWEETS", "ITEM_USE_KAMINARI_GOROGORO", "ITEM_USE_NANCY_COOKIE", 0, 5, Only(&Effects::charge, 3)},
        {"STOMP_STEW", "ITEM_USE_SUPER_KINOKO", "ITEM_USE_DEKADEKA_DRINK", "ITEM_USE_KINOKO_FOIL_YAKI", 10, 0, Attack(1, 4)},
        {"THORNY_HASH", "ITEM_USE_COCONUTS", "ITEM_USE_DEKADEKA_DRINK", "ITEM_USE_COCONUTS_BOMB", 5, 0, Only(&Effects::paybackTurns, 3)},
        {"TREASURE_TART", "ITEM_USE_GOLDEN_HAPPA", "ITEM_USE_BASE_OF_SWEETS", "ITEM_USE_PEACH_TALT", 15, 15, Effects()},
        {"GHOST_GELATO", "ITEM_USE_KOORINO_IBUKI", "ITEM_USE_TERESANO_FUKU", "ITEM_USE_ICE_CANDY", 0, 5, Only(&Effects::invisibleTurns, 2)},
        {"IRON_OMELETTE", "ITEM_USE_WONDERFUL_EGG", "ITEM_USE_KATIKATI_KOURA", "ITEM_USE_SEASONAL_OMELET", 5, 0, Defence(3, 2)},
        {"PLANE_PIE", "ITEM_USE_TEKI_YOKEERU", "ITEM_USE_BASE_OF_SWEETS", "ITEM_USE_MEROMERO_CAKE", 0, 5, Only(&Effects::dodgyTurns, 3)},
        {"HEARTBEAT_JELLY", "ITEM_USE_ROYAL_JELLY", "ITEM_USE_GOLDEN_HAPPA", "ITEM_USE_ROYAL_KINOKOZ", 20, 20, Regen(3, 0, 3)},
        {"SLOW_SIMMER", "ITEM_USE_JIWAJIWA_KINOKO", "ITEM_USE_TROPICAL_MANGO", "ITEM_USE_HANNY_CANDY", 0, 0, Regen(3, 3, 5)},
        {"HOTTEST_DOG", "ITEM_USE_HOTDOG", "ITEM_USE_FIRE_FLOWER", "ITEM_USE_HOTDOG", 15, 5, Attack(2, 3)},
    };
    return s_Dishes;
}

std::string GetId(const Dish& dish) { return std::string("PCE_DISH_") + dish.id; }

bool HasEffect(const Effects& e) {
    return e.attackTurns + e.defenceTurns + e.regenTurns + e.charge + e.dodgyTurns + e.fastTurns + e.invisibleTurns + e.paybackTurns > 0;
}

void SetEffects(Weapon* weapon, const Effects& e) {
    weapon->m_AttackChangeRate = e.attackTurns > 0 ? 100 : 0;
    weapon->m_AttackChangeTurn = e.attackTurns;
    weapon->m_AttackChangeStrength = e.attack;
    weapon->m_DefenceChangeRate = e.defenceTurns > 0 ? 100 : 0;
    weapon->m_DefenceChangeTurn = e.defenceTurns;
    weapon->m_DefenceChangeStrength = e.defence;
    weapon->m_RegenerationHpTurn = e.regenHp > 0 ? e.regenTurns : 0;
    weapon->m_RegenerationHpStrength = e.regenHp;
    weapon->m_RegenerationFpTurn = e.regenFp > 0 ? e.regenTurns : 0;
    weapon->m_RegenerationFpStrength = e.regenFp;
    // The game takes the strength of a charge from its turns.
    weapon->m_ChargeTurn = e.charge;
    weapon->m_YokeyokeRate = e.dodgyTurns > 0 ? 100 : 0;
    weapon->m_YokeyokeTurn = e.dodgyTurns;
    weapon->m_QuickRate = e.fastTurns > 0 ? 100 : 0;
    weapon->m_QuickTurn = e.fastTurns;
    weapon->m_TransRate = e.invisibleTurns > 0 ? 100 : 0;
    weapon->m_TransTurn = e.invisibleTurns;
    weapon->m_CounterTurn = e.paybackTurns;
}

// --- the recipes --------------------------------------------------------------------------------------------------------

/** A list of Zess T.'s script, by default that of the pairs; null while the script is not there. */
CScriptArray* FindRecipes(const char* list = "cooking_x2") {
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
            const asITypeInfo* info = script->m_Module->GetEngine()->GetTypeInfoById(type);
            // The address is that of the variable, which is a handle to the array.
            void* address = script->m_Module->GetAddressOfGlobalVar(i);
            if (info != nullptr && strcmp(info->GetName(), "array") == 0 && address != nullptr) {
                return (type & asTYPEID_OBJHANDLE) != 0 ? *static_cast<CScriptArray**>(address) : static_cast<CScriptArray*>(address);
            }
        }
    }
    return nullptr;
}

/** The recipe in the array's place `index`, or null. */
asIScriptObject* GetRecipe(CScriptArray* recipes, asUINT index) {
    void* element = recipes->At(index);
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

bool IsOurs(CScriptArray* recipes, asUINT index) {
    const as::string* dish = GetProperty(GetRecipe(recipes, index), "cook");
    return dish != nullptr && strncmp(dish->c_str(), PREFIX, sizeof(PREFIX) - 1) == 0;
}

/** Adds a recipe at the end, so that the game's own for the same pair would win. */
bool AddRecipe(CScriptArray* recipes, const Dish& dish) {
    recipes->Resize(recipes->GetSize() + 1);
    const asUINT last = recipes->GetSize() - 1;
    if ((recipes->GetElementTypeId() & asTYPEID_OBJHANDLE) != 0) {
        asIScriptEngine* engine = recipes->GetArrayObjectType()->GetEngine();
        asITypeInfo* type = recipes->GetArrayObjectType()->GetSubType();
        void* recipe = type != nullptr ? engine->CreateScriptObject(type) : nullptr;
        if (recipe != nullptr) {
            recipes->SetValue(last, &recipe);
            engine->ReleaseScriptObject(recipe, type);
        }
    }
    asIScriptObject* recipe = GetRecipe(recipes, last);
    as::string* first = GetProperty(recipe, "item1");
    as::string* second = GetProperty(recipe, "item2");
    as::string* cook = GetProperty(recipe, "cook");
    if (first == nullptr || second == nullptr || cook == nullptr) {
        recipes->RemoveLast();
        return false;
    }
    *first = dish.first;
    *second = dish.second;
    *cook = GetId(dish).c_str();
    return true;
}

/**
 * Keeps the new recipes in the list while the option is on, and only then. The script is loaded anew with the map, so
 * this looks again and again.
 */
void Update() {
    static bool s_HasFailed = false, s_HasAdded = false;
    const bool isOn = pce_GetOption("new_items.dishes") != 0;
    if (s_HasFailed || (!isOn && !s_HasAdded) || !(pouch::g_PouchData->mapName == "gor_01") || !pages::IsFieldFree()) {
        return;
    }
    CScriptArray* recipes = FindRecipes();
    if (recipes == nullptr || recipes->GetSize() == 0) {
        return;
    }
    if (isOn == IsOurs(recipes, recipes->GetSize() - 1)) {
        return;
    }
    if (!isOn) {
        while (recipes->GetSize() > 0 && IsOurs(recipes, recipes->GetSize() - 1)) {
            recipes->RemoveLast();
        }
        return;
    }
    s_HasAdded = true;
    for (const Dish& dish : GetDishes()) {
        if (!AddRecipe(recipes, dish)) {
            fprintf(stderr, "[new_items] the recipes are not what they were thought to be: no new dishes\n");
            s_HasFailed = true;
            return;
        }
    }
    fprintf(stderr, "[new_items] %d recipes, the new ones among them\n", static_cast<int>(recipes->GetSize()));
}
pages::RegisterFrame s_Update(Update);

}  // namespace

std::vector<Recipe> GetRecipes(bool hasLearned) {
    std::vector<Recipe> found;
    const auto add = [&found](CScriptArray* recipes, const char* first, const char* second, const char* dish) {
        for (asUINT i = 0; recipes != nullptr && i < recipes->GetSize(); i++) {
            asIScriptObject* recipe = GetRecipe(recipes, i);
            const as::string* a = GetProperty(recipe, first);
            const as::string* b = second != nullptr ? GetProperty(recipe, second) : nullptr;
            const as::string* c = GetProperty(recipe, dish);
            if (a != nullptr && c != nullptr && (second == nullptr || b != nullptr) && c->c_str()[0] != '\0') {
                found.push_back({a->c_str(), b != nullptr ? b->c_str() : "", c->c_str()});
            }
        }
    };
    add(FindRecipes("cooking_x1"), "item", nullptr, hasLearned ? "cook_lv2" : "cook_lv1");
    if (hasLearned) {
        add(FindRecipes("cooking_x2"), "item1", "item2", "cook");
    }
    return found;
}

void AddDishes() {
    for (const Dish& dish : GetDishes()) {
        PutDish(GetId(dish).c_str(), dish.look, std::string("NEW_ITEMS_") + dish.id, dish.hp, dish.fp,
                10 + (dish.hp + dish.fp) / 2 + (HasEffect(dish.effects) ? 5 : 0));
    }
}

}  // namespace new_items
}  // namespace pce

void pce_AddItemWeapons() {
    using namespace pce::new_items;
    // A dish that restores HP and FP and has an effect too: the new ones are eaten like it.
    const Weapon* like = wld::btl::data::GetWeapon("ITEM_WEAPON_KARARINA_PASTA");
    if (like == nullptr) {
        return;
    }
    // Battles keep pointers to the weapons, so their place stays the same.
    static std::vector<Weapon> s_Weapons(GetDishes().size());
    for (size_t i = 0; i < s_Weapons.size(); i++) {
        const Dish& dish = GetDishes()[i];
        const wld::fld::data::ItemData* row = GetRow(GetId(dish));
        if (row == nullptr) {
            continue;
        }
        s_Weapons[i] = *like;
        s_Weapons[i].m_ItemId = row->id;
        SetEffects(&s_Weapons[i], dish.effects);
        wld::btl::data::AddWeapon(row->weapon, &s_Weapons[i]);
    }
}
