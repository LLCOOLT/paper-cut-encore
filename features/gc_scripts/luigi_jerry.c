/* Jerry's battle moves, as Paper Cut has them. */
#include "luigi_host.h"
#define SLOT 3

#include "../../extern/paper_cut/src/common/luigi_moves/jerry.inc"

#include "../../extern/paper_cut/src/common/luigi_moves/jerry_text.inc"

static void make(void) {
    jerryUnit();
    sFirst.attackEvtScript = jerry_first_attack;
}
const LuigiMoves gLuigiJerry = {sWaza, kText, kMenuRanks, make, kBattlePoses, sizeof(kBattlePoses) / sizeof(kBattlePoses[0]), &sFirst};
