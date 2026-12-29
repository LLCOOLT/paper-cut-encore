#include <math.h>
#include <string.h>

#include <algorithm>

#include "check.h"
#include "nn/gfx/gfx_Texture.h"
#include "nn/util/util_BitArray.h"
#include "nn/util/util_CharacterEncoding.h"
#include "nn/util/util_Color.h"
#include "nn/util/util_FormatString.h"
#include "nn/util/util_MathEst.h"
#include "nn/util/util_Vector.h"

namespace util = nn::util;

namespace nn {
namespace util {
struct MatrixRowMajor3x2fType {
    float32x2_t _m[3];
};
class MatrixRowMajor3x2f : public MatrixRowMajor3x2fType {
public:
    static const MatrixRowMajor3x2f ConstantIdentity;
};
namespace detail {
extern const uint32_t AngleIndexHalfRound;
struct SinCosSample {
    float cosValue;
    float sinValue;
    float cosDelta;
    float sinDelta;
};
extern const SinCosSample SinCosSampleTable[];
}  // namespace detail
}  // namespace util
}  // namespace nn

static bool Is(float32x4_t v, float x, float y, float z, float w) {
    return vgetq_lane_f32(v, 0) == x && vgetq_lane_f32(v, 1) == y && vgetq_lane_f32(v, 2) == z &&
           vgetq_lane_f32(v, 3) == w;
}

static void TestConstants() {
    CHECK(vget_lane_f32(util::Vector2f::ConstantZero._v, 1) == 0.0f);
    CHECK(Is(util::Vector3f::ConstantZero._v, 0, 0, 0, 0));
    CHECK(Is(util::Vector3f::ConstantOne._v, 1, 1, 1, 0));
    CHECK(Is(util::Vector3f::ConstantUnitX._v, 1, 0, 0, 0));
    CHECK(Is(util::Vector3f::ConstantUnitY._v, 0, 1, 0, 0));
    CHECK(Is(util::Vector3f::ConstantUnitZ._v, 0, 0, 1, 0));
    CHECK(Is(util::Vector4f::ConstantZero._v, 0, 0, 0, 0));
    CHECK(Is(util::Vector4f::ConstantOne._v, 1, 1, 1, 1));
    CHECK(Is(util::Vector4f::ConstantUnitX._v, 1, 0, 0, 0));
    CHECK(Is(util::Vector4f::ConstantUnitY._v, 0, 1, 0, 0));
    CHECK(Is(util::Vector4f::ConstantUnitZ._v, 0, 0, 1, 0));
    CHECK(Is(util::Vector4f::ConstantUnitW._v, 0, 0, 0, 1));
    CHECK(Is(util::Quaternion::ConstantIdentity._v, 0, 0, 0, 1));
    CHECK(vget_lane_f32(util::MatrixRowMajor3x2f::ConstantIdentity._m[1], 1) == 1.0f);
    for (int row = 0; row < 4; row++) {
        const float x = row == 0, y = row == 1, z = row == 2, w = row == 3;
        CHECK(Is(util::MatrixRowMajor4x4f::ConstantIdentity._m.val[row], x, y, z, w));
        CHECK(Is(util::MatrixRowMajor4x3f::ConstantIdentity._m.val[row], x, y, z, 0));
        CHECK(Is(util::MatrixRowMajor4x4f::ConstantZero._m.val[row], 0, 0, 0, 0));
        CHECK(Is(util::MatrixRowMajor4x3f::ConstantZero._m.val[row], 0, 0, 0, 0));
    }
    const util::Color4u8 u8[] = {util::Color4u8::ConstantBlack,   util::Color4u8::ConstantGray,
                                 util::Color4u8::ConstantWhite,   util::Color4u8::ConstantRed,
                                 util::Color4u8::ConstantGreen,   util::Color4u8::ConstantBlue,
                                 util::Color4u8::ConstantYellow,  util::Color4u8::ConstantMagenta,
                                 util::Color4u8::ConstantCyan};
    const util::Color4f f[] = {util::Color4f::ConstantBlack,  util::Color4f::ConstantGray,
                               util::Color4f::ConstantWhite,  util::Color4f::ConstantRed,
                               util::Color4f::ConstantGreen,  util::Color4f::ConstantBlue,
                               util::Color4f::ConstantYellow, util::Color4f::ConstantMagenta,
                               util::Color4f::ConstantCyan};
    for (int i = 0; i < 9; i++) {
        CHECK(fabsf(u8[i].r / 255.0f - vgetq_lane_f32(f[i].v, 0)) < 0.01f);
        CHECK(fabsf(u8[i].g / 255.0f - vgetq_lane_f32(f[i].v, 1)) < 0.01f);
        CHECK(fabsf(u8[i].b / 255.0f - vgetq_lane_f32(f[i].v, 2)) < 0.01f);
        CHECK(u8[i].a == 255 && vgetq_lane_f32(f[i].v, 3) == 1.0f);
    }
    CHECK(util::Color4f::SrgbDefault * util::Color4f::LinearDefault == 1.0f);
    CHECK(util::Color4u8::SrgbDefault == util::Color4f::SrgbDefault);
    CHECK(util::Color4u8::LinearDefault == util::Color4f::LinearDefault);
    CHECK(util::FloatPi == util::detail::FloatPi && util::detail::FloatPi == static_cast<float>(M_PI));
    CHECK(util::detail::Float2Pi == 2 * util::detail::FloatPi);
    CHECK(util::detail::FloatPiDivided2 == util::detail::FloatPi / 2);
    CHECK(fabsf(util::detail::Float1Divided2Pi * util::detail::Float2Pi - 1) < 1e-6f);
    CHECK(util::detail::FloatDegree180 == 180.0f);
    CHECK(1.0f + util::detail::FloatUlp > 1.0f && 1.0f + util::detail::FloatUlp / 2 == 1.0f);
    CHECK(util::detail::FloatQuaternionEpsilon > 0);
}

