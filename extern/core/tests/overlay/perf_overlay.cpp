#include "pcc/perf_overlay.h"

#include <cmath>
#include <limits>

#include "check.h"

using namespace pcc::perf_overlay;

namespace {

bool Near(float a, float b, float eps = 1e-2f) { return std::fabs(a - b) <= eps; }

}  // namespace

int main() {
    Tracker tracker;
    Stats s = tracker.Compute();
    CHECK(s.samples == 0 && s.fps == 0.0f && s.avgMs == 0.0f && s.minMs == 0.0f && s.maxMs == 0.0f && s.onePercentLowFps == 0.0f);
    CHECK(tracker.GetHistory(nullptr, 10) == 0);
    float buf[Tracker::CAPACITY] = {};
    CHECK(tracker.GetHistory(buf, 0) == 0);
    CHECK(tracker.GetHistory(buf, 10) == 0);

    // Non-finite samples are ignored; negative samples clamp to 0.
    tracker.AddFrameMs(std::numeric_limits<float>::quiet_NaN());
    tracker.AddFrameMs(std::numeric_limits<float>::infinity());
    tracker.AddFrameMs(-std::numeric_limits<float>::infinity());
    CHECK(tracker.Compute().samples == 0);

    tracker.AddFrameMs(-5.0f);
    s = tracker.Compute();
    CHECK(s.samples == 1 && Near(s.minMs, 0.0f) && Near(s.maxMs, 0.0f) && Near(s.fps, 0.0f));

    // Exact stats on 100 samples: 99 at 10ms, 1 spike at 50ms -> p99 is 50ms (20 FPS 1% low).
    tracker.Reset();
    CHECK(tracker.Compute().samples == 0);
    for (int i = 0; i < 99; i++) {
        tracker.AddFrameMs(10.0f);
    }
    tracker.AddFrameMs(50.0f);
    s = tracker.Compute();
    CHECK(s.samples == 100);
    CHECK(Near(s.minMs, 10.0f));
    CHECK(Near(s.maxMs, 50.0f));
    CHECK(Near(s.avgMs, 10.4f));
    CHECK(Near(s.fps, 1000.0f / 10.4f, 0.1f));
    CHECK(Near(s.onePercentLowFps, 20.0f, 0.1f));

    // Ring buffer wraparound preserves the newest CAPACITY samples in chronological order.
    tracker.Reset();
    for (size_t i = 1; i <= Tracker::CAPACITY + 30; i++) {
        tracker.AddFrameMs(static_cast<float>(i));
    }
    CHECK(tracker.Compute().samples == Tracker::CAPACITY);
    const size_t n = tracker.GetHistory(buf, Tracker::CAPACITY);
    CHECK(n == Tracker::CAPACITY);
    CHECK(Near(buf[0], 31.0f));
    CHECK(Near(buf[n - 1], 150.0f));

    // Partial history returns the newest maxCount samples.
    const size_t tail = tracker.GetHistory(buf, 5);
    CHECK(tail == 5);
    CHECK(Near(buf[0], 146.0f));
    CHECK(Near(buf[4], 150.0f));

    return Finish();
}
