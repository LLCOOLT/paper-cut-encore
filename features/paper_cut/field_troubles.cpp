// The Troubles that are held and how far each is, for Paper Cut's hints (port/troubles_more.h, trouble_hints.h). The game
// works on one at a time; features/troubles keeps up to three, and the marks of each.
#include <stdio.h>

#include <algorithm>
#include <string>
#include <vector>

#include "field_numbers.h"
#include "port/trouble_hints.h"
#include "port/troubles_more.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"

namespace {

using namespace pce;

const int TROUBLES = 30, PLACES = 3;
const int FIRST = PORT_TROUBLE_HINT_FIRST, BACK = PORT_TROUBLE_HINT_BACK;

int GetWord(const std::string& name) { return pouch::g_Switch->getGsw(name.c_str()); }
/** One of the marks of a Trouble. */
bool Is(const char* mark) { return field::IsSet("GSWF_IRI_" + std::string(mark)); }
bool Has(const char* item) { return pouch::g_PouchData->checkItem(item) != 0; }

std::vector<int> GetHeld() {
    std::vector<int> held;
    if (!shared::IsInGame() || pouch::g_Switch == nullptr) {
        return held;
    }
    const auto add = [&held](int number) {
        if (number >= 1 && number <= TROUBLES && std::find(held.begin(), held.end(), number) == held.end()) {
            held.push_back(number);
        }
    };
    add(GetWord("GSW_IRI_NUM"));
    for (int place = 1; place <= PLACES; place++) {
        add(GetWord("GSW_PCE_TROUBLE_" + std::to_string(place)));
    }
    if (held.size() > static_cast<size_t>(PLACES)) {
        held.resize(static_cast<size_t>(PLACES));
    }
    return held;
}

/** The present that the Trouble of Bub's asks for: 0 a cake, 1 a Keel Mango, 2 a Fright Mask. */
int GetWish() { return GetWord("GSW_IRI_29_PRESENT"); }

}  // namespace

extern "C" {

int portTroublesHeld(int* ids) {
    const std::vector<int> held = GetHeld();
    if (ids != nullptr) {
        std::copy(held.begin(), held.end(), ids);
    }
    return static_cast<int>(held.size());
}

int portTroubleHeld(int id) {
    const std::vector<int> held = GetHeld();
    return std::find(held.begin(), held.end(), id) != held.end() ? 1 : 0;
}

int portTroubleGame(int what) {
    switch (what) {
    case PORT_TROUBLE_GAME_IN_FIELD:
        return shared::IsInGame() && !tools::IsInBattle() ? 1 : 0;
    case PORT_TROUBLE_GAME_COINS:
        return pouch::g_PouchData != nullptr ? pouch::g_PouchData->coin : 0;
    case PORT_TROUBLE_GAME_COOKBOOK_BACK:
        return pouch::g_Switch != nullptr && Is("COMP_18") ? 1 : 0;
    default:
        // Missing: which of the three goods the waitress of the Excess Express has already: only the game's scripts know
        // which bit of their number stands for which. Her hint names all three.
        // (the ring lies on the ground, as in the later releases; and nothing is printed for tests)
        return 0;
    }
}

void portTroublePay(int coins) {
    pouch::g_PouchData->coin = static_cast<s16>(std::max(0, pouch::g_PouchData->coin - coins));
}

/** How far a held Trouble is, by the marks that the game's own hints go by (script/gor_Irai.cpp). */
int portTroubleHintStep(int id) {
    if (!portTroubleHeld(id)) {
        return 0;
    }
    switch (id) {
    case 1: return Has("ITEM_KEY_IRAI_HOUSE_KEY") ? BACK : Is("FLAG_01_00") ? 1 : FIRST;
    case 2: return Is("FLAG_02_01") ? BACK : Is("FLAG_02_00") ? 1 : FIRST;
    case 4: return Is("FLAG_04_03") ? BACK : Is("FLAG_04_02") ? 3 : Is("FLAG_04_01") ? 2 : Is("FLAG_04_00") ? 1 : FIRST;
    case 6: return Is("FLAG_06_00") ? 1 : FIRST;
    case 9: return Is("09_TALK") ? 1 : FIRST;
    case 12: return Is("12_MAKKINO_RETURN") ? BACK : Is("12_TALK_MAKKINO") ? 2 : 1;
    case 13: return Is("13_RENRAKU") ? (Has("ITEM_KEY_SENSYU_PANTS") ? 2 : BACK) : Is("13_TALK_KINOSIKOWA") ? 1 : FIRST;
    case 14: return Is("14_MADOWASE") ? 3 : Is("14_TALK_KINOBESU") ? 2 : 1;
    case 15: return Is("15_HOTDOG2") ? 3 : Is("15_HOTDOG1") ? 2 : Is("15_TALK") ? 1 : FIRST;
    case 16: return Is("16_BADGE") ? 3 : Is("16_TALK") ? 2 : 1;
    case 17: return Is("17_NOK") ? 3 : Is("17_MRI") ? 2 : Is("17_USU") ? 1 : FIRST;
    case 18: return Has("ITEM_KEY_COOKING__BOOK") ? BACK : Is("18_TALK") ? 1 : FIRST;
    case 19: return Is("19_RING") ? BACK : Is("19_TALK") ? 1 : FIRST;
    case 20: return Is("20_MASTER") ? BACK : Is("20_TALK") ? 1 : FIRST;
    case 21: return Is("21_TALK") ? 2 : 1;
    case 23: return Has("ITEM_KEY_PROWRES_MAGAZINE") ? 2 : 1;
    case 24: return Is("24_TALK") ? 1 : FIRST;
    case 25:
        return Is("25_WHITE_OTODOKE")    ? BACK
               : Is("25_WHITE_OKOSU")    ? 6
               : Is("25_NARIKINPAPA")    ? 5
               : Is("25_TOU_MASTER")     ? 4
               : Is("25_DEALE")          ? 3
               : Is("25_BOMHEI")         ? 2
               : Is("25_OTODOKEMONO")    ? 1
                                         : FIRST;
    case 27: return Is("27_TALK") ? 1 : FIRST;
    case 28: return Is("28_TALK") ? 1 : FIRST;
    case 29:
        return Is("29_NARIKINMAMA")      ? BACK
               : Has("ITEM_KEY_PRESENT") ? 4
               : !Is("29_KONARIKIN")     ? FIRST
               : GetWish() == 0          ? 1
               : GetWish() == 1          ? 2
                                         : 3;
    case 30: return Is("30_BOMB_RAKUGAKI") ? BACK : Is("30_TALK") ? 1 : FIRST;
    default: return 1;  // (3, 5, 7, 8, 10, 11, 22, 26: one step)
    }
}

}  // extern "C"
