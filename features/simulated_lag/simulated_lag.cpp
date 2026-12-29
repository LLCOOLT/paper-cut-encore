// Paper Cut's "Simulated lag" (port/practice_lag.h, which has its row and the line on the screen): in a battle the game gets
// what the player held some frames ago. Never online, whose own wait is real.
#include <deque>

#include "paper_cut/comfort_setting.h"
#include "port/statesync.h"
#include "tool_kit/pad.h"
#include "tool_kit/tools.h"

namespace pce {
namespace simulated_lag {
namespace {

const int STEP = 50;  // milliseconds from one choice to the next
const int FRAMES = 30;  // of the game in a second

const paper_cut::Setting s_Lag("practice_lag");
std::deque<tools::Pad> s_Pads;  // the oldest first

int GetDelay() { return s_Lag.Get() * STEP; }

void Filter(tools::Pad* pad) {
    const size_t frames = static_cast<size_t>((GetDelay() * FRAMES + 500) / 1000);
    const bool isActive = frames > 0 && tools::IsInBattle() && !portStateSyncOn();
    if (!isActive) {
        s_Pads.clear();
        return;
    }
    // At the beginning nothing is held, so that no press counts twice or is lost.
    while (s_Pads.size() < frames) {
        s_Pads.push_front(tools::Pad());
    }
    s_Pads.push_back(*pad);
    while (s_Pads.size() > frames + 1) {
        s_Pads.pop_front();
    }
    *pad = s_Pads.front();
}
tools::PadFilter s_Filter(tools::PAD_ORDER_LAG, Filter);

}  // namespace
}  // namespace simulated_lag
}  // namespace pce
