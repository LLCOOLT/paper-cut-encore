// The first page of the adventure book, and what its parts share.
#include "book.h"

#include <stdlib.h>

#include <algorithm>
#include <iterator>
#include <sstream>

#include "online/online.h"
#include "achievements/achievements.h"
#include "badge_try/badge_try.h"
#include "encore/adventure_book.h"
#include "encore/features.h"
#include "encore/guard_notes.h"
#include "encore/open_world.h"
#include "encore/restart.h"
#include "framework/mode.h"
#include "album/album.h"
#include "framework/package.h"
#include "mode_kit/kit.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/journal_quests.h"
#include "paper_cut/settings_tab.h"
#include "paper_cut/stats_page.h"
#include "port/rando_tracker.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/view.h"
#include "pouch/pouch.h"
#include "script/game.h"
#include "tool_kit/tools.h"
#include "story_extras/people.h"
#include "story_recap/story_recap.h"
#include "wld/btl/ac.h"
#include "wld/btl/acrobat/constants.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace pce {
namespace adventure_book {
namespace {

using modes::FormatLabel;
using modes::GetText;

/** The events that end the chapters: their last battles, not the ways home. */
const char* const ENDS[CHAPTERS] = {"STG1_00", "STG1_17", "STG2_25", "STG3_33", "STG4_15", "STG5_42", "STG6_48", "STG7_20", "STG8_END"};

Fight s_Fight;
bool s_IsFighting = false;
s32 s_Acrobat = 0;

/** Follows the battle for what the game says only while it is on. */
void WatchFight() {
    const bool isFighting = pouch::g_PouchData != nullptr && features::IsInGame() && pouch::g_PouchData->inBattle;
    if (isFighting && !s_IsFighting) {
        s_Fight = Fight();
        s_Acrobat = 0;
    }
    s_IsFighting = isFighting;
    const wld::btl::BattleWork* work = isFighting ? wld::btl::g_BattleWork : nullptr;
    if (work == nullptr) {
        return;
    }
    s_Fight.taken = static_cast<int>(work->m_MarioDamageTaken + work->m_PartyDamageTaken);
    s_Fight.items = static_cast<int>(work->m_MarioAtItemUseCount + work->m_MarioSpItemUseCount + work->m_PartyAtItemUseCount +
                                     work->m_PartySpItemUseCount);
    if (work->m_AC != nullptr) {
        const s32 result = work->m_AC->m_AcrobatResult;
        if (result != s_Acrobat && result == wld::btl::acrobat::ACROBAT_SUCCESS) {
            s_Fight.stylish++;
            achievements::Count("stylish");
        }
        s_Acrobat = result;
    }
}
features::EachFrame s_WatchFight(WatchFight);

// Asked once when the book opens: the rows are made again in every frame.
std::u16string s_PlaqueCount;
bool s_HasWeek = false;

/** The page of the book: each row opens a part of it over the list. */
/** After how many days away the recap opens by itself, as the Settings have it (settings/features/story_recap.cpp). */
game_ui::ListRow MakeRecapRow() {
    static const struct {
        int days;
        const char* name;
    } CHOICES[] = {{0, "Off"}, {1, "After 1 day"}, {3, "After 3 days"}, {7, "After 7 days"}, {14, "After 14 days"}, {30, "After 30 days"}};
    int *const on = portSettingsFind("recap_on"), *const days = portSettingsFind("recap_days");
    const int count = static_cast<int>(std::size(CHOICES));
    int now = 0;
    if (on != nullptr && days != nullptr && *on != 0) {
        now = 1;
        for (int i = 2; i < count; i++) {
            now = abs(CHOICES[i].days - *days) < abs(CHOICES[now].days - *days) ? i : now;
        }
    }
    const auto turn = [on, days, now, count](int step) {
        const int next = (now + step + count) % count;
        *on = next > 0;
        *days = next > 0 ? CHOICES[next].days : *days;
        portSettingsSave();
    };
    game_ui::ListRow row = {features::ToWide(portTrGame("Story recap")), features::ToWide(portTrGame(CHOICES[now].name)),
                            features::ToWide(portTrGame("A short recap of the story so far opens as you load a save that sat unplayed this long."))};
    if (on == nullptr || days == nullptr || portReplayActive() != 0) {
        row.isDim = true;
        return row;
    }
    row.choose = [turn] { turn(1); };
    row.turn = turn;
    return row;
}

/** A page of the settings, which this list would lie over. */
void OpenSettings(const char* tab, const char* label) {
    game_ui::CloseAllLists();
    pce_OpenPaperCutSettings(tab, label);
}

std::vector<game_ui::ListRow> MakeRows() {
    const auto text = [](const char* label) { return features::ToWide(GetText(label)); };
    if (!features::IsInGame()) {
        return {};
    }
    std::vector<game_ui::ListRow> rows;
    if (journal_quests::IsOn()) {
        rows.push_back({features::ToWide(portTrGame("Quests")), u"", text("ADVENTURE_BOOK_QUESTS_HELP"), journal_quests::Open});
    }
    rows.push_back({text("ADVENTURE_BOOK_PROGRESS"), features::ToWide(std::to_string(CountChaptersOver()) + " / " + std::to_string(CHAPTERS)),
                    text("ADVENTURE_BOOK_PROGRESS_HELP"), OpenProgress});
    game_ui::ListRow notes = {text("ADVENTURE_BOOK_NOTES"), u"", text("ADVENTURE_BOOK_CLUES_ABOUT"), OpenClues};
    if (pce_GetOption("adventure_book.clues") == 0) {
        notes.isDim = true;
        notes.help = text("ADVENTURE_BOOK_CLUES_OFF");
    } else if (!HasClues()) {
        notes.isDim = true;
        notes.help = text("ADVENTURE_BOOK_NO_CLUES");
    }
    rows.push_back(notes);
    if (album::IsOn()) {
        rows.push_back({text("ALBUM_TITLE"), u"", text("ALBUM_HELP"), album::Open});
    }
    rows.push_back({text("ADVENTURE_BOOK_PHOTOS"), u"", text("ADVENTURE_BOOK_PHOTOS_HELP"), OpenPhotos});
    game_ui::ListRow photo = {features::ToWide(portTrGame("Photo mode"))};
    photo.isDim = portPhotoAvailable() == 0;
    photo.choose = [] {
        game_ui::CloseAllLists();
        pce_ClosePaperCutSettings();
        portPhotoRequest();
    };
    rows.push_back(photo);
    rows.push_back({text("ADVENTURE_BOOK_SCRAPS"), u"", text("ADVENTURE_BOOK_SCRAPS_HELP"), OpenScrapbook});
    rows.push_back({text("ADVENTURE_BOOK_TAB_MILESTONES"), u"", text("ADVENTURE_BOOK_MILESTONES_HELP"), OpenMilestones});
    game_ui::ListRow numbers = {text("ADVENTURE_BOOK_NUMBERS"), u"", text("ADVENTURE_BOOK_CHAPTERS_ABOUT"), OpenNumbers};
    if (pce_GetOption("adventure_book.chapters") == 0) {
        numbers.isDim = true;
        numbers.help = text("ADVENTURE_BOOK_CHAPTERS_OFF");
    }
    rows.push_back(numbers);
    rows.push_back({text("ADVENTURE_BOOK_LIFETIME"), u"", text("ADVENTURE_BOOK_LIFETIME_HELP"), OpenLifetime});
    rows.push_back({features::ToWide(portTrGame("Stats")), u"", u"", paper_cut::OpenStats});
    rows.push_back({features::ToWide(portTrGame("Plaques")), s_PlaqueCount, u"", OpenPlaques});
    game_ui::ListRow week = {features::ToWide(portTrGame("This week")), u"", u"", OpenWeek};
    if (!s_HasWeek) {
        week.isDim = true;
        week.help = features::ToWide(portTrGame("This week's challenges come with Show This week: Settings, Modes, Shown."));
    }
    rows.push_back(week);
    rows.push_back({features::ToWide(portTrGame("The story so far")), u"", u"", story_recap::OpenRecap});
    rows.push_back(MakeRecapRow());
    // The notes that players leave on the ground: the switch, and a page to leave one, as in Paper Cut's journal.
    static const paper_cut::Setting s_HasPaperNotes("paper_notes");
    rows.push_back({features::ToWide(portTrGame("Paper notes")), features::ToWide(portTrGame(s_HasPaperNotes.IsOn() ? "On" : "Off")),
                    features::ToWide(portTrGame("Notes other players left on the ground, and yours for them.")), [] {
                        portSettingsSetKey("paper_notes", s_HasPaperNotes.IsOn() ? "0" : "1");
                        portSettingsSave();
                    }});
    if (s_HasPaperNotes.IsOn()) {
        rows.push_back({features::ToWide(portTrGame("Your notes...")), u"",
                        features::ToWide(portTrGame("Leave a note where Mario stands for other players, and rate the ones they left in this room.")),
                        [] { OpenSettings("Multiplayer", "Paper notes"); }});
    }
    static const paper_cut::Setting s_HasJukebox("jukebox");
    if (s_HasJukebox.IsOn()) {
        rows.push_back({features::ToWide(portTrGame("Jukebox")), u"", u"", [] { OpenSettings("Audio", "Jukebox"); }});
    }
    static const paper_cut::Setting s_HasRelay("relay_play");
    if (s_HasRelay.IsOn()) {
        game_ui::ListRow relay = {features::ToWide(portTrGame("Relay")), u"",
                                  features::ToWide(portTrGame("Who played each chapter of this file in a relay, their time and their best fight."))};
        relay.isDim = online::GetRelayLines().empty();
        if (relay.isDim) {
            relay.help = features::ToWide(portTrGame("No part of the relay played on this file yet."));
        }
        relay.choose = [] {
            game_ui::Book book;
            book.parts.emplace_back();
            for (const std::u16string& line : online::GetRelayLines()) {
                book.parts[0].lines.push_back({line, u""});
            }
            game_ui::OpenBooks({book});
        };
        rows.push_back(relay);
    }
    for (game_ui::ListRow& row : journal_quests::MakeMoreRows()) {
        rows.push_back(std::move(row));
    }
    return rows;
}

void OpenBook() {
    if (tools::IsInBattle()) {
        return;
    }
    if (!features::IsInGame()) {
        ShowText(GetText("ADVENTURE_BOOK_NO_FILE"));
        return;
    }
    s_PlaqueCount = GetPlaqueCount();
    s_HasWeek = HasWeek();
    portTrackerRefresh();
    game_ui::ListPage page;
    page.title = [] { return features::ToWide(GetText("ADVENTURE_BOOK_TITLE")); };
    page.rows = MakeRows;
    game_ui::OpenList(page);
}
features::OnButton s_Open("adventure_book.open", OpenBook);

}  // namespace

/** A level of the player's own has another place in the story: no chapter of the file ends there. */
bool IsOwnFile() { return features::IsInGame() && !features::IsModeOn() && !pce_KeepsFile() && !badge_try::IsPractice(); }

int CountChaptersOver() {
    int count = 0;
    if (pce_IsOpenWorld()) {
        return static_cast<int>(std::count_if(std::begin(ENDS), std::end(ENDS), people::IsStoryAt));  // in any order
    }
    while (count < CHAPTERS && people::IsStoryAt(ENDS[count])) {
        count++;
    }
    return count;
}

std::string GetChapterName(int chapter) {
    return chapter == 0 ? GetText("ADVENTURE_BOOK_PROLOGUE") : FormatLabel("ADVENTURE_BOOK_CHAPTER", {std::to_string(chapter)});
}

void ShowText(const std::string& text) {
    if (!game_ui::IsListOpen() && !game_ui::IsStartMenuUp()) {
        ShowList(text, [] { return std::vector<Row>(); });
        return;
    }
    game_ui::Book book;
    book.parts.emplace_back();
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        // "Badges: 3 / 86": the count to the page's edge.
        const size_t at = line.rfind(": ");
        const bool isCount = at != std::string::npos && line.find_first_not_of("0123456789 /", at + 2) == std::string::npos;
        book.parts[0].lines.push_back({features::ToWide(isCount ? line.substr(0, at) : line), features::ToWide(isCount ? line.substr(at + 2) : "")});
    }
    game_ui::OpenBooks({book});
}

