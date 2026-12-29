// Every file the player saves is also kept in "library" of the save folder, so that there can be more than four:
//
//   library/TIME/save.bin    the last save of the file, as the game wrote it
//   library/TIME/info.txt    what the list says of it, and the mark of the save, by which the file is known when it is
//                            loaded and saved again
//   library/TIME/picture.png the screen when it was saved, small
//
// A new file and a copy of one each get a folder of their own.
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "../backups/backups.h"
#include "../file_records/records.h"
#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../framework/settings.h"
#include "../game_ui/sheets.h"
#include "port/play_as_text.h"
#include "../paper_cut/comfort_saves.h"
#include "../paper_cut/comfort_setting.h"
#include "../shared/desktop.h"
#include "../shared/places.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "nn/os/os_Tick.h"
#include "pce/gfx.h"
#include "pouch/pouch.h"
#include "save_library.h"

namespace pce {
namespace save_library {
namespace {

namespace stdfs = std::filesystem;
using shared::GetText;

const char SAVE[] = "save.bin", INFO[] = "info.txt", PICTURE[] = "picture.png";
const int FILES = 4;
const int PICTURE_WIDTH = 320;
const int NAME_LENGTH = 24;

std::u16string ToText(int number) { return features::ToWide(std::to_string(number)); }

stdfs::path GetFolder() { return shared::GetSaveFolder() / "library"; }

struct Entry {
    std::string folder;  // its name
    // As info.txt has them. A save that was put in without being played has only its mark and time.
    std::string mark, time, level, chapter, place, played;
    std::string name;  // the player's own for it
    std::string who;   // is played, unless it is Mario
    std::string kind, coopPlayers, coopSummary;  // optional snapshot metadata (e.g. co-op host adventure snapshot)

