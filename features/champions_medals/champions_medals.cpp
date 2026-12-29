// Champions' medals: each team of the Glitz Pit can be beaten three times harder, each worth a medal; and a gauntlet of
// the strongest teams without a rest. After the story.

#include "battle_kit/setup.h"

namespace pce {
namespace {

using namespace kit;

enum Tier { TIER_WIN = 1, TIER_CONDITION, TIER_HEAT };
const char* const TIER_NAMES[] = {"", "CHAMPIONS_MEDALS_WIN", "CHAMPIONS_MEDALS_CONDITION", "CHAMPIONS_MEDALS_HEAT"};
/** The gauntlet begins with Craw-Daddy and goes up to Rawk Hawk, then the Golden Talon. */
const size_t GAUNTLET_FIRST = 4;

/** Each team always has the same condition, the ten strongest one of the major league. */
const Condition& GetTeamCondition(size_t team) {
    return team < 10 ? MAJOR_CONDITIONS[team] : MINOR_CONDITIONS[team % 10];
}

std::string GetMedalRecord(size_t team) { return std::string("champions_medals.") + TEAMS[team].id; }

class ChampionsMedals : public Mode {
public:
    void Next() override {
        if (m_IsOver) {
            return;
        }
        if (!IsStoryAt("STG8_END")) {
            Show(Say("CHAMPIONS_MEDALS_CLOSED"));
            m_IsOver = true;
            return;
        }
        if (m_Bout > 0) {
            Show(Say("CHAMPIONS_MEDALS_BOUT", {Number(m_Bout), GetName()}));
            BeginFight();
            return;
        }
        int medals = 0;
        std::vector<Row> rows = {{Say("CHAMPIONS_MEDALS_GAUNTLET"), [this] { AskGauntlet(); }}};
        for (size_t i = 0; i < TEAMS.size(); i++) {
            const int own = GetRecord(GetMedalRecord(i));
            medals += own;
            rows.push_back({Say("CHAMPIONS_MEDALS_TEAM", {GetTeamName(i), Number(own)}), [this, i] {
                                m_Cursor = i + 1;
                                AskTier(i);
                            }});
        }
        rows.push_back({Say("CHAMPIONS_MEDALS_LEAVE"), [this] { m_IsOver = true; }});
        Ask(Say("CHAMPIONS_MEDALS_PAGE", {Number(medals), Number(static_cast<int>(3 * TEAMS.size()))}), rows, m_Cursor);
    }

    void End() override {
        const Result& result = GetResult();
        if (m_Bout > 0) {
            EndBout(result.isWon);
            return;
        }
        Log(std::string("result: ") + (!result.isWon ? "lost" : result.isRuleKept ? "medal" : "condition broken"));
        if (!result.isWon) {
            Show(Say("CHAMPIONS_MEDALS_LOST", {GetName()}));
        } else if (!result.isRuleKept) {
            Show(Say("CHAMPIONS_MEDALS_BROKEN"));
        } else {
            const bool isNew = RaiseRecord(GetMedalRecord(m_Team), m_Tier);
            Show(Say(isNew ? "CHAMPIONS_MEDALS_WON" : "CHAMPIONS_MEDALS_AGAIN", {GetName(), Say(TIER_NAMES[m_Tier])}));
        }
    }

private:
    Text GetName() const { return m_IsTalon ? Say("CHAMPIONS_MEDALS_TALON") : GetTeamName(m_Team); }

    void AskTier(size_t team) {
        std::vector<Row> rows;
        for (int tier = TIER_WIN; tier <= TIER_HEAT; tier++) {
            rows.push_back({Say(TIER_NAMES[tier]), [this, team, tier] {
                                m_Team = team;
                                m_Tier = tier;
                                m_IsTalon = false;
                                Rest(100);
                                BeginFight();
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("CHAMPIONS_MEDALS_TIER", {GetTeamName(team), GetConditionText(GetTeamCondition(team))}), rows);
    }

    void AskGauntlet() {
        m_Cursor = 0;
        Ask(Say("CHAMPIONS_MEDALS_GAUNTLET_ABOUT", {Number(GetRecord("champions_medals.gauntlet"))}),
            {{Say("CHAMPIONS_MEDALS_START"), [this] {
                  m_Bout = 1;
                  m_Team = GAUNTLET_FIRST;
                  m_Tier = TIER_WIN;
                  m_IsTalon = false;
                  Rest(100);
              }},
             {Say("BATTLE_KIT_KEEP"), {}}});
    }

    void EndBout(bool isWon) {
        const int won = isWon ? m_Bout : m_Bout - 1;
        const bool isLast = m_IsTalon;
        if (isWon && !isLast) {
            m_Bout++;
            m_IsTalon = m_Team == 0;
            m_Team -= m_IsTalon ? 0 : 1;
            return;
        }
        Log("result: gauntlet, " + std::to_string(won) + " bouts");
        m_Bout = 0;
        const bool isNew = RaiseRecord("champions_medals.gauntlet", won);
        Show(isWon ? Say("CHAMPIONS_MEDALS_GAUNTLET_WON") : Say("CHAMPIONS_MEDALS_GAUNTLET_LOST", {GetName(), Number(won)}));
        if (isNew) {
            Show(Say("CHAMPIONS_MEDALS_RECORD"));
        }
        m_IsTalon = false;
    }

    void BeginFight() {
        Battle battle;
        if (m_IsTalon) {
            battle = GetGoldenTalon();
        } else {
            battle.name = TEAMS[m_Team].battle;
        }
        if (m_Tier >= TIER_CONDITION) {
            SetCondition(&battle, GetTeamCondition(m_Team));
        }
        if (m_Tier == TIER_HEAT) {
            battle.hp = 150;
            battle.extraAttack = 1;
        }
        Fight(battle);
    }

    size_t m_Cursor = 0;
    size_t m_Team = 0;
    int m_Tier = TIER_WIN;
    int m_Bout = 0;  // of the gauntlet; 0: none is on
    bool m_IsTalon = false;
    bool m_IsOver = false;
};

const ModeEntry s_Entry("champions_medals", [] { return static_cast<Mode*>(new ChampionsMedals); });

}  // namespace
}  // namespace pce
