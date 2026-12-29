#pragma once
#include "types.h"

namespace pce {
namespace challenge_seals {

/** A new game is in the pouch: its rules are held from here. */
void Begin();
/** The file select has read the file `slot` (0 to 3) into the pouch. */
void NoteFile(s32 slot);

}  // namespace challenge_seals
}  // namespace pce
