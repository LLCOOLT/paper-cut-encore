/* Torque's battle moves, as Paper Cut has them. */
#include "luigi_host.h"
#define SLOT 2

#include "../../extern/paper_cut/src/common/luigi_moves/torque.inc"

#include "../../extern/paper_cut/src/common/luigi_moves/torque_text.inc"

static void make(void) { torqueUnit(); }
const LuigiMoves gLuigiTorque = {sWaza, kText, kMenuRanks, make, kBattlePoses, sizeof(kBattlePoses) / sizeof(kBattlePoses[0]), &sFirst};
