// The emotes between the players of a room: what one shows over his character is over his figure in the others' games.
#include "coop/coop.h"
#include "coop/emote_room.h"
#include "coop/player_card.h"
#include "online/net/bytes.h"
#include "online/online.h"
#include "tool_kit/tools.h"

namespace pce {
namespace online {
namespace {

const f32 FIGURE_HEIGHT = 4.2f;    // in the field's units

void Tell(int player, int emote) {
    if (IsTogether() && !tools::IsInBattle()) {
        GetRoom().send(MESSAGE_EMOTE, Writer().put<u8>(static_cast<u8>(player)).put<u8>(static_cast<u8>(emote)).bytes, EVERYONE, true);
    }
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const int player = reader.get<u8>(), emote = reader.get<u8>();
    if (reader.isGood && player < coop::PLAYER_COUNT && emote < coop::EMOTE_COUNT && tools::IsInGame() && !tools::IsLoadingMap()) {
        coop::ShowRemoteEmote(message.from * coop::PLAYER_COUNT + player, emote);
    }
}

bool GetHead(int body, f32 head[3]) {
    math::Vec3 place;
    if (!GetFigurePlace(body / coop::PLAYER_COUNT, &place, body % coop::PLAYER_COUNT)) {
        return false;
    }
    head[0] = place.get_x();
    head[1] = place.get_y() + FIGURE_HEIGHT;
    head[2] = place.get_z();
    return true;
}

tools::Task s_Task([] {
    static const bool s_IsReady = [] {
        Listen(MESSAGE_EMOTE, Take);
        coop::g_ToldEmote = Tell;
        coop::g_GetRemoteHead = GetHead;
        return true;
    }();
    (void)s_IsReady;
});

}  // namespace
}  // namespace online
}  // namespace pce
