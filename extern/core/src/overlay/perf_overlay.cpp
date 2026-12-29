#include "pcc/perf_overlay.h"

#include <algorithm>
#include <cmath>

namespace pcc {
namespace perf_overlay {

void Tracker::Reset() {
    m_Head = 0;
    m_Count = 0;
}

void Tracker::AddFrameMs(float ms) {
    if (!std::isfinite(ms)) {
        return;
    }
    if (ms < 0.0f) {
        ms = 0.0f;
    }
    m_Samples[m_Head] = ms;
    m_Head = (m_Head + 1) % CAPACITY;
    if (m_Count < CAPACITY) {
        m_Count++;
    }
}

Stats Tracker::Compute() const {
    Stats s;
    s.samples = m_Count;
    if (m_Count == 0) {
        return s;
    }
    float sorted[CAPACITY];
    double sum = 0.0;
    float lo = m_Samples[0], hi = m_Samples[0];
    for (size_t i = 0; i < m_Count; i++) {
        const float v = m_Samples[i];
        sorted[i] = v;
        sum += v;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    std::sort(sorted, sorted + m_Count);
    s.avgMs = static_cast<float>(sum / double(m_Count));
    s.minMs = lo;
    s.maxMs = hi;
    s.fps = s.avgMs > 0.0001f ? 1000.0f / s.avgMs : 0.0f;
    const size_t p99Idx = (m_Count * 99) / 100;
    const float p99Ms = sorted[p99Idx >= m_Count ? m_Count - 1 : p99Idx];
    s.onePercentLowFps = p99Ms > 0.0001f ? 1000.0f / p99Ms : 0.0f;
    return s;
}

size_t Tracker::GetHistory(float* out, size_t maxCount) const {
    if (out == nullptr || maxCount == 0) {
        return 0;
    }
    const size_t n = m_Count < maxCount ? m_Count : maxCount;
    const size_t start = (m_Head + CAPACITY - n) % CAPACITY;
    for (size_t i = 0; i < n; i++) {
        out[i] = m_Samples[(start + i) % CAPACITY];
    }
    return n;
}

}  // namespace perf_overlay
}  // namespace pcc
