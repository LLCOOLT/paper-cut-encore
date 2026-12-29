// Battle puzzles: a battle, a Mario made for it, and few rounds. A star for solving it, one for par, one for the master
// variant; and one puzzle for each day.

#include <algorithm>

#include "framework/package.h"
#include "puzzles.h"

namespace pce {
namespace {

using namespace kit;

std::string GetRecordName(size_t puzzle, bool isMaster) {
    return std::string("battle_puzzles.") + GetPuzzles()[puzzle].id + (isMaster ? ".master" : "");
}

/** The rounds it was solved in are the record. */
int CountStars(size_t puzzle) {
    const int best = GetRecord(GetRecordName(puzzle, false));
    return (best > 0 ? 1 : 0) + (best > 0 && best <= GetPuzzles()[puzzle].challenge.par ? 1 : 0) +
           (GetRecord(GetRecordName(puzzle, true)) > 0 ? 1 : 0);
}

Text GetText(size_t puzzle, const char* what) { return Say(std::string("BATTLE_PUZZLES_") + GetPuzzles()[puzzle].id + what); }

Challenge GetChallenge(size_t index, bool isMaster) {
    const Puzzle& puzzle = GetPuzzles()[index];
    Challenge challenge = puzzle.challenge;
    if (isMaster) {
        const Master& master = puzzle.master;
        const auto change = [](int* value, int other) { *value = other != 0 ? other : *value; };
        change(&challenge.rounds, master.rounds);
        change(&challenge.superguards, master.superguards);
        change(&challenge.points.hp, master.points.hp);
        change(&challenge.points.fp, master.points.fp);
        change(&challenge.points.starPower, master.points.starPower);
        change(&challenge.points.partnerHp, master.points.partnerHp);
        challenge.rules |= master.rules;
        challenge.par = std::min(challenge.par, challenge.rounds);
    }
    return challenge;
}

/** Today's: easy at the beginning of the week and hard at its end, and no lesson. */
size_t GetDaily() {
    static const int s_Low[] = {1, 2, 3, 3, 4, 5, 4}, s_High[] = {2, 2, 3, 3, 4, 5, 5};  // from Monday on
    const unsigned day = GetDay();
    const unsigned weekday = (day + 3) % 7;  // day 0 was a Thursday
    std::vector<size_t> pool;
    for (size_t i = 0; i < GetPuzzles().size(); i++) {
        const Puzzle& puzzle = GetPuzzles()[i];
        if (puzzle.track != TRACK_TUTORIAL && puzzle.difficulty >= s_Low[weekday] && puzzle.difficulty <= s_High[weekday]) {
            pool.push_back(i);
        }
    }
    return pool.empty() ? 0 : pool[Mix(day) % pool.size()];
}

class BattlePuzzles : public Mode {
public:
    void Next() override {
        switch (m_Page) {
            case PAGE_TRACKS:
                AskTrack();
                break;
            case PAGE_TRACK:
                AskPuzzle();
                break;
            case PAGE_PUZZLE:
                ShowPuzzle();
                break;
            case PAGE_FIGHT:
                m_Run.FightWave();
                break;
            case PAGE_OVER:
                break;
        }
    }

    void Setup() override { m_Run.Setup(); }
    void Frame() override { m_Run.Frame(); }
    int Strike(wld::btl::unit::BTLUNIT*, int damage) override { return m_Run.Strike(damage); }

    void End() override {
        if (!m_Run.End()) {
            return;  // another wave
        }
        m_Page = PAGE_PUZZLE;
        const int rounds = m_Run.GetRounds();
        Log(std::string("result: ") + GetPuzzles()[m_Puzzle].id + (m_Run.IsSolved() ? ", solved in " + std::to_string(rounds) : ", not solved"));
        if (!m_Run.IsSolved()) {
            Show(Say("BATTLE_PUZZLES_FAILED") + u"\n" + m_Run.GetReason());
            return;
        }
        LowerRecord(GetRecordName(m_Puzzle, m_IsMaster), std::max(1, rounds));
        Show(Say("BATTLE_PUZZLES_SOLVED", {Number(rounds), Number(GetChallenge(m_Puzzle, m_IsMaster).par), Number(CountStars(m_Puzzle))}));
        if (m_IsDaily && GetRecord("battle_puzzles.last_day") != static_cast<int>(GetDay())) {
            const bool isNextDay = GetRecord("battle_puzzles.last_day") == static_cast<int>(GetDay()) - 1;
            SetRecord("battle_puzzles.days", isNextDay ? GetRecord("battle_puzzles.days") + 1 : 1);
            SetRecord("battle_puzzles.last_day", static_cast<int>(GetDay()));
            Show(Say("BATTLE_PUZZLES_DAYS", {Number(GetRecord("battle_puzzles.days"))}));
        }
        m_IsDaily = false;
        m_Page = PAGE_TRACK;
    }

private:
    enum Page { PAGE_TRACKS, PAGE_TRACK, PAGE_PUZZLE, PAGE_FIGHT, PAGE_OVER };

