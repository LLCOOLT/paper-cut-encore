#pragma once
// Where an enemy starts on the stage (features/battle_kit/foe_place.cpp).

namespace wld {
namespace btl {
namespace data {
struct ENTRYUNIT;
}  // namespace data
}  // namespace btl
}  // namespace wld

/** The unit as it is to enter: `entry`, or `own` with changes when it could not stand like that on this stage. */
wld::btl::data::ENTRYUNIT* pce_PlaceFoe(wld::btl::data::ENTRYUNIT* entry, wld::btl::data::ENTRYUNIT* own);
