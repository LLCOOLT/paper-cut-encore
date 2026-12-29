#include "pcc/colour_filter.h"

namespace pcc {
namespace colour_filter {
namespace {

struct Matrix {
    float m[3][3];

    Matrix operator*(const Matrix& other) const {
        Matrix result = {};
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                for (int k = 0; k < 3; k++) {
                    result.m[i][j] += m[i][k] * other.m[k][j];
                }
            }
        }
        return result;
    }
};

const Matrix RGB_TO_LMS = {{{17.8824f, 43.5161f, 4.11935f}, {3.45565f, 27.1554f, 3.86714f}, {0.0299566f, 0.184309f, 1.46709f}}};
const Matrix LMS_TO_RGB = {{{0.0809444479f, -0.130504409f, 0.116721066f},
                            {-0.0102485335f, 0.0540193266f, -0.113614708f},
                            {-0.000365296938f, -0.00412161469f, 0.693511405f}}};
const Matrix MISSING[] = {
    {{{0.0f, 2.02344f, -2.52581f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}},
    {{{1.0f, 0.0f, 0.0f}, {0.494207f, 0.0f, 1.24827f}, {0.0f, 0.0f, 1.0f}}},
    {{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {-0.395913f, 0.801109f, 0.0f}}},
};
const Matrix SHIFT = {{{0.0f, 0.0f, 0.0f}, {0.7f, 1.0f, 0.0f}, {0.7f, 0.0f, 1.0f}}};

}  // namespace

bool ComputeMatrix(int kind, int strengthPercent, float out9[9]) {
    if (out9 == nullptr || kind <= KIND_OFF || kind > KIND_TRITANOPIA || strengthPercent <= 0) {
        return false;
    }
    const float strength = (strengthPercent > 100 ? 100 : strengthPercent) / 100.0f;
    const Matrix seen = LMS_TO_RGB * MISSING[kind - 1] * RGB_TO_LMS;
    Matrix lost = {};
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            lost.m[i][j] = (i == j ? 1.0f : 0.0f) - seen.m[i][j];
        }
    }
    const Matrix shifted = SHIFT * lost;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            out9[i * 3 + j] = (i == j ? 1.0f : 0.0f) + strength * shifted.m[i][j];
        }
    }
    return true;
}

}  // namespace colour_filter
}  // namespace pcc
