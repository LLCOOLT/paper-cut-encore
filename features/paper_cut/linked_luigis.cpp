// What Luigi's partners do every frame (features/luigis_partners). Paper Cut's own setting switches them on.
#include "framework/kit.h"

void pce_PutLuigisPartnersAway();
void pce_UpdateLuigisMoves();

namespace {
pce::features::EachFrame s_Update([] {
    pce_PutLuigisPartnersAway();
    pce_UpdateLuigisMoves();
});
}  // namespace
