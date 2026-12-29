#pragma once
// A battle that has to be won in a certain way: with a given Mario, within some rounds, by certain means. The battle
// puzzles and the battle maker play these.

#include "setup.h"

namespace pce {
namespace kit {

enum Goal {
    GOAL_WIN,
    GOAL_SURVIVE,      // stand until the rounds are over
    GOAL_STAR_POWER,   // earn so much (hundredths of a star) and win
    GOAL_PARTNER,      // the partner never falls
    GOAL_NO_HITS,      // only superguards and what comes after them may hurt the enemies
    GOAL_ITEMS,        // only items
    GOAL_NO_COMMANDS,  // no action command may succeed
    GOAL_FINISHER,     // the last blow by a certain kind of action (Act)
    GOAL_FIRST,        // a certain enemy falls first
    GOAL_LAST,         // or last
};

enum Rule { RULE_NO_ITEMS = 1, RULE_NO_DAMAGE = 2, RULE_NO_JUMP = 4, RULE_NO_HAMMER = 8, RULE_NO_SPECIAL = 16 };

/** Mario's points at the start. 0: as many as he can have; star power below 0: none. */
struct Points {
    int hp, fp, starPower, partnerHp;
};

struct Wave {
    std::string place;       // a battle by its name; with foes, the area
    std::vector<Foe> foes;
    std::string stage;       // with foes: the battle whose stage it is
};

struct Challenge {
    std::vector<Wave> waves;
    int tier;     // Mario's level and things, 0 (the beginning) to 5 (the end of the story)
    int partner;  // PARTY_*; 0 nobody
    std::vector<std::string> badges, items;
    Points points;
    int goal;          // Goal
    int number;        // what GOAL_STAR_POWER and GOAL_FINISHER want
    const char* kind;  // what GOAL_FIRST and GOAL_LAST want
    int rounds;        // at most, over all waves
    int par;
    unsigned rules;    // Rule, a bit each
    int superguards;   // so many are asked for
};

const int TIERS = 6;

/** What has to be done, in words. */
Text GetGoalText(const Challenge& challenge);

/** Plays one: the mode hands on what it is called for. */
class ChallengeRun {
public:
    void Begin(const Challenge& challenge);
    /** Chooses the battle of the wave that is due. */
    void FightWave();
    void Setup();
    void Frame();
    int Strike(int damage);
    /** After a battle. False: another wave follows, FightWave. */
    bool End();

    bool IsSolved() const { return m_IsSolved; }
    int GetRounds() const { return m_Rounds; }
    /** Why it was not solved. */
    const Text& GetReason() const { return m_Reason; }

private:
    /** The label of the reason why it is lost as it stands, or null. */
    const char* FindFault() const;
    /** What has happened so far, with the waves before. */
    Result Add(const Result& result) const;

    Challenge m_Challenge;
    size_t m_Wave = 0;
    bool m_IsSecondHalf = false;  // of the Shadow Queen
    Result m_Before;              // the waves before this one
    int m_Hits = 0;
    bool m_HasStopped = false, m_HasSurvived = false;
    bool m_IsSolved = false;
    int m_Rounds = 0;
    Text m_Reason;
};

}  // namespace kit
}  // namespace pce
