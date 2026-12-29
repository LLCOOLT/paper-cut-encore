// Players who have lost each other come together again, by Paper Cut's rules (statesync_call_pc.inc): "Come to me" and "Call everyone"
// ask the others, "Go to them" asks nobody, and is only declined by who has muted the caller. One call in ten seconds. Every player has
// a Mario of his own here, so whoever comes travels himself: to the map and the place that the word brought.
#include "online_calls.h"

#include <math.h>
#include <stdio.h>

#include <string>

#include "framework/kit.h"
#include "framework/package.h"
#include "online/net/bytes.h"
#include "online/online.h"
#include "online_rows.h"
#include "port/friends.h"
#include "port/tr.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

const u8 ANSWER = 4;
enum Reply : u8 { REPLY_YES = 1, REPLY_NOT_NOW, REPLY_BUSY };
const double GAP_SECONDS = 10.0, WAIT_SECONDS = 25.0, LAND_SECONDS = 15.0;

struct Spot {
    std::string map;
    f32 at[4] = {};
};
double s_CalledAt = -100.0;
u32 s_Id = 0;
u8 s_Kind = 0;
int s_To = -1;
double s_HeardAt[MAX_PLAYERS] = {-100.0, -100.0, -100.0, -100.0};
// Where this player is on his way to, and until when he tries.
Spot s_Goal;
double s_GoalUntil = 0.0;

Spot GetOwnSpot() {
    Spot spot;
    if (tools::IsInGame() && tools::GetMario() != nullptr) {
        const math::Vec3& place = tools::GetMario()->m_Position;
        spot.map = GetMapName();
        spot.at[0] = place.get_x();
        spot.at[1] = place.get_y();
        spot.at[2] = place.get_z();
        spot.at[3] = 90.0f;
    }
    return spot;
}

void Send(u8 kind, u32 id, u8 reply, int to) {
    const Spot spot = GetOwnSpot();
    Writer writer;
    writer.put(kind).put(id).put(reply).text(spot.map).put(spot.at[0]).put(spot.at[1]).put(spot.at[2]);
    GetRoom().send(MESSAGE_CALL, writer.bytes, to, true);
}

void Tell(int seat, const char* form) {
    char line[160];
    snprintf(line, sizeof(line), portTr(form), shared::ToUtf8(GetShownName(seat)).c_str());
    tools::Notify(features::ToWide(line));
}

void SetOut(const Spot& spot) {
    s_Goal = spot;
    s_GoalUntil = GetTime() + LAND_SECONDS;
}

void Ask(int seat, u32 id, const Spot& spot) {
    tools::List list;
    list.text = [seat] {
        char line[200];
        snprintf(line, sizeof(line), portTr("%s calls you. You land beside them."), shared::ToUtf8(GetShownName(seat)).c_str());
        return features::ToWide(line);
    };
    list.rows = [seat, id, spot] {
        const auto answer = [seat, id](u8 reply) {
            tools::CloseLists();
            Send(ANSWER, id, reply, seat);
        };
        return std::vector<tools::List::Row>{{features::ToWide(portTr("Go")), [answer, spot] {
                                                  answer(REPLY_YES);
                                                  SetOut(spot);
                                              }},
                                             {features::ToWide(portTr("Not now")), [answer] { answer(REPLY_NOT_NOW); }}};
    };
    tools::OpenList(list);
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const u8 kind = reader.get<u8>();
    const u32 id = reader.get<u32>();
    const u8 reply = reader.get<u8>();
    Spot spot;
    spot.map = reader.text();
    for (int i = 0; i < 3; i++) {
        spot.at[i] = reader.get<f32>();
        reader.isGood = reader.isGood && isfinite(spot.at[i]) && fabsf(spot.at[i]) < 100000.0f;
    }
    spot.at[3] = 90.0f;
    if (!reader.isGood || kind < CALL_COME || kind > ANSWER || !IsWorldShared()) {
        return;
    }
    const double now = GetTime();
    const bool isPlace = !spot.map.empty() && tools::HasMap(spot.map);
    if (kind == ANSWER) {
        const bool isAsked = s_Kind != 0 && id == s_Id && now - s_CalledAt < WAIT_SECONDS && (s_Kind == CALL_EVERYONE || message.from == s_To);
        if (!isAsked) {
            return;
        }
        if (reply != REPLY_YES || (s_Kind == CALL_GO && !isPlace)) {
            Tell(message.from, reply == REPLY_BUSY ? "%s is busy now." : "%s: not now.");
        } else if (s_Kind == CALL_GO) {
            s_Kind = 0;
            SetOut(spot);
        } else {
            Tell(message.from, "%s is coming.");
        }
        return;
    }
    if (now - s_HeardAt[message.from] + 0.5 < GAP_SECONDS) {
        return;
    }
    s_HeardAt[message.from] = now;
    if (portFriendsMuted(message.from + 1)) {
        if (kind == CALL_GO) {
            Send(ANSWER, id, REPLY_NOT_NOW, message.from);
        }
        return;
    }
    if (kind == CALL_GO) {
        Send(ANSWER, id, GetOwnSpot().map.empty() ? REPLY_BUSY : REPLY_YES, message.from);
    } else if (!isPlace || !tools::IsFieldFree()) {
        Send(ANSWER, id, REPLY_BUSY, message.from);
    } else {
        Ask(message.from, id, spot);
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_CALL, Take);
        return true;
    }();
    (void)s_IsListening;
    if (s_Goal.map.empty()) {
        return;
    }
    if (GetTime() > s_GoalUntil || !IsWorldShared()) {
        s_Goal.map.clear();
    } else if (tools::IsFieldFree() && tools::Warp(s_Goal.map, "", s_Goal.at)) {
        fprintf(stderr, "[online] call: on the way to %s\n", s_Goal.map.c_str());
        s_Goal.map.clear();
    }
});

}  // namespace

bool CanCall(CallKind kind, int seat, const char** why) {
    static const paper_cut::Row s_IsOn("onl_call", 1);
    *why = nullptr;
    if (s_IsOn == 0 || !IsTogether() || !IsWorldShared() || (kind != CALL_EVERYONE && (seat == GetRoom().getSeat() || !GetRoom().getPlayer(seat).isHere))) {
        return false;
    }
    if (GetTime() - s_CalledAt < GAP_SECONDS) {
        *why = "One call every 10 seconds.";
        return false;
    }
    return true;
}

bool SendCall(CallKind kind, int seat, const char** why) {
    if (!CanCall(kind, seat, why)) {
        *why = *why != nullptr ? *why : "They're not here now.";
        return false;
    }
    if (GetOwnSpot().map.empty()) {
        *why = "Not now.";
        return false;
    }
    s_CalledAt = GetTime();
    s_Kind = static_cast<u8>(kind);
    s_To = kind == CALL_EVERYONE ? -1 : seat;
    Send(s_Kind, ++s_Id, 0, kind == CALL_EVERYONE ? EVERYONE : seat);
    fprintf(stderr, "[online] call: kind %d, player %d\n", kind, s_To + 1);
    return true;
}

}  // namespace online
}  // namespace pce
