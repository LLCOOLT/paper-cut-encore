#pragma once
// The field trials' rooms (fights_trials.cpp).

namespace pce {
namespace fights {

/** Whether field trial `trial` begins in `room` or has something to do there. */
bool HasTrialRoom(int trial, const char* room);

}  // namespace fights
}  // namespace pce
