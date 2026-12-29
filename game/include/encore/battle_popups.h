#pragma once
// What the setting "Battle pop-ups" adds to a battle (features/battle_info/pop_ups.cpp). The game itself says when a hit was
// guarded or superguarded.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** `unit` has shaken off the status `status` (STATUS_*), which an attack could have given it. */
void pce_StatusIsResisted(wld::btl::unit::BTLUNIT* unit, s32 status);
/** Whether the icons of the statuses stay up while targets are picked and moves play. */
bool pce_KeepsStatusIcons();
