/* Hayzee's battle moves, as Paper Cut has them. */
#include "luigi_host.h"
#define SLOT 5

#include "../../extern/paper_cut/src/common/luigi_moves/hayzee.inc"

#include "../../extern/paper_cut/src/common/luigi_moves/hayzee_text.inc"

static void make(void) { hayzeeUnit(); }
const LuigiMoves gLuigiHayzee = {sWaza, kText, kMenuRanks, make, kBattlePoses, sizeof(kBattlePoses) / sizeof(kBattlePoses[0])};
