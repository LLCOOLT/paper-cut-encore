#pragma once
// Another player plays the enemies (features/dungeon_master).

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** `unit` is about to start its attack event. True: not yet, as its player still chooses; asked again each frame. */
bool pce_DungeonMasterChooses(wld::btl::unit::BTLUNIT* unit);
