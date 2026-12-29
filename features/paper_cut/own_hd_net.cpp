#include "own_hd_net.h"

#include <string.h>
#if defined(_WIN32)
#include "../shared/windows_headers.h"
#elif defined(__APPLE__)
#include <pthread.h>
#else
#include <sys/resource.h>
#endif

#include <algorithm>
#include <vector>

namespace linked {
namespace {

const int PIECE = 256;  // points of a side, with what a point sees round it (hd::kPad)

// Eight numbers at once; the compiler makes two times four of them where a processor has no more. The loose ones stand anywhere in memory.
typedef float Eight __attribute__((vector_size(32)));
typedef float LooseEight __attribute__((vector_size(32), aligned(4), may_alias));

/**
 * One 3x3 layer for the rows of a picture whose points have their channels side by side, with an empty border of one point. `weights`:
 * for each of the nine neighbours, for each channel that comes in, one number for each that goes out.
 */
#define LAYER_BODY                                                                                                       \
    for (int y = 0; y < height; y++) {                                                                                   \
        for (int x = 0; x < width; x++) {                                                                                \
            Eight sum[8];                                                                                                \
            memcpy(sum, bias, sizeof(sum));                                                                              \
            const float* weight = weights;                                                                               \
            for (int k = 0; k < 9; k++) {                                                                                \
                const float* const point = from + (static_cast<size_t>(y + k / 3) * stride + static_cast<size_t>(x + k % 3)) * static_cast<size_t>(in); \
                for (int c = 0; c < in; c++, weight += 64) {                                                             \
                    const Eight value = point[c] - Eight{};                                                              \
                    _Pragma("clang loop unroll(full)") for (int o = 0; o < 8; o++) {                                     \
                        sum[o] += value * reinterpret_cast<const LooseEight*>(weight)[o];                                \
                    }                                                                                                    \
                }                                                                                                        \
            }                                                                                                            \
            float sums[64];                                                                                              \
            memcpy(sums, sum, sizeof(sums));                                                                             \
            float* const to = into + (static_cast<size_t>(y + 1) * stride + static_cast<size_t>(x + 1)) * static_cast<size_t>(out); \
            for (int o = 0; o < out; o++) {                                                                              \
                to[o] = sums[o] < 0.0f ? sums[o] * slope[o] : sums[o];                                                   \
            }                                                                                                            \
        }                                                                                                                \
    }

typedef void (*LayerFunction)(const float* from, float* into, size_t stride, int width, int height, int in, int out, const float* weights, const float* bias, const float* slope);

void RunLayer(const float* from, float* into, size_t stride, int width, int height, int in, int out, const float* weights, const float* bias, const float* slope) {
    LAYER_BODY
}

#if defined(__x86_64__)
__attribute__((target("avx2,fma"))) void RunLayerWide(const float* from, float* into, size_t stride, int width, int height, int in, int out, const float* weights,
                                                      const float* bias, const float* slope) {
#pragma clang fp contract(fast)
    LAYER_BODY
}
#endif

LayerFunction GetLayerFunction() {
#if defined(__x86_64__)
    if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")) {
        return RunLayerWide;
    }
#endif
    return RunLayer;
}

/** The weights in the order that LAYER_BODY reads them in. */
struct Ordered {
    struct Layer {
        int in, out;
        std::vector<float> weights, bias, slope;
    };
    std::vector<Layer> layers;

    explicit Ordered(const hd::Weights& from) {
        for (const hd::Layer& layer : from.layers) {
            Layer made = {layer.in, layer.out, {}, layer.bias, layer.slope};
            made.weights.resize(static_cast<size_t>(layer.in) * 9 * 64);
            made.bias.resize(64);
            made.slope.resize(64, 1.0f);  // (the last layer lets everything through)
            for (int o = 0; o < layer.out; o++) {
                for (int c = 0; c < layer.in; c++) {
                    for (int k = 0; k < 9; k++) {
                        made.weights[static_cast<size_t>((k * layer.in + c) * 64 + o)] = layer.w[static_cast<size_t>((o * layer.in + c) * 9 + k)];
                    }
                }
            }
            layers.push_back(std::move(made));
        }
    }
};

}  // namespace

void StepBack() {
#if defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#elif defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#else
    setpriority(PRIO_PROCESS, 0, 10);  // (of this thread alone, there)
#endif
}

hd::Image RunNetwork(const hd::Weights& weights, const hd::Image& rgb, bool (*mayGoOn)()) {
    static const Ordered s_Ordered(weights);
    static const LayerFunction s_Run = GetLayerFunction();
    const int SCALE = 4, core = PIECE - 2 * hd::kPad;
    hd::Image made;
    if (weights.layers.empty() || weights.scale != SCALE || std::any_of(s_Ordered.layers.begin(), s_Ordered.layers.end(), [](const auto& layer) { return layer.out > 64; })) {
        return made;
    }
    made.resize(rgb.w * SCALE, rgb.h * SCALE);
    std::vector<float> now, next;
    for (int top = 0; top < rgb.h; top += core) {
        for (int left = 0; left < rgb.w; left += core) {
            // The piece and as much round it as its points see.
            const int x0 = std::max(0, left - hd::kPad), y0 = std::max(0, top - hd::kPad);
            const int x1 = std::min(rgb.w, left + core + hd::kPad), y1 = std::min(rgb.h, top + core + hd::kPad);
            const int width = x1 - x0, height = y1 - y0;
            const size_t stride = static_cast<size_t>(width) + 2, points = stride * (static_cast<size_t>(height) + 2);
            now.assign(points * 3, 0.0f);
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    const uint8_t* const from = &rgb.px[(static_cast<size_t>(y0 + y) * static_cast<size_t>(rgb.w) + static_cast<size_t>(x0 + x)) * 4];
                    for (size_t c = 0; c < 3; c++) {
                        now[(static_cast<size_t>(y + 1) * stride + static_cast<size_t>(x + 1)) * 3 + c] = static_cast<float>(from[c]) / 255.0f;
                    }
                }
            }
            for (const Ordered::Layer& layer : s_Ordered.layers) {
                if (!mayGoOn()) {
                    return hd::Image();
                }
                next.assign(points * static_cast<size_t>(layer.out), 0.0f);
                s_Run(now.data(), next.data(), stride, width, height, layer.in, layer.out, layer.weights.data(), layer.bias.data(), layer.slope.data());
                now.swap(next);
            }
            const int right = std::min(rgb.w, left + core), bottom = std::min(rgb.h, top + core);
            for (int y = top * SCALE; y < bottom * SCALE; y++) {
                for (int x = left * SCALE; x < right * SCALE; x++) {
                    const int px = x / SCALE, py = y / SCALE, part = y % SCALE * SCALE + x % SCALE;
                    const float* const values = &now[(static_cast<size_t>(py - y0 + 1) * stride + static_cast<size_t>(px - x0 + 1)) * 48];
                    const uint8_t* const own = &rgb.px[(static_cast<size_t>(py) * static_cast<size_t>(rgb.w) + static_cast<size_t>(px)) * 4];
                    uint8_t* const out = &made.px[(static_cast<size_t>(y) * static_cast<size_t>(made.w) + static_cast<size_t>(x)) * 4];
                    for (int c = 0; c < 3; c++) {
                        const float value = values[c * SCALE * SCALE + part] + static_cast<float>(own[c]) / 255.0f;
                        out[c] = static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
                    }
                    out[3] = 255;
                }
            }
        }
    }
    return made;
}

}  // namespace linked
