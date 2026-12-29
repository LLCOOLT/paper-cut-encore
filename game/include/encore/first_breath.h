#pragma once
// Bowser strikes first with his breath, not with a hammer (features/play_as/fire_breath.cpp).

namespace wld {
namespace btl {
namespace data {
struct WEAPON;
}
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** The weapon that hits: a hammer's first strike by Mario while Bowser is the pick is fire and burns; any other comes back as it is. */
wld::btl::data::WEAPON* pce_FirstBreath(const wld::btl::unit::BTLUNIT* attacker, wld::btl::data::WEAPON* weapon);
