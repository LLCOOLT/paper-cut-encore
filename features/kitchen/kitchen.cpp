// The talk with Zess T.: today's order, and the dishes she makes by name. Her own cooking is the talk's last choice.
#include <time.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "achievements/achievements.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "new_items/items.h"
#include "pages/pages.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "recipes.h"
#include "scene.h"
#include "story_extras/people.h"

namespace pce {
namespace {

using new_items::GetName;
using pages::Format;
using pages::GetText;
using pages::Number;
using pages::Page;
using pages::Row;

// ---------------------------------------------------------------------------------------------------------------------
// Orders
// ---------------------------------------------------------------------------------------------------------------------

struct Order {
    const char* dish;
    const char* from;
    const char* event;  // from here on the ingredient can be had; null: from the beginning
};
const Order ORDERS[] = {{"ITEM_USE_KINOKO_ITAME", "ITEM_USE_KINOKO", nullptr},
                        {"ITEM_USE_HOT_SOUP", "ITEM_USE_FIRE_FLOWER", nullptr},
                        {"ITEM_USE_FRESH_JUICE", "ITEM_USE_HONEY_SYRUP", nullptr},
                        {"ITEM_USE_NANCY_TEA", "ITEM_USE_GOLDEN_HAPPA", "STG3_00"},
                        {"ITEM_USE_KINOKO_STEAK", "ITEM_USE_ULTRA_KINOKO", "STG7_00"}};
// What she pays with, in turn.
const char* const PRIZES[] = {"ITEM_USE_GOLDEN_HAPPA",   "ITEM_USE_WONDERFUL_EGG", "ITEM_USE_BASE_OF_SWEETS", "ITEM_USE_RAW_PASTA",
                              "ITEM_USE_TROPICAL_MANGO", "ITEM_USE_PICHI_PEACH",   "ITEM_USE_KAMEKAME_HAPPA", "ITEM_USE_SUMI_SOUP"};
const s32 PRIZE_COUNT = sizeof(PRIZES) / sizeof(PRIZES[0]);
const s32 RANKS[] = {1, 3, 6, 10, 15, 25};  // from this many orders
const s32 ORDERS_FOR_TWO = 10;              // from then on she wants two of a dish
// Ours, in the save: how many orders were filled, and on which day the last one.
const char FILLED[] = "GSW_PCE_ZESS_ORDERS";
const char LAST_DAY[] = "GSW_PCE_ZESS_DAY";

/** The day of the player's own clock and place. */
s32 GetDay() {
    const time_t now = time(nullptr);
    const tm* date = localtime(&now);
    return date != nullptr ? (date->tm_year * 12 + date->tm_mon) * 31 + date->tm_mday : 1;
}

s32 GetFilled() { return pouch::g_Switch->getGsw(FILLED); }
bool IsFilledToday() { return pouch::g_Switch->getGsw(LAST_DAY) == GetDay(); }
s32 GetNumberWanted() { return GetFilled() >= ORDERS_FOR_TWO ? 2 : 1; }

/** The same all day. */
const Order& GetToday() {
    std::vector<const Order*> open;
    for (const Order& order : ORDERS) {
        if (order.event == nullptr || people::IsStoryAt(order.event)) {
            open.push_back(&order);
        }
    }
    u32 mixed = static_cast<u32>(GetDay()) * 2654435761u;
    mixed ^= mixed >> 13;
    return *open[mixed % open.size()];
}

/** 0 before the first order, then from 1. */
s32 GetRank(s32 filled) {
    s32 rank = 0;
    for (const s32 from : RANKS) {
        rank += filled >= from;
    }
    return rank;
}
std::u16string GetRankName(s32 rank) { return GetText("KITCHEN_RANK_" + std::to_string(rank)); }

std::u16string GetOrderText() {
    const s32 filled = GetFilled();
    const std::u16string rank = filled == 0 ? GetText("KITCHEN_RANK_NONE") : Format("KITCHEN_RANK", {GetRankName(GetRank(filled)), Number(filled)});
    if (IsFilledToday()) {
        return GetText("KITCHEN_ORDER_FILLED") + u"\n" + rank;
    }
    const Order& order = GetToday();
    const std::vector<std::u16string> names = {GetName(order.dish), GetName(order.from)};
    // The window has three lines, and the order for two takes them all.
    return GetNumberWanted() > 1 ? Format("KITCHEN_ORDER_TWO", names) : Format("KITCHEN_ORDER", names) + u"\n" + rank;
}

void FillOrder() {
    const Order& order = GetToday();
    const s32 number = GetNumberWanted();
    if (pouch::g_PouchData->checkItem(order.dish) < number) {
        pages::OpenText(Format("KITCHEN_MISSING", {GetName(order.dish)}));
        return;
    }
    for (s32 i = 0; i < number; i++) {
        pouch::g_PouchData->removeItem(order.dish);
    }
    const s32 filled = GetFilled();
    const s32 rank = GetRank(filled + 1);
    const s32 coins = 10 + 5 * rank * number;
    const char* prize = PRIZES[filled % PRIZE_COUNT];
    pouch::g_Switch->setGsw(FILLED, filled + 1);
    pouch::g_Switch->setGsw(LAST_DAY, GetDay());
    achievements::Count("zess_orders");
    portDiscoverUsed("zess_orders");
    const bool hasRoom = pouch::AddItem(prize);
    people::AddCoins(coins + (hasRoom ? 0 : 15));
    pages::CloseAll();
    const std::u16string pay = hasRoom ? Format("KITCHEN_PAY", {Number(coins), GetName(prize)}) : Format("KITCHEN_PAY_FULL", {Number(coins)});
    const std::u16string thanks = rank != GetRank(filled) ? Format("KITCHEN_RANK_NOW", {GetRankName(rank)}) : GetText("KITCHEN_THANKS");
    // The page under it shows next.
    pages::OpenText(pay);
    pages::OpenText(thanks);
}

// ---------------------------------------------------------------------------------------------------------------------
// The book
// ---------------------------------------------------------------------------------------------------------------------

/** Whether both ingredients are in the bag, two of them if they are the same. */
bool HasIngredients(const new_items::Recipe& recipe) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    if (recipe.first == recipe.second) {
        return pouch->checkItem(recipe.first.c_str()) >= 2;
    }
    return pouch->checkItem(recipe.first.c_str()) != 0 && (recipe.second.empty() || pouch->checkItem(recipe.second.c_str()) != 0);
}

/** Whether she cooks with two ingredients: her own errand has taught her. */
bool HasLearned() { return pouch::g_Switch->getGswf("GSWF_IRI_COMP_18"); }
bool CanCook(const new_items::Recipe& recipe) { return recipe.second.empty() || HasLearned(); }

kitchen::Recipe ToBook(const new_items::Recipe& recipe) { return {recipe.first, recipe.second, recipe.dish}; }

void Cook(const new_items::Recipe& recipe) {
    pages::CloseAll();
    if (!HasIngredients(recipe)) {
        return;
    }
    // She takes the ingredients herself, and the scene notes that the dish was cooked.
    kitchen::PlayScene(recipe.first, recipe.second);
}

/** The dish by the first of its recipes that the bag has everything for. */
void ChooseDish(const std::vector<new_items::Recipe>& recipes, const std::string& dish) {
    const new_items::Recipe* chosen = nullptr;
    for (const new_items::Recipe& recipe : recipes) {
        if (recipe.dish == dish && (chosen == nullptr || HasIngredients(recipe))) {
            chosen = &recipe;
            if (HasIngredients(recipe)) {
                break;
            }
        }
    }
    if (chosen == nullptr) {
        return;
    }
    const new_items::Recipe recipe = *chosen;
    const std::vector<std::u16string> names = {GetName(dish), kitchen::GetIngredients(ToBook(recipe))};
    if (!CanCook(recipe)) {
        pages::OpenText(Format("KITCHEN_BOOK_TWO", names));
        return;
    }
    if (!HasIngredients(recipe)) {
        pages::OpenText(Format("KITCHEN_BOOK_NEEDS", names));
        return;
    }
    Page page;
    page.text = [names] { return Format("KITCHEN_BOOK_TAKES", names); };
    page.rows = [recipe] { return std::vector<Row>{{GetText("KITCHEN_BOOK_START"), [recipe] { Cook(recipe); }}}; };
    pages::Open(page);
}

void OpenBook() {
    // Dishes of two ingredients are in the book too before she has learned to cook with two: she says so.
    const auto recipes = std::make_shared<std::vector<new_items::Recipe>>(new_items::GetRecipes(HasLearned()));
    if (!HasLearned()) {
        for (const new_items::Recipe& recipe : new_items::GetRecipes(true)) {
            const auto isSame = [&recipe](const new_items::Recipe& other) { return other.dish == recipe.dish; };
            if (!recipe.second.empty() && std::none_of(recipes->begin(), recipes->end(), isSame)) {
                recipes->push_back(recipe);
            }
        }
    }
    // The ones that can be made at once come first.
    std::vector<std::string> ready, others;
    for (const new_items::Recipe& recipe : *recipes) {
        if (!kitchen::IsKnown(recipe.dish)) {
            continue;
        }
        const bool isReady = std::find(ready.begin(), ready.end(), recipe.dish) != ready.end();
        const auto other = std::find(others.begin(), others.end(), recipe.dish);
        if (!isReady && CanCook(recipe) && HasIngredients(recipe)) {
            ready.push_back(recipe.dish);
            if (other != others.end()) {
                others.erase(other);
            }
        } else if (!isReady && other == others.end()) {
            others.push_back(recipe.dish);
        }
    }
    const size_t readyCount = ready.size();
    ready.insert(ready.end(), others.begin(), others.end());
    if (ready.empty()) {
        pages::OpenText(GetText("KITCHEN_BOOK_EMPTY"));
        return;
    }
    Page page;
    page.text = [] { return GetText("KITCHEN_BOOK_ASK"); };
    page.rows = [recipes, ready, readyCount] {
        std::vector<Row> rows;
        for (size_t i = 0; i < ready.size(); i++) {
            const std::string dish = ready[i];
            // (this window has no grey rows)
            const std::u16string name = i < readyCount ? GetName(dish) : Format("KITCHEN_BOOK_LACKS", {GetName(dish)});
            rows.push_back({name, [recipes, dish] { ChooseDish(*recipes, dish); }});
        }
        return rows;
    };
    pages::Open(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// The talk
// ---------------------------------------------------------------------------------------------------------------------

/** She has her lens back, and Mario isn't on the errand she has for him: her talk is the way to it. */
bool IsWanted() {
    pouch::Switch* flags = pouch::g_Switch;
    return (pce_GetOption("kitchen.orders") != 0 || pce_GetOption("kitchen.book") != 0) && flags->getGswf("GSWF_GOR_01_NANCY_CONTACT") && flags->getGsw("GSW_IRI_NUM") != 18;
}

void Talk() {
    const auto talkAsUsual = [] {
        pages::CloseAll();
        people::TalkAsUsual();
    };
    if (!IsWanted()) {
        // The options were turned off on this map, or her errand began.
        talkAsUsual();
        return;
    }
    Page page;
    page.text = [] { return pce_GetOption("kitchen.orders") != 0 ? GetOrderText() : GetText("KITCHEN_HELLO"); };
    page.rows = [talkAsUsual] {
        std::vector<Row> rows;
        if (pce_GetOption("kitchen.orders") != 0 && !IsFilledToday()) {
            rows.push_back({GetText("KITCHEN_ROW_GIVE"), FillOrder});
        }
        if (pce_GetOption("kitchen.book") != 0) {
            rows.push_back({GetText("KITCHEN_ROW_BOOK"), OpenBook});
        }
        rows.push_back({GetText("KITCHEN_ROW_COOK"), talkAsUsual});
        return rows;
    };
    pages::Open(page);
}
const people::Register s_Zess({"ナンシー", nullptr, "gor_01", 0.0f, 0.0f, 0.0f, 0.0f, IsWanted, Talk});

}  // namespace
}  // namespace pce
