#pragma once
// The moves whose scripts are Paper Cut's own (features/gc_scripts): their weapons as this game's.
#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct WEAPON;
}  // namespace data
}  // namespace btl
}  // namespace wld

namespace gc_scripts {

/** A weapon of the scripts in this game's table, as it is now. It stays where it is. */
const wld::btl::data::WEAPON* GetWeapon(const void* weapon);

}  // namespace gc_scripts
