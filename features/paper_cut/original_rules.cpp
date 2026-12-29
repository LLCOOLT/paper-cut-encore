// "Play it like the original": the GameCube game's rules in this game, one by one or all at once. Paper Cut's "Remake rules" is
// the same choice seen from the other game: there the remake's rules are put in, here they are the game's own, and a rule that
// is switched on goes back to what the GameCube game does. All are off by default, and then the game is as it was released.
//
// original_rules.inc is the list. What a rule does is in the game where it belongs (encore/original_rules.h asks for it) or in
// original_*.cpp, which look at the calls of the game's scripts.
#include "encore/original_rules.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>

#include "framework/kit.h"
#include "own_places.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/settings_place_here.h"
#include "port/setup_more_keys.h"
#include "port/toggles.h"

const int* pce_OriginalSettings[PCE_ORIGINAL_COUNT];

namespace {

enum Category { FIELD, BATTLE, ENEMIES, MAPS, ITEMS, COMFORT, SCENES, CATEGORY_COUNT };

const char* const CATEGORIES[CATEGORY_COUNT][3] = {
    // name, help, id
    {"Original: Field", "The original's moves and rules on the field.", "original_cat_field"},
    {"Original: Battles", "The original's battle rules, for what you see in a battle and for what happens there.", "original_cat_battle"},
    {"Original: Enemies and bosses", "Enemies and bosses as the original has them.", "original_cat_enemies"},
    {"Original: Maps and places", "The original's rooms: without the ways, blocks, fights and shops that this game added.", "original_cat_maps"},
    {"Original: Items and coins", "Items, badges, shops and coins as the original has them.", "original_cat_items"},
    {"Original: Comforts", "Without the small helps that this game added.", "original_cat_comfort"},
    {"Original: Scenes and words", "The original's way of telling some things.", "original_cat_scenes"},
};

struct Rule {
    pce_OriginalRule id;
    Category category;
    const char* key;
    const char* label;
    const char* note;
    const char* words;  // what a search finds it by
};

const Rule RULES[] = {
#include "original_rules.inc"
};
const int COUNT = static_cast<int>(std::size(RULES));

const char TAB[] = "Remake";  // where Paper Cut adds its Remake rules
const char ROW[] = "Play it like the original";
const char* const OFF_ON[] = {"Off", "On"};
const char* const CHOICES[] = {"Off", "On", "Custom"};
const char* const CATEGORY_CHOICES[] = {"Off", "On", "One by one"};
enum { CHOICE_OFF, CHOICE_ON, CHOICE_EACH };

bool s_IsCustom;  // Custom was chosen, or a rule in it: the categories stay in sight until Off or On is chosen
bool s_IsOpen[CATEGORY_COUNT];

const char BAG[] = "bigger_bag";  // a row of its own, with three sizes: the original's is the smallest
enum { BAG_OF_10, BAG_OF_15 = 2 };

/** How many of the rules of `category`, or of all (CATEGORY_COUNT), are the original's now: none, all or some. */
int GetChoice(int category) {
    int on = 0, all = 0;
    for (const Rule& rule : RULES) {
        if (category == CATEGORY_COUNT || rule.category == category) {
            all++;
            on += pce_IsOriginal(rule.id) ? 1 : 0;
        }
    }
    if (const int* const bag = category == CATEGORY_COUNT ? portSettingsFind(BAG) : nullptr) {
        all++;
        on += *bag == BAG_OF_10 ? 1 : 0;
    }
    return on == 0 ? CHOICE_OFF : on == all ? CHOICE_ON : CHOICE_EACH;
}

void SetAll(int category, int value) {
    for (const Rule& rule : RULES) {
        if (category == CATEGORY_COUNT || rule.category == category) {
            if (int* const setting = portSettingsFind(rule.key)) {
                *setting = value;
            }
        }
    }
}

void SetBag(int value) {
    if (int* const bag = portSettingsFind(BAG)) {
        *bag = value == CHOICE_ON ? BAG_OF_10 : BAG_OF_15;
    }
}

int GetAll() {
    s_IsCustom = s_IsCustom || GetChoice(CATEGORY_COUNT) == CHOICE_EACH;
    return s_IsCustom ? CHOICE_EACH : GetChoice(CATEGORY_COUNT);
}

void ChooseAll(int value) {
    s_IsCustom = value == CHOICE_EACH;
    if (!s_IsCustom) {
        std::fill(std::begin(s_IsOpen), std::end(s_IsOpen), false);
        SetAll(CATEGORY_COUNT, value);
        SetBag(value);
        fprintf(stderr, "[original] all rules %s\n", value == CHOICE_ON ? "on" : "off");
    }
}

template <int C>
int GetCategory() {
    s_IsOpen[C] = s_IsOpen[C] || GetChoice(C) == CHOICE_EACH;
    return s_IsOpen[C] ? CHOICE_EACH : GetChoice(C);
}
template <int C>
void ChooseCategory(int value) {
    s_IsOpen[C] = value == CHOICE_EACH;
    if (!s_IsOpen[C]) {
        SetAll(C, value);
    }
}
template <int C>
int IsCategoryOpen() {
    return GetAll() == CHOICE_EACH && GetCategory<C>() == CHOICE_EACH ? 1 : 0;
}
int IsCustom() { return GetAll() == CHOICE_EACH ? 1 : 0; }

struct CategoryRow {
    int (*get)();
    void (*choose)(int);
    int (*isOpen)();
};
template <int C>
constexpr CategoryRow MakeRow() {
    return {GetCategory<C>, ChooseCategory<C>, IsCategoryOpen<C>};
}
const CategoryRow ROWS[CATEGORY_COUNT] = {MakeRow<0>(), MakeRow<1>(), MakeRow<2>(), MakeRow<3>(), MakeRow<4>(), MakeRow<5>(), MakeRow<6>()};

// Paper Cut folds this one into its Remake rules, but this game's Journal has no such hints itself: it needs a row here.
const char COIN_HINTS[] = "Hints for coins in the Journal";

bool IsRowOfOurs(const char* label) {
    const auto isIt = [label](const char* row) { return strcmp(label, row) == 0; };
    return isIt(ROW) || isIt(COIN_HINTS) ||
           std::any_of(std::begin(CATEGORIES), std::end(CATEGORIES), [&](const auto& category) { return isIt(category[0]); }) ||
           std::any_of(std::begin(RULES), std::end(RULES), [&](const Rule& rule) { return isIt(rule.label); }) ||
           std::any_of(std::begin(pce::paper_cut::OWN_PLACES), std::end(pce::paper_cut::OWN_PLACES),
                       [&](const pce::paper_cut::OwnPlaces& own) { return isIt(own.label); });
}

// The switches of making_mods_switches.cpp: with the mods.
const char* const MODS_ROWS[] = {"Use mods", "Run Lua mods", "Mods with libraries"};

/** On the page where Paper Cut has its Remake rules: this row first, then each category with its rules under it. */
int GetPlace(const char* tab, const char* label, PortSettingsPlaceInfo* out) {
    for (const char* const row : MODS_ROWS) {
        if (strcmp(label, row) == 0) {
            return portSettingsPlace("Mods", "Mods", out);  // (the same place: they stay as they were added, after that row)
        }
    }
    static PortSettingsPlaceInfo s_Page = {};
    if (!IsRowOfOurs(label) || (s_Page.tab == nullptr && portSettingsPlace(TAB, "Remake rules", &s_Page) == 0)) {
        return 0;
    }
    out->tab = s_Page.tab;
    out->group = s_Page.group;
    const bool isOwn = std::any_of(std::begin(pce::paper_cut::OWN_PLACES), std::end(pce::paper_cut::OWN_PLACES),
                                   [label](const pce::paper_cut::OwnPlaces& own) { return strcmp(label, own.label) == 0; });
    // The same for all of a kind: they stay as they were added, the things of neither game after the original's rules.
    out->order = s_Page.order + (isOwn ? 1 : 0);
    out->isNew = 1;
    return 1;
}

/** A preset or a setup brings this game's own rules back, as it does with everything that changes play. */
const char* GetMoreKey(int i) {
    const int own = i - COUNT;
    return i < 0                                    ? nullptr
           : i < COUNT                              ? RULES[i].key
           : own < pce::paper_cut::OWN_PLACES_COUNT ? pce::paper_cut::OWN_PLACES[own].key
                                                    : nullptr;
}
/** Before every other global object: the presets make their list of keys once, and some ask for it as they are made. */
__attribute__((constructor(200))) void AnnounceKeys() { gPortSetupMoreKeys = GetMoreKey; }

const bool s_IsAdded = [] {
    gPortSettingPlaceHere = GetPlace;
    portSettingsAddChoiceOf(TAB, ROW,
                            "On plays by the GameCube game's rules where they can be told apart from this game's. Custom shows "
                            "them by kind and one by one. How the game looks and sounds stays as it is.",
                            PORT_SETTING_CHANGES_PLAY, "original_rules", GetAll, ChooseAll, CHOICES, 3,
                            "original rules gamecube classic remake rules play it like the original balance");
    for (int c = 0; c < CATEGORY_COUNT; c++) {
        const auto& category = CATEGORIES[c];
        portSettingsAddChoiceOf(TAB, category[0], category[1], PORT_SETTING_CHANGES_PLAY, category[2], ROWS[c].get, ROWS[c].choose,
                                CATEGORY_CHOICES, 3, "original rules gamecube");
        portSettingsSetShown(category[2], IsCustom);
        for (const Rule& rule : RULES) {
            if (rule.category == c) {
                pce_OriginalSettings[rule.id] = portSettingsDeclare(rule.key, 0, 0, 1);
                portSettingsAddToggle(TAB, rule.label, rule.note, PORT_SETTING_CHANGES_PLAY, rule.key, rule.words);
                portSettingsSetShown(rule.key, ROWS[c].isOpen);
            }
        }
    }
    portSettingsAddToggle(TAB, COIN_HINTS, "The Journal sells a hint for 10 coins: where a Star Piece or Shine Sprite is still hidden, in this area first. "
                          "Another 10 coins buy the next step of a Trouble you hold.",
                          PORT_SETTING_CHANGES_PLAY, "coin_hints", "hint coins star piece shine sprite journal trouble buy");
    return true;
}();

/** Console-accurate mode is this game as it came: none of the original's rules holds then, and the choices are kept. */
pce::features::EachFrame s_Frame([] {
    static bool s_IsHeld = false;
    const bool isAccurate = portConsoleAccurate() != 0;
    if (isAccurate == s_IsHeld) {
        return;
    }
    s_IsHeld = isAccurate;
    for (const Rule& rule : RULES) {
        pce_OriginalSettings[rule.id] = isAccurate ? nullptr : portSettingsFind(rule.key);
    }
    fprintf(stderr, "[original] the rules are %s\n", isAccurate ? "held off" : "free again");
});

}  // namespace
