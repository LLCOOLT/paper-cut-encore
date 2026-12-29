// Enhancements > Loadout codes: a badge loadout as a short code to share, and a friend's code read into one, as rows under
// that switch. The codes are Paper Cut's (src/aurora/loadout_codes_aurora.c): they name the badges by the GameCube's numbers,
// so a code made in either game works in the other.
#include <stdio.h>

#include <string>

#include "field_numbers.h"
#include "new_items/folded_slots.h"
#include "port/badge_builder.h"
#include "port/discover.h"
#include "port/gameplus.h"
#include "loadouts_list.h"
#include "port/loadout_codes.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"

using namespace pce;

namespace {

enum { ACT_COPY, ACT_LOAD, ACT_COUNT };
const int MISSING_MAX = 16;

int s_Loading;          // the loadout that a typed code goes into
std::string s_Message;  // what came of the last one, under the rows

void OnTyped(const char* text) {
    PortLoadoutMissing missing[MISSING_MAX];
    int loaded = 0, kinds = 0, total = 0;
    if (text == nullptr || text[0] == '\0') {
        return;
    }
    switch (portLoadoutCodeLoad(s_Loading, text, &loaded, missing, MISSING_MAX, &kinds, &total)) {
    case PORT_LCODE_OK: {
        portDiscoverUsed("loadout_codes");
        char line[160];
        snprintf(line, sizeof(line), portTrGame(total > 0 ? "Loaded. Mario's bag hasn't %d of its badges." : "Loaded: %d badges, every one in Mario's bag."),
                 total > 0 ? total : loaded);
        s_Message = line;
        for (int i = 0; i < kinds; i++) {
            portLoadoutMissingLine(&missing[i], line, sizeof(line));
            s_Message += (i == 0 ? " " : ", ") + std::string(line);
        }
        break;
    }
    case PORT_LCODE_NEWER: s_Message = portTrGame("This code is from a newer Paper Cut: update to load it."); break;
    case PORT_LCODE_NO_GAME: s_Message = portTrGame("No game is being played."); break;
    default: s_Message = portTrGame("That isn't a badge loadout code. Nothing changed."); break;
    }
}

int GetRows(PortPauseRow* out, int max) {
    int count = 0;
    if (portLoadoutCodesOn() == 0 || portGameplus("badge_loadouts") == 0 || portLoadoutGet(0, nullptr, 0) < 0) {
        return 0;  // (Badge loadouts' own rows say what is missing)
    }
    for (int i = 0; i < PORT_LOADOUT_COUNT && count + 4 <= max; i++) {
        char name[PORT_LOADOUT_NAME];
        const int badges = portLoadoutGet(i, name, sizeof(name));
        if (name[0] == '\0') {  // (nothing stored yet: named as it will be)
            snprintf(name, sizeof(name), "Loadout %d", i + 1);
        }
        PortPauseRow heading = portPauseRow(nullptr, nullptr, nullptr, -1, PORT_PAUSE_ROW_HEADING);
        snprintf(heading.text, sizeof(heading.text), "%s", name);
        out[count++] = heading;
        out[count++] = portPauseRow("Share as code", "Copies this loadout as a short code to paste wherever you share it.",
                                    nullptr, i * ACT_COUNT + ACT_COPY, badges > 0 ? 0 : PORT_PAUSE_ROW_DIM);
        out[count++] = portPauseRow("Load code", "A friend's code, pasted or typed, in this loadout's place.", nullptr,
                                    i * ACT_COUNT + ACT_LOAD);
    }
    if (!s_Message.empty() && count < max) {
        PortPauseRow row = portPauseRow(nullptr, nullptr, nullptr, -1, PORT_PAUSE_ROW_DIM);
        snprintf(row.text, sizeof(row.text), "%s", s_Message.c_str());
        out[count++] = row;
    }
    return count;
}

const char* Act(int id, int dir) {
    if (dir != 0 || id < 0) {
        return nullptr;
    }
    const int loadout = id / ACT_COUNT;
    if (id % ACT_COUNT == ACT_LOAD) {
        s_Loading = loadout;
        portPauseTextOpen("Load code", "", PORT_LOADOUT_CODE_MAX, PORT_LOADOUT_CODE_CHARS, OnTyped);
        return nullptr;
    }
    char code[PORT_LOADOUT_CODE_MAX + 1];
    int leftOut = 0;
    if (portLoadoutCodeMake(loadout, code, sizeof(code), &leftOut) <= 0) {
        return leftOut > 0 ? "Badges made with the badge maker are yours alone: this loadout has nothing else to share."
                           : "This loadout is empty: Store worn fills it.";
    }
    portDiscoverUsed("loadout_codes");
    portLoadoutCodeShare(code);
    return "Code copied: paste it wherever you share it.";
}

const PortPauseForm FORM = {"Enhancements", "Loadout codes", GetRows, Act, 0};
[[maybe_unused]] const bool s_IsAdded = (portPauseAddForm(&FORM), true);

}  // namespace

std::string pce::paper_cut::ShareLoadout(int loadout) {
    const char* const answer = Act(loadout * ACT_COUNT + ACT_COPY, 0);
    return answer != nullptr ? answer : "";
}
void pce::paper_cut::LoadLoadoutCode(int loadout) {
    s_Message.clear();
    Act(loadout * ACT_COUNT + ACT_LOAD, 0);
}
std::string pce::paper_cut::GetLoadoutCodeAnswer() { return s_Message; }

extern "C" {

int portLoadoutBag(short* out, int max) {
    if (pouch::g_PouchData == nullptr || !shared::IsInGame()) {
        return -1;
    }
    int count = 0;
    for (s32 slot = 0; slot < pouch::BADGE_COUNT && count < max; slot++) {
        const std::string badge = pouch::g_PouchData->haveBadges[slot];
        // (this game's own badges have numbers of their own, field_numbers.cpp)
        const int number = badge != pouch::ITEM_NULL ? field::GetBadgeNumber(badge) : 0;
        if (number != 0) {
            out[count++] = static_cast<short>(number);
        }
    }
    return count;
}

int portBadgeComboIs(int id) {
    const int slot = id - PORT_BADGE_COMBO_MIN;
    return slot >= 0 && slot < PORT_BADGE_COMBO_COUNT ? slot : -1;
}
int portBadgeComboPair(int slot, int* a, int* b) {
    std::string first, second;
    if (!new_items::GetFoldedParts(slot, &first, &second)) {
        return 0;
    }
    *a = field::GetItemNumber(first.c_str());
    *b = field::GetItemNumber(second.c_str());
    return *a != 0 && *b != 0 ? 1 : 0;
}

}  // extern "C"
