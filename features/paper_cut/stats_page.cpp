// Paper Cut's Stats as a book of the Journal: what this file and what all files on this device have counted (port/stats.h, counted by
// field_achievements.cpp). Its order is that of port/src/aurora/stats_journal_aurora.c.
#include "stats_page.h"

#include <stdio.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "field_numbers.h"
#include "framework/package.h"
#include "game_ui/sheets.h"
#include "port/battlex.h"
#include "port/stats.h"
#include "port/tr.h"
#include "ui/hud/monosiri.h"

namespace pce {
namespace {

const int FRAMES_IN_MINUTE = 60 * 60, METER = 100, KILOMETER = 100000;

std::u16string Tr(const char* text) { return features::ToWide(portTrGame(text)); }

std::string GetHours(long long frames) {
    char text[32];
    const long long minutes = frames / FRAMES_IN_MINUTE;
    snprintf(text, sizeof(text), "%lld:%02lld", minutes / 60, minutes % 60);
    return text;
}

std::string GetDistance(long long distance) {
    char text[32];
    if (distance >= KILOMETER) {
        snprintf(text, sizeof(text), "%lld.%lld km", distance / KILOMETER, distance / (KILOMETER / 10) % 10);
    } else {
        snprintf(text, sizeof(text), "%lld m", distance / METER);
    }
    return text;
}

std::string GetChapter(int chapter) {
    char text[64];
    snprintf(text, sizeof(text), portTrGame("Chapter %d"), chapter);
    return chapter == 0 ? portTrGame("Prologue") : chapter == PORT_STATS_CHAPTERS - 1 ? portTrGame("Epilogue and after") : text;
}

/** The foe's name in the game's language, "" for one that this game has not. */
std::string GetFoe(int kind) {
    const char* const flag = field::GetFlagName(4474 + kind);  // (its flag in the Tattle Log ends with its name)
    const std::string prefix = "GSWF_BTL_MONOSIRI_";
    if (flag == nullptr || std::string(flag).compare(0, prefix.size(), prefix) != 0) {
        return "";
    }
    const ui::hud::MonosiriData* const data = ui::hud::GetMonosiriData(flag + prefix.size());
    return data != nullptr && data->name != nullptr ? field::GetGameText(data->name) : "";
}

/** What Goombella says to the numbers (port/src/aurora/progress_hub_aurora.c). */
game_ui::BookPart MakeNotes(const PortStats& stats) {
    game_ui::BookPart notes = {Tr("Goombella's notes"), {}};
    const auto note = [&](const char* text, auto... values) {
        char line[400];
        snprintf(line, sizeof(line), portTrGame(text), values...);
        notes.lines.push_back({features::ToWide(line)});
    };
    const auto get = [&](int which) { return static_cast<int>(stats.v[which]); };
    if (stats.v[PORT_STAT_PLAY_FRAMES] >= FRAMES_IN_MINUTE) {
        note("We've been at this for %s. Time flies when you're stomping!", GetHours(stats.v[PORT_STAT_PLAY_FRAMES]).c_str());
    }
    const int meters = static_cast<int>(stats.v[PORT_STAT_DISTANCE] / METER);
    if (meters >= 1000) {
        note("%d.%d km on foot. That's a lot of paper soles!", meters / 1000, meters % 1000 / 100);
    } else if (meters > 0) {
        note("%d metres on foot so far. Let's stretch those legs!", meters);
    }
    if (get(PORT_STAT_BATTLES_WON) > 0) {
        note("%d battles won, %d run away from. I won't tell anyone!", get(PORT_STAT_BATTLES_WON), get(PORT_STAT_BATTLES_FLED));
    }
    if (get(PORT_STAT_BEST_HIT) > 0) {
        note("Your hardest hit: %d damage. Ouch... for them!", get(PORT_STAT_BEST_HIT));
    }
    const int most = static_cast<int>(std::max_element(stats.enemies, stats.enemies + PORT_STATS_KINDS) - stats.enemies);
    if (const std::string foe = stats.enemies[most] > 0 ? GetFoe(most) : ""; !foe.empty()) {
        note("Your most-stomped foe: %s, %d times. Poor things!", foe.c_str(), static_cast<int>(stats.enemies[most]));
    }
    if (get(PORT_STAT_STYLISH) + get(PORT_STAT_SUPERGUARDS) > 0) {
        note("%d Stylish moves and %d Superguards. The crowd loves you!", get(PORT_STAT_STYLISH), get(PORT_STAT_SUPERGUARDS));
    }
    return notes;
}

game_ui::Book MakeBook(const char* name, const PortStats& stats) {
    const auto text = [](const char* label, const std::string& value) { return game_ui::BookLine{Tr(label), features::ToWide(value)}; };
    const auto number = [&](const char* label, int which) { return text(label, std::to_string(stats.v[which])); };
    game_ui::Book book;
    book.name = Tr(name);
    book.parts.push_back({Tr("Adventure"),
                          {text("Time played", GetHours(stats.v[PORT_STAT_PLAY_FRAMES])), text("Distance walked", GetDistance(stats.v[PORT_STAT_DISTANCE])),
                           number("Coins gained", PORT_STAT_COINS), number("Jumps", PORT_STAT_FIELD_JUMPS), number("Spin Jumps", PORT_STAT_SPIN_JUMPS),
                           number("Hammer swings", PORT_STAT_FIELD_HAMMERS), number("Enemies defeated", PORT_STAT_ENEMIES),
                           number("Star Points earned", PORT_STAT_STAR_POINTS)}});
    book.parts.push_back({Tr("Battles"),
                          {number("Battles won", PORT_STAT_BATTLES_WON), number("Battles fled", PORT_STAT_BATTLES_FLED),
                           number("Battles lost", PORT_STAT_BATTLES_LOST), number("Turns", PORT_STAT_TURNS), number("Damage dealt", PORT_STAT_DAMAGE_DEALT),
                           number("Damage taken", PORT_STAT_DAMAGE_TAKEN), number("Best hit", PORT_STAT_BEST_HIT),
                           number("Superguards", PORT_STAT_SUPERGUARDS), number("Guards", PORT_STAT_GUARDS), number("Stylish moves", PORT_STAT_STYLISH)}});
    book.parts.push_back({Tr("In battle"),
                          {number("Jump attacks", PORT_STAT_JUMP_ATTACKS), number("Hammer attacks", PORT_STAT_HAMMER_ATTACKS),
                           number("Special moves", PORT_STAT_SPECIALS), number("Partner moves", PORT_STAT_PARTNER_MOVES),
                           number("Items used", PORT_STAT_ITEMS_USED), number("FP spent", PORT_STAT_FP_SPENT), number("Appeals", PORT_STAT_APPEALS)}});

    game_ui::BookPart grades = {Tr("Battle grades"), {}};
    int best = -1;
    for (int grade = PORT_GRADE_COUNT - 1; grade >= 0; grade--) {
        char label[64];
        snprintf(label, sizeof(label), portTrGame("Grade %s"), portBattleGradeLetter(grade));
        const long long count = stats.v[PORT_STAT_GRADE_D + grade];
        grades.lines.push_back({features::ToWide(label), features::ToWide(std::to_string(count))});
        best = best < 0 && count > 0 ? grade : best;
    }
    grades.lines.push_back(text("Best grade", best >= 0 ? portBattleGradeLetter(best) : "-"));
    book.parts.push_back(grades);

    game_ui::BookPart chapters = {Tr("Time per chapter"), {}};
    int last = 0;
    for (int i = 0; i < PORT_STATS_CHAPTERS; i++) {
        last = stats.chapterFrames[i] > 0 ? i : last;
    }
    for (int i = 0; i <= last; i++) {
        chapters.lines.push_back({features::ToWide(GetChapter(i)), features::ToWide(GetHours(stats.chapterFrames[i]))});
    }
    book.parts.push_back(chapters);

    game_ui::BookPart foes = {Tr("Enemies defeated"), {}};
    std::vector<int> kinds;
    for (int i = 1; i < PORT_STATS_KINDS; i++) {
        if (stats.enemies[i] > 0) {
            kinds.push_back(i);
        }
    }
    std::stable_sort(kinds.begin(), kinds.end(), [&](int a, int b) { return stats.enemies[a] > stats.enemies[b]; });
    for (const int kind : kinds) {
        const std::string foe = GetFoe(kind);
        foes.lines.push_back({features::ToWide(foe.empty() ? "#" + std::to_string(kind) : foe), features::ToWide(std::to_string(stats.enemies[kind]))});
    }
    if (kinds.empty()) {
        foes.lines.push_back({Tr("None yet.")});
    }
    book.parts.push_back(foes);
    if (game_ui::BookPart notes = MakeNotes(stats); !notes.lines.empty()) {
        book.parts.push_back(std::move(notes));
    }
    return book;
}

}  // namespace

void paper_cut::OpenStats() {
    std::vector<game_ui::Book> books;
    if (const PortStats* const file = portStatsFile()) {
        books.push_back(MakeBook("This file", *file));
    }
    if (const PortStats* const all = portStatsTotals()) {
        books.push_back(MakeBook("All files", *all));
    }
    if (!books.empty()) {
        game_ui::OpenBooks(books);
    }
}

}  // namespace pce
