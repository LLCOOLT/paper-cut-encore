// What the achievements' watcher of the modes (extern/paper_cut/src/aurora/achievements_modes_aurora.c) asks of this game
// besides the modes themselves, the frame it is called in, and the coins that are spent.
#include "field_game.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "online/online.h"
#include "port/achievements.h"
#include "port/achievements_game.h"
#include "port/luigi.h"
#include "port/play_as_text.h"
#include "port/playmodes.h"
#include "port/pm64_foes.h"
#include "port/statesync.h"
#include "pouch/pouch.h"

namespace {

using namespace pce;

void WatchCoins() {
    static s32 s_Coins = -1;
    if (!features::IsInGame() || features::IsModeOn() || !field::IsOwnPlay()) {
        s_Coins = -1;  // another purse, or none
        return;
    }
    const s32 coins = pouch::g_PouchData->coin;
    if (s_Coins > coins) {
        portAchievementCounterAdd("coins_spent", s_Coins - coins);
    }
    s_Coins = coins;
}

features::EachFrame s_Frame([] {
    WatchCoins();
    portAchievementsModesFrame();
});

}  // namespace

extern "C" {

int portLuigiOn(void) { return portPlayAs() == 1 ? 1 : 0; }
/** A new file whose story has not begun. */
int portGameOpening(void) { return pce::field::IsNewFile() ? 1 : 0; }

/** The seat of this program's player in the room, 1 the host's; 0 without a room. */
int portStateSyncMe(void) {
    return portStateSyncLinked() ? online::GetRoom().getSeat() + 1 : 0;
}

}  // extern "C"