game_ui::BookLine MakeLine(const char* label, const std::string& value) { return {features::ToWide(GetText(label)), features::ToWide(value)}; }
game_ui::BookLine MakeCount(const char* label, int count, int all) { return MakeLine(label, std::to_string(count) + " / " + std::to_string(all)); }

void ShowList(const std::string& text, std::function<std::vector<Row>()> rows) {
    const std::u16string pages = modes::MakePages(text);
    features::Page page;
    page.text = [pages] { return pages; };
    page.rows = [rows] {
        std::vector<features::Page::Row> wide;
        for (const Row& row : rows()) {
            wide.push_back({features::ToWide(row.text), row.choose ? row.choose : [] {}});
        }
        return wide;
    };
    features::OpenPage(page);
}

/** All of them; they stay until the program ends. */
static std::vector<Additions*>& GetAdditions() {
    static std::vector<Additions*> s_All;
    return s_All;
}

Additions::Additions() { GetAdditions().push_back(this); }

void Additions::renew() {
    std::map<std::string, Entry> old;
    old.swap(m_Entries);
    for (const auto& entry : old) {
        // (a feature's text has been set anew in the new language already)
        const std::u16string* const now = features::FindText(entry.first.c_str());
        if (now != nullptr && *now == entry.second.made) {
            features::ClearText(entry.first);
        }
    }
    for (const auto& entry : old) {
        put(entry.first, entry.second.addition, entry.second.maxLines);
    }
}

