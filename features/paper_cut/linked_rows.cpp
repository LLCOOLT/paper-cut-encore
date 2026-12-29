// The settings of the linked games in this game: old values are carried over once the settings are read. Their rows are Paper
// Cut's own, which say themselves what they need.
#include "framework/kit.h"

extern "C" {
void portPm64PartnersCarryOver(void);
void portLuigiPartnersCarryOver(void);
}

namespace {

pce::features::EachFrame s_Once([] {
    static bool s_IsDone = false;
    if (!s_IsDone) {
        s_IsDone = true;
        portPm64PartnersCarryOver();
        portLuigiPartnersCarryOver();
    }
});

}  // namespace
