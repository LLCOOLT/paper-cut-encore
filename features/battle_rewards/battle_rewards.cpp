// More coins and star points from battles, by Paper Cut's settings "coin_multiplier" and "exp_multiplier" (x1, x1.5 .. x3).
#include "framework/kit.h"
#include "paper_cut/fights_rules.h"

namespace {

using namespace pce;

/** The setting in halves: 2 is the game's own. */
s32 GetHalves(const char* key) { return fights::GetRule(key) + 2; }

// Coins come one by one: the half that x1.5 and x2.5 leave over goes to the next.
features::OnEvent s_Coins("coins", [](s32 coins) {
    static s32 s_HalfLeft = 0;
    const s32 halves = GetHalves("coin_multiplier");
    if (halves <= 2 || coins <= 0) {
        return coins;
    }
    const s32 all = coins * halves + s_HalfLeft;
    s_HalfLeft = all % 2;
    return all / 2;
});

// The star points of a battle, before the limit of 100.
features::OnEvent s_StarPoints("star_points", [](s32 points) {
    const s32 halves = GetHalves("exp_multiplier");
    return halves > 2 ? (points * halves + 1) / 2 : points;
});

}  // namespace
