/* The Pit of 1000's rules by name (core/include/port/pit1000.h, docs/PIT_OF_1000.md): one more every 100 floors, in the
 * order they join. What each does in a battle is the game's half (port/src/aurora/pit1000_rules_aurora.c). */
#include "port/pit1000.h"

static const struct {
    const char* name;
    const char* about;
} kRules[PIT1000_RULES] = {
    {"Charged enemies", "Every enemy starts each battle charged: its first attack hits 2 harder."},
    {"No battle items", "The Items command can't be chosen in a battle."},
    {"Poisoned field", "Mario and his partner start each battle poisoned: 1 damage a turn for 3 turns."},
    {"Double damage", "The enemies' attacks do twice the damage."},
    {"Hardened enemies", "Every enemy starts each battle with 1 more defense."},
    {"Superguard or nothing", "A Guard does nothing: only a Superguard stops a hit."},
    {"Tight attack commands", "Attack commands' timing as with two Unsimplifiers."},
    {"Double enemy HP", "Every enemy has twice its HP."},
    {"No guarding", "Neither a Guard nor a Superguard stops a hit."},
    {"Fast enemies", "Every enemy acts twice in its first turn."},
};

int portPit1000RulesAt(int floor) {
    const int n = floor / 100;
    return n < 0 ? 0 : n > PIT1000_RULES ? PIT1000_RULES : n;
}

const char* portPit1000RuleName(int i) {
    return i >= 0 && i < PIT1000_RULES ? kRules[i].name : "";
}

const char* portPit1000RuleAbout(int i) {
    return i >= 0 && i < PIT1000_RULES ? kRules[i].about : "";
}
