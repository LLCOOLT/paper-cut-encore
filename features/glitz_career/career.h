#pragma once
// A career as it is kept between plays: numbers in the records, items and badges in a file of their own.

#include <string>
#include <vector>

#include "battle_kit/setup.h"

namespace pce {

const int RANKS = 20;     // steps up to the belt: step 0 meets the 20th
const int DEFENCES = 5;   // of the belt
const int STEPS = RANKS + DEFENCES;
const int TITLE_STEP = RANKS - 1;
const int MAJOR_STEP = RANKS / 2;

enum Difficulty { DIFFICULTY_EASY, DIFFICULTY_NORMAL, DIFFICULTY_HARD };
enum Prize { PRIZE_MAJOR = 1, PRIZE_BELT = 2, PRIZE_HALL = 4 };
enum Rival { RIVAL_AHEAD, RIVAL_BEATEN, RIVAL_PASSED };

struct Career {
    int isOn = 0;
    int difficulty = DIFFICULTY_NORMAL;
    int step = 0;  // the matches won on the ladder; from RANKS on the defences too
    int fans = 0, bestFans = 0;
    int wins = 0, losses = 0;
    int streak = 0, bestStreak = 0;
    int tries = 0;     // matches lost at this step
    int seed = 0;
    int style = -1;
    int hasFreeTurn = 0;
    int deal = 0;      // the goal of the sponsors' deal for the next match, plus 1; 0 none
    int savings = 0;   // coins for the player's file, sent when the career is left
    int prizes = 0, prizesSent = 0;
    int rival = 0, rivalState = RIVAL_AHEAD;
    int sponsors = 0;  // a bit each
    int seconds = 0;   // played
    int sentHome = 0;  // coins in all
    // Mario
    int level = 8, maxHp = 20, maxFp = 15, bp = 12, coins = 50;
    int hp = 0, fp = 0, starPower = 0;
    int partnerHp[8] = {};
    int partner = 1;
    int hasYoshi = 0, isChampion = 0;
    std::vector<std::string> items;
    std::vector<std::string> badges;      // all he has
    std::vector<std::string> wornBadges;

    void Read();
    void Write();
    /** Dresses the mode's Mario as this one. */
    void PutOn() const;
    /** Takes over what a battle has left of him. */
    void TakeOff();
    /** HP, FP and star power of everybody, by so many percent. */
    void Recover(int percent);
    int GetWornPoints() const;
};

/** The place in the ranking after so many steps. */
int GetRank(int step);
int GetBadgePoints(const std::string& badge);

}  // namespace pce
