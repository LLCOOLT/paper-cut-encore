// Endless Glitz Pit: one team after another, stronger each round. A broken condition is a strike and means a rematch;
// three strikes or a defeat end the run. Coins that were won go home.

#include <algorithm>

#include "battle_kit/setup.h"
#include "pouch/pouch.h"

namespace pce {
namespace {

using namespace kit;

const int STRIKES = 3;
/** The teams from the weakest to the strongest, by their place in TEAMS. */
const size_t LADDER[] = {19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 20, 21, 0};
const int LADDER_LENGTH = sizeof(LADDER) / sizeof(LADDER[0]);
const size_t IRON_TWINS = 10;

const Setting LOADOUT = {"endless_pit.loadout", "ENDLESS_PIT_LOADOUT", GetLoadouts()};

class EndlessPit : public Mode {
public:
    void Next() override {
        if (m_IsOver) {
            return;
        }
        if (!IsPitOpen()) {
            Show(Say("ENDLESS_PIT_CLOSED"));
            m_IsOver = true;
            return;
        }
        if (m_Round == 0) {
            AskSettings(Say("ENDLESS_PIT_PAGE", {Number(GetRecord("endless_pit.rounds")), Number(GetRecord("endless_pit.fans"))}),
                        {{"ENDLESS_PIT_START",
                          [this] {
                              Dress(GetValue(LOADOUT), 0);
                              m_Round = 1;
                              ChooseTeam();
                              ChooseCondition();
                          }}},
                        {&LOADOUT}, {"ENDLESS_PIT_LEAVE", [this] { m_IsOver = true; }}, &m_Cursor);
            return;
        }
        Text text = Say(m_Title == 0 ? "ENDLESS_PIT_MATCH" : "ENDLESS_PIT_TITLE_MATCH", {Number(m_Round), m_Name});
        if (m_Condition != nullptr) {
            text += u"\n" + GetConditionText(*m_Condition);
        }
        Ask(text, {{Say("ENDLESS_PIT_FIGHT"), [this] { BeginFight(); }},
                   {Say("ENDLESS_PIT_RETIRE"), [this] {
                        Ask(Say("ENDLESS_PIT_RETIRE_ASK"),
                            {{Say("ENDLESS_PIT_RETIRE"), [this] { Finish("ENDLESS_PIT_RETIRED"); }}, {Say("BATTLE_KIT_KEEP"), {}}});
                    }}});
    }

    void End() override {
        const Result& result = GetResult();
        if (!result.isWon) {
            Finish("ENDLESS_PIT_LOST");
            return;
        }
        if (!result.isRuleKept) {
            m_Strikes++;
            if (m_Strikes == STRIKES) {
                Finish("ENDLESS_PIT_OUT");
                return;
            }
            Show(Say("ENDLESS_PIT_STRIKE", {Number(m_Strikes), Number(STRIKES)}));
            ChooseCondition();
            return;
        }
        const int fans = 10 + (m_Condition != nullptr ? 5 : 0) + (result.crowd >= 75 ? 5 : 0) + (m_Title != 0 ? 20 : 0);
        const int coins = 10 + m_Round + (m_Title != 0 ? 30 : 0);
        m_Fans += fans;
        m_Coins += coins;
        m_Won++;
        Show(Say("ENDLESS_PIT_WON", {m_Name, Number(fans), Number(coins)}));
        if (m_Title != 0) {
            Rest(100);
            Show(Say("ENDLESS_PIT_REST"));
        }
        m_Round++;
        ChooseTeam();
        ChooseCondition();
    }

private:
    void ChooseTeam() {
        // A champion every fifth round, and every tenth the owner himself.
        m_Title = m_Round % 10 == 0 ? 2 : m_Round % 5 == 0 ? 1 : 0;
        if (m_Title == 2) {
            m_Name = Say("BATTLE_KIT_BOSS_GRUBBA");
            m_Battle = "tou_boss";
            return;
        }
        size_t team = 0;
        if (m_Title == 0) {
            do {
                const int step = m_Round <= LADDER_LENGTH ? m_Round - 1 + Draw(3) : 13 + Draw(LADDER_LENGTH - 13);
                team = LADDER[std::min(step, LADDER_LENGTH - 1)];
                // Nothing but Yoshi's attack can hurt the Iron Adonis Twins.
            } while (team == IRON_TWINS && !pouch::g_PouchData->party[pouch::PARTY_YOSHI].joined);
        }
        m_Name = GetTeamName(team);
        m_Battle = TEAMS[team].battle;
    }

    void ChooseCondition() {
        const bool hasOne = m_Round > 10 || m_Round % 2 == 1 || m_Title != 0;
        m_Condition = hasOne ? &MAJOR_CONDITIONS[static_cast<size_t>(Draw(static_cast<int>(MAJOR_CONDITIONS.size())))] : nullptr;
    }

    void BeginFight() {
        Battle battle;
        battle.name = m_Battle;
        battle.hp = std::min(400, 100 + 8 * (m_Round - 1));
        battle.attack = std::min(250, 100 + 4 * (m_Round - 1));
        if (m_Condition != nullptr) {
            SetCondition(&battle, *m_Condition);
        }
        Fight(battle);
    }

    void Finish(const char* reason) {
        m_IsOver = true;
        Log("result: " + std::to_string(m_Won) + " rounds, " + std::to_string(m_Fans) + " fans");
        SendHome(m_Coins);
        const bool isMoreRounds = RaiseRecord("endless_pit.rounds", m_Won);
        const bool isMoreFans = RaiseRecord("endless_pit.fans", m_Fans);
        Show(Say(reason));
        Show(Say("ENDLESS_PIT_RESULT", {Number(m_Won), Number(m_Fans), Number(m_Coins)}));
        if (isMoreRounds || isMoreFans) {
            Show(Say("ENDLESS_PIT_RECORD"));
        }
    }

    size_t m_Cursor = 0;
    int m_Round = 0;  // 0: not begun
    int m_Won = 0, m_Strikes = 0, m_Fans = 0, m_Coins = 0;
    int m_Title = 0;  // 1 the champion, 2 Macho Grubba
    Text m_Name;
    std::string m_Battle;
    const Condition* m_Condition = nullptr;
    bool m_IsOver = false;
};

const ModeEntry s_Entry("endless_pit", [] { return static_cast<Mode*>(new EndlessPit); });

}  // namespace
}  // namespace pce
