#pragma once
// What a guest's body does to who touches it (features/battle_kit/guest_bodies.cpp).

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** `attacker` touches `target`, who is Watt: the hit lands and the enemy is shocked, as by the Static badge. */
bool pce_HasShockingBody(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target);

/** The foe `unit` begins its act. True: a Pixl at Mario's side stops it, as Boomer does who was planted at its feet. */
bool pce_PixlStopsFoe(const wld::btl::unit::BTLUNIT* unit);