static void TestMath() {
    double sinError = 0, cosError = 0, atanError = 0, atan2Error = 0, arcError = 0, tableError = 0, vectorError = 0;
    for (int i = -100000; i <= 100000; i++) {
        const float x = i * 0.0001f;  // -10 to 10
        sinError = std::max(sinError, fabs(util::SinEst(x) - sin(static_cast<double>(x))));
        cosError = std::max(cosError, fabs(util::CosEst(x) - cos(static_cast<double>(x))));
        atanError = std::max(atanError, fabs(util::AtanEst(x) - atan(static_cast<double>(x))));
        const float y = sinf(x * 3), z = cosf(x * 7) * 2;
        atan2Error = std::max(atan2Error, fabs(util::Atan2Est(y, z) - atan2(static_cast<double>(y), z)));
        const float unit = x * 0.1f;
        arcError = std::max(arcError, fabs(util::AsinEst(unit) - asin(static_cast<double>(unit))));
        arcError = std::max(arcError, fabs(util::AcosEst(unit) - acos(static_cast<double>(unit))));

        float32x4_t s, c;
        util::neon::VectorSinCosEst(&s, &c, vdupq_n_f32(x));
        vectorError = std::max(vectorError, fabs(vgetq_lane_f32(s, 2) - sin(static_cast<double>(x))));
        vectorError = std::max(vectorError, fabs(vgetq_lane_f32(c, 1) - cos(static_cast<double>(x))));

        const uint32_t angle = static_cast<uint32_t>(static_cast<int64_t>(
            x * (static_cast<float>(util::detail::AngleIndexHalfRound) / util::detail::FloatPi)));
        const util::detail::SinCosSample& sample = util::detail::SinCosSampleTable[angle >> 24];
        const float rest = static_cast<float>(angle & 0xffffff) / 0x1000000;
        tableError = std::max(tableError, fabs(sample.sinValue + sample.sinDelta * rest - sin(static_cast<double>(x))));
        tableError = std::max(tableError, fabs(sample.cosValue + sample.cosDelta * rest - cos(static_cast<double>(x))));
    }
    printf("max errors: sin %.2g cos %.2g atan %.2g atan2 %.2g asin/acos %.2g vector %.2g table %.2g\n", sinError,
           cosError, atanError, atan2Error, arcError, vectorError, tableError);
    // -10 to 10 includes the rounding of the angle's reduction, about 1e-6.
    CHECK(sinError < 3e-6);
    CHECK(cosError < 3e-6);
    CHECK(vectorError < 3e-6);
    CHECK(atanError < 5e-7);
    CHECK(atan2Error < 6e-7);
    CHECK(arcError < 1e-6);
    // Straight lines between 256 samples: at most (2 pi / 256)^2 / 8 = 7.5e-5.
    CHECK(tableError < 8e-5);
    CHECK(util::detail::SinCosSampleTable[0].cosValue == 1.0f && util::detail::SinCosSampleTable[0].sinValue == 0.0f);
    CHECK(util::detail::SinCosSampleTable[64].cosValue == 0.0f && util::detail::SinCosSampleTable[64].sinValue == 1.0f);
}

