// The connection's icon (port/online_status.h measures it): three bars in a corner, or that this game is reconnecting.
#include <algorithm>

#include "encore/features.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "online.h"
#include "paper_cut/online_rows.h"
#include "port/online_status.h"
#include "port/tr.h"
#include "tool_kit/tools.h"

namespace pce {
namespace online {
namespace {

enum IconChoice { ICON_ALWAYS, ICON_BAD, ICON_NEVER };
const paper_cut::Row s_Icon("online_quality_icon", ICON_BAD);  // Multiplayer > Connection icon

const unsigned long long UNSTABLE_SECONDS = 10, STEADY_SECONDS = 30;

/** The worst line that is measured here: a guest's to the host, a host's to each of the others. */
int GetLevel() {
    if (GetRoom().getPhase() == Room::PHASE_FAILED) {
        return PORT_LINK_NONE;  // (it is over: the room's page and a message say why)
    }
    int level = PORT_LINK_NONE;
    for (int player = 1; player <= MAX_PLAYERS; player++) {
        level = std::max(level, portOnlineLinkQuality(player));
    }
    return GetRoom().getPhase() == Room::PHASE_RECONNECTING ? static_cast<int>(PORT_LINK_DOWN) : level;
}

/** Says once that a player's line stays poor, and again only after it was good for a while. */
tools::Task s_Task([] {
    struct Line {
        double poorSince = 0.0, goodSince = 0.0;
        bool isTold = false;
    };
    static Line s_Lines[MAX_PLAYERS];
    const double now = GetTime();
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        Line& line = s_Lines[seat];
        const int level = portOnlineLinkQuality(seat + 1);
        line.poorSince = level != PORT_LINK_POOR ? 0.0 : line.poorSince == 0.0 ? now : line.poorSince;
        line.goodSince = level != PORT_LINK_GOOD ? 0.0 : line.goodSince == 0.0 ? now : line.goodSince;
        if (level == PORT_LINK_NONE || (line.goodSince != 0.0 && now - line.goodSince > STEADY_SECONDS)) {
            line.isTold = false;
        }
        if (!line.isTold && line.poorSince != 0.0 && now - line.poorSince > UNSTABLE_SECONDS && tools::IsFieldFree()) {
            line.isTold = true;
            char text[160];
            snprintf(text, sizeof(text), portTr("%s's connection is unstable."), tools::ToUtf8(GetShownName(seat)).c_str());
            tools::Notify(features::ToWide(text));
        }
    }
});

hud::Painter s_Painter([](hud::Canvas& canvas) {
    const int level = GetLevel();
    if (s_Icon == ICON_NEVER || !hud::IsInGame() || level == PORT_LINK_NONE || (s_Icon == ICON_BAD && level == PORT_LINK_GOOD)) {
        return;
    }
    const f32 right = hud::WIDTH - 40.0f, bottom = hud::HEIGHT - 40.0f;
    if (level == PORT_LINK_DOWN) {
        hud::TextStyle style;
        style.size = 28.0f;
        style.align = hud::ALIGN_RIGHT;
        canvas.plate(right, bottom - 50.0f, features::ToWide(portTr("Reconnecting...")), style);
        return;
    }
    const hud::Color color = level == PORT_LINK_GOOD ? 0x50d060ff : level == PORT_LINK_FAIR ? hud::YELLOW : hud::RED;
    const int bars = level == PORT_LINK_GOOD ? 3 : level == PORT_LINK_FAIR ? 2 : 1;
    for (int i = 0; i < 3; i++) {
        const f32 height = 14.0f + 10.0f * i;
        canvas.box(right - 48.0f + 17.0f * i, bottom - height, 12.0f, height, 3.0f, i < bars ? color : 0x20182890,
                   hud::INK, 2.0f);
    }
});

}  // namespace
}  // namespace online
}  // namespace pce
