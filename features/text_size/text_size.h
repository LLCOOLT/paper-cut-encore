#pragma once
// Shared scale accessors for features/text_size.

#include "types.h"

namespace pce {
namespace text_scale {

/** How much larger the message windows are, and their letters once more: a window only grows as far as it fits in the picture. */
f32 GetMessageScale();
f32 GetLetterScale();
f32 GetNoteScale();
f32 GetMenuScale();
f32 GetBattleScale();

}  // namespace text_scale
}  // namespace pce
