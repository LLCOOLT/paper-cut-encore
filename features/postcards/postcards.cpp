// The postcards: which chapter has ended without one, the picture for it, and the list of all.
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "encore/features.h"
#include "encore/restart.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "game_ui/sheets.h"
#include "pages/pages.h"
#include "photo_jobs/pictures.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/save_files.h"
#include "tool_kit/tools.h"
#include "story_extras/people.h"

namespace pce {
namespace {

namespace stdfs = std::filesystem;
using pages::Format;
using pages::GetText;
using pages::Number;

// With these events a chapter is over, the prologue first.
const char* const ENDS[] = {"STG1_00", "STG1_17", "STG2_25", "STG3_33", "STG4_15", "STG5_42", "STG6_48", "STG7_20", "STG8_END"};
const s32 CHAPTERS = sizeof(ENDS) / sizeof(ENDS[0]);
/** The cards of the file that is played, which go where it goes (features/file_records). */
std::string GetFolderName() { return "postcards/file" + std::to_string(shared::GetSlot() + 1); }
/** Where all files' cards were before: such a one is shown to a file that has none of its own for that chapter. */
const char OLD_FOLDER[] = "postcards";
// Ours, in the save: how many chapters were over when it was looked at last, plus one, and when that was (in minutes).
const char SEEN[] = "GSW_PCE_POSTCARDS";
const char SEEN_TIME[] = "GSW_PCE_POSTCARDS_TIME";

s32 GetMinutes() { return static_cast<s32>(time(nullptr) / 60); }

s32 CountEnded() {
    s32 count = 0;
    while (count < CHAPTERS && people::IsStoryAt(ENDS[count])) {
        count++;
    }
    return count;
}

/** The newest picture the player took since then, or an empty path. */
stdfs::path FindPicture(s32 minutes) {
    stdfs::path newest;
    stdfs::file_time_type newestTime;
    // The files' clock isn't the calendar's, so both are compared by their age.
    const auto oldest = stdfs::file_time_type::clock::now() - std::chrono::minutes(std::max(GetMinutes() - minutes, 0));
    std::error_code error;
    for (stdfs::directory_iterator file(stdfs::u8path(photo_jobs::GetFolder("photos")), error), end; !error && file != end; file.increment(error)) {
        std::error_code none;
        const auto written = stdfs::last_write_time(file->path(), none);
        if (!none && file->path().extension() == ".png" && written >= oldest && (newest.empty() || written > newestTime)) {
            newest = file->path();
            newestTime = written;
        }
    }
    return newest;
}

bool MakeCard(s32 chapter, s32 since) {
    const std::string prefix = "chapter" + std::to_string(chapter);
    const stdfs::path picture = FindPicture(since);
    if (picture.empty()) {
        return !photo_jobs::Take(GetFolderName(), prefix).empty();
    }
    std::error_code error;
    const stdfs::path folder = stdfs::u8path(photo_jobs::GetFolder(GetFolderName()));
    // The picture's own name keeps the cards of several files apart.
    return stdfs::copy_file(picture, folder / (prefix + "_" + picture.filename().u8string()), stdfs::copy_options::overwrite_existing, error);
}

void Update() {
    static s32 s_Frames = 0;
    if (pce_GetOption("postcards.on") == 0 || !features::IsInGame() || !features::IsFieldFree() || features::IsModeOn() || pce_KeepsFile()) {
        s_Frames = 0;
        return;
    }
    pouch::Switch* flags = pouch::g_Switch;
    if (flags == nullptr) {
        return;
    }
    const s32 ended = CountEnded();
    const s32 seen = flags->getGsw(SEEN) - 1;
    if (seen < 0 || ended < seen || ended > seen + 1) {
        // Turned on in the middle of the story, or the story has jumped: what is over has no card.
        flags->setGsw(SEEN, ended + 1);
        flags->setGsw(SEEN_TIME, GetMinutes());
        return;
    }
    if (ended == seen) {
        return;
    }
    // Until the scene is on the screen as Mario walks in it.
    if (++s_Frames < 60) {
        return;
    }
    s_Frames = 0;
    const s32 chapter = ended - 1;
    if (MakeCard(chapter, flags->getGsw(SEEN_TIME))) {
        portDiscoverReady("postcards");
        pages::Notify(GetText("POSTCARDS_TITLE"), chapter == 0 ? GetText("POSTCARDS_CAME_PROLOGUE") : Format("POSTCARDS_CAME", {Number(chapter)}));
    }
    flags->setGsw(SEEN, ended + 1);
    flags->setGsw(SEEN_TIME, GetMinutes());
}
features::EachFrame s_Frame(Update);

std::u16string FormatStampDate(const std::string& stem) {
    // Photo filenames contain _YYYYMMDD_ (e.g. chapter1_photo_20260131_120000 or chapter1_20260131_120000).
    for (size_t i = 0; i + 10 <= stem.size(); i++) {
        if (stem[i] == '_' && stem[i + 9] == '_') {
            bool allDigits = true;
            for (size_t j = 1; j <= 8; j++) {
                if (stem[i + j] < '0' || stem[i + j] > '9') {
                    allDigits = false;
                    break;
                }
            }
            if (allDigits) {
                const std::string date = stem.substr(i + 1, 4) + "-" + stem.substr(i + 5, 2) + "-" + stem.substr(i + 7, 2);
                return std::u16string(date.begin(), date.end());
            }
        }
    }
    return std::u16string();
}

struct Card {
    s32 chapter;
    std::string path;
    std::u16string date;
};

void AddCards(const std::string& folder, std::vector<Card>* cards) {
    const std::vector<Card> own = *cards;
    std::error_code error;
    for (stdfs::directory_iterator file(stdfs::u8path(photo_jobs::GetFolder(folder)), error), end; !error && file != end; file.increment(error)) {
        const std::string name = file->path().filename().u8string();
        if (name.compare(0, 7, "chapter") != 0 || file->path().extension() != ".png") {
            continue;
        }
        const s32 chapter = atoi(name.c_str() + strlen("chapter"));
        const bool isThere = std::any_of(own.begin(), own.end(), [chapter](const Card& card) { return card.chapter == chapter; });
        if (chapter >= 0 && chapter < CHAPTERS && !isThere) {
            cards->push_back({chapter, file->path().u8string(), FormatStampDate(file->path().stem().u8string())});
        }
    }
}

std::vector<Card> FindCards() {
    std::vector<Card> cards;
    AddCards(GetFolderName(), &cards);
    std::vector<Card> all = cards;
    AddCards(OLD_FOLDER, &all);
    const s32 ended = CountEnded();
    for (size_t i = cards.size(); i < all.size(); i++) {
        if (all[i].chapter < ended) {
            cards.push_back(all[i]);
        }
    }
    std::sort(cards.begin(), cards.end(), [](const Card& a, const Card& b) { return a.path < b.path; });
    return cards;
}

/** All chapters in the game's list: the cards with their dates, and the chapters that have none yet. A card opens as a letter. */
features::OnButton s_Show("postcards.show", [] {
    portDiscoverUsed("postcards");
    if (tools::IsInBattle()) {
        return;
    }
    const std::vector<Card> cards = FindCards();
    const auto getName = [](s32 chapter) { return chapter == 0 ? GetText("POSTCARDS_PROLOGUE") : Format("POSTCARDS_CHAPTER", {Number(chapter)}); };
    std::vector<game_ui::PictureItem> pictures;
    s32 count = 0;
    std::vector<game_ui::ListRow> rows;
    for (s32 chapter = 0; chapter < CHAPTERS; chapter++) {
        const size_t before = pictures.size();
        for (const Card& card : cards) {
            if (card.chapter == chapter) {
                rows.push_back({getName(chapter), card.date, GetText("POSTCARDS_OPEN_HELP")});
                pictures.push_back({card.path, getName(chapter), card.date});
            }
        }
        if (pictures.size() == before) {
            rows.push_back({getName(chapter), GetText("POSTCARDS_NOT_YET"), GetText("POSTCARDS_NONE")});
            rows.back().isDim = true;
        }
        count += pictures.size() != before;
    }
    size_t at = 0;
    for (game_ui::ListRow& row : rows) {
        if (!row.isDim) {
            row.choose = [pictures, at] { game_ui::OpenPictures(pictures, at); };
            at++;
        }
    }
    game_ui::ListPage page;
    page.title = [count] { return Format("POSTCARDS_LIST", {Number(count), Number(CHAPTERS)}); };
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
});

}  // namespace
}  // namespace pce
