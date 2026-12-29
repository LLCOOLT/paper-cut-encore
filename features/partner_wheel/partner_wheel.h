#pragma once

#include "types.h"

enum pce_WheelWish {
    PCE_WHEEL_NONE,  // the wheel does what it always does
    PCE_WHEEL_TAKE,  // take the partner it points at
    PCE_WHEEL_NEXT,  // take the one after
};

/**
 * One frame of the partners' wheel, before it looks at the buttons. `party` is the partner it points at; `hasMoved`: the
 * player has turned it since it opened.
 */
pce_WheelWish pce_PartnerWheel(s32 party, bool hasMoved);

namespace pce {
namespace partner_wheel {

/** One frame: has the partner that was chosen with X use the ability as soon as it can. */
void Update();

}  // namespace partner_wheel
}  // namespace pce
