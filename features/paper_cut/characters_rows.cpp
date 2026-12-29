// Rows of Paper Cut's settings for things that the GameCube game lacks and this one has by itself. They would switch nothing
// here, so they aren't listed.
#include "framework/kit.h"
#include "port/settings.h"

namespace {

const char* const OWN_THINGS[] = {
    "remake_gallery",  // the gallery with the art, which the game opens itself
    "partner_hint",    // the partner's word on where to go, on the game's own button; without it: original_partner_hint
};

int IsNeverShown() { return 0; }

void HideOwnThings() {
    // At the first frame every row has been added.
    static bool s_IsDone = false;
    if (!s_IsDone) {
        s_IsDone = true;
        for (const char* const key : OWN_THINGS) {
            portSettingsSetShown(key, IsNeverShown);
        }
    }
}
pce::features::EachFrame s_Frame(HideOwnThings);

}  // namespace
