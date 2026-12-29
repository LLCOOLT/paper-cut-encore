// The limits of Paper Cut's "Balanced badges". Foes keep what the game gives them.
#include "encore/balanced_badges.h"

#include <algorithm>

#include "paper_cut/fights_rules.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace {

const s32 MOST_CHARGE = 5;
const f32 MOST_POWER_LIFT = 3.0f;

bool IsOn() { return pce::fights::GetRule("balanced_badges") != 0; }
bool IsOurs(const wld::btl::unit::BTLUNIT* unit) { return unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER; }

}  // namespace

s32 pce_CountRushBadges(const wld::btl::unit::BTLUNIT* unit, s32 number) { return IsOn() && IsOurs(unit) ? std::min(number, 1) : number; }

s32 pce_LimitCharge(const wld::btl::unit::BTLUNIT* unit, s32 most) { return IsOn() && IsOurs(unit) ? std::min(most, MOST_CHARGE) : most; }

f32 pce_LimitPowerLift(f32 most) { return IsOn() ? std::min(most, MOST_POWER_LIFT) : most; }
