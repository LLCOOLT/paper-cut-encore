#include "pcc/colour_filter.h"

#include <cmath>
#include <initializer_list>

#include "check.h"

using namespace pcc::colour_filter;

namespace {

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

}  // namespace

int main() {
    float m[9] = {};
    float half[9] = {};

    // Off, invalid kind, non-positive strength, or null output return false.
    CHECK(!ComputeMatrix(KIND_OFF, 100, m));
    CHECK(!ComputeMatrix(-1, 100, m));
    CHECK(!ComputeMatrix(99, 100, m));
    CHECK(!ComputeMatrix(KIND_PROTANOPIA, 0, m));
    CHECK(!ComputeMatrix(KIND_PROTANOPIA, -25, m));
    CHECK(!ComputeMatrix(KIND_PROTANOPIA, 100, nullptr));

    // All three modes produce valid, non-identity matrices that preserve neutral grey (row sums ~= 1).
    for (int kind : {KIND_PROTANOPIA, KIND_DEUTERANOPIA, KIND_TRITANOPIA}) {
        CHECK(ComputeMatrix(kind, 100, m));
        for (int i = 0; i < 9; i++) {
            CHECK(std::isfinite(m[i]));
        }
        for (int row = 0; row < 3; row++) {
            const float sum = m[row * 3] + m[row * 3 + 1] + m[row * 3 + 2];
            CHECK(Near(sum, 1.0f, 0.01f));
        }

        // Strength interpolates linearly from identity and clamps above 100.
        CHECK(ComputeMatrix(kind, 50, half));
        for (int row = 0; row < 3; row++) {
            for (int col = 0; col < 3; col++) {
                const float id = row == col ? 1.0f : 0.0f;
                CHECK(Near(half[row * 3 + col], id + 0.5f * (m[row * 3 + col] - id)));
            }
        }
        float clamped[9] = {};
        CHECK(ComputeMatrix(kind, 150, clamped));
        for (int i = 0; i < 9; i++) {
            CHECK(Near(clamped[i], m[i]));
        }
    }

    // Modes differ from each other.
    float prot[9] = {}, deut[9] = {}, trit[9] = {};
    CHECK(ComputeMatrix(KIND_PROTANOPIA, 100, prot));
    CHECK(ComputeMatrix(KIND_DEUTERANOPIA, 100, deut));
    CHECK(ComputeMatrix(KIND_TRITANOPIA, 100, trit));
    bool protVsDeut = false, protVsTrit = false;
    for (int i = 0; i < 9; i++) {
        protVsDeut = protVsDeut || !Near(prot[i], deut[i], 1e-3f);
        protVsTrit = protVsTrit || !Near(prot[i], trit[i], 1e-3f);
    }
    CHECK(protVsDeut);
    CHECK(protVsTrit);

    return Finish();
}
