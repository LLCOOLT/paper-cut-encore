// The numbers of each chapter of a file, kept in the save, and unified cross-mode lifetime records results screen (X19).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "achievements/achievements.h"
#include "battle_kit/battle_kit.h"
#include "book.h"
#include "encore/features.h"
#include "encore/open_world.h"
#include "framework/package.h"
#include "framework/ready.h"
#include "mode_kit/kit.h"
#include "nn/os/os_Tick.h"
#include "pcc/leaderboard.h"
#include "pce/files.h"
#include "port/postgame.h"
#include "port/stats.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/btl/constants.h"

namespace pce {
namespace adventure_book {
namespace {

using modes::FormatLabel;
using modes::GetText;

/** The word of the save that holds a number of a chapter. */
std::string GetWord(int chapter, const std::string& what) { return "GSW_PCE_BOOK_" + std::to_string(chapter) + "_" + what; }
int Get(int chapter, const std::string& what) { return pouch::g_Switch->getGsw(GetWord(chapter, what).c_str()); }
void Add(int chapter, const std::string& what, int number) {
    if (number != 0) {
        pouch::g_Switch->setGsw(GetWord(chapter, what).c_str(), Get(chapter, what) + number);
    }
}
std::string GetPartnerWord(int partner) { return "PARTNER_" + std::to_string(partner); }

// Ours, in the save: how many chapters were over when the numbers were looked at last, plus one.
const char SEEN[] = "GSW_PCE_BOOK_SEEN";

/** What is over counts for the last chapter: after the story too. */
int GetChapter() { return pce_IsOpenWorld() ? std::clamp<int>(pce_GetOpenChapter(), 0, CHAPTERS - 1) : std::min(CountChaptersOver(), CHAPTERS - 1); }

/** The sum over the chapters `first` to `last`. */
int Sum(int first, int last, const std::string& what) {
    int sum = 0;
    for (int chapter = first; chapter <= last; chapter++) {
        sum += Get(chapter, what);
    }
    return sum;
}

std::string FormatTenths(int total, int count) {
    if (count <= 0) {
        return "0.0";
    }
    const int scaled = (total * 10 + count / 2) / count;
    return std::to_string(scaled / 10) + "." + std::to_string(scaled % 10);
}

std::pair<int, int> GetTopPartner(int first, int last) {
    int best = 0, most = 0;
    for (int partner = 1; partner < pouch::PARTY_COUNT; partner++) {
        const int count = Sum(first, last, GetPartnerWord(partner));
        if (count > most) {
            most = count;
            best = partner;
        }
    }
    return {best, most};
}

/** The page of some chapters. */
game_ui::BookPart MakePart(const std::string& title, int first, int last) {
    const auto sum = [first, last](const char* what) { return Sum(first, last, what); };
    game_ui::BookPart part;
    part.title = features::ToWide(title);
    if (first != last) {
        part.lines.push_back(MakeCount("ADVENTURE_BOOK_CARD_CHAPTERS", CountChaptersOver(), CHAPTERS));
    }
    part.lines.push_back(MakeLine("ADVENTURE_BOOK_CARD_TIME", modes::GetClock(sum("TIME"))));
    part.lines.push_back(MakeCount("ADVENTURE_BOOK_CARD_BATTLES", sum("WON"), sum("TURNS")));
    if (sum("WON") > 0) {
        part.lines.push_back(MakeLine("ADVENTURE_BOOK_CARD_AVG_TURNS", FormatTenths(sum("TURNS"), sum("WON"))));
    }
    part.lines.push_back(MakeLine("ADVENTURE_BOOK_CARD_ENEMIES", std::to_string(sum("ENEMIES"))));
    part.lines.push_back(MakeCount("ADVENTURE_BOOK_CARD_SKILL", sum("SUPERGUARDS"), sum("STYLISH")));
    part.lines.push_back(MakeLine("ADVENTURE_BOOK_CARD_SPENT", std::to_string(sum("SPENT"))));
    const auto top = GetTopPartner(first, last);
    if (top.first != 0) {
        part.lines.push_back(MakeLine("ADVENTURE_BOOK_CARD_PARTNER", modes::GetPartnerName(top.first) + " (" + std::to_string(top.second) + ")"));
    }
    return part;
}

void CountBattle(const modes::Battle& battle) {
    if (!IsOwnFile()) {
        return;
    }
    const Fight& fight = GetFight();
    const bool isWon = battle.result == wld::btl::BATTLERESULT_WIN;
    const int enemies = isWon ? static_cast<int>(battle.kinds.size()) : 0;
    // All files together: always, since it is no part of any save.
    modes::AddNumbers({{"life.battles", 1},
                       {isWon                                               ? "life.won"
                        : battle.result == wld::btl::BATTLERESULT_ESCAPE ? "life.fled"
                                                                            : "life.lost",
                        1},
                       {"life.enemies", enemies},
                       {"life.turns", battle.turns},
                       {"life.dealt", fight.dealt},
                       {"life.taken", fight.taken},
                       {"life.superguards", fight.superguards},
                       {"life.stylish", fight.stylish},
                       {"life.items", fight.items}});
    if (fight.best > modes::GetSavedNumber("life.best")) {
        modes::SaveNumber("life.best", fight.best);
    }
    if (battle.turns > modes::GetSavedNumber("life.longest")) {
        modes::SaveNumber("life.longest", battle.turns);
    }
    if (pce_GetOption("adventure_book.chapters") == 0 || pouch::g_Switch == nullptr) {
        return;
    }
    // The story may have gone on with the end of the battle; the chapter seen before it is the right one.
    const int chapter = pce_IsOpenWorld() ? GetChapter() : std::min(std::max(pouch::g_Switch->getGsw(SEEN) - 1, 0), CHAPTERS - 1);
    Add(chapter, "WON", isWon);
    Add(chapter, "TURNS", battle.turns);
    Add(chapter, "ENEMIES", enemies);
    Add(chapter, "SUPERGUARDS", fight.superguards);
    Add(chapter, "STYLISH", fight.stylish);
    if (battle.partner != 0) {
        Add(chapter, GetPartnerWord(battle.partner), 1);
    }
}
modes::BattleFunction s_CountBattle(CountBattle);

void Update() {
    static s64 s_PlayTime = -1;
    static int s_Coins = 0;
    if (pce_GetOption("adventure_book.chapters") == 0 || !IsOwnFile() || pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        s_PlayTime = -1;
        return;
    }
    const pouch::PouchData* pouch = pouch::g_PouchData;
    const s64 second = nn::os::ConvertToTimeSpan(nn::os::Tick{pouch->playTime}).m_NanoSeconds / 1000000000;
    pouch::Switch* flags = pouch::g_Switch;
    const int over = CountChaptersOver();
    if (flags->getGsw(SEEN) == 0) {
        flags->setGsw(SEEN, over + 1);  // the numbers begin here
    }
    // A step of the time that is no step of a second is another file, or the same one loaded again.
    if (s_PlayTime < 0 || second < s_PlayTime || second > s_PlayTime + 5) {
        s_PlayTime = second;
        s_Coins = pouch->coin;
    }
    const int seen = flags->getGsw(SEEN) - 1;
    if (second != s_PlayTime) {
        Add(GetChapter(), "TIME", static_cast<int>(second - s_PlayTime));
        s_PlayTime = second;
    }
    if (pouch->coin < s_Coins) {
        Add(GetChapter(), "SPENT", s_Coins - pouch->coin);
    }
    s_Coins = pouch->coin;
    if (over > seen && features::IsFieldFree() && !features::IsPageOpen() && !game_ui::IsListOpen() && !game_ui::IsSheetOpen()) {
        flags->setGsw(SEEN, over + 1);
        const int last = pce_IsOpenWorld() ? GetChapter() : over - 1;
        const std::string heading = FormatLabel("ADVENTURE_BOOK_CHAPTER_OVER", {GetChapterName(last)});
        game_ui::Book book = {features::ToWide(heading), {MakePart(heading, last, last)}};
        if (over == CHAPTERS) {
            book.parts.push_back(MakePart(GetText("ADVENTURE_BOOK_ALL_CHAPTERS"), 0, CHAPTERS - 1));
        }
        game_ui::OpenBooks({book});
    } else if (over < seen) {
        flags->setGsw(SEEN, over + 1);
    }
}
features::EachFrame s_Update(Update);

}  // namespace

void OpenNumbers() {
    game_ui::Book book = {features::ToWide(GetText("ADVENTURE_BOOK_NUMBERS")), {MakePart(GetText("ADVENTURE_BOOK_ALL_CHAPTERS"), 0, CHAPTERS - 1)}};
    for (int chapter = 0; chapter <= (pce_IsOpenWorld() ? CHAPTERS - 1 : GetChapter()); chapter++) {
        book.parts.push_back(MakePart(GetChapterName(chapter), chapter, chapter));
    }
    game_ui::OpenBooks({book});
}

void OpenLifetime() {
    const auto getNum = [](const char* what) { return modes::GetSavedNumber(std::string("life.") + what); };
    const auto get = [&](const char* what) { return std::to_string(getNum(what)); };
    const int battles = getNum("battles");
    const int won = getNum("won");
    const int turns = getNum("turns");
    const int winRate = battles > 0 ? (won * 100 / battles) : 0;

    // Load cross-mode run leaderboard store (Pit of 1000, Paper Tower, Time Trials, Field Trials).
    pcc::leaderboard::Store boards;
    {
        const std::filesystem::path resultsPath = std::filesystem::u8path(pce::files::GetSaveDirectory()) / "runs" / "results.txt";
        std::ifstream file(resultsPath, std::ios::binary);
        if (file) {
            std::ostringstream ss;
            ss << file.rdbuf();
            boards.LoadText(ss.str());
        }
    }

    const auto text = [](const char* label) { return features::ToWide(GetText(label)); };
    const auto pair = [](int first, int second) { return std::to_string(first) + " / " + std::to_string(second); };

    // ---- The battles of all files, and what this one has found ----
    game_ui::Book life;
    life.name = text("ADVENTURE_BOOK_TAB_LIFETIME");
    life.parts.push_back({text("ADVENTURE_BOOK_CARD_LIFE_TITLE"),
                          {MakeLine("ADVENTURE_BOOK_CARD_WIN_RATE", std::to_string(winRate) + "%"),
                           MakeLine("ADVENTURE_BOOK_CARD_LIFE_BATTLES", get("battles") + " / " + get("won")),
                           MakeLine("ADVENTURE_BOOK_CARD_LOST_FLED", get("lost") + " / " + get("fled")),
                           MakeLine("ADVENTURE_BOOK_CARD_ENEMIES", get("enemies")),
                           MakeLine("ADVENTURE_BOOK_CARD_DAMAGE", get("dealt") + " / " + get("taken")),
                           MakeLine("ADVENTURE_BOOK_CARD_BEST", get("best")),
                           MakeLine("ADVENTURE_BOOK_CARD_LONGEST", get("longest") + " / " + get("turns")),
                           MakeLine("ADVENTURE_BOOK_CARD_AVG_TURNS", FormatTenths(turns, won)),
                           MakeLine("ADVENTURE_BOOK_CARD_SKILL", get("superguards") + " / " + get("stylish")),
                           MakeLine("ADVENTURE_BOOK_CARD_ITEMS", get("items"))}});
    if (features::IsInGame()) {
        const achievements::Totals totals = achievements::GetTotals();
        life.parts.push_back({text("ADVENTURE_BOOK_REC_FILE_TOTALS"),
                              {MakeCount("ADVENTURE_BOOK_CARD_CHAPTERS", CountChaptersOver(), CHAPTERS),
                               MakeCount("ADVENTURE_BOOK_BAR_TROUBLES", totals.troubles.count, totals.troubles.all),
                               MakeCount("ADVENTURE_BOOK_BAR_BADGES", totals.badges.count, totals.badges.all),
                               MakeCount("ADVENTURE_BOOK_BAR_RECIPES", totals.recipes.count, totals.recipes.all),
                               MakeCount("ADVENTURE_BOOK_BAR_TATTLES", totals.tattles.count, totals.tattles.all),
                               MakeCount("ADVENTURE_BOOK_BAR_STAR_PIECES", totals.starPieces.count, totals.starPieces.all),
                               MakeCount("ADVENTURE_BOOK_BAR_SHINES", totals.shines.count, totals.shines.all)}});
    }
    // (Paper Cut counts these, on this device)
    const PortStats* const stats = portStatsTotals();
    const auto getStat = [stats](int which) { return stats != nullptr ? static_cast<int>(stats->v[which]) : 0; };
    life.parts.push_back({text("ADVENTURE_BOOK_REC_CURTAIN"),
                          {MakeLine("ADVENTURE_BOOK_REC_CURTAIN_WON", pair(getStat(PORT_STAT_BATTLES_WON), getStat(PORT_STAT_TURNS))),
                           MakeLine("ADVENTURE_BOOK_REC_CURTAIN_LOST", pair(getStat(PORT_STAT_BATTLES_LOST), getStat(PORT_STAT_BATTLES_FLED)))}});

    // ---- The modes that go on, and the chapters against the clock ----
    game_ui::Book endless;
    endless.name = text("ADVENTURE_BOOK_TAB_MODES");
    const auto* pitBest = boards.Get("pit_1000", 0);
    int towerFloor = 0;
    unsigned long long towerMs = 0;
    portTowerBest(&towerFloor, &towerMs);
    static const char* const TIME_COURSES[] = {"petal_dash", "shhwonk_road", "rogueport_rush", "sewer_sprint",
                                               "boggly_run", "twilight_trail", "keelhaul_jungle", "fahr_loop"};
    static const char* const FIELD_TRIALS[] = {"koops_grotto", "bobbery_sewers", "vivian_palace", "goombella_meadows", "goombella_sewers",
                                               "yoshi_meadows", "yoshi_moon", "bobbery_moon", "flurrie_sewers", "mowz_keelhaul"};
    int timeCleared = 0, fieldCleared = 0;
    for (const char* course : TIME_COURSES) {
        timeCleared += boards.Count(std::string("time_") + course) > 0 ? 1 : 0;
    }
    for (const char* trial : FIELD_TRIALS) {
        fieldCleared += boards.Count(std::string("field_") + trial) > 0 ? 1 : 0;
    }
    const int rank = pce::kit::GetRecord("glitz_career_best.rank");
    game_ui::BookPart records = {text("ADVENTURE_BOOK_REC_ENDLESS_TITLE"),
                                 {MakeCount("ADVENTURE_BOOK_REC_PIT", pitBest ? pitBest->value : 0, 1000),
                                  MakeCount("ADVENTURE_BOOK_REC_TOWER", towerFloor, 30),
                                  MakeLine("ADVENTURE_BOOK_REC_TOWER_TIME", towerMs != 0 ? modes::GetClock(static_cast<int>(towerMs / 1000)) : "-"),
                                  MakeCount("ADVENTURE_BOOK_REC_TIME_TRIALS", timeCleared, 8),
                                  MakeCount("ADVENTURE_BOOK_REC_FIELD_TRIALS", fieldCleared, 10),
                                  MakeLine("ADVENTURE_BOOK_REC_GLITZ_RANK", rank > 0 ? std::to_string(rank) : "-"),
                                  MakeLine("ADVENTURE_BOOK_REC_GLITZ_DEF", std::to_string(pce::kit::GetRecord("glitz_career_best.defences"))),
                                  MakeLine("ADVENTURE_BOOK_REC_GLITZ_FANS", std::to_string(pce::kit::GetRecord("glitz_career_best.fans")))}};
    endless.parts.push_back(records);
    game_ui::BookPart chapters = {text("ADVENTURE_BOOK_REC_CHAPTERS_TITLE"), {}};
    int chaptersCleared = 0;
    for (int i = 1; i <= 8; i++) {
        const std::string key = "chapter." + std::to_string(i);
        const int own = modes::GetSavedNumber(key + ".own"), kit = modes::GetSavedNumber(key + ".kit");
        const int best = own != 0 && (kit == 0 || own < kit) ? own : kit;
        chaptersCleared += best != 0 ? 1 : 0;
        chapters.lines.push_back({features::ToWide(GetChapterName(i)), features::ToWide(best != 0 ? modes::GetClock(best) : "-")});
    }
    chapters.lines.insert(chapters.lines.begin(), MakeCount("ADVENTURE_BOOK_REC_CHAPTERS_CLEARED", chaptersCleared, 8));
    endless.parts.push_back(chapters);

    // ---- Party modes and the dojo ----
    game_ui::Book party;
    party.name = text("ADVENTURE_BOOK_TAB_PARTY");
    int cardWins = 0;
    for (const char* opponent : {"rookie", "regular", "champion"}) {
        cardWins += modes::GetSavedNumber(std::string("cards.won_") + opponent);
    }
    const int bingoLine = modes::GetSavedNumber("bingo.line"), bingoAll = modes::GetSavedNumber("bingo.all");
    party.parts.push_back({text("ADVENTURE_BOOK_REC_PARTY_TITLE"),
                           {MakeLine("ADVENTURE_BOOK_REC_QUIZ_BEST", std::to_string(modes::GetSavedNumber("quiz.best"))),
                            MakeLine("ADVENTURE_BOOK_REC_CARDS_WINS", std::to_string(cardWins)),
                            MakeLine("ADVENTURE_BOOK_REC_BINGO_LINE", bingoLine > 0 ? modes::GetClock(bingoLine) : "-"),
                            MakeLine("ADVENTURE_BOOK_REC_BINGO_ALL", bingoAll > 0 ? modes::GetClock(bingoAll) : "-"),
                            MakeLine("ADVENTURE_BOOK_REC_WEEK_STREAK", pair(modes::GetSavedNumber("week.streak"), modes::GetSavedNumber("week.streak_best"))),
                            MakeLine("ADVENTURE_BOOK_REC_OFFICE_TICKETS", std::to_string(modes::GetSavedNumber("office.tickets")) + " (" +
                                                                              std::to_string(modes::GetSavedNumber("office.earned")) + ")")}});
    game_ui::BookPart dojo = {text("ADVENTURE_BOOK_REC_DOJO_TITLE"), {}};
    for (const char* kind : {"JUMP", "HAMMER", "SPECIAL", "GUARD", "SUPERGUARD"}) {
        const int hits = pce::kit::GetRecord(std::string("dojo.") + kind + ".hits"), misses = pce::kit::GetRecord(std::string("dojo.") + kind + ".misses");
        const int total = hits + misses;
        dojo.lines.push_back(MakeLine((std::string("ADVENTURE_BOOK_DOJO_") + kind).c_str(),
                                      total > 0 ? std::to_string(hits * 100 / total) + "% (" + std::to_string(hits) + "/" + std::to_string(total) + ")" : "-"));
    }
    party.parts.push_back(dojo);
    game_ui::OpenBooks({life, endless, party});
}

void PassChapterCards() {
    if (pouch::g_Switch != nullptr && pouch::g_Switch->getGsw(SEEN) != 0) {
        pouch::g_Switch->setGsw(SEEN, CountChaptersOver() + 1);
    }
}

}  // namespace adventure_book
}  // namespace pce
