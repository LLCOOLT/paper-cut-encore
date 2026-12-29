#pragma once
// Shared frame-time statistics tracker for the performance overlay (FPS, average/min/max/1% low frame times).

#include <stddef.h>

namespace pcc {
namespace perf_overlay {

struct Stats {
    float fps = 0.0f;
    float avgMs = 0.0f;
    float minMs = 0.0f;
    float maxMs = 0.0f;
    float onePercentLowFps = 0.0f;
    size_t samples = 0;
};

class Tracker {
public:
    static constexpr size_t CAPACITY = 120;

    void Reset();
    void AddFrameMs(float ms);
    Stats Compute() const;
    size_t GetHistory(float* out, size_t maxCount) const;

private:
    float m_Samples[CAPACITY] = {};
    size_t m_Head = 0;
    size_t m_Count = 0;
};

}  // namespace perf_overlay
}  // namespace pcc
