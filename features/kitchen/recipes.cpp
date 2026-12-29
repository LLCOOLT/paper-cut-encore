#include "recipes.h"

#include "as/string.h"
#include "framework/kit.h"
#include "new_items/items.h"
#include "pages/pages.h"
#include "pouch/pouch.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace kitchen {
namespace {

const char FILE_NAME[] = "kitchen_recipes.txt";

std::vector<Recipe>& GetStored() {
    static std::vector<Recipe> s_Book;
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        // One recipe a line: dish, first and second ingredient.
        for (const std::string& line : features::ReadLines(FILE_NAME)) {
            const size_t a = line.find(' ');
            if (a == std::string::npos) {
                continue;
            }
            const size_t b = line.find(' ', a + 1);
            s_Book.push_back({line.substr(a + 1, b == std::string::npos ? b : b - a - 1), b == std::string::npos ? "" : line.substr(b + 1), line.substr(0, a)});
        }
    }
    return s_Book;
}

/** Reads her recipes when Mario is where she cooks. New dishes can join them while he is there. */
void Update() {
    static s32 s_Wait = 0;
    if (!features::IsInGame() || !(pouch::g_PouchData->mapName == "gor_01") || !features::IsFieldFree() || --s_Wait > 0) {
        return;
    }
    s_Wait = 60;
    const std::vector<new_items::Recipe> recipes = new_items::GetRecipes(true);
    std::vector<Recipe>& book = GetStored();
    if (recipes.empty() || recipes.size() == book.size()) {
        return;
    }
    book.clear();
    std::vector<std::string> lines;
    for (const new_items::Recipe& recipe : recipes) {
        book.push_back({recipe.first, recipe.second, recipe.dish});
        lines.push_back(recipe.dish + " " + recipe.first + (recipe.second.empty() ? "" : " " + recipe.second));
    }
    features::WriteLines(FILE_NAME, lines);
}
features::EachFrame s_Frame(Update);

}  // namespace

const std::vector<Recipe>& GetBook() { return GetStored(); }

std::u16string GetIngredients(const Recipe& recipe) {
    const std::u16string first = new_items::GetName(recipe.first);
    return recipe.second.empty() ? first : pages::Format("KITCHEN_AND", {first, new_items::GetName(recipe.second)});
}

bool IsKnown(const std::string& dish) { return wld::fld::item::IsCollected(as::string(dish.c_str())); }

}  // namespace kitchen
}  // namespace pce
