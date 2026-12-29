// Paper Cut's row for the Pit of 100 Trials (pit_plus): coins for each floor cleared, and the Mover on every floor once floor
// 50 was cleared.

#include <algorithm>
#include <cstring>

#include "as/context.h"
#include "encore/features.h"
#include "hud/hud.h"
#include "paper_cut/online_rows.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"

namespace {

using namespace pce;

const s32 MOVER_FLOOR = 50;
const s32 NO_FLOOR = -1;
const s32 NOTICE_FRAMES = 180;

/** The floor Mario is on, from 0; NO_FLOOR outside. */
s32 s_Floor = NO_FLOOR;
std::u16string s_Notice;
s32 s_NoticeFrames = 0;

const paper_cut::Row s_Plus("pit_plus", 0);
bool IsOn() { return s_Plus != 0; }

bool IsInPit() { return hud::IsInGame() && strncmp(pouch::g_PouchData->mapName.c_str(), "jon_", 4) == 0; }

/** `floor` is behind Mario. The floors with a chest have no fight and pay nothing. */
void PayFloor(s32 floor) {
    if (floor % 10 == 9) {
        return;
    }
    pouch::PouchData* pouch = pouch::g_PouchData;
    const s32 coins = floor / 10 + 1;
    pouch->coin = static_cast<s16>(std::min<s32>(pouch->coin + coins, pouch::COIN_MAX));
    s_Notice = hud::GetText(coins == 1 ? "PIT_EXTRAS_COIN" : "PIT_EXTRAS_COINS", {hud::ToText(floor + 1), hud::ToText(coins)});
    s_NoticeFrames = NOTICE_FRAMES;
}

hud::Updater s_Updater([] {
    if (s_NoticeFrames > 0) {
        s_NoticeFrames--;
    }
    if (!IsInPit() || !hud::IsFieldFree()) {
        if (!hud::IsInGame()) {
            s_Floor = NO_FLOOR;
        }
        return;
    }
    const s32 floor = pouch::g_Switch->getGsw("GSW_JON_FLOOR");
    // The Mover takes Mario down by more than one floor; those are not cleared.
    if (s_Floor != NO_FLOOR && floor == s_Floor + 1 && IsOn()) {
        PayFloor(s_Floor);
    }
    s_Floor = floor;
});

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (s_NoticeFrames > 0) {
        canvas.notice(s_Notice);
    }
});

}  // namespace

/**
 * A script asks for a random number up to `max`. In the script of the Mover that is his chance to be there, and a small
 * number brings him. He still stays away where he never comes, as on the last floors.
 */
bool pce_IsMoverDue(s32 max) {
    if (max != 1000 || !IsOn() || !IsInPit() || pouch::g_Switch->getGsw("GSW_MAP_JON_MAX_FLOOR") <= MOVER_FLOOR) {
        return false;
    }
    // Not proven in play: the travelling merchant asks for the same number, so the function's name decides.
    const as::Context* context = as::Context::current();
    const asIScriptFunction* function = context != nullptr ? context->m_ScriptContext->GetFunction() : nullptr;
    return function != nullptr && strcmp(function->GetName(), "idouya_setup") == 0;
}
