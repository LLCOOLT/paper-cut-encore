// The console's system tick: monotonic, 19.2 MHz (12 ticks every 625 ns).

#include "nn/os/os_Tick.h"

#include "internal.h"

namespace {

// value * multiply / divide without overflowing on the way.
int64_t Scale(int64_t value, int64_t multiply, int64_t divide) {
    return value / divide * multiply + value % divide * multiply / divide;
}

}  // namespace

nn::os::Tick nn::os::GetSystemTick() { return Tick(Scale(pce::os::MonotonicNanoseconds(), 12, 625)); }

int64_t nn::os::GetSystemTickFrequency() { return 19200000; }

nn::TimeSpan nn::os::ConvertToTimeSpan(Tick tick) { return TimeSpan::FromNanoSeconds(Scale(tick.m_Value, 625, 12)); }

nn::os::Tick nn::os::ConvertToTick(TimeSpan timeSpan) { return Tick(Scale(timeSpan.m_NanoSeconds, 12, 625)); }
