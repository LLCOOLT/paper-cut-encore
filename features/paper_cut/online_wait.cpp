// The window that asks while a room lets a player wait: a join that takes long, and a guest whose host is away. Paper Cut's
// online_status_pc.c and online_end_pc.c have the same: Keep waiting, Copy diagnostics, Leave the room.
#include <stdio.h>

#include "framework/package.h"
#include "hud/hud.h"
#include "online/online.h"
#include "port/online_status.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "tool_kit/tools.h"

namespace pce {
namespace online {
namespace {

const double JOIN_SECONDS = 12.0, HOST_SECONDS = 8.0;
const double AGAIN_SECONDS = 30.0;  // after Keep waiting

double s_Since = -1.0, s_NextAt = 0.0;
bool s_IsJoin = false, s_IsOpen = false;
std::string s_Answer;

bool IsWaiting() {
    const Room::Phase phase = GetRoom().getPhase();
    s_IsJoin = phase == Room::PHASE_CONNECTING && !IsWorldShared();
    return !GetRoom().isHost() && (s_IsJoin || phase == Room::PHASE_RECONNECTING);
}

std::u16string GetLine() {
    char step[256];
    const int seconds = static_cast<int>(GetTime() - s_Since);
    char time[160];
    snprintf(time, sizeof(time), portTr("Still waiting %d:%02d. You can leave at any time."), seconds / 60, seconds % 60);
    std::string line = !s_IsJoin                                  ? portTr("Reconnecting...")
                       : portOnlineJoinLine(step, sizeof(step)) != 0 ? step
                                                                  : portTr("Joining...");
    line += std::string("\n") + (s_Answer.empty() ? time : s_Answer.c_str());
    return features::ToWide(line);
}

void CopyDiagnostics() { s_Answer = portTr(portOnlineCopyDiagnostics() != 0 ? "Copied." : "Couldn't copy it."); }

void Ask() {
    s_IsOpen = true;
    s_NextAt = GetTime() + AGAIN_SECONDS;  // (closed without a choice it comes again then)
    s_Answer.clear();
    fprintf(stderr, "[online] still waiting: the player is asked\n");
    tools::List list;
    list.text = GetLine;
    list.rows = [] {
        return std::vector<tools::List::Row>{{features::ToWide(portTr("Keep waiting")), [] {
                                                  s_NextAt = GetTime() + AGAIN_SECONDS;
                                                  s_IsOpen = false;
                                                  tools::CloseLists();
                                              }},
                                             {features::ToWide(portTr("Copy diagnostics")), CopyDiagnostics},
                                             {features::ToWide(portTr("Leave the room")), [] {
                                                  s_IsOpen = false;
                                                  tools::CloseLists();
                                                  portStateSyncLeave();
                                              }}};
    };
    tools::OpenList(list);
}

tools::Task s_Task([] {
    if (!IsWaiting()) {
        s_Since = -1.0;
        if (s_IsOpen) {
            s_IsOpen = false;
            if (!tools::IsFieldFree()) {
                tools::CloseLists();  // it is over by itself
            }
        }
        return;
    }
    const double now = GetTime();
    if (s_Since < 0.0) {
        s_Since = now;
        s_NextAt = now + (s_IsJoin ? JOIN_SECONDS : HOST_SECONDS);
    }
    if (now >= s_NextAt && tools::IsFieldFree()) {
        Ask();
    }
});

}  // namespace
}  // namespace online
}  // namespace pce
