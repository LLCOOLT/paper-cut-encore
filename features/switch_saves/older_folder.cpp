// "Move from an older Paper Cut": the settings, the saves and whatever else is kept with them, from the save folder of another copy
// of this program. They are only copied; the older folder stays as it is.
//
// What is in memory would be written over what was brought in, so nothing is copied while the game runs: the folder is noted, and as
// the program starts the next time, before anything is read, its files take the places of those here (move_files.h).
#include <filesystem>
#include <string>
#include <vector>

#include "../backups/backups.h"
#include "../framework/package.h"
#include "../paper_cut/comfort_saves.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "../shared/title_pages.h"
#include "move_files.h"
#include "older_folder.h"
#include "pce/files.h"

namespace pce {
namespace switch_saves {
namespace {

namespace stdfs = std::filesystem;
using shared::GetText;

/** The save folder in or above the chosen one: a player may point at the program's folder, or at "data". */
stdfs::path FindSaveFolder(const stdfs::path& chosen) {
    for (const stdfs::path& folder : {chosen, chosen / "save", chosen / "saves", chosen.parent_path()}) {
        if (!folder.empty() && IsSaveFolder(folder)) {
            return folder;
        }
    }
    return {};
}

/** What came of the move at this start, until the player has read it. */
MoveResult s_Result = MOVE_NOTHING;

bool s_IsAsked = false;  // the folder window that is open is this one's

void Note(const stdfs::path& folder) {
    shared::CloseAllPages();
    shared::OpenText(GetText(TakeAtNextStart(folder) ? "SWITCH_SAVES_OLDER_NOTED" : "SWITCH_SAVES_FAILED"));
}

void Ask(const std::string& chosen) {
    const stdfs::path folder = FindSaveFolder(stdfs::u8path(chosen));
    std::error_code error;
    if (folder.empty() || stdfs::equivalent(folder, shared::GetSaveFolder(), error)) {
        shared::OpenText(GetText("SWITCH_SAVES_OLDER_NONE"));
        return;
    }
    shared::Page page;
    page.text = [folder] { return GetText("SWITCH_SAVES_OLDER_ASK", {features::ToWide((folder.parent_path().filename() / folder.filename()).generic_u8string())}); };
    page.rows = [folder] { return std::vector<shared::Row>{{GetText("SWITCH_SAVES_OLDER_YES"), [folder] { Note(folder); }}}; };
    shared::OpenPage(page);
}

shared::EachFrame s_EachFrame([] {
    if (s_Result != MOVE_NOTHING && shared::IsInGame()) {
        const MoveResult result = s_Result;
        s_Result = MOVE_NOTHING;
        shared::OpenText(GetText(result == MOVE_DONE ? "SWITCH_SAVES_OLDER_DONE" : result == MOVE_GOES_ON ? "SWITCH_SAVES_OLDER_GOES_ON" : "SWITCH_SAVES_OLDER_UNCHANGED"));
        return;
    }
    std::string chosen;
    if (!s_IsAsked || (!shared::IsInGame() && !shared::IsTitleUp()) || backups::IsGameSaving() || !shared::TakeFolderChoice(&chosen)) {
        return;
    }
    s_IsAsked = false;
    if (!chosen.empty()) {
        shared::Run([chosen] { Ask(chosen); });
    }
});

}  // namespace

bool TakeAtNextStart(const stdfs::path& folder) { return NoteMove(shared::GetSaveFolder(), folder); }

void AskOlderFolder() {
    if (!shared::CanChooseFolder()) {
        shared::OpenText(GetText("SWITCH_SAVES_WINDOW_NONE"));
    } else if (shared::StartFolderChoice(stdfs::path(GetText("SWITCH_SAVES_OLDER_WINDOW")).u8string())) {
        s_IsAsked = true;
    }
}

}  // namespace switch_saves
}  // namespace pce

void pce_TakeOlderFolder() {
    using namespace pce::switch_saves;
    const std::string& here = pce::files::GetSaveDirectory();
    if (here.empty()) {
        return;
    }
    static const char* const RESULTS[] = {"", "everything is here", "no saves or settings there, nothing was changed", "it can't be copied, nothing was changed", "goes on at the next start"};
    const MoveResult result = FinishMove(stdfs::u8path(here), "before_move_" + pce::backups::GetTimeName());
    if (result != MOVE_NOTHING) {
        s_Result = result;
        fprintf(stderr, "[older folder] %s\n", RESULTS[result]);
    }
}
