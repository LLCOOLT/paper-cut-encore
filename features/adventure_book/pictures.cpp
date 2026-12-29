// The scrapbook: a picture of its own accord at the big moments of the story. Also the list of the player's photos.
#include <algorithm>
#include <filesystem>
#include <iterator>
#include <system_error>

#include "book.h"
#include "encore/features.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "mode_kit/kit.h"
#include "photo_jobs/pictures.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "screenshot/screenshot.h"
#include "story_extras/people.h"

namespace pce {
namespace adventure_book {
namespace {

using modes::FormatLabel;
using modes::GetText;

/**
 * A big moment: once the story is at the event, or once Mario has what no event tells of (one that may come late or never). Its name is
 * in the picture's name, and in capitals in the label of its text.
 */
struct Moment {
    const char* name;
    const char* event;
    bool (*hasCome)() = nullptr;
};
// (the first of them is the Magical Map's)
template <int STAR>
bool HasStar() { return (pouch::g_PouchData->starStones >> STAR & 1) != 0; }
bool HasMowz() { return pouch::g_PouchData->party[pouch::PARTY_CHUCHULINA].joined; }

const Moment MOMENTS[] = {
    {"goombella", "STG0_07"}, {"blooper", "STG0_END"},
    {"koops", "STG1_07"},     {"hooktail", "STG1_17"},   {"star1", nullptr, HasStar<1>}, {"chapter1", "STG1_END"},
    {"flurrie", "STG2_09"},   {"magnus", "STG2_25"},     {"star2", nullptr, HasStar<2>}, {"chapter2", "STG2_END"},
    {"yoshi", "STG3_12"},     {"champion", "STG3_30"},   {"grubba", "STG3_33"},          {"star3", nullptr, HasStar<3>}, {"chapter3", "STG3_END"},
    {"mowz", nullptr, HasMowz},
    {"vivian", "STG4_13"},    {"doopliss", "STG4_15_03"}, {"star4", nullptr, HasStar<4>}, {"chapter4", "STG4_END"},
    {"bobbery", "STG5_18_01"}, {"cortez", "STG5_33"},    {"star5", nullptr, HasStar<5>}, {"crump", "STG5_43"},   {"chapter5", "STG5_END"},
    {"smorg", "STG6_48"},     {"star6", nullptr, HasStar<6>}, {"chapter6", "STG6_END"},
    {"fortress", "STG7_20"},  {"star7", nullptr, HasStar<7>}, {"door", "STG7_END"},
    {"gloomtail", "STG8_05"}, {"grodus", "STG8_16"},     {"queen", "STG8_END"},          {"home", "STG9_02"},
};

bool HasCome(const Moment& moment) { return moment.hasCome != nullptr ? moment.hasCome() : people::IsStoryAt(moment.event); }

// Ours, in the save: the moments that have been, a flag for each, and one that says that the flags are kept. (An older version counted
// the moments of a shorter list in "GSW_PCE_SCRAPBOOK".)
const char KEPT[] = "GSWF_PCE_SCRAP_KEPT";
std::string GetSeenFlag(const Moment& moment) { return "GSWF_PCE_SCRAP_" + features::ToCapitals(moment.name); }
/** So long Mario has walked about before the picture: the map has faded in, and no window is left. */
const int STEADY = 60;

int CountMoments() { return static_cast<int>(std::count_if(std::begin(MOMENTS), std::end(MOMENTS), HasCome)); }

/** Each slot has pictures of its own. */
std::string GetScrapFolder() {
    const int slot = save::g_Manager != nullptr && save::g_Manager->m_Pouch != nullptr ? save::g_Manager->m_Pouch->m_Slot : 0;
    return "scrapbook/file" + std::to_string(slot + 1);
}

void Update() {
    static int s_Free = 0;
    if (pce_GetOption("adventure_book.scrapbook") == 0 || !IsOwnFile() || !features::IsFieldFree() || features::IsPageOpen() ||
        pouch::g_Switch == nullptr) {
        s_Free = 0;
        return;
    }
    if (++s_Free < STEADY || s_Free % 10 != 0) {
        return;
    }
    // What was before the scrapbook was turned on has no picture.
    pouch::Switch* const flags = pouch::g_Switch;
    const bool isKept = flags->getGswf(KEPT);
    for (const Moment& moment : MOMENTS) {
        const std::string seen = GetSeenFlag(moment);
        if (!HasCome(moment) || flags->getGswf(seen.c_str())) {
            continue;
        }
        if (isKept) {
            const std::string number = std::to_string(CountMoments() + 10);
            if (photo_jobs::Take(GetScrapFolder(), number + "_" + moment.name).empty()) {
                return;
            }
            modes::ShowNotice(FormatLabel("ADVENTURE_BOOK_SCRAP_TAKEN", {GetText("ADVENTURE_BOOK_MOMENT_" + features::ToCapitals(moment.name))}));
        }
        flags->setGswf(seen.c_str(), true);
        if (isKept) {
            s_Free = 0;  // two at once: the next picture a little later
            return;
        }
    }
    flags->setGswf(KEPT, true);
}
features::EachFrame s_Update(Update);

/** The pictures of a folder in the save folder by name, which begins or ends with the time. */
std::vector<std::filesystem::path> GetPictures(const std::string& folder) {
    std::vector<std::filesystem::path> pictures;
    std::error_code error;
    for (std::filesystem::directory_iterator it(std::filesystem::u8path(photo_jobs::GetFolder(folder)), error), end; !error && it != end;
         it.increment(error)) {
        if (it->path().extension() == ".png") {
            pictures.push_back(it->path());
        }
    }
    std::sort(pictures.begin(), pictures.end());
    return pictures;
}

/** "17_hooktail_20260131_120000": the moment's text and the day. Other names are the picture's title as they are, but for the day. */
game_ui::PictureItem MakeItem(const std::filesystem::path& picture) {
    const std::string name = picture.stem().u8string();
    game_ui::PictureItem item = {picture.u8string(), {}, {}};
    for (size_t i = 0; i + 8 <= name.size(); i++) {
        const auto isDigit = [&name](size_t at) { return at < name.size() && name[at] >= '0' && name[at] <= '9'; };
        size_t length = 0;
        while (isDigit(i + length)) {
            length++;
        }
        if (length == 8 && (i == 0 || !isDigit(i - 1))) {
            item.note = features::ToWide(name.substr(i, 4) + "-" + name.substr(i + 4, 2) + "-" + name.substr(i + 6, 2));
            break;
        }
    }
    for (const Moment& moment : MOMENTS) {
        if (name.find("_" + std::string(moment.name) + "_") != std::string::npos) {
            item.title = features::ToWide(GetText("ADVENTURE_BOOK_MOMENT_" + features::ToCapitals(moment.name)));
        }
    }
    if (item.title.empty()) {
        item.title = item.note.empty() ? features::ToWide(name) : features::ToWide(GetText("ADVENTURE_BOOK_POLAROID_PHOTO"));
    }
    return item;
}

game_ui::Gallery MakeGallery(const char* title, const std::string& folder, const char* empty) {
    game_ui::Gallery gallery = {features::ToWide(GetText(title)), {}, features::ToWide(GetText(empty))};
    gallery.xName = features::ToWide(portTrGame("Copy"));
    gallery.onX = [](const std::string& picture) {
        const bool isCopied = screenshot::GiveToSystem(picture);
        game_ui::Play(isCopied ? game_ui::SOUND_CHOOSE : game_ui::SOUND_CANT);
        modes::ShowNotice(portTrGame(isCopied ? "A copy is in Pictures, Paper Cut." : "The copy could not be saved."));
    };
    for (const std::filesystem::path& picture : GetPictures(folder)) {
        gallery.items.push_back(MakeItem(picture));
    }
    return gallery;
}

/** Both kinds of pictures, one after the other by L and R. */
void OpenBoth(size_t first) {
    game_ui::OpenGalleries({MakeGallery("ADVENTURE_BOOK_TAB_SCRAPS", GetScrapFolder(), "ADVENTURE_BOOK_NO_SCRAPS"),
                            MakeGallery("ADVENTURE_BOOK_TAB_PHOTOS", "photos", "ADVENTURE_BOOK_NO_PHOTOS")},
                           first);
}

}  // namespace

void OpenScrapbook() { OpenBoth(0); }
void OpenPhotos() { OpenBoth(1); }

/** The big moments of the story: those that have been, and how many there are. */
void OpenMilestones() {
    game_ui::Book book;
    book.name = features::ToWide(GetText("ADVENTURE_BOOK_TAB_MILESTONES"));
    game_ui::BookPart part = {book.name, {MakeCount("ADVENTURE_BOOK_MILESTONES_BAR", CountMoments(), static_cast<int>(std::size(MOMENTS)))}};
    for (const Moment& moment : MOMENTS) {
        const bool isOver = HasCome(moment);
        part.lines.push_back({features::ToWide(GetText("ADVENTURE_BOOK_MOMENT_" + features::ToCapitals(moment.name))), isOver ? u"\u2605" : u"\u2606"});
    }
    book.parts.push_back(part);
    game_ui::OpenBooks({book});
}

}  // namespace adventure_book
}  // namespace pce