    /** The lines of info.txt: "KEY=VALUE". */
    std::vector<std::pair<const char*, std::string*>> getFields() {
        return {{"mark", &mark},
                {"time", &time},
                {"level", &level},
                {"chapter", &chapter},
                {"place", &place},
                {"played", &played},
                {"name", &name},
                {"who", &who},
                {"kind", &kind},
                {"coop_players", &coopPlayers},
                {"coop_summary", &coopSummary}};
    }
};

Entry ReadEntry(const stdfs::path& folder) {
    Entry entry;
    entry.folder = entry.time = folder.filename().u8string();
    for (const std::string& line : shared::ReadLines(folder / INFO)) {
        const size_t equals = line.find('=');
        for (const auto& field : entry.getFields()) {
            if (equals != std::string::npos && line.compare(0, equals, field.first) == 0) {
                *field.second = line.substr(equals + 1);
            }
        }
    }
    return entry;
}

bool WriteEntry(Entry entry) {
    std::vector<std::string> lines;
    for (const auto& field : entry.getFields()) {
        lines.push_back(std::string(field.first) + "=" + *field.second);
    }
    return shared::WriteLines(GetFolder() / stdfs::u8path(entry.folder) / INFO, lines);
}

enum Order { SORT_TIME, SORT_NAME, SORT_LEVEL, SORT_PLAYED, ORDER_COUNT };
const paper_cut::Setting s_Keep("save_library");
int s_Order = SORT_TIME;  // chosen in the list, until the game ends
const char* const ORDER_TEXTS[] = {"SAVE_LIBRARY_SORT_TIME", "SAVE_LIBRARY_SORT_NAME", "SAVE_LIBRARY_SORT_LEVEL", "SAVE_LIBRARY_SORT_PLAYED"};

/** The files of the library, in the order the player wants. */
std::vector<Entry> GetEntries() {
    std::vector<Entry> entries;
    std::error_code error;
    for (stdfs::directory_iterator it(GetFolder(), error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (stdfs::is_regular_file(it->path() / SAVE, ignored)) {
            entries.push_back(ReadEntry(it->path()));
        }
    }
    const int order = s_Order;
    std::sort(entries.begin(), entries.end(), [order](const Entry& a, const Entry& b) {
        if (order == SORT_NAME && a.name != b.name) {
            // Those without a name at the end.
            return a.name.empty() != b.name.empty() ? b.name.empty() : a.name < b.name;
        }
        const std::string& first = order == SORT_LEVEL ? a.level : a.played;
        const std::string& second = order == SORT_LEVEL ? b.level : b.played;
        if ((order == SORT_LEVEL || order == SORT_PLAYED) && atoi(first.c_str()) != atoi(second.c_str())) {
            return atoi(first.c_str()) > atoi(second.c_str());
        }
        return a.time > b.time;
    });
    return entries;
}

/** The picture on the screen, small: a whole one would take more room than many saves. */
void WritePicture(const stdfs::path& file) {
    gfx::Picture screen, small;
    if (!gfx::CaptureScreen(&screen) || screen.width < PICTURE_WIDTH || screen.height < 1) {
        return;
    }
    const int step = screen.width / PICTURE_WIDTH;
    small.width = screen.width / step;
    small.height = screen.height / step;
    try {
        small.pixels.resize(static_cast<size_t>(small.width) * small.height * 4);
    } catch (const std::bad_alloc&) {
        return;  // (the entry is without a picture then)
    }
    for (int y = 0; y < small.height; y++) {
        for (int x = 0; x < small.width; x++) {
            // The middle of each square of pixels: good enough for a small picture.
            const size_t from = (static_cast<size_t>(y * step + step / 2) * screen.width + x * step + step / 2) * 4;
            memcpy(&small.pixels[(static_cast<size_t>(y) * small.width + x) * 4], &screen.pixels[from], 4);
        }
    }
    gfx::WritePng(file.u8string(), small);
}

/** A name for a new folder of the library, from the time. */
std::string MakeFolderName(const std::string& time) {
    std::string name = time;
    std::error_code error;
    for (int i = 2; stdfs::exists(GetFolder() / stdfs::u8path(name), error); i++) {
        name = time + " (" + std::to_string(i) + ")";
    }
    return name;
}

/** Copies the save into the entry's folder and writes what is known of it. */
bool PutIn(const Entry& entry, const stdfs::path& save) {
    const stdfs::path folder = GetFolder() / stdfs::u8path(entry.folder);
    // Under another name until it is whole. The old one is good until then.
    const stdfs::path next = folder / "save.new";
    std::error_code error;
    stdfs::create_directories(folder, error);
    stdfs::copy_file(save, next, stdfs::copy_options::overwrite_existing, error);
    if (!error) {
        stdfs::rename(next, folder / SAVE, error);
    }
    return !error && WriteEntry(entry);
}

void Keep(int slot, const std::string& before) {
    if (!s_Keep.IsOn() || features::IsModeOn()) {
        return;
    }
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    Entry entry;
    entry.time = backups::GetTimeName();
    entry.folder = MakeFolderName(entry.time);
    for (const Entry& other : GetEntries()) {
        if (!before.empty() && other.mark == before) {
            entry.folder = other.folder;
            entry.name = other.name;
            break;
        }
    }
    entry.mark = shared::GetSaveMark(slot);
    entry.level = std::to_string(pouch.level);
    entry.chapter = shared::GetChapterName();
    entry.place = shared::GetAreaName(pouch.mapName);
    entry.who = portPlayAs() != 0 ? portPlayAsName() : "";
    entry.played = std::to_string(nn::os::ConvertToTimeSpan(nn::os::Tick(pouch.playTime)).GetMilliSeconds() / 60000);
    const bool isKept = PutIn(entry, shared::GetSaveFile(slot));
    fprintf(stderr, "[library] %s: %s\n", entry.folder.c_str(), isKept ? "kept" : "not kept");
    if (isKept) {
        WritePicture(GetFolder() / stdfs::u8path(entry.folder) / PICTURE);
    }
}

/** Puts the four files that are there into the library, those that aren't in it. */
}  // namespace

void AddAll() {
    if (shared::IsSaving()) {
        return;
    }
    int count = 0;
    for (int slot = 0; slot < FILES; slot++) {
        const stdfs::path save = shared::GetSaveFile(slot);
        const std::string mark = shared::GetSaveMark(slot);
        const std::vector<Entry> entries = GetEntries();
        const bool isKnown = std::any_of(entries.begin(), entries.end(), [&mark](const Entry& entry) { return entry.mark == mark; });
        if (!backups::IsSaveFile(save) || isKnown) {
            continue;
        }
        Entry entry;
        entry.time = backups::GetTimeName();
        entry.folder = MakeFolderName(entry.time);
        entry.mark = mark;
        entry.name = shared::ToUtf8(GetText("SAVE_LIBRARY_PLACE", {ToText(slot + 1)}));
        count += PutIn(entry, save) ? 1 : 0;
    }
    shared::OpenMessage(GetText("SAVE_LIBRARY_ADDED", {ToText(count)}));
}

void PutBack(const std::string& folder, int slot) {
    features::CloseAllPages();
    const stdfs::path save = GetFolder() / stdfs::u8path(folder) / SAVE;
    const bool isDone = !backups::MakeBackup().empty() && backups::ReplaceSave(save, slot);
    if (isDone) {
        file_records::ComeIn(slot, save);
        shared::GoToTitle();
    }
    shared::OpenText(GetText(isDone ? "SAVE_LIBRARY_DONE" : "SAVE_LIBRARY_FAILED"));
}

std::u16string GetTitle(const Entry& entry) { return features::ToWide(entry.name.empty() ? entry.time : entry.name); }

namespace {

/** "Chapter 3, Glitzville, level 12, 14:05", with what is known of it. */
std::u16string GetDetails(const Entry& entry) {
    std::u16string text;
    const auto add = [&text](const std::u16string& part) { text += (text.empty() ? u"" : u", ") + part; };
    for (int slot = 0; slot < FILES; slot++) {
        if (!entry.mark.empty() && shared::GetSaveMark(slot) == entry.mark) {
            add(GetText("SAVE_LIBRARY_PLACE", {ToText(slot + 1)}));  // (it is one of the four now)
        }
    }
    for (const std::string* part : {&entry.who, &entry.chapter, &entry.place}) {
        if (!part->empty()) {
            add(features::ToWide(*part));
        }
    }
    if (!entry.level.empty()) {
        add(GetText("SAVE_LIBRARY_LEVEL", {features::ToWide(entry.level)}));
    }
    if (!entry.played.empty()) {
        const int minutes = atoi(entry.played.c_str());
        char played[32];
        snprintf(played, sizeof(played), "%d:%02d", minutes / 60, minutes % 60);
        add(features::ToWide(played));
    }
    if (entry.kind == "coop") {
        const std::u16string countText = features::ToWide(entry.coopPlayers.empty() ? "?" : entry.coopPlayers);
        const std::u16string summaryText = features::ToWide(entry.coopSummary);
        text += u"\n" + GetText("SAVE_LIBRARY_COOP_META", {countText, summaryText});
    }
    return text;
}

/** One line to choose; the way back is always there. */
void OpenQuestion(const std::u16string& question, const char* yes, const std::function<void()>& answer) {
    features::Page page;
    page.text = [question] { return question; };
    page.rows = [yes, answer] { return std::vector<features::Page::Row>{{GetText(yes), answer}}; };
    features::OpenPage(page);
}

void OpenPlaces(const std::string& folder) {
    features::Page page;
    page.text = [] { return GetText("SAVE_LIBRARY_WHERE"); };
    page.rows = [folder] {
        std::vector<features::Page::Row> rows;
        for (int slot = 0; slot < FILES; slot++) {
            rows.push_back({GetText("SAVE_LIBRARY_PLACE", {ToText(slot + 1)}), [folder, slot] {
                OpenQuestion(GetText("SAVE_LIBRARY_ASK", {ToText(slot + 1)}), "SAVE_LIBRARY_YES", [folder, slot] { PutBack(folder, slot); });
            }});
        }
        return rows;
    };
    features::OpenPage(page);
}

void Rename(const std::string& folder) {
    Entry entry = ReadEntry(GetFolder() / stdfs::u8path(folder));
    if (shared::AskText(GetText("SAVE_LIBRARY_NAME_TITLE"), NAME_LENGTH, &entry.name)) {
        WriteEntry(entry);
    }
}

void Delete(const std::string& folder) {
    std::error_code error;
    stdfs::remove_all(GetFolder() / stdfs::u8path(folder), error);
    fprintf(stderr, "[library] %s: %s\n", folder.c_str(), error ? "not deleted" : "deleted");
    // The question, and the page of the file.
    features::ClosePage();
    features::ClosePage();
}

/** The pictures of all entries as letters, beginning with this one's: where each was saved. */
void ShowPictures(const std::string& folder) {
    std::vector<game_ui::PictureItem> items;
    size_t at = 0;
    for (const Entry& entry : GetEntries()) {
        const stdfs::path picture = GetFolder() / stdfs::u8path(entry.folder) / PICTURE;
        std::error_code error;
        if (stdfs::exists(picture, error)) {
            at = entry.folder == folder ? items.size() : at;
            items.push_back({picture.u8string(), GetTitle(entry), features::ToWide(entry.time.substr(0, 10))});
        }
    }
    features::CloseAllPages();
    game_ui::OpenPictures(items, at);
}

void OpenEntry(const std::string& folder) {
    features::Page page;
    page.text = [folder] {
        const Entry entry = ReadEntry(GetFolder() / stdfs::u8path(folder));
        if (entry.name.empty()) {  // (its title would be the time once more, and the window holds three lines)
            return GetText("SAVE_LIBRARY_UNNAMED", {features::ToWide(entry.time), GetDetails(entry)});
        }
        return GetText("SAVE_LIBRARY_ENTRY", {GetTitle(entry), features::ToWide(entry.time), GetDetails(entry)});
    };
    page.rows = [folder] {
        std::vector<features::Page::Row> rows = {
            {GetText("SAVE_LIBRARY_PLAY"), [folder] { OpenPlaces(folder); }},
            {GetText("SAVE_LIBRARY_RENAME"), [folder] { Rename(folder); }},
            {GetText("SAVE_LIBRARY_SHOW"), [folder] { shared::ShowFolder((GetFolder() / stdfs::u8path(folder)).u8string()); }},
            {GetText("SAVE_LIBRARY_DELETE"), [folder] {
                OpenQuestion(GetText("SAVE_LIBRARY_DELETE_ASK"), "SAVE_LIBRARY_DELETE_YES", [folder] { Delete(folder); });
            }},
        };
        std::error_code error;
        if (stdfs::exists(GetFolder() / stdfs::u8path(folder) / PICTURE, error)) {
            rows.insert(rows.begin() + 1, {GetText("SAVE_LIBRARY_PICTURE"), [folder] { ShowPictures(folder); }});
        }
        return rows;
    };
    features::OpenPage(page);
}

}  // namespace

void OpenList() {
    if (GetEntries().empty()) {
        shared::OpenMessage(GetText("SAVE_LIBRARY_NONE"));
        return;
    }
    features::Page page;
    page.text = [] { return GetText("SAVE_LIBRARY_LIST"); };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        rows.push_back({GetText("SAVE_LIBRARY_SORT") + u": " + GetText(ORDER_TEXTS[s_Order]), [] { s_Order = (s_Order + 1) % ORDER_COUNT; }});
        for (const Entry& entry : GetEntries()) {
            const std::string folder = entry.folder;
            const std::u16string more = features::ToWide(entry.chapter.empty() ? entry.place : entry.chapter);
            std::u16string rowText = more.empty() ? GetTitle(entry) : GetText("SAVE_LIBRARY_ROW", {GetTitle(entry), more});
            if (entry.kind == "coop") {
                const std::u16string countText = features::ToWide(entry.coopPlayers.empty() ? "2" : entry.coopPlayers);
                rowText = GetText("SAVE_LIBRARY_COOP_ROW", {countText, rowText});
            }
            rows.push_back({rowText, [folder] { OpenEntry(folder); }});
        }
        return rows;
    };
    features::OpenPage(page);
}

namespace {

shared::WhenSaved s_WhenSaved(Keep);

}  // namespace

std::string SaveSnapshot(const SnapshotMeta& meta) {
    if (shared::IsSaving()) {
        return "";
    }
    const int slot = shared::GetSlot();
    const stdfs::path save = shared::GetSaveFile(slot);
    if (!backups::IsSaveFile(save)) {
        return "";
    }
    Entry entry;
    entry.time = backups::GetTimeName();
    entry.folder = MakeFolderName(entry.time);
    entry.mark = shared::GetSaveMark(slot);
    if (pouch::g_PouchData != nullptr) {
        const pouch::PouchData& pouch = *pouch::g_PouchData;
        entry.level = std::to_string(pouch.level);
        entry.chapter = shared::GetChapterName();
        entry.place = shared::GetAreaName(pouch.mapName);
    entry.who = portPlayAs() != 0 ? portPlayAsName() : "";
        entry.played = std::to_string(nn::os::ConvertToTimeSpan(nn::os::Tick(pouch.playTime)).GetMilliSeconds() / 60000);
    }
    entry.name = meta.name.empty() ? (entry.place.empty() ? entry.time : entry.place) : meta.name;
    entry.kind = meta.tag;
    if (meta.playerCount > 0) {
        entry.coopPlayers = std::to_string(meta.playerCount);
    }
    entry.coopSummary = meta.playerSummary;
    const bool isKept = PutIn(entry, save);
    fprintf(stderr, "[library] snapshot %s (%s): %s\n", entry.folder.c_str(), entry.kind.c_str(), isKept ? "saved" : "failed");
    if (!isKept) {
        return "";
    }
    WritePicture(GetFolder() / stdfs::u8path(entry.folder) / PICTURE);
    return entry.folder;
}

}  // namespace save_library
}  // namespace pce