    void AskTrack() {
        std::vector<Row> rows = {{Say("BATTLE_PUZZLES_DAILY"), [this] {
                                      m_Puzzle = GetDaily();
                                      m_Track = GetPuzzles()[m_Puzzle].track;
                                      m_IsMaster = false;
                                      m_IsDaily = true;
                                      m_Page = PAGE_PUZZLE;
                                  }}};
        int all = 0;
        for (int track = 0; track < TRACK_COUNT; track++) {
            int stars = 0, most = 0;
            for (size_t i = 0; i < GetPuzzles().size(); i++) {
                if (GetPuzzles()[i].track == track) {
                    stars += CountStars(i);
                    most += GetPuzzles()[i].master.isThere ? 3 : 2;
                }
            }
            all += stars;
            rows.push_back(
                {Say("BATTLE_PUZZLES_TRACK", {Say("BATTLE_PUZZLES_TRACK_" + std::to_string(track)), Number(stars), Number(most)}), [this, track] {
                     m_Track = static_cast<Track>(track);
                     m_Cursor = 0;
                     m_Page = PAGE_TRACK;
                 }});
        }
        rows.push_back({Say("BATTLE_PUZZLES_LEAVE"), [this] { m_Page = PAGE_OVER; }});
        Ask(Say("BATTLE_PUZZLES_PAGE", {Number(all)}), rows, static_cast<size_t>(m_Track) + 1);
    }

    void AskPuzzle() {
        std::vector<Row> rows;
        for (size_t i = 0; i < GetPuzzles().size(); i++) {
            if (GetPuzzles()[i].track == m_Track) {
                rows.push_back({Say("BATTLE_PUZZLES_ROW", {GetText(i, ""), Number(CountStars(i))}), [this, i, row = rows.size()] {
                                    m_Cursor = row;
                                    m_Puzzle = i;
                                    m_IsMaster = m_IsDaily = false;
                                    m_Page = PAGE_PUZZLE;
                                }});
            }
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] { m_Page = PAGE_TRACKS; }});
        Ask(Say("BATTLE_PUZZLES_TRACK_" + std::to_string(static_cast<int>(m_Track)) + "_ABOUT"), rows, m_Cursor);
    }

    void ShowPuzzle() {
        const Puzzle& puzzle = GetPuzzles()[m_Puzzle];
        const Challenge challenge = GetChallenge(m_Puzzle, m_IsMaster);
        std::vector<Row> rows = {{Say(m_IsMaster ? "BATTLE_PUZZLES_START_MASTER" : "BATTLE_PUZZLES_START"), [this, challenge] {
                                      m_Run.Begin(challenge);
                                      m_Page = PAGE_FIGHT;
                                  }}};
        rows.push_back({Say("BATTLE_PUZZLES_THINGS"), [challenge] { ShowThings(challenge); }});
        rows.push_back({Say("BATTLE_PUZZLES_HINT"), [this] { ShowHint(); }});
        // The harder variant is for those who have solved the puzzle.
        if (puzzle.master.isThere && !m_IsDaily && GetRecord(GetRecordName(m_Puzzle, false)) > 0) {
            rows.push_back({Say(m_IsMaster ? "BATTLE_PUZZLES_PLAIN" : "BATTLE_PUZZLES_MASTER"), [this] { m_IsMaster = !m_IsMaster; }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] { m_Page = m_IsDaily ? PAGE_TRACKS : PAGE_TRACK; }});
        Ask(Say("BATTLE_PUZZLES_PUZZLE", {GetText(m_Puzzle, ""), Number(puzzle.difficulty), GetText(m_Puzzle, "_FOES")}) + u"\n" +
                GetGoalText(challenge),
            rows);
    }

    static void ShowThings(const Challenge& challenge) {
        const auto name = [](const std::vector<std::string>& things) {
            std::vector<Text> names;
            for (const std::string& thing : things) {
                names.push_back(GetItemName(thing));
            }
            return names.empty() ? Say("BATTLE_PUZZLES_NOTHING") : Join(names);
        };
        Show(Say("BATTLE_PUZZLES_BADGES", {name(challenge.badges)}));
        Show(Say("BATTLE_PUZZLES_ITEMS", {name(challenge.items)}));
    }

    /** The first hint, and the second when it is asked for again. */
    void ShowHint() {
        const std::string second = std::string("BATTLE_PUZZLES_") + GetPuzzles()[m_Puzzle].id + "_HINT_2";
        const bool isSecond = m_Hinted == m_Puzzle + 1 && features::FindText(second.c_str()) != nullptr;
        Show(isSecond ? Say(second) : GetText(m_Puzzle, "_HINT"));
        m_Hinted = isSecond ? 0 : m_Puzzle + 1;
    }

    Page m_Page = PAGE_TRACKS;
    Track m_Track = TRACK_TUTORIAL;
    size_t m_Cursor = 0;
    size_t m_Puzzle = 0;
    size_t m_Hinted = 0;  // the puzzle whose first hint was shown, plus 1
    bool m_IsMaster = false, m_IsDaily = false;
    ChallengeRun m_Run;
};

const ModeEntry s_Entry("battle_puzzles", [] { return static_cast<Mode*>(new BattlePuzzles); });

}  // namespace
}  // namespace pce
