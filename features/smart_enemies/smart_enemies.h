#pragma once

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace pce {
namespace smart_enemies {

/** Whether the setting holds for this unit now: an enemy that decides for itself. */
bool IsSmart(const wld::btl::unit::BTLUNIT* unit);

}  // namespace smart_enemies
}  // namespace pce
