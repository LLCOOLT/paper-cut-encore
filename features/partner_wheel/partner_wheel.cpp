// The game's own ring of partners, on L, with two things of Paper Cut's: a short tap that swaps to the next one (its setting
// "quick_swap", which also puts the ring on Paper Cut's own binding for it) and X for a partner's ability ("wheel_abilities").
#include "partner_wheel.h"

#include "bindings/bindings.h"
#include "brothers/brothers.h"
#include "encore/features.h"
#include "hid/manager.h"
#include "list_window/list_window.h"
#include "port/bindings.h"
#include "port/gameplus.h"
#include "port/settings.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace partner_wheel {
namespace {

const u32 TAP_FRAMES = 9;     // the ring is up for a third of a second at most
const u32 GIVE_UP_FRAMES = 150;
const u32 CLOSE_FRAMES = 20;  // Mario counts as free while the ring still goes away, but doesn't look at X yet

u32 s_LastFrame = 0;  // of the wheel
u32 s_OpenFrames = 0;
s32 s_Ability = 0;    // the partner who shall use the ability, 0 for none
u32 s_AbilityFrames = 0;
bool s_IsOnBinding = false;  // the ring was opened by Paper Cut's binding, which is still held

bool HasAbilities() {
    const int* value = portSettingsFind("wheel_abilities");
    return value != nullptr && *value != 0;
}

}  // namespace

void Update() {
    // The game's own button for as long as Paper Cut's is held: a tap swaps, and the ring opens as on L.
    const bool isHeld = portGameplus("quick_swap") && portBindingsHeld(PORT_BIND_QUICK_SWAP);
    s_IsOnBinding = isHeld && (s_IsOnBinding || list_window::GetFreePlayer() != nullptr);
    if (s_IsOnBinding) {
        bindings::Press(hid::PAD_L);
    }
    if (s_Ability == 0) {
        return;
    }
    if (++s_AbilityFrames > GIVE_UP_FRAMES) {
        s_Ability = 0;  // something came between, such as a talk
        return;
    }
    if (bindings::GetFrame() - s_LastFrame < CLOSE_FRAMES) {
        return;
    }
    wld::fld::player::Player* player = list_window::GetFreePlayer();
    if (player != nullptr && player->m_Party != nullptr && player->m_Party->m_PartyMemberType == s_Ability && player->isEnablePartyAbility()) {
        // The button itself, so that the game asks everything it asks when the player presses it.
        bindings::Press(hid::PAD_X);
        s_Ability = 0;
    }
}

}  // namespace partner_wheel
}  // namespace pce

pce_WheelWish pce_PartnerWheel(s32 party, bool hasMoved) {
    using namespace pce::partner_wheel;
    const u32 frame = pce::bindings::GetFrame();
    s_OpenFrames = frame - s_LastFrame > 2 ? 0 : s_OpenFrames + 1;
    s_LastFrame = frame;
    if (HasAbilities() && (hid::g_Manager->m_PadTrigger & hid::PAD_X) != 0) {
        s_Ability = party;
        s_AbilityFrames = 0;
        return PCE_WHEEL_TAKE;
    }
    const bool isTap = (hid::g_Manager->m_PadHold & hid::PAD_L) == 0 && !hasMoved && s_OpenFrames <= TAP_FRAMES;
    if (!isTap || !portGameplus("quick_swap")) {
        return PCE_WHEEL_NONE;
    }
    // With Luigi in the partner's place a tap sends back the partner who is out.
    return pce::brothers::SendPartnerBack() ? PCE_WHEEL_NONE : PCE_WHEEL_NEXT;
}
