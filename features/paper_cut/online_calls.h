#pragma once
// "Come to me", "Go to them", "Call everyone" between the players of a room (online_calls.cpp).

namespace pce {
namespace online {

enum CallKind : int { CALL_COME = 1, CALL_GO, CALL_EVERYONE };
/** Whether the call can go out now; else `why`, when there is something to say about it. `seat`: of CALL_COME and CALL_GO. */
bool CanCall(CallKind kind, int seat, const char** why);
/** False: it can't; `why` says it. */
bool SendCall(CallKind kind, int seat, const char** why);

}  // namespace online
}  // namespace pce
