#pragma once

#include "types.h"

namespace pce {
namespace partner_voices {

/** One frame: hears whether another partner is out or Mario has reached a new level. */
void Update();

/** Both halves of a move of two landed well; the partner by the battle's own number (wld::btl::TransPartyId). */
void PlayForDuo(s32 battleParty);

}  // namespace partner_voices
}  // namespace pce
