// Boss refights: any boss that was beaten in the player's story, as often as wanted. Practice: nothing is won or lost.

#include "battle_kit/setup.h"

namespace pce {
namespace {

using namespace kit;

const Setting LOADOUT = {"boss_refights.loadout", "BOSS_REFIGHTS_LOADOUT", GetLoadouts()};

class BossRefights : public Mode {
public:
    void Next() override {
        if (m_IsOver) {
            return;
        }
        if (m_IsSecondHalf) {
            m_IsSecondHalf = false;
            Battle battle;
            battle.name = BOSSES[m_Boss].secondHalf;
            Fight(battle);
            return;
        }
        std::vector<Action> bosses;
        for (size_t i = 0; i < BOSSES.size(); i++) {
            if (IsBossBeaten(i)) {
                bosses.push_back({std::string("BATTLE_KIT_BOSS_") + BOSSES[i].id, [this, i] { Choose(i); }});
            }
        }
        if (bosses.empty()) {
            Show(Say("BOSS_REFIGHTS_NONE"));
            m_IsOver = true;
            return;
        }
        AskSettings(Say("BOSS_REFIGHTS_PAGE", {Number(static_cast<int>(bosses.size())), Number(static_cast<int>(BOSSES.size()))}), bosses,
                    {&LOADOUT}, {"BOSS_REFIGHTS_LEAVE", [this] { m_IsOver = true; }}, &m_Cursor);
    }

    void End() override {
        const Result& result = GetResult();
        const Boss& boss = BOSSES[m_Boss];
        // The Shadow Queen's first battle ends by itself; between the two everybody is healed, as in the story.
        if (!m_WasSecondHalf && boss.secondHalf != nullptr && (result.isInterrupted || result.isWon)) {
            m_First = result;
            m_WasSecondHalf = m_IsSecondHalf = true;
            Rest(100);
            return;
        }
        Log(std::string("result: ") + boss.id + (result.isWon ? ", won" : ", lost"));
        if (!result.isWon) {
            Show(Say(result.isFled ? "BOSS_REFIGHTS_FLED" : "BOSS_REFIGHTS_LOST", {GetBossName(m_Boss)}));
            return;
        }
        Result all = result;
        if (m_WasSecondHalf) {
            all.rounds += m_First.rounds;
            all.damageTaken += m_First.damageTaken;
        }
        const int medals = GetMedals(all, boss.par);
        const std::string record = std::string("boss_refights.medals.") + boss.id;
        SetRecord(record, GetRecord(record) | medals);
        Show(Say("BOSS_REFIGHTS_WON", {GetBossName(m_Boss), Number(all.rounds), Number(boss.par), Number(all.damageTaken)}));
        Show(Say("BOSS_REFIGHTS_MEDALS", {GetMedalNames(medals)}));
    }

private:
    void Choose(size_t i) {
        m_Boss = i;
        m_WasSecondHalf = false;
        const int medals = GetRecord(std::string("boss_refights.medals.") + BOSSES[i].id);
        Ask(Say("BOSS_REFIGHTS_BOSS", {GetBossName(i), Number(BOSSES[i].par), Number(CountMedals(medals))}),
            {{Say("BOSS_REFIGHTS_FIGHT"), [this] {
                  Dress(GetValue(LOADOUT), 0);
                  Battle battle;
                  battle.name = BOSSES[m_Boss].battle;
                  Fight(battle);
              }},
             {Say("BATTLE_KIT_KEEP"), {}}});
    }

    size_t m_Cursor = 0;
    size_t m_Boss = 0;
    bool m_IsSecondHalf = false, m_WasSecondHalf = false;
    Result m_First;
    bool m_IsOver = false;
};

const ModeEntry s_Entry("boss_refights", [] { return static_cast<Mode*>(new BossRefights); });

}  // namespace
}  // namespace pce