static features::EachFrame s_RenewAdditions([] {
    static s32 s_Language = -1;
    const s32 language = static_cast<s32>(sys::g_Language);
    if (s_Language >= 0 && s_Language != language) {
        for (Additions* const additions : GetAdditions()) {
            additions->renew();
        }
    }
    s_Language = language;
});

void Additions::put(const std::string& label, const std::string& addition, int maxLines) {
    auto found = m_Entries.find(label);
    if (found == m_Entries.end()) {
        // With its tags, whose data can hold zeros: so the size is asked for, and the zero at the end is cut off.
        const char16_t* text = msg::AsChar16(msg::g_Manager->getText(label.c_str()));
        std::u16string original(text, msg::g_Manager->getTextSize(label.c_str()) / sizeof(char16_t));
        while (!original.empty() && original.back() == u'\0') {
            original.pop_back();
        }
        if (original.empty() || original == u" ") {
            return;  // the game hasn't loaded it
        }
        found = m_Entries.emplace(label, Entry{original, "", maxLines, features::FindText(label.c_str()) != nullptr, u""}).first;
    }
    if (found->second.addition != addition) {
        found->second.addition = addition;
        std::u16string text = found->second.original + features::ToWide(addition);
        const int lines = static_cast<int>(std::count(text.begin(), text.end(), u'\n')) + 1;
        if (maxLines != 0 && lines > maxLines) {
            const char16_t percent = static_cast<char16_t>(100 * maxLines / lines);
            text = std::u16string{static_cast<char16_t>(LMS_CHAR_TAG), msg::TAG_GROUP_SYSTEM, msg::TAG_SIZE, sizeof(percent), percent} + text;
        }
        found->second.made = text;
        features::SetText(label, text);
    }
}

