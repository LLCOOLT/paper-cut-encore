#pragma once
// Smarter enemies pick the move that fits the moment (features/smart_enemies).

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** `unit` starts its attack event now. */
void pce_PickEnemyMove(wld::btl::unit::BTLUNIT* unit);
/** `unit` would keep its attack item, whose weapon this is, for later: whether it can beat somebody with it now. */
bool pce_CanItemFinish(const wld::btl::unit::BTLUNIT* unit, const char* weapon);
