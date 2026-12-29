// The seeds' generator by itself, without the game: clang++ -std=c++17 -I features/randomizer
// tests/randomizer/generator_test.cpp features/randomizer/generator.cpp. Says "good" and ends with 0, or names what is wrong.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>

#include "generator.h"

using namespace pce::randomizer;

static void Need(bool holds, const char* what) {
    if (!holds) {
        printf("wrong: %s\n", what);
        exit(1);
    }
}

int main() {
    std::vector<Place> places;
    const unsigned pools[] = {POOL_BADGES, POOL_ITEMS, POOL_STAR_PIECES, POOL_SHINE_SPRITES, POOL_BADGES | POOL_PIT};
    for (int i = 0; i < 200; i++) {
        const int kind = i % 5;
        places.push_back({"FLAG_" + std::to_string(i), "map", kind == 2 ? "STAR" : kind == 3 ? "SHINE" : "ITEM_" + std::to_string(i), pools[kind]});
    }
    Options options;
    options.seed = "SEED";
    const Result first = Generate(places, options);
    Need(first.error == ERROR_NONE && first.shuffled == 160, "how many take part");
    Need(first.items == Generate(places, options).items, "the same seed gives the same places");
    std::vector<std::string> before, after = first.items;
    for (size_t i = 0; i < places.size(); i++) {
        before.push_back(places[i].item);
        Need(first.isShuffled[i] || first.items[i] == places[i].item, "what takes no part stays");
    }
    std::sort(before.begin(), before.end());
    std::sort(after.begin(), after.end());
    Need(before == after, "nothing is lost or doubled");
    options.seed = "OTHER";
    Need(first.items != Generate(places, options).items, "another seed gives other places");

    options.plan = {{GetNumber("FLAG_0"), GetNumber("SHINE")}, {GetNumber("FLAG_1"), GetNumber("ITEM_5")}};
    options.seed += "~" + GetPlanId(options.plan);
    const Result planned = Generate(places, options);
    Need(planned.error == ERROR_NONE && planned.items[0] == "SHINE" && planned.items[1] == "ITEM_5", "the plan is kept");
    Options read;
    Need(ReadLink(WriteLink(options), &read) && read.seed == options.seed && read.pools == options.pools && read.plan == options.plan, "a code read back");
    Need(!ReadLink("PCE1-F-", &read) && !ReadLink("PCE1-F-A|1.2", &read) && !ReadLink("text", &read), "bad codes");
    options.plan.push_back({GetNumber("FLAG_6"), GetNumber("ITEM_5")});
    Need(Generate(places, options).error == ERROR_PLAN_ITEM, "an item planned twice");
    options.plan = {{GetNumber("FLAG_4"), GetNumber("SHINE")}};
    Need(Generate(places, options).error == ERROR_PLAN_PLACE, "a planned place without a part");
    options.plan.clear();
    options.kept.assign(places.size(), false);
    options.kept[0] = true;
    const Result later = Generate(places, options);
    Need(later.shuffled == 159 && !later.isShuffled[0] && later.items[0] == "ITEM_0", "a kept place keeps its item");
    options.kept.clear();
    options.pools = 0;
    Need(Generate(places, options).error == ERROR_EMPTY, "nothing chosen");
    Need(CleanSeed(" ab-1~\xC3\xA9") == "AB-1~", "a seed's text");
    printf("good\n");
    return 0;
}
