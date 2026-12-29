// An enemy notices the players of other computers, too. Their figures are only pictures here, so a character that is never shown stands
// where each of them does. The enemy's touch counts in the game of whom it touches (paper_cut/online_room.cpp).

#include "coop/quarry.h"

#include "coop/coop.h"
#include "online.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

const int BODIES = MAX_PLAYERS * coop::PLAYER_COUNT;
wld::chr::Chr* s_Bodies[BODIES];  // made when first needed and kept: an enemy's script may still hold one

wld::chr::Chr* Find(const math::Vec3& place, f32* distance) {
    const wld::fld::player::Player* const mario = tools::GetMario();
    if (mario == nullptr || !GetRoom().isInRoom() || !IsWorldShared()) {
        return nullptr;
    }
    wld::chr::Chr* found = nullptr;
    for (int i = 0; i < BODIES; i++) {
        const int seat = i / coop::PLAYER_COUNT, player = i % coop::PLAYER_COUNT;
        math::Vec3 at;
        if (seat == GetRoom().getSeat() || !GetFigurePlace(seat, &at, player) || (at - place).Length() >= *distance) {
            continue;
        }
        *distance = (at - place).Length();
        if (s_Bodies[i] == nullptr) {
            s_Bodies[i] = new wld::chr::Chr(nullptr, nullptr);
        }
        found = s_Bodies[i];
        found->m_Position = at;
        found->m_HitWidth = mario->m_HitWidth;
        found->m_HitHeight = mario->m_HitHeight;
    }
    return found;
}

tools::Task s_Task([] {
    static const bool s_IsSet = [] {
        coop::SetQuarryFinder(Find);
        return true;
    }();
    (void)s_IsSet;
});

}  // namespace
}  // namespace online
}  // namespace pce
