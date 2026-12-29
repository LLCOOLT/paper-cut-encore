// The quick states of Paper Cut's buttons, kept in the first three slots of features/save_states, and the "Saved" mark of its
// autosave (port/quick_states.h, port/resume.h).
#include <SDL3/SDL_timer.h>

#include <string>
#include <vector>

#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "port/ap_native.h"
#include "port/practice.h"
#include "port/quick_states.h"
#include "port/resume.h"
#include "port/settings.h"
#include "port/tr.h"
#include "save_states/slots.h"
#include "save_states/state.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"

extern "C" {
int portReplayActive(void);
int portStateSyncOn(void);
void portPracticeTaint(void);
int portPracticeTainted(void);
}

namespace {

using namespace pce;

int s_LastSlot = 0;

const char* GetRefusal() {
    if (portStateSyncOn()) {
        return "Not while playing online.";
    }
    if (portReplayActive()) {
        return "Not in a replay.";
    }
    if (portApSessionOn()) {
        return "Not in an Archipelago game: items sent and received can't go back.";
    }
    // (what a mode lends is no part of a state)
    return features::IsModeOn() ? "Not while a mode runs: leave it first." : nullptr;
}

/** A file that goes on from a state is a practised one: no achievements and no saving by itself until a file is loaded. */
void Update() {
    if (states::IsPractice() && shared::IsInGame() && !portPracticeTainted()) {
        portPracticeTaint();
    }
}
shared::EachFrame s_Frame(Update);

/** The three slots in the game's own list. */
void OpenSlots(bool isLoad) {
    game_ui::ListPage page;
    page.title = [isLoad] { return features::ToWide(portTr(isLoad ? "Load state" : "Save state")); };
    page.rows = [isLoad] {
        std::vector<game_ui::ListRow> rows;
        for (int slot = 0; slot < PORT_QUICK_STATE_SLOTS; slot++) {
            const char* const info = states::GetSlotInfo(slot);
            game_ui::ListRow row;
            row.name = features::ToWide(std::string(portTr("Slot")) + " " + std::to_string(slot + 1));
            row.value = features::ToWide(info != nullptr ? info : portTr("Empty"));
            row.help = features::ToWide(portTr(isLoad ? "Puts the game back as a quick slot kept it: what you played since is lost. Counts as practice: "
                                                        "no achievements until a file is loaded."
                                                      : "Saves the whole game in one of three quick slots, for this run. Your save file stays as it is."));
            row.isDim = isLoad && info == nullptr;
            row.choose = [slot, isLoad] {
                game_ui::CloseAllLists();
                portQuickStateNow(slot, isLoad);
            };
            rows.push_back(row);
        }
        return rows;
    };
    page.cursor = static_cast<size_t>(s_LastSlot);
    game_ui::OpenList(page);
}

}  // namespace

extern "C" {

int portQuickStatesShown(void) { return *portSettingsDeclare("quick_states", 0, 0, 1); }
void portQuickStatesPageOpen(int load) { OpenSlots(load != 0); }

int portQuickStateLast(void) { return s_LastSlot; }

void portQuickStateNow(int slot, int load) {
    if (slot < 0 || slot >= PORT_QUICK_STATE_SLOTS) {
        return;
    }
    if (const char* const why = GetRefusal()) {
        tools::Notify(features::ToWide(portTr(why)));
        return;
    }
    if (load && states::GetSlotInfo(slot) == nullptr) {
        states::RequestLoad(slot);  // (it says that the slot is empty)
        return;
    }
    s_LastSlot = slot;
    if (load) {
        states::RequestLoad(slot);
    } else {
        states::RequestSave(slot);
    }
}

unsigned long long gPortAutosaveAt = 0;
int gPortAutosaveFailed = 0;

int portAutosaveOn(void) { return *portSettingsDeclare("autosave", PORT_AUTOSAVE_DEFAULT, 0, 4) != 0 ? 1 : 0; }

void portAutosaveMark(int ok) {
    const unsigned long long now = SDL_GetTicks();
    gPortAutosaveFailed = ok ? 0 : 1;
    gPortAutosaveAt = now != 0 ? now : 1;  // (0 is "none")
}

}  // extern "C"
