#pragma once
// Zess T.'s recipes, also while Mario is elsewhere: they are only loaded with her, so a file in the save folder keeps them.

#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace kitchen {

struct Recipe {
    std::string first;
    std::string second;  // empty with one ingredient
    std::string dish;
};

/** All that she can cook in the end. Empty until Mario has been in her part of Rogueport once. */
const std::vector<Recipe>& GetBook();
/** "Mushroom" or "Mushroom and Fire Flower". */
std::u16string GetIngredients(const Recipe& recipe);
/** Whether Mario has had the dish. */
bool IsKnown(const std::string& dish);

}  // namespace kitchen
}  // namespace pce