static void TestEncoding() {
    // "A", e-acute, a CJK character and one beyond the BMP.
    const char* text = "A\xc3\xa9\xe3\x81\x82\xf0\x9f\x98\x80";
    const u16 wide[] = {0x41, 0xe9, 0x3042, 0xd83d, 0xde00, 0};
    u16 out16[16];
    char out8[32];
    int length = -1;
    CHECK(util::ConvertStringUtf8ToUtf16Native(out16, 16, text) == 0 && memcmp(out16, wide, sizeof(wide)) == 0);
    CHECK(util::ConvertStringUtf16NativeToUtf8(out8, 32, wide) == 0 && strcmp(out8, text) == 0);
    CHECK(util::GetLengthOfConvertedStringUtf8ToUtf16Native(&length, text, static_cast<int>(strlen(text))) == 0 &&
          length == 5);
    CHECK(util::GetLengthOfConvertedStringUtf16NativeToUtf8(&length, wide, 5) == 0 && length == 10);
    CHECK(util::GetLengthOfConvertedStringUtf16NativeToUtf8(&length, wide, 0) == 0 && length == 0);
    CHECK(util::ConvertStringUtf16NativeToUtf8(out8, 32, wide, 2) == 0 && strcmp(out8, "A\xc3\xa9") == 0);
    CHECK(util::ConvertStringUtf16NativeToUtf8(out8, 32, wide, 0) == 0 && strcmp(out8, text) == 0);
    CHECK(util::ConvertStringUtf8ToUtf16Native(out16, 16, text, 3) == 0 && out16[1] == 0xe9 && out16[2] == 0);
    // No room: whole characters only, always terminated, nothing written past the length.
    memset(out8, 'x', sizeof(out8));
    CHECK(util::ConvertStringUtf16NativeToUtf8(out8, 3, wide) == 1 && strcmp(out8, "A") == 0 && out8[3] == 'x');
    CHECK(util::ConvertStringUtf8ToUtf16Native(out16, 5, text) == 1 && out16[3] == 0);
    CHECK(util::ConvertStringUtf16NativeToUtf8(out8, 0, wide) == 1 && out8[0] == 'A');
    // Invalid input becomes U+FFFD.
    const u16 lone[] = {0xd800, 0x41, 0xdc00, 0};
    CHECK(util::ConvertStringUtf16NativeToUtf8(out8, 32, lone) == 2 &&
          strcmp(out8, "\xef\xbf\xbd" "A" "\xef\xbf\xbd") == 0);
    CHECK(util::ConvertStringUtf16NativeToUtf8(out8, 32, wide, 4) == 2);  // cut inside a pair
    for (const char* bad : {"\x80", "\xc0\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe3\x81", "\xff"}) {
        CHECK(util::ConvertStringUtf8ToUtf16Native(out16, 16, bad) == 2 && out16[0] == 0xfffd);
    }
    CHECK(util::GetLengthOfConvertedStringUtf8ToUtf16Native(&length, "a\xe3\x81" "b", 4) == 2 && length == 3);
}

static void TestMisc() {
    char buffer[8];
    CHECK(util::SNPrintf(buffer, sizeof(buffer), "%s-%03d-%s", "abc", 7, "tail") == 12);
    CHECK(strcmp(buffer, "abc-007") == 0);
    uint64_t words[3] = {~0ull, ~0ull, ~0ull};
    struct {
        uint64_t* words;
        int32_t count;
    } bits = {words, 65};
    reinterpret_cast<util::BitArray*>(&bits)->reset();
    CHECK(words[0] == 0 && words[1] == 0 && words[2] == ~0ull);
    util::BinaryBlockHeader header = {};
    header.reserved[8] = 0x34;
    header.reserved[9] = 0x12;
    CHECK(header.GetBlockSize() == 0x1234);
}

int main() {
    TestConstants();
    TestMath();
    TestEncoding();
    TestMisc();
    return Report("test_util");
}
