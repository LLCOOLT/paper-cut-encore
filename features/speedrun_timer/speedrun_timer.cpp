// The speedrun timer is Paper Cut's (port/practice.h), and features/paper_cut/field_game.cpp gives it the frames of this game.
// Here is what other features ask of its run.
#include "framework/package.h"
#include "port/practice.h"
#include "timer.h"

namespace pce {
namespace timer {

State GetState() { return static_cast<State>(portTimerState()); }
double GetGameTime() { return portTimerGameSeconds(); }
double GetRealTime() { return portTimerRealSeconds(); }
bool IsLoading() { return portTimerLoading() != 0; }

const std::vector<Split>& GetSplits() {
    static std::vector<Split> s_Splits;
    s_Splits.resize(portSplitCount());
    for (size_t i = 0; i < s_Splits.size(); i++) {
        const int number = static_cast<int>(i);
        const char* const name = portSplitName(number);
        s_Splits[i].name = features::ToWide(name != nullptr ? name : "");
        s_Splits[i].game = portSplitTime(number);
        s_Splits[i].real = portSplitRealTime(number);
    }
    return s_Splits;
}

size_t GetNextSplit() { return static_cast<size_t>(portSplitNext()); }

std::string FormatTime(double seconds) {
    char text[32];
    portTimerFormat(seconds, text, sizeof(text));
    return text;
}

}  // namespace timer
}  // namespace pce
