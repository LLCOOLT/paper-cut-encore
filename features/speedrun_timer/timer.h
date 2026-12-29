#pragma once
// The run that Paper Cut's speedrun timer measures. Only for the main thread.

#include <string>
#include <vector>

namespace pce {
namespace timer {

enum State { STATE_IDLE, STATE_RUNNING, STATE_DONE };

struct Split {
    std::u16string name;
    double game = -1.0;  // the times it was reached at, in seconds; below 0 not yet
    double real = -1.0;
};

State GetState();
/** Seconds: the frames counted, and the clock's time. */
double GetGameTime();
double GetRealTime();
bool IsLoading();
const std::vector<Split>& GetSplits();
/** The split that comes next; as many as there are when all are reached. */
size_t GetNextSplit();

/** "1:02:03.45", the hours only when there are some. */
std::string FormatTime(double seconds);

}  // namespace timer
}  // namespace pce
