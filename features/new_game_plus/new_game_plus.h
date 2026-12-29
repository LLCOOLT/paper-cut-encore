#pragma once
#include "types.h"

namespace pouch {
struct PouchData;
}  // namespace pouch

namespace pce {
namespace new_game_plus {

/** The file select has read the file `slot` (0 to 3). */
void NoteFile(s32 slot);
/** Gives the new game in the pouch what the option says of one of the save files. */
void Apply(const pouch::PouchData* files, const bool* hasData);

}  // namespace new_game_plus
}  // namespace pce
