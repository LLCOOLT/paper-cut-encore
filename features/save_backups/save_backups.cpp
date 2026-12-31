// Dated copies of each save file, made after each save, in "file_backups" of the save folder: the newest few of each
// file (pcc/saves.h does the copying and the counting). How many, and the way in: Paper Cut's Saves page
// (paper_cut/comfort_saves.cpp). What an import replaced ("backups_import", import_saves/import_saves.cpp) is listed among them, and
// stays however many newer ones there are.
#include <stdio.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "../backups/backups.h"
#include "../file_records/records.h"
#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../game_ui/game_ui.h"
#include "../paper_cut/comfort_saves.h"
#include "../paper_cut/comfort_setting.h"
#include "../paper_cut/save_info.h"
#include "../paper_cut/text_tags.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "keep.h"
#include "pcc/saves.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "ui/hud/win_root.h"

namespace pce {
namespace save_backups {
namespace {

namespace stdfs = std::filesystem;
using pcc::saves::Backup;
using shared::GetText;

const int FILES = 4;
const paper_cut::Setting s_Kept("save_backups");

std::u16string ToText(int number) { return features::ToWide(std::to_string(number)); }
stdfs::path GetFolder() { return shared::GetSaveFolder() / "file_backups"; }
std::string GetName(int slot) { return shared::GetSaveFile(slot).filename().u8string(); }

stdfs::path GetReplacedFolder() { return shared::GetSaveFolder() / "backups_import"; }

std::unique_ptr<pcc::saves::Store> OpenStore(int keep = s_Kept.Get(), const stdfs::path& backups = GetFolder()) {
    pcc::saves::Store::Options options;
    options.folder = (shared::GetSaveFolder() / "data").u8string();
    options.backups = backups.u8string();
    options.keep = keep;
    return std::unique_ptr<pcc::saves::Store>(new pcc::saves::Store(options));
}

std::string ReadBytes(const stdfs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

/** An older save of a file. */
struct Copy {
    Backup backup;
    stdfs::path path;
    bool isReplaced = false;  // an import came in its place
};

/** All older saves of a file, the newest first. */
std::vector<Copy> ListCopies(int slot) {
    std::vector<Copy> copies;
    for (const Backup& backup : OpenStore()->ListBackups(GetName(slot))) {
        copies.push_back({backup, GetFolder() / stdfs::u8path(backup.file)});
    }
    for (const Backup& backup : OpenStore(0, GetReplacedFolder())->ListBackups(GetName(slot))) {
        const Copy replaced = {backup, GetReplacedFolder() / stdfs::u8path(backup.file), true};
        // The import has put it among the others, too: it is there until newer ones take its place.
        const auto same = std::find_if(copies.begin(), copies.end(), [&](const Copy& copy) {
            return !copy.isReplaced && copy.backup.date == backup.date && ReadBytes(copy.path) == ReadBytes(replaced.path);
        });
        if (same != copies.end()) {
            same->isReplaced = true;
        } else {
            copies.push_back(replaced);
        }
    }
    std::stable_sort(copies.begin(), copies.end(), [](const Copy& a, const Copy& b) { return a.backup.date > b.backup.date; });
    return copies;
}

void BackUp(int slot) {
    if (s_Kept.Get() == 0) {
        return;
    }
    std::string why;
    if (!OpenStore()->BackUp(GetName(slot), &why)) {
        fprintf(stderr, "[file backups] no backup of file %d: %s\n", slot, why.c_str());
    }
}

bool Restore(int slot, const Copy& copy) {
    std::string why;
    // As it is now, first. With a full list that could take the oldest away, the one chosen: so it is copied before.
    const stdfs::path chosen = shared::GetSaveFolder() / "chosen_backup.bin";
    std::error_code error;
    stdfs::copy_file(copy.path, chosen, stdfs::copy_options::overwrite_existing, error);
    const bool isDone = !error && OpenStore()->BackUp(GetName(slot), &why) && backups::ReplaceSave(chosen, slot);
    if (isDone) {
        file_records::ComeIn(slot, chosen, true);
    }
    fprintf(stderr, "[file backups] file %d from %s: %s\n", slot, copy.path.u8string().c_str(), isDone ? "put back" : why.c_str());
    stdfs::remove(chosen, error);
    return isDone;
}

void PutBack(int slot, const Copy& copy) {
    features::CloseAllPages();
    const bool isDone = Restore(slot, copy);
    if (isDone) {
        shared::GoToTitle();
    }
    shared::OpenText(isDone ? GetText("SAVE_BACKUPS_DONE", {ToText(slot + 1)}) : GetText("SAVE_BACKUPS_FAILED"));
}

void OpenQuestion(int slot, const Copy& copy) {
    features::Page page;
    page.text = [slot, copy] { return GetText("SAVE_BACKUPS_ASK", {ToText(slot + 1), features::ToWide(copy.backup.date)}); };
    page.rows = [slot, copy] {
        return std::vector<features::Page::Row>{{GetText("SAVE_BACKUPS_YES"), [slot, copy] { PutBack(slot, copy); }}};
    };
    features::OpenPage(page);
}

void OpenFile(int slot) {
    features::Page page;
    page.text = [slot] { return GetText("SAVE_BACKUPS_LIST", {ToText(slot + 1)}); };
    const std::vector<Copy> list = ListCopies(slot);
    page.rows = [slot, list] {
        std::vector<features::Page::Row> rows;
        for (const Copy& copy : list) {
            const std::u16string date = features::ToWide(copy.backup.date);
            const std::u16string row = copy.backup.number > 1 ? GetText("SAVE_BACKUPS_ROW_MORE", {date, ToText(copy.backup.number)}) : GetText("SAVE_BACKUPS_ROW", {date});
            rows.push_back({copy.isReplaced ? GetText("SAVE_BACKUPS_ROW_MORE", {row, GetText("SAVE_BACKUPS_REPLACED")}) : row,
                            [slot, copy] { OpenQuestion(slot, copy); }});
        }
        return rows;
    };
    features::OpenPage(page);
}

}  // namespace

void KeepNow(int slot) {
    std::string why;
    // (0: takes none away)
    if (slot >= 0 && slot < FILES && !OpenStore(0)->BackUp(GetName(slot), &why)) {
        fprintf(stderr, "[file backups] no copy of file %d before it is replaced: %s\n", slot + 1, why.c_str());
    }
}

void OpenFiles() {
    std::vector<int> counts;
    int all = 0;
    for (int slot = 0; slot < FILES; slot++) {
        counts.push_back(static_cast<int>(ListCopies(slot).size()));
        all += counts.back();
    }
    if (all == 0) {
        shared::OpenMessage(GetText("SAVE_BACKUPS_NONE"));
        return;
    }
    features::Page page;
    page.text = [] { return GetText("SAVE_BACKUPS_FILES"); };
    page.rows = [counts] {
        std::vector<features::Page::Row> rows;
        for (int slot = 0; slot < FILES; slot++) {
            if (counts[slot] > 0) {
                rows.push_back({GetText("SAVE_BACKUPS_FILE", {ToText(slot + 1), ToText(counts[slot])}), [slot] { OpenFile(slot); }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
}

namespace {

// Also when a file is loaded: it may have been saved while this was off, or come from elsewhere.
shared::WhenSaved s_WhenSaved([](int slot, const std::string&) { BackUp(slot); });
shared::WhenLoaded s_WhenLoaded(BackUp);

// ---------------------------------------------------------------------------------------------------------------------
// On the file select, as Paper Cut has it (port/src/aurora/file_backups_aurora.c)
// ---------------------------------------------------------------------------------------------------------------------

struct Offer {
    int slot = -1;  // the file under the cursor whose saves were counted
    std::vector<Copy> list;
    int asked = -1;  // the save chosen once: the second time puts it back
    bool isOpen = false, isDone = false;
};
Offer& GetOffer() {
    static Offer* const s_Offer = new Offer;
    return *s_Offer;
}

/** The file's older saves, newest first: not the one that it has now. */
std::vector<Copy> GetOlder(int slot) {
    const std::string now = ReadBytes(shared::GetSaveFile(slot));
    std::vector<Copy> older;
    for (const Copy& copy : ListCopies(slot)) {
        if (ReadBytes(copy.path) != now) {
            older.push_back(copy);
        }
    }
    return older;
}

/** When it was saved, to the minute, and how far the story was then. */
std::u16string GetLine(const Copy& copy) {
    const std::string date = copy.backup.date.substr(0, 16);
    PortSaveInfo info = {};
    char line[160];
    if (!ReadSaveInfo(copy.path, &info)) {
        return features::ToWide(date);
    }
    snprintf(line, sizeof(line), portTr("%s  Chapter %d, level %d"), date.c_str(), info.chapter, info.level);
    return features::ToWide(line);
}

void OpenOffer() {
    Offer& offer = GetOffer();
    offer.isOpen = true;
    offer.asked = -1;
    game_ui::ListPage page;
    page.title = [&offer] { return features::ToWide(portTr("Older saves")) + u" (" + ToText(offer.slot + 1) + u")"; };
    page.rows = [&offer] {
        std::vector<game_ui::ListRow> rows;
        for (size_t i = 0; i < offer.list.size(); i++) {
            const Copy& copy = offer.list[i];
            const bool isAsked = offer.asked == static_cast<int>(i);
            rows.push_back({GetLine(copy), isAsked ? GetText("SAVE_BACKUPS_YES") + u"?" : copy.isReplaced ? GetText("SAVE_BACKUPS_REPLACED") : std::u16string(),
                            isAsked ? GetText("SAVE_BACKUPS_ASK", {ToText(offer.slot + 1), features::ToWide(copy.backup.date)})
                                    : GetText("SAVE_BACKUPS_RESTORE_ABOUT"),
                            [&offer, i] {
                                if (offer.asked != static_cast<int>(i)) {
                                    offer.asked = static_cast<int>(i);
                                    return;
                                }
                                offer.isDone = Restore(offer.slot, offer.list[i]);
                                game_ui::CloseList();
                                game_ui::Notice(offer.isDone ? GetText("SAVE_BACKUPS_BACK", {ToText(offer.slot + 1)})
                                                             : GetText("SAVE_BACKUPS_FAILED"));
                            }});
        }
        rows.push_back({features::ToWide(portTr("Back")), u"",
                        offer.list.empty() ? features::ToWide(portTr("No other saves of this file in the backups yet: one is kept each time the game saves."))
                                           : std::u16string(),
                        game_ui::CloseList});
        return rows;
    };
    game_ui::OpenList(page);
}

}  // namespace
}  // namespace save_backups
}  // namespace pce

namespace pce {
namespace online {
int RunCopiesOnFileSelect(int slot);  // features/paper_cut/online_copies.cpp
}
}  // namespace pce

bool pce_TitleTakesGuest();  // features/title_menu

/** Each frame in which the file select waits for a choice. 1: a page is up; 2: a file was put back, and the title reads them anew. */
s32 pce_RunOlderSaves(s32 slot, bool hasData) {
    using namespace pce;
    using namespace pce::save_backups;
    Offer& offer = GetOffer();
    if (offer.isOpen) {
        if (game_ui::IsListOpen()) {
            return 1;
        }
        const bool isDone = offer.isDone;
        offer = Offer();
        return isDone ? 2 : 0;
    }
    if (pce_TitleTakesGuest()) {
        return 2;
    }
    if (!hasData && slot >= 0 && slot < FILES) {
        offer.slot = -1;
        return online::RunCopiesOnFileSelect(slot);
    }
    if (slot < 0 || slot >= FILES || s_Kept.Get() == 0) {
        offer.slot = -1;
        return 0;
    }
    if (offer.slot != slot) {
        offer.slot = slot;
        offer.list = GetOlder(slot);
    }
    static game_ui::Plate* const s_Hint = new game_ui::Plate(game_ui::PLATE_KEYS);  // (as long as the program runs)
    s_Hint->set(paper_cut::ToGameText((std::string("{L} ") + portTr("Older saves")).c_str()), 0.0f, 60.0f);
    if ((pouch::g_PouchData->buttonTrigger & ui::hud::WIN_KEY_L) != 0) {
        OpenOffer();
        return 1;
    }
    return 0;
}
