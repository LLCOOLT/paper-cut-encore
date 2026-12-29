// Back to the files, back to the launcher, or out of the program, and first of all what that costs.
#include "leave_list.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "paper_cut/settings_tab.h"
#include "paper_cut/text_tags.h"
#include "port/launcher_back.h"
#include "port/quit.h"
#include "port/resume.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "shared/shared.h"

namespace pce {
namespace leave_list {
namespace {

#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
const bool CAN_QUIT = false;  // an app there never ends itself
#else
const bool CAN_QUIT = true;
#endif

bool s_WantsFiles = false;     // the title is only on the way
const char* s_Why = nullptr;   // why a row was refused, in English
const char* s_Done = nullptr;  // what is on its way

std::u16string Tr(const char* english) { return paper_cut::ToGameText(portTrGame(english)); }

/** What leaving costs, a page for each. */
std::u16string GetCost() {
    std::u16string text;
    if (portLauncherBackUnsaved() != 0) {
        text = Tr("Progress since your last save will be lost.");
        if (portResumeHave() != 0) {
            text += u" " + Tr("The launcher's Continue can bring back quick resume's save.");
        }
    } else {
        text = Tr("Everything is saved.");
    }
    if (portStateSyncOn() != 0) {
        text += u" " + Tr("You leave the online room first.");
    }
    return text;
}

/** `ask` says whether it was taken, and why not. */
game_ui::ListRow MakeRow(const char* name, const char* note, const char* done, int (*ask)(const char** why)) {
    game_ui::ListRow row;
    row.name = Tr(name);
    row.help = s_Done != nullptr ? Tr(s_Done) : s_Why != nullptr ? Tr(s_Why) : GetCost() + u"\f" + Tr(note);
    row.isDim = s_Done != nullptr;
    row.choose = [done, ask] {
        s_Why = nullptr;
        if (ask(&s_Why) != 0) {
            s_Done = done;
        } else {
            game_ui::Play(game_ui::SOUND_CANT);
        }
    };
    return row;
}

/** The game goes over its title, which ends what runs, so the menu has to be closed for it. */
int GoToFiles(const char**) {
    game_ui::CloseAllLists();
    pce_ClosePaperCutSettings();
    s_WantsFiles = true;
    shared::GoToTitle();
    return 1;
}

std::vector<game_ui::ListRow> GetRows() {
    std::vector<game_ui::ListRow> rows;
    if (portLauncherBackAvailable() != 0) {
        rows.push_back(MakeRow("Back to the launcher", "The launcher's screen, without closing Paper Cut (even if you skip the launcher at start).",
                               "On its way to the launcher...", portLauncherBackRequest));
    }
    if (features::IsInGame() && !features::IsModeOn()) {
        rows.push_back(MakeRow("Back to file select", "The file select, without the launcher.", "On its way to the file select...", GoToFiles));
    }
    if (CAN_QUIT) {
        rows.push_back(MakeRow("Quit Paper Cut", "Closes Paper Cut, as closing its window does.", "Closing Paper Cut...", portQuitRequest));
    }
    game_ui::ListRow stay;
    stay.name = Tr("Stay in the game");
    stay.help = Tr("Back to the game.");
    stay.choose = game_ui::CloseList;
    rows.push_back(stay);
    return rows;
}

}  // namespace

void Open() {
    s_Why = s_Done = nullptr;
    game_ui::ListPage page;
    page.title = [] { return Tr("Leave the game?"); };
    page.rows = GetRows;
    page.closed = [] { s_Why = s_Done = nullptr; };
    // On "Stay" with something to lose, else on the way to the launcher.
    const size_t count = GetRows().size();
    page.cursor = portLauncherBackUnsaved() != 0 ? count - 1 : 0;
    game_ui::OpenList(page);
}

}  // namespace leave_list
}  // namespace pce

/** The title begins: whether it goes on to the files by itself. Asked once. */
bool pce_GoesToFiles() {
    using namespace pce::leave_list;
    const bool goes = s_WantsFiles;
    s_WantsFiles = false;
    return goes;
}
