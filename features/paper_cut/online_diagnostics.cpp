// The online diagnostics for a report (port/online_status.h): Paper Cut's first lines, then what is known of
// each player's line and the last lines of the online log. Names and the room's code stay out, as a report is posted where anyone reads it.
#include <stdio.h>
#include <string.h>

#include <string>

#include "online/net/room.h"
#include "online/online.h"
#include "port/build_id.h"
#include "port/online_diag.h"
#include "port/online_status.h"
#include "port/statesync.h"
#include "port/versions.h"

extern "C" {

size_t portOnlineDiagnostics(char* out, size_t cap) {
    if (cap == 0) {
        return 0;
    }
    const pce::online::Room& room = pce::online::GetRoom();
    std::string text = "Paper Cut online diagnostics (made on this computer; nothing was sent anywhere)\n";
    text += std::string("build ") + portBuildVersion() + " | protocol " + std::to_string(ssNetProtocol()) + " | rooms of " + pce::online::BUILD + " | disc " +
            std::string(portVersionSelf()->id).substr(0, 6) + " | " + portOnlineDiagPlatform() + "\n";
    const std::string note = portStateSyncNote();
    if (!room.isInRoom()) {
        text += "online: not in a room" + (note.empty() ? "" : ": " + note) + "\n";
    } else {
        text += std::string("online: ") + (room.isHost() ? "host" : "guest") + " (player " + std::to_string(room.getSeat() + 1) +
                ")" + (note.empty() ? "" : " | " + note) + "\n";
        for (int player = 1; player <= pce::online::MAX_PLAYERS; player++) {
            const int seat = player - 1;
            if (room.getPlayer(seat).isHere && seat != room.getSeat() && (room.isHost() || seat == 0)) {
                static const char* const LEVELS[] = {"not measured", "good", "fair", "poor", "down"};
                text += "player " + std::to_string(player) + ": " + (ssNetLinked(player) ? "linked" : "not linked") + ", way " +
                        portOnlineWay(player) + ", last " + std::to_string(ssNetRttMs(player)) + " ms, p90 " +
                        std::to_string(portOnlineLinkRttP90(player)) + " ms, quiet " + std::to_string(ssNetQuietMs(player)) + " ms, " +
                        LEVELS[portOnlineLinkQuality(player)] + "\n";
            }
        }
        text += "reconnected " + std::to_string(room.getReconnectCount()) + " times\n";
    }
    text += "last online lines (" + std::to_string(portOnlineDiagLines()) + "):\n";
    for (int i = 0; i < portOnlineDiagLines(); i++) {
        text += std::string("  ") + portOnlineDiagLine(i) + "\n";
    }
    snprintf(out, cap, "%s", text.c_str());
    if (room.isInRoom()) {
        for (int seat = 0; seat < pce::online::MAX_PLAYERS; seat++) {
            const std::string shown = "P" + std::to_string(seat + 1);
            portOnlineDiagScrub(out, cap, room.getPlayer(seat).name.c_str(), shown.c_str());
        }
        const std::string code = room.getCode();
        const size_t dash = code.find('-');
        portOnlineDiagScrub(out, cap, code.c_str(), "****");
        if (dash != std::string::npos) {
            portOnlineDiagScrub(out, cap, (code.substr(0, dash) + code.substr(dash + 1)).c_str(), "****");
            portOnlineDiagScrub(out, cap, code.substr(dash + 1).c_str(), "****");
        }
    }
    return strlen(out);
}

int portOnlineCopyDiagnostics(void) {
    static char s_Text[12288];
    return portOnlineDiagnostics(s_Text, sizeof(s_Text)) > 0 && pce::online::CopyText(s_Text) ? 1 : 0;
}

}  // extern "C"
