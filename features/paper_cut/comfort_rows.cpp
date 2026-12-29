// Rows of Paper Cut's settings for comforts that this game has by itself, or that stand for something only the GameCube game
// has. They would switch nothing here, so they aren't listed.
#include "framework/kit.h"
#include "port/pm64.h"
#include "port/settings.h"

namespace {

const char* const NOT_HERE[] = {
    "levelup_dpad",   // the level-up screen here always takes the D-pad as well as the stick
    "eu_text_fixes",       // the European GameCube text in the American game
    "grodus_reply_fix",  // two answers the GameCube script has swapped
    "title_follows",  // the sky and the cast of the GameCube title; here it is a scene of its own
};

int IsNeverShown() { return 0; }
int IsPm64Linked() { return portPm64Linked() != PM64_NONE; }

void HideRows() {
    // At the first frame every row has been added.
    static bool s_IsDone = false;
    if (!s_IsDone) {
        s_IsDone = true;
        for (const char* const key : NOT_HERE) {
            portSettingsSetShown(key, IsNeverShown);
        }
        // The mistakes in the GameCube game's text, which this one's hasn't, and one of Paper Mario 64's.
        portSettingsSetShown("text_fixes", IsPm64Linked);
    }
}
pce::features::EachFrame s_Frame(HideRows);

}  // namespace
