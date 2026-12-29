// "Paused by": while the host's Start menu is up, his game stands, and so do its people and enemies in everybody else's. The guests
// are told why.
#include <stdio.h>

#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "online/net/bytes.h"
#include "online/online.h"
#include "online_rows.h"
#include "port/tr.h"
#include "tool_kit/tools.h"

namespace pce {
namespace online {
namespace {

const double AGAIN_SECONDS = 1.0, LOST_SECONDS = 4.0;

double s_ToldAt = -100.0, s_HeardAt = -100.0;
bool s_IsTold = false, s_IsPaused = false;

void Take(const Room::Message& message) {
    if (message.from == 0 && !message.bytes.empty()) {
        s_IsPaused = message.bytes[0] != 0;
        s_HeardAt = GetTime();
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_PAUSED, Take);
        return true;
    }();
    (void)s_IsListening;
    if (!GetRoom().isHost() || !IsTogether() || !IsWorldShared()) {
        s_IsTold = false;
        return;
    }
    const bool isPaused = game_ui::IsStartMenuUp();
    const double now = GetTime();
    if (isPaused != s_IsTold || (isPaused && now - s_ToldAt > AGAIN_SECONDS)) {
        s_IsTold = isPaused;
        s_ToldAt = now;
        GetRoom().send(MESSAGE_PAUSED, Writer().put<u8>(isPaused ? 1 : 0).bytes, EVERYONE, true);
    }
});

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (GetRoom().isHost() || !IsTogether() || !IsWorldShared() || !s_IsPaused || GetTime() - s_HeardAt > LOST_SECONDS || tools::IsInBattle() ||
        paper_cut::IsPageOpen()) {
        return;
    }
    const bool isNamed = !IsStreaming() && !GetRoom().getPlayer(0).name.empty();
    char line[128];
    snprintf(line, sizeof(line), portTr("Paused by %s"), isNamed ? GetRoom().getPlayer(0).name.c_str() : portTr("the host"));
    canvas.notice(features::ToWide(line));
});

}  // namespace
}  // namespace online
}  // namespace pce
