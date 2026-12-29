/* Screamy's battle moves, as Paper Cut has them. */
#include "luigi_host.h"
#define SLOT 6
#define LUIGI_HOST_POWER(weapon, power) ((weapon)->hpDamageWork[0] = (power))

#include "../../extern/paper_cut/src/common/luigi_moves/screamy.inc"

#include "../../extern/paper_cut/src/common/luigi_moves/screamy_text.inc"

static void make(void) { screamyUnit(); }
const LuigiMoves gLuigiScreamy = {sWaza, kText, kMenuRanks, make, kBattlePoses, sizeof(kBattlePoses) / sizeof(kBattlePoses[0])};
