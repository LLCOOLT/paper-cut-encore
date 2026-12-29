#pragma once
#include "types.h"

namespace pce {
namespace hardcore {

/** The file select has read the file `slot` (0 to 3). */
void NoteFile(s32 slot);
/** Makes the new game in the pouch a hardcore file, if the player asked for that. */
void Begin();

}  // namespace hardcore
}  // namespace pce
