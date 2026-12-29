// The Tattle Log of Paper Mario 64: its enemies and newcomers once they were met in battle, its bosses once Goombella has
// tattled them, with their HP and their Tattles, in the list window of the game's menus. The names and Tattles are read from the
// player's own ROM, or are Paper Cut's where that game has none. Super Paper Mario's log holds its enemies and its bosses, Sticker
// Star's its bosses, with pictures made from their models. And the book of the card players of the journey.
#include "linked_logs.h"

#include <functional>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "encore/features.h"
#include "pages/pages.h"
#include "pouch/switch.h"
#include "paper_cut/linked_boss.h"
#include "paper_cut/linked_enemies.h"
#include "paper_cut/linked_face_icon.h"
#include "paper_cut/linked_fights.h"
#include "paper_cut/linked_rivals.h"
#include "paper_cut/text_tags.h"
#include "port/battlex.h"
#include "port/cards_journey_list.h"
#include "port/party.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/pm64_foes.h"
#include "port/pm64_media.h"
#include "port/spm.h"
#include "port/spm_foes.h"
#include "port/sticker_star.h"
#include "port/tr.h"

namespace pce {
namespace {

using pages::Format;
using pages::GetText;
using pages::Number;

struct Entry {
    bool isKnown;
    std::function<std::string()> name, tattle;
    int hp;
    std::function<std::string()> where;  // where it is met; none: as with the bosses, by Goombella's Tattle
    int sprite = -1, palette = -1, row = 0;  // its picture
    std::function<bool(gfx::models::DefaultObj* icon)> picture;  // or this one
    int host = -1;  // the enemy here whose moves it has, by its number in Paper Cut
    std::string page;  // of its defeats
};

std::vector<Entry> GetFoes() {
    std::vector<Entry> foes;
    for (int i = 0; i < portPm64EnemyCount(); i++) {
        const Pm64EnemyInfo* const info = portPm64EnemyInfo(i);
        foes.push_back({portPm64EnemySeen(i) != 0,
                        [i] {
                            char name[96];
                            return std::string(portPm64EnemyName(i, name, sizeof(name)));
                        },
                        [i] {
                            char text[PORT_PM64_TATTLE_MAX];
                            return std::string(portPm64EnemyTattle(i, text, sizeof(text)));
                        },
                        info != nullptr ? info->hp : 0,
                        [i] {
                            char text[512];
                            return std::string(portPm64EnemyWhere(i, text, sizeof(text)));
                        },
                        info != nullptr ? info->sprite : -1, info != nullptr ? info->palette : -1, info != nullptr ? info->idle : 0, nullptr, info != nullptr ? info->host : -1});
        foes.back().page = "PM64_" + std::to_string(i);
    }
    for (int i = 0; i < portPm64NewcomerCount(); i++) {
        int sprite = -1, palette = -1, idle = 0, hp = 0;
        if (!portPm64StoryFoeLook(portPm64NewcomerEnglish(i), &sprite, &palette, &idle, &hp)) {
            hp = 0;
        }
        foes.push_back({portPm64NewcomerSeen(i) != 0,
                        [i] {
                            char name[96];
                            return std::string(portPm64NewcomerName(i, name, sizeof(name)));
                        },
                        [i] {
                            char text[1024];
                            return std::string(portPm64NewcomerTattle(i, 0, text, sizeof(text)));
                        },
                        hp,
                        [i] {
                            char text[512];
                            return std::string(portPm64NewcomerWhere(i, text, sizeof(text)));
                        },
                        sprite, palette, idle});
        foes.back().page = "PM64_" + std::to_string(portPm64EnemyCount() + i);
    }
    return foes;
}

std::vector<Entry> GetBosses() {
    std::vector<Entry> bosses;
    for (int i = 0; i < portPm64BossEntryCount(); i++) {
        int sprite = -1, palette = -1, idle = 0;
        if (!portPm64BossEntryLook(i, &sprite, &palette, &idle)) {
            sprite = -1;
        }
        bosses.push_back({portPm64BossEntryTattled(i) != 0,
                          [i] {
                              char name[96];
                              return std::string(portPm64BossEntryName(i, name, sizeof(name)));
                          },
                          [i] {
                              char text[PORT_PM64_TATTLE_MAX];
                              return std::string(portPm64BossEntryTattle(i, text, sizeof(text)));
                          },
                          portPm64BossEntryHp(i), nullptr, sprite, palette, idle});
        bosses.back().page = linked::GetEntryPage(i);
    }
    return bosses;
}

/** Paper Cut's own words, which the shared texts have in every language. */
std::string Say(const char* english) { return portTrGame(english); }

/** Super Paper Mario's enemies, one for each name, with the numbers of the enemies here whose places they take. */
std::vector<Entry> GetSpmFoes() {
    std::vector<Entry> foes;
    for (int i = 0; i < portSpmFoeCount(); i++) {
        if (portSpmFoeOfCard(PORT_CARDS_SPM + i) != i) {
            continue;
        }
        const PortCardStats* const host = portPartyStats(portSpmFoeHost(i));
        Entry foe;
        foe.isKnown = portSpmFoeSeen(i) != 0;
        foe.name = [i] {
            char name[96];
            return std::string(portSpmFoeName(i, name, sizeof(name)));
        };
        foe.tattle = [i, host] {
            int attack, defense;
            portSpmFoeTwist(i, &attack, &defense);
            char text[1024];
            return std::string(portSpmFoeTattle(i, host != nullptr ? host->hp : -1, (host != nullptr ? host->atk : 0) + attack, text, sizeof(text)));
        };
        foe.hp = host != nullptr ? host->hp : 0;
        foe.host = portSpmFoeHost(i);
        foe.where = [] {
            return Say("Not met yet. Super Paper Mario's enemies turn up in about half the fights of the "
                       "Pits, Master Quest, the boss rush, the Paper Tower, the raid and the roguelike.");
        };
        foe.picture = [i](gfx::models::DefaultObj* icon) { return linked::PutSpmFoeOnIcon(icon, i); };
        foe.page = "SPM_" + std::to_string(i);
        foes.push_back(foe);
    }
    return foes;
}

/** Those who wait in Star Haven: from fight `first` on. */
std::vector<Entry> GetRivals(int first) {
    using namespace linked;
    const int L_TYPE = fights::FIGHT_SPM + 8;  // Mr. L's rematch
    std::vector<Entry> bosses;
    for (int fight = first; fights::GetCast(fight) != nullptr && fight < first + 10; fight++) {
        const bool isBeaten = IsBossBeaten(fight), isTattled = fights::IsTattled(fight);
        if (fight == L_TYPE && !isBeaten && !isTattled && !rivals::HasCome(fight)) {
            continue;
        }
        Entry boss;
        boss.isKnown = isBeaten || isTattled;
        boss.name = [fight] { return fights::GetName(fight); };
        boss.tattle = [fight, isTattled] {
            if (!isTattled) {
                return Say("Not tattled yet. Have Goombella tattle it in its fight in Star Haven.");
            }
            std::string text = fights::GetText(fights::GetCast(fight)->tattle);
            for (size_t at; (at = text.find("<p>")) != std::string::npos;) {
                text.replace(at, 3, "\n");
            }
            return text.substr(0, text.find("<k>"));
        };
        fights::Options options;
        options.isScaled = false;
        boss.hp = fights::GetHp(fight, options);
        boss.where = [fight, L_TYPE] {
            if (fight == L_TYPE) {
                return Say("Not met yet. Ask Mr. L in Star Haven for his rematch.");
            }
            if (rivals::HasCome(fight)) {
                return Say("Not met yet. It waits in Star Haven, above the clouds, reached from Rogueport's plaza.");
            }
            char text[256];
            snprintf(text, sizeof(text), portTrGame("Not met yet. It comes to Star Haven after chapter %d."), rivals::GetChapter(fight));
            return std::string(text);
        };
        boss.picture = [fight](gfx::models::DefaultObj* icon) { return fights::PutBossOnIcon(icon, fight); };
        boss.page = "BOSS_" + std::to_string(fight);
        bosses.push_back(boss);
    }
    return bosses;
}
std::vector<Entry> GetSpmBosses() { return GetRivals(linked::fights::FIGHT_SPM); }
std::vector<Entry> GetSsBosses() { return GetRivals(linked::fights::FIGHT_SS); }

int Count(const std::vector<Entry>& entries) {
    int count = 0;
    for (const Entry& entry : entries) {
        count += entry.isKnown;
    }
    return count;
}

std::u16string FormatCount(const char* label, const std::vector<Entry>& entries) {
    return Format(label, {Number(Count(entries)), Number(static_cast<s32>(entries.size()))});
}

void AddLines(const std::u16string& text, std::vector<game_ui::BookLine>* lines) {
    size_t at = 0;
    for (size_t end = 0; end != std::u16string::npos; at = end + 1) {
        end = text.find(u'\n', at);
        lines->push_back({text.substr(at, end == std::u16string::npos ? end : end - at)});
    }
}

/** One page of the game's book. */
void ShowText(const std::u16string& title, const std::u16string& text) {
    game_ui::Book book;
    book.name = title;
    book.parts.emplace_back();
    book.parts[0].title = title;
    AddLines(text, &book.parts[0].lines);
    game_ui::OpenBooks({book});
}

/** The log as a book, a spread for each entry, with entry `at` open: L and R turn to the next. */
void OpenBook(const std::vector<Entry>& entries, size_t at) {
    std::vector<game_ui::Book> books;
    for (size_t i = 0; i < entries.size(); i++) {
        const Entry& entry = entries[i];
        game_ui::Book book;
        book.name = entry.isKnown ? paper_cut::ToGameText(entry.name().c_str()) : GetText("LINKED_LOGS_UNKNOWN");
        book.parts.emplace_back();
        book.parts[0].title = book.name;
        std::vector<game_ui::BookLine>& lines = book.parts[0].lines;
        const auto add = [&lines](const char* english, int number) {
            char line[128];
            snprintf(line, sizeof(line), Say(english).c_str(), number);
            lines.push_back({paper_cut::ToGameText(line)});
        };
        add("No. %d", static_cast<int>(i) + 1);
        if (entry.isKnown) {
            if (entry.hp > 0) {
                add("Max HP %d", entry.hp);
            }
            if (entry.host > 0) {
                const std::string host = portPartyEnemyName(entry.host);
                char line[192];
                snprintf(line, sizeof(line), Say("Fights as: %s").c_str(), host.c_str());
                lines.push_back({paper_cut::ToGameText(line)});
            }
            if (pce_GetOption("adventure_book.defeats") != 0 && !entry.page.empty()) {
                add("Defeated: %d", pouch::g_Switch->getGsw(("GSW_PCE_DEFEATED_" + entry.page).c_str()));
            }
        }
        lines.push_back({u""});
        AddLines(paper_cut::ToGameText((entry.isKnown  ? entry.tattle()
                                        : entry.where ? entry.where()
                                                      : Say("Not tattled yet. Have Goombella tattle this Paper Mario boss in its fight.")).c_str()), &lines);
        books.push_back(book);
    }
    game_ui::OpenBooks(books, at);
}

void OpenEntries(const char* head, std::vector<Entry> (*get)()) {
    game_ui::ListPage page;
    page.title = [head, get] { return FormatCount(head, get()); };
    page.rows = [get] {
        std::vector<game_ui::ListRow> rows;
        const std::vector<Entry> entries = get();
        for (size_t at = 0; at < entries.size(); at++) {
            const Entry& entry = entries[at];
            game_ui::ListRow row;
            if (entry.isKnown) {
                const std::u16string name = paper_cut::ToGameText(entry.name().c_str());
                row = {name, entry.hp > 0 ? Format("LINKED_LOGS_HP", {Number(entry.hp)}) : u"", u"", [get, at] { OpenBook(get(), at); }};
                if (entry.sprite >= 0) {
                    row.icon = [sprite = entry.sprite, palette = entry.palette, idle = entry.row](gfx::models::DefaultObj* icon) {
                        return linked::PutSpriteOnIcon(icon, sprite, palette, idle);
                    };
                } else if (entry.picture) {
                    row.icon = entry.picture;
                }
            } else {
                row = {GetText("LINKED_LOGS_UNKNOWN"), u"", u"", nullptr};
                row.isDim = true;
                row.choose = [get, at] { OpenBook(get(), at); };  // (its page says where it is met)
            }
            rows.push_back(row);
        }
        return rows;
    };
    game_ui::OpenList(page);
}

std::u16string FormatNumbers(const std::vector<Entry>& entries) {
    return Number(Count(entries)) + u" / " + Number(static_cast<s32>(entries.size()));
}

void OpenLog() {
    if (portPm64Linked() == PM64_NONE || !features::IsInGame()) {
        ShowText(GetText("LINKED_LOGS_TITLE"), GetText("LINKED_LOGS_NONE"));
        return;
    }
    game_ui::ListPage page;
    page.title = [] { return GetText("LINKED_LOGS_PM64"); };
    page.rows = [] {
        return std::vector<game_ui::ListRow>{
            {GetText("LINKED_LOGS_ENEMIES"), FormatNumbers(GetFoes()), FormatCount("LINKED_LOGS_ENEMIES_HEAD", GetFoes()), [] { OpenEntries("LINKED_LOGS_ENEMIES_HEAD", GetFoes); }},
            {GetText("LINKED_LOGS_BOSSES"), FormatNumbers(GetBosses()), FormatCount("LINKED_LOGS_BOSSES_HEAD", GetBosses()), [] { OpenEntries("LINKED_LOGS_BOSSES_HEAD", GetBosses); }}};
    };
    game_ui::OpenList(page);
}
features::OnButton s_Open("linked_logs.pm64", OpenLog);

features::OnButton s_OpenSpm("linked_logs.spm", [] {
    if (portSpmLinked() == 0 || !features::IsInGame()) {
        ShowText(GetText("LINKED_LOGS_SPM"), GetText("LINKED_LOGS_NOT_LINKED"));
        return;
    }
    game_ui::ListPage page;
    page.title = [] { return GetText("LINKED_LOGS_SPM"); };
    page.rows = [] {
        const std::vector<Entry> foes = GetSpmFoes(), bosses = GetSpmBosses();
        return std::vector<game_ui::ListRow>{
            {GetText("LINKED_LOGS_ENEMIES"), FormatNumbers(foes), FormatCount("LINKED_LOGS_ENEMIES_HEAD", foes), [] { OpenEntries("LINKED_LOGS_ENEMIES_HEAD", GetSpmFoes); }},
            {GetText("LINKED_LOGS_BOSSES"), FormatNumbers(bosses), FormatCount("LINKED_LOGS_RIVALS_HEAD", bosses), [] { OpenEntries("LINKED_LOGS_RIVALS_HEAD", GetSpmBosses); }}};
    };
    game_ui::OpenList(page);
});

features::OnButton s_OpenSs("linked_logs.ss", [] {
    if (portSsOn() == 0 || !features::IsInGame()) {
        ShowText(GetText("LINKED_LOGS_SS"), GetText("LINKED_LOGS_NOT_LINKED"));
        return;
    }
    OpenEntries("LINKED_LOGS_RIVALS_HEAD", GetSsBosses);
});

/** One of the card players: where they are, how the duels went, their own card. */
std::u16string GetPlayerPage(int i) {
    const PortCardPlayer& player = gPortCardPlayers[i];
    std::string text = Say(player.area) + "\n" + Say(player.hint);
    text += "\n" + Say("Signature cards") + ": " + Say(player.card);
    return paper_cut::ToGameText(text.c_str());
}

features::OnButton s_OpenCards("linked_logs.cards", [] {
    if (!features::IsInGame()) {
        return;
    }
    portCardsRecordRead();
    game_ui::ListPage page;
    page.title = [] {
        char text[96];
        snprintf(text, sizeof(text), portTrGame("Players beaten: %d of %d"), portCardsJourneyBeaten(), PORT_CARD_PLAYERS);
        return paper_cut::ToGameText(text);
    };
    page.rows = [] {
        std::vector<game_ui::ListRow> rows;
        for (int i = 0; i < PORT_CARD_PLAYERS; i++) {
            const PortCardPlayer& player = gPortCardPlayers[i];
            const PortCardRecord& record = gPortCardRecords[i];
            const bool isMet = record.met != 0 || record.wins > 0;
            game_ui::ListRow row;
            if (!isMet && !modes::HasReached(player.story)) {
                row = {GetText("LINKED_LOGS_UNKNOWN"), u"", paper_cut::ToGameText(portTrGame("(later in the journey)")), nullptr};
                row.isDim = true;
            } else {
                const std::u16string name = paper_cut::ToGameText(portTrGame(player.name)), place = GetPlayerPage(i);
                const std::u16string result = isMet ? Number(record.wins) + u" - " + Number(record.losses) : u"";
                char text[160];
                if (record.wins > 0) {
                    snprintf(text, sizeof(text), portTrGame("%s: beaten %d-%d"), portTrGame(player.name), record.wins, record.losses);
                } else if (isMet) {
                    snprintf(text, sizeof(text), portTrGame("%s: met, 0-%d"), portTrGame(player.name), record.losses);
                } else {
                    snprintf(text, sizeof(text), portTrGame("%s: not met"), portTrGame(player.name));
                }
                row = {name, result, paper_cut::ToGameText(text), [name, place] { ShowText(name, place); }};
            }
            rows.push_back(row);
        }
        return rows;
    };
    game_ui::OpenList(page);
});

}  // namespace

namespace linked_logs {

bool HasCardPlayers() {
    const int* const on = portSettingsFind("mode_on_cards");
    return on != nullptr && *on != 0 && portStateSyncOn() == 0 && portReplayActive() == 0;
}

void CountFoes(int* met, int* all) {
    *met = 0;
    *all = portPm64EnemyCount();
    for (int i = 0; i < *all; i++) {
        *met += portPm64EnemyMetInPlay(i) != 0;
    }
}

void CountDishes(int* cooked, int* all) {
    *cooked = 0;
    *all = PORT_PM64_DISHES;
    for (int i = 0; i < *all; i++) {
        *cooked += portPm64FoodCooked(PORT_PM64_FOOD_MIN + i) != 0;
    }
}

}  // namespace linked_logs
}  // namespace pce
