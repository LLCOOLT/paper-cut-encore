/* Blooey's battle moves, as Paper Cut has them. */
#include "luigi_host.h"
#define SLOT 1

#include "../../extern/paper_cut/src/common/luigi_moves/blooey.inc"

#include "../../extern/paper_cut/src/common/luigi_moves/blooey_text.inc"

static void make(void) { blooeyUnit(); }
const LuigiMoves gLuigiBlooey = {sWaza, kText, kMenuRanks, make, kBattlePoses, sizeof(kBattlePoses) / sizeof(kBattlePoses[0])};
