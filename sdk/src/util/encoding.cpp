// UTF-8 and UTF-16 conversion. Invalid input becomes U+FFFD, and a character that doesn't fit is left out whole.

#include "nn/util/util_CharacterEncoding.h"

#include <limits.h>

namespace nn {
namespace util {
namespace {

// The header declares no values and the game ignores the results; these follow the SDK's public order.
const CharacterEncodingResult SUCCESS = static_cast<CharacterEncodingResult>(0);
const CharacterEncodingResult INSUFFICIENT_LENGTH = static_cast<CharacterEncodingResult>(1);
const CharacterEncodingResult INVALID_FORMAT = static_cast<CharacterEncodingResult>(2);

const uint32_t REPLACEMENT = 0xfffd;

/** The character at `*src`, moving past it; reads nothing at `end` or beyond. */
uint32_t Decode(const u16** src, const u16* end, bool* valid) {
    const u16* p = *src;
    uint32_t c = *p++;
    if (c >= 0xd800 && c <= 0xdfff) {
        if (c <= 0xdbff && p != end && *p >= 0xdc00 && *p <= 0xdfff) {
            c = 0x10000 + ((c - 0xd800) << 10) + (*p++ - 0xdc00);
        } else {
            c = REPLACEMENT;
            *valid = false;
        }
    }
    *src = p;
    return c;
}

uint32_t Decode(const char** src, const char* end, bool* valid) {
    const unsigned char* p = reinterpret_cast<const unsigned char*>(*src);
    const uint32_t lead = *p++;
    int more = 0;
    uint32_t c = lead;
    // The first continuation byte's range rules out overlong forms, surrogates and values past U+10FFFF.
    unsigned low = 0x80;
    unsigned high = 0xbf;
    if (lead >= 0xc2 && lead <= 0xdf) {
        more = 1;
        c = lead & 0x1f;
    } else if (lead >= 0xe0 && lead <= 0xef) {
        more = 2;
        c = lead & 0x0f;
        low = lead == 0xe0 ? 0xa0 : 0x80;
        high = lead == 0xed ? 0x9f : 0xbf;
    } else if (lead >= 0xf0 && lead <= 0xf4) {
        more = 3;
        c = lead & 0x07;
        low = lead == 0xf0 ? 0x90 : 0x80;
        high = lead == 0xf4 ? 0x8f : 0xbf;
    } else if (lead >= 0x80) {
        c = REPLACEMENT;
        *valid = false;
    }
    for (int i = 0; i < more; i++) {
        if (reinterpret_cast<const char*>(p) == end || *p < low || *p > high) {
            c = REPLACEMENT;
            *valid = false;
            break;
        }
        c = c << 6 | (*p++ & 0x3f);
        low = 0x80;
        high = 0xbf;
    }
    *src = reinterpret_cast<const char*>(p);
    return c;
}

int Encode(uint32_t c, char* out) {
    if (c < 0x80) {
        out[0] = static_cast<char>(c);
        return 1;
    }
    const int length = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    for (int i = length - 1; i > 0; i--) {
        out[i] = static_cast<char>(0x80 | (c & 0x3f));
        c >>= 6;
    }
    out[0] = static_cast<char>((0xf00 >> length) | c);
    return length;
}

int Encode(uint32_t c, u16* out) {
    if (c < 0x10000) {
        out[0] = static_cast<u16>(c);
        return 1;
    }
    out[0] = static_cast<u16>(0xd800 + ((c - 0x10000) >> 10));
    out[1] = static_cast<u16>(0xdc00 + (c & 0x3ff));
    return 2;
}

// `srcLength` below 0 means up to the terminator. With `dst` null it only counts.
template <typename From, typename To>
CharacterEncodingResult Convert(To* dst, int dstLength, int* outLength, const From* src, int srcLength) {
    if (src == nullptr || (dst == nullptr && outLength == nullptr)) {
        return INVALID_FORMAT;
    }
    // Without a length, the terminator ends a sequence too: it is no continuation of anything.
    const From* end = srcLength < 0 ? nullptr : src + srcLength;
    CharacterEncodingResult result = SUCCESS;
    int length = 0;
    while (src != end && *src != 0) {
        bool valid = true;
        const uint32_t c = Decode(&src, end, &valid);
        To units[4];
        const int count = Encode(c, units);
        if (!valid) {
            result = INVALID_FORMAT;
        }
        // One place stays free for the terminator.
        if (dst != nullptr && count > dstLength - 1 - length) {
            result = INSUFFICIENT_LENGTH;
            break;
        }
        for (int i = 0; dst != nullptr && i < count; i++) {
            dst[length + i] = units[i];
        }
        length += count;
    }
    if (dst != nullptr && dstLength > 0) {
        dst[length] = 0;
    }
    if (outLength != nullptr) {
        *outLength = length;
    }
    return result;
}

}  // namespace

CharacterEncodingResult ConvertStringUtf16NativeToUtf8(char* dst, int dstLength, const u16* src, int srcLength) {
    // Here 0 too means up to the terminator, as the header says.
    return dst == nullptr ? INVALID_FORMAT
                          : Convert(dst, dstLength, nullptr, src, srcLength == 0 ? -1 : srcLength);
}

CharacterEncodingResult ConvertStringUtf16NativeToUtf8(char* dst, int dstLength, __attribute__((noescape)) const u16* src) {
    return dst == nullptr ? INVALID_FORMAT : Convert(dst, dstLength, nullptr, src, -1);
}

CharacterEncodingResult ConvertStringUtf8ToUtf16Native(u16* dst, int dstLength, const char* src) {
    return dst == nullptr ? INVALID_FORMAT : Convert(dst, dstLength, nullptr, src, -1);
}

CharacterEncodingResult ConvertStringUtf8ToUtf16Native(u16* dst, int dstLength, const char* src, int srcLength) {
    return dst == nullptr ? INVALID_FORMAT : Convert(dst, dstLength, nullptr, src, srcLength);
}

CharacterEncodingResult GetLengthOfConvertedStringUtf8ToUtf16Native(int* outLength, const char* src, int srcLength) {
    return Convert(static_cast<u16*>(nullptr), INT_MAX, outLength, src, srcLength);
}

CharacterEncodingResult GetLengthOfConvertedStringUtf16NativeToUtf8(int* outLength, const u16* src, int srcLength) {
    return Convert(static_cast<char*>(nullptr), INT_MAX, outLength, src, srcLength);
}

}  // namespace util
}  // namespace nn