void Additions::clear() {
    for (const auto& entry : m_Entries) {
        if (entry.second.isFeature) {
            features::SetText(entry.first, entry.second.original);
        } else {
            features::ClearText(entry.first);
        }
    }
    m_Entries.clear();
}

const Fight& GetFight() { return s_Fight; }

void OpenProgress() {
    const achievements::Totals totals = achievements::GetTotals();
    game_ui::Book book;
    book.name = features::ToWide(GetText("ADVENTURE_BOOK_PROGRESS_TAB"));
    book.parts.push_back({book.name,
                          {MakeCount("ADVENTURE_BOOK_CARD_CHAPTERS", CountChaptersOver(), CHAPTERS),
                           MakeCount("ADVENTURE_BOOK_BAR_TROUBLES", totals.troubles.count, totals.troubles.all),
                           MakeCount("ADVENTURE_BOOK_BAR_BADGES", totals.badges.count, totals.badges.all)}});
    book.parts.push_back({features::ToWide(GetText("ADVENTURE_BOOK_COLLECTIBLES_TAB")),
                          {MakeCount("ADVENTURE_BOOK_BAR_RECIPES", totals.recipes.count, totals.recipes.all),
                           MakeCount("ADVENTURE_BOOK_BAR_TATTLES", totals.tattles.count, totals.tattles.all),
                           MakeCount("ADVENTURE_BOOK_BAR_STAR_PIECES", totals.starPieces.count, totals.starPieces.all),
                           MakeCount("ADVENTURE_BOOK_BAR_SHINES", totals.shines.count, totals.shines.all)}});
    game_ui::OpenBooks({book});
}

}  // namespace adventure_book
}  // namespace pce

bool pce_OpenAdventureBook() {
    if (pce_GetOption("adventure_book.books") == 0 || pce::features::IsModeOn()) {
        return false;
    }
    pce::adventure_book::OpenBook();
    return true;
}

void pce_CountHit(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, s32 damage, s32 how) {
    using namespace pce::adventure_book;
    if (target == nullptr) {
        return;
    }
    if (how == PCE_ATTACK_SUPERGUARDED) {
        if (target->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER) {
            s_Fight.superguards++;
            pce::achievements::Count("superguards");
        }
    } else if (target->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && attacker != nullptr &&
               attacker->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER && damage > 0) {
        s_Fight.dealt += damage;
        s_Fight.best = damage > s_Fight.best ? damage : s_Fight.best;
    }
}
