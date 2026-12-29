// The exact constants of nn::util. They are built at compile time, so that the game's own global objects may copy
// them while the program starts.

#include "nn/util/util_Color.h"
#include "nn/util/util_MathEst.h"
#include "nn/util/util_Vector.h"

namespace nn {
namespace util {

// Not in the SDK's headers the game has; the game's decal renderer declares it this way.
struct MatrixRowMajor3x2fType {
    float32x2_t _m[3];
};
class MatrixRowMajor3x2f : public MatrixRowMajor3x2fType {
public:
    static const MatrixRowMajor3x2f ConstantIdentity;
};

namespace {

// Some of the classes have a constructor, so they can't be brace-initialized: copy the floats' bits instead.
struct Row {
    float f[4];
};
struct Rows {
    float f[4][4];
};

}  // namespace

const Vector2f Vector2f::ConstantZero = {{{0.0f, 0.0f}}};

const Vector3f Vector3f::ConstantZero = {{{0.0f, 0.0f, 0.0f, 0.0f}}};
const Vector3f Vector3f::ConstantOne = {{{1.0f, 1.0f, 1.0f, 0.0f}}};
const Vector3f Vector3f::ConstantUnitX = {{{1.0f, 0.0f, 0.0f, 0.0f}}};
const Vector3f Vector3f::ConstantUnitY = {{{0.0f, 1.0f, 0.0f, 0.0f}}};
const Vector3f Vector3f::ConstantUnitZ = {{{0.0f, 0.0f, 1.0f, 0.0f}}};

const Vector4f Vector4f::ConstantZero = __builtin_bit_cast(Vector4f, (Row{{0.0f, 0.0f, 0.0f, 0.0f}}));
const Vector4f Vector4f::ConstantOne = __builtin_bit_cast(Vector4f, (Row{{1.0f, 1.0f, 1.0f, 1.0f}}));
const Vector4f Vector4f::ConstantUnitX = __builtin_bit_cast(Vector4f, (Row{{1.0f, 0.0f, 0.0f, 0.0f}}));
const Vector4f Vector4f::ConstantUnitY = __builtin_bit_cast(Vector4f, (Row{{0.0f, 1.0f, 0.0f, 0.0f}}));
const Vector4f Vector4f::ConstantUnitZ = __builtin_bit_cast(Vector4f, (Row{{0.0f, 0.0f, 1.0f, 0.0f}}));
const Vector4f Vector4f::ConstantUnitW = __builtin_bit_cast(Vector4f, (Row{{0.0f, 0.0f, 0.0f, 1.0f}}));

const Quaternion Quaternion::ConstantIdentity = {{{0.0f, 0.0f, 0.0f, 1.0f}}};

const MatrixRowMajor3x2f MatrixRowMajor3x2f::ConstantIdentity = {{{{1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, 0.0f}}}};

const MatrixRowMajor4x3f MatrixRowMajor4x3f::ConstantZero = {
    {{{{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}}}};
const MatrixRowMajor4x3f MatrixRowMajor4x3f::ConstantIdentity = {
    {{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}}}}};
const MatrixRowMajor4x4f MatrixRowMajor4x4f::ConstantZero = __builtin_bit_cast(
    MatrixRowMajor4x4f, (Rows{{{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}}));
const MatrixRowMajor4x4f MatrixRowMajor4x4f::ConstantIdentity = __builtin_bit_cast(
    MatrixRowMajor4x4f, (Rows{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}));

const Color4u8 Color4u8::ConstantBlack = {0, 0, 0, 255};
const Color4u8 Color4u8::ConstantGray = {128, 128, 128, 255};
const Color4u8 Color4u8::ConstantWhite = {255, 255, 255, 255};
const Color4u8 Color4u8::ConstantRed = {255, 0, 0, 255};
const Color4u8 Color4u8::ConstantGreen = {0, 255, 0, 255};
const Color4u8 Color4u8::ConstantBlue = {0, 0, 255, 255};
const Color4u8 Color4u8::ConstantYellow = {255, 255, 0, 255};
const Color4u8 Color4u8::ConstantMagenta = {255, 0, 255, 255};
const Color4u8 Color4u8::ConstantCyan = {0, 255, 255, 255};

const float Color4u8::SrgbDefault = 1.0f / 2.2f;
const float Color4u8::LinearDefault = 2.2f;

const Color4f Color4f::ConstantBlack = {{0.0f, 0.0f, 0.0f, 1.0f}};
const Color4f Color4f::ConstantGray = {{0.5f, 0.5f, 0.5f, 1.0f}};
const Color4f Color4f::ConstantWhite = {{1.0f, 1.0f, 1.0f, 1.0f}};
const Color4f Color4f::ConstantRed = {{1.0f, 0.0f, 0.0f, 1.0f}};
const Color4f Color4f::ConstantGreen = {{0.0f, 1.0f, 0.0f, 1.0f}};
const Color4f Color4f::ConstantBlue = {{0.0f, 0.0f, 1.0f, 1.0f}};
const Color4f Color4f::ConstantYellow = {{1.0f, 1.0f, 0.0f, 1.0f}};
const Color4f Color4f::ConstantMagenta = {{1.0f, 0.0f, 1.0f, 1.0f}};
const Color4f Color4f::ConstantCyan = {{0.0f, 1.0f, 1.0f, 1.0f}};

const float Color4f::SrgbDefault = 1.0f / 2.2f;
const float Color4f::LinearDefault = 2.2f;

}  // namespace util
}  // namespace nn
