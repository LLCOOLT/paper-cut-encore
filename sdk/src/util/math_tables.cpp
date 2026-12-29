// The numbers behind the estimate functions of util_MathEst.h and the sine table of g3d's animation blender.

#include <stdint.h>

#include "nn/util/util_MathEst.h"
#include "nn/util/util_Vector.h"

namespace nn {
namespace util {

extern const float FloatPi = 3.14159265358979323846f;

namespace detail {

extern const float FloatPi = 3.14159265358979323846f;
extern const float Float2Pi = 6.28318530717958647692f;
extern const float FloatPiDivided2 = 1.57079632679489661923f;
extern const float Float1Divided2Pi = 0.15915494309189533577f;
extern const float FloatDegree180 = 180.0f;

extern const float FloatUlp = 1.1920928955078125e-7f;  // 2^-23
// Chosen: below it, straight interpolation of two quaternions is as good as the spherical one.
extern const float FloatQuaternionEpsilon = 0.001f;

// Taylor series, up to x^11 and x^10, highest power first: their error over [-pi/2, pi/2] is below a float's.
extern const float SinCoefficients[5] = {
    static_cast<float>(1.0 / 39916800), static_cast<float>(1.0 / 362880), static_cast<float>(1.0 / 5040),
    static_cast<float>(1.0 / 120),      static_cast<float>(1.0 / 6),
};
extern const float CosCoefficients[5] = {
    static_cast<float>(1.0 / 3628800), static_cast<float>(1.0 / 40320), static_cast<float>(1.0 / 720),
    static_cast<float>(1.0 / 24),      static_cast<float>(1.0 / 2),
};
// A published fit, not a series (which converges too slowly at 1): Abramowitz and Stegun 4.4.49, atan x on [0, 1]
// with an error of at most 2e-8. Magnitudes; AtanEst alternates the signs.
extern const float AtanCoefficients[8] = {
    0.0028662257f, 0.0161657367f, 0.0429096138f, 0.0752896400f,
    0.1065626393f, 0.1420889944f, 0.1999355085f, 0.3333314528f,
};

// A full turn is 2^32.
extern const uint32_t AngleIndexHalfRound = 0x80000000u;

struct SinCosSample {
    float cosValue;
    float sinValue;
    float cosDelta;
    float sinDelta;
};

namespace {

constexpr double PI = 3.14159265358979323846;

// sin over [0, pi/2] by its series, so that the table is a compile-time constant.
constexpr double SinSeries(double x) {
    double term = x;
    double sum = x;
    for (int n = 3; n <= 23; n += 2) {
        term *= -x * x / (n * (n - 1));
        sum += term;
    }
    return sum;
}

// sin(2 pi step / 256), mirrored from the first quarter so that the zeros and ones are exact.
constexpr double SinStep(int step) {
    step &= 0xff;
    const bool negative = step >= 128;
    step &= 0x7f;
    step = step > 64 ? 128 - step : step;
    const double value = step == 64 ? 1.0 : SinSeries(step * (PI / 128));
    return negative ? -value : value;
}

constexpr SinCosSample MakeSample(int i) {
    const double c = SinStep(i + 64);
    const double s = SinStep(i);
    return {static_cast<float>(c), static_cast<float>(s), static_cast<float>(SinStep(i + 65) - c),
            static_cast<float>(SinStep(i + 1) - s)};
}

}  // namespace

#define SAMPLES_4(i) MakeSample(i), MakeSample(i + 1), MakeSample(i + 2), MakeSample(i + 3)
#define SAMPLES_16(i) SAMPLES_4(i), SAMPLES_4(i + 4), SAMPLES_4(i + 8), SAMPLES_4(i + 12)
#define SAMPLES_64(i) SAMPLES_16(i), SAMPLES_16(i + 16), SAMPLES_16(i + 32), SAMPLES_16(i + 48)

extern const SinCosSample SinCosSampleTable[256] = {SAMPLES_64(0), SAMPLES_64(64), SAMPLES_64(128),
                                                    SAMPLES_64(192)};

}  // namespace detail
}  // namespace util
}  // namespace nn
