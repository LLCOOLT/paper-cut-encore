#include "pictures.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>

#if defined(_WIN32)
#include "../shared/windows_headers.h"

#include <objbase.h>
#include <wincodec.h>
#else
#include <zlib.h>
#endif

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

const u32 SIZE_MAX_PICTURE = 16384;  // what every graphics card for this game can take

// The numbers of nn::gfx for channels.
const u32 RGBA8 = 0x0b, BGRA8 = 0x0c, BC1 = 0x1a, BC2 = 0x1b, BC3 = 0x1c, BC4 = 0x1d, BC5 = 0x1e, BC7 = 0x20, ASTC_4X4 = 0x2d;

bool Complain(const stdfs::path& file, const char* why) {
    fprintf(stderr, "[mods] %s: %s\n", file.u8string().c_str(), why);
    return false;
}

/** Adds the smaller sizes, each pixel the average of four; clear ones count by how much of them there is. */
void AddLevels(Picture* picture) {
    for (u32 width = picture->width, height = picture->height; width > 1 || height > 1;) {
        const u32 nextWidth = std::max(width / 2, 1u), nextHeight = std::max(height / 2, 1u);
        const std::vector<u8>& from = picture->levels.back();
        std::vector<u8> to(static_cast<size_t>(nextWidth) * nextHeight * 4);
        for (u32 y = 0; y < nextHeight; y++) {
            for (u32 x = 0; x < nextWidth; x++) {
                u32 sum[4] = {}, plain[3] = {};
                for (u32 i = 0; i < 4; i++) {
                    const size_t column = std::min(x * 2 + (i & 1), width - 1), row = std::min(y * 2 + (i >> 1), height - 1);
                    const u8* pixel = &from[(row * width + column) * 4];
                    for (u32 c = 0; c < 3; c++) {
                        sum[c] += pixel[c] * pixel[3];
                        plain[c] += pixel[c];
                    }
                    sum[3] += pixel[3];
                }
                u8* pixel = &to[(static_cast<size_t>(y) * nextWidth + x) * 4];
                for (u32 c = 0; c < 3; c++) {
                    pixel[c] = static_cast<u8>(sum[3] != 0 ? sum[c] / sum[3] : plain[c] / 4);
                }
                pixel[3] = static_cast<u8>(sum[3] / 4);
            }
        }
        picture->levels.push_back(std::move(to));
        width = nextWidth;
        height = nextHeight;
    }
}

#if defined(_WIN32)
template <class T>
struct ComPointer {
    T* object = nullptr;
    ~ComPointer() {
        if (object != nullptr) {
            object->Release();
        }
    }
    T* operator->() const { return object; }
};

/** Reads a .png with the part of Windows for pictures. */
bool ReadPng(const stdfs::path& file, Picture* picture) {
    // Any thread of the game may be the one that loads. One that has used it in another way already can use this, too.
    const HRESULT entered = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const auto read = [&]() -> bool {
        ComPointer<IWICImagingFactory> factory;
        ComPointer<IWICBitmapDecoder> decoder;
        ComPointer<IWICBitmapFrameDecode> frame;
        ComPointer<IWICFormatConverter> converter;
        // {CACAF262-9370-4615-A13B-9F5539DA4C0A} and {F5C7AD2D-6A8D-43DD-A7A8-A29935261AE9}
        const GUID factoryClass = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
        const GUID rgba = {0xf5c7ad2d, 0x6a8d, 0x43dd, {0xa7, 0xa8, 0xa2, 0x99, 0x35, 0x26, 0x1a, 0xe9}};
        UINT width = 0, height = 0;
        if (FAILED(CoCreateInstance(factoryClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory.object))) ||
            FAILED(factory->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder.object)) ||
            FAILED(decoder->GetFrame(0, &frame.object)) || FAILED(factory->CreateFormatConverter(&converter.object)) ||
            FAILED(converter->Initialize(frame.object, rgba, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) ||
            FAILED(converter->GetSize(&width, &height)) || width == 0 || height == 0 || width > SIZE_MAX_PICTURE || height > SIZE_MAX_PICTURE) {
            return false;
        }
        std::vector<u8> pixels(static_cast<size_t>(width) * height * 4);
        if (FAILED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data()))) {
            return false;
        }
        picture->channels = RGBA8;
        picture->width = width;
        picture->height = height;
        picture->levels.push_back(std::move(pixels));
        return true;
    };
    const bool isRead = read();
    if (SUCCEEDED(entered)) {
        CoUninitialize();
    }
    if (!isRead) {
        return Complain(file, "this picture can't be read");
    }
    AddLevels(picture);
    return true;
}
#else
u32 ReadBe32(const u8* p) {
    return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) | (static_cast<u32>(p[2]) << 8) | static_cast<u32>(p[3]);
}

u32 ReadBe16(const u8* p) { return (static_cast<u32>(p[0]) << 8) | static_cast<u32>(p[1]); }

uLong ComputeChunkCrc(const u8* data, size_t size) {
    uLong crc = crc32(0L, Z_NULL, 0);
    size_t offset = 0;
    while (offset < size) {
        const uInt chunk = static_cast<uInt>(std::min<size_t>(size - offset, 0x40000000u));
        crc = crc32(crc, data + offset, chunk);
        offset += chunk;
    }
    return crc;
}

u8 ScaleSampleTo8(u32 value, u32 bitDepth) {
    switch (bitDepth) {
    case 1: return value != 0 ? 255 : 0;
    case 2: return static_cast<u8>(value * 85u);
    case 4: return static_cast<u8>(value * 17u);
    case 8: return static_cast<u8>(value);
    case 16: return static_cast<u8>((value + 128u) / 257u);
    default: return 0;
    }
}

u32 ReadPackedSample(const u8* row, u32 x, u32 bitDepth) {
    switch (bitDepth) {
    case 1: return (row[x >> 3] >> (7u - (x & 7u))) & 1u;
    case 2: return (row[x >> 2] >> ((3u - (x & 3u)) * 2u)) & 3u;
    case 4: return (row[x >> 1] >> ((1u - (x & 1u)) * 4u)) & 15u;
    case 8: return row[x];
    default: return 0;
    }
}

struct ZlibInflateGuard {
    z_stream stream = {};
    bool initialized = false;
    ~ZlibInflateGuard() {
        if (initialized) {
            inflateEnd(&stream);
        }
    }
};

/** Reads a .png (RFC 2083) to RGBA8 using zlib. */
bool ReadPng(const stdfs::path& file, Picture* picture) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream.is_open()) {
        return Complain(file, "this picture can't be read");
    }
    const std::vector<u8> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (stream.bad()) {
        return Complain(file, "this picture can't be read");
    }
    static const u8 kSignature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (bytes.size() < sizeof(kSignature) || memcmp(bytes.data(), kSignature, sizeof(kSignature)) != 0) {
        return Complain(file, "this is no .png file");
    }

    u32 width = 0, height = 0, bitDepth = 0, colorType = 0, interlace = 0, channels = 0;
    bool hasIhdr = false, hasPlte = false, hasTrns = false, hasIend = false;
    bool sawIdat = false, idatClosed = false;
    u32 paletteCount = 0;
    u8 palette[256 * 3] = {};
    u8 paletteAlpha[256];
    memset(paletteAlpha, 255, sizeof(paletteAlpha));
    u32 trnsGray = 0, trnsR = 0, trnsG = 0, trnsB = 0;
    std::vector<u8> idat;

    size_t pos = sizeof(kSignature);
    while (pos < bytes.size()) {
        if (bytes.size() - pos < 12) {
            return Complain(file, "this .png file is truncated");
        }
        const size_t chunkStart = pos;
        const u32 chunkLen = ReadBe32(&bytes[pos]);
        const u8* type = &bytes[pos + 4];
        if (static_cast<size_t>(chunkLen) > bytes.size() - pos - 12) {
            return Complain(file, "this .png file is truncated");
        }
        const u8* data = &bytes[pos + 8];
        const u32 storedCrc = ReadBe32(&bytes[pos + 8 + chunkLen]);
        const u32 computedCrc = static_cast<u32>(ComputeChunkCrc(&bytes[chunkStart + 4], 4 + static_cast<size_t>(chunkLen)));
        if (storedCrc != computedCrc) {
            return Complain(file, "this .png file is corrupted");
        }
        pos += 12 + static_cast<size_t>(chunkLen);

        const bool isIhdr = memcmp(type, "IHDR", 4) == 0;
        const bool isPlte = memcmp(type, "PLTE", 4) == 0;
        const bool isTrns = memcmp(type, "tRNS", 4) == 0;
        const bool isIdat = memcmp(type, "IDAT", 4) == 0;
        const bool isIend = memcmp(type, "IEND", 4) == 0;

        if (!hasIhdr) {
            if (!isIhdr || chunkLen != 13) {
                return Complain(file, "this .png file has an invalid header");
            }
            width = ReadBe32(data);
            height = ReadBe32(data + 4);
            bitDepth = data[8];
            colorType = data[9];
            const u32 compression = data[10];
            const u32 filterMethod = data[11];
            interlace = data[12];
            if (width == 0 || height == 0 || width > SIZE_MAX_PICTURE || height > SIZE_MAX_PICTURE || compression != 0 ||
                filterMethod != 0 || interlace > 1) {
                return Complain(file, "this kind of .png file isn't supported");
            }
            switch (colorType) {
            case 0:
                if (bitDepth != 1 && bitDepth != 2 && bitDepth != 4 && bitDepth != 8 && bitDepth != 16) {
                    return Complain(file, "this .png file has an invalid bit depth");
                }
                channels = 1;
                break;
            case 2:
                if (bitDepth != 8 && bitDepth != 16) {
                    return Complain(file, "this .png file has an invalid bit depth");
                }
                channels = 3;
                break;
            case 3:
                if (bitDepth != 1 && bitDepth != 2 && bitDepth != 4 && bitDepth != 8) {
                    return Complain(file, "this .png file has an invalid bit depth");
                }
                channels = 1;
                break;
            case 4:
                if (bitDepth != 8 && bitDepth != 16) {
                    return Complain(file, "this .png file has an invalid bit depth");
                }
                channels = 2;
                break;
            case 6:
                if (bitDepth != 8 && bitDepth != 16) {
                    return Complain(file, "this .png file has an invalid bit depth");
                }
                channels = 4;
                break;
            default: return Complain(file, "this .png file has an invalid color type");
            }
            hasIhdr = true;
            continue;
        }

        if (isIhdr) {
            return Complain(file, "this .png file has a duplicate header");
        }
        if (sawIdat && !isIdat) {
            idatClosed = true;
        }
        if (isPlte) {
            if (hasPlte || sawIdat || colorType == 0 || colorType == 4 || chunkLen == 0 || chunkLen % 3 != 0 || chunkLen > 256 * 3) {
                return Complain(file, "this .png file has an invalid palette");
            }
            paletteCount = chunkLen / 3;
            memcpy(palette, data, chunkLen);
            hasPlte = true;
        } else if (isTrns) {
            if (hasTrns || sawIdat) {
                return Complain(file, "this .png file has invalid transparency data");
            }
            if (colorType == 0) {
                if (chunkLen != 2) {
                    return Complain(file, "this .png file has invalid transparency data");
                }
                trnsGray = ReadBe16(data);
            } else if (colorType == 2) {
                if (chunkLen != 6) {
                    return Complain(file, "this .png file has invalid transparency data");
                }
                trnsR = ReadBe16(data);
                trnsG = ReadBe16(data + 2);
                trnsB = ReadBe16(data + 4);
            } else if (colorType == 3) {
                if (!hasPlte || chunkLen > paletteCount) {
                    return Complain(file, "this .png file has invalid transparency data");
                }
                memcpy(paletteAlpha, data, chunkLen);
            } else {
                return Complain(file, "this .png file has invalid transparency data");
            }
            hasTrns = true;
        } else if (isIdat) {
            if (idatClosed) {
                return Complain(file, "this .png file has non-consecutive image data");
            }
            if (chunkLen > 0) {
                idat.insert(idat.end(), data, data + chunkLen);
            }
            sawIdat = true;
        } else if (isIend) {
            if (chunkLen != 0 || !sawIdat) {
                return Complain(file, "this .png file is invalid");
            }
            hasIend = true;
            break;
        } else if ((type[0] & 0x20u) == 0) {
            return Complain(file, "this .png file uses an unsupported feature");
        }
    }

    if (!hasIhdr || !hasIend || idat.empty() || (colorType == 3 && !hasPlte)) {
        return Complain(file, "this .png file is incomplete");
    }

    struct Pass {
        u32 x0, y0, dx, dy;
    };
    static const Pass kNonePass[1] = {{0, 0, 1, 1}};
    static const Pass kAdam7Passes[7] = {
        {0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2},
    };
    const Pass* passes = interlace == 1 ? kAdam7Passes : kNonePass;
    const int passCount = interlace == 1 ? 7 : 1;

    const uint64_t bitsPerPixel = static_cast<uint64_t>(channels) * bitDepth;
    const size_t filterBpp = static_cast<size_t>((bitsPerPixel + 7) / 8);
    // Exact upper bound prevents decompression bombs from allocating beyond the image size.
    const uint64_t maxExpected = (static_cast<uint64_t>(SIZE_MAX_PICTURE) * 8u + 1u) * SIZE_MAX_PICTURE * 2u;
    uint64_t expectedSize64 = 0;
    for (int p = 0; p < passCount; p++) {
        const Pass& pass = passes[p];
        const u32 pw = width > pass.x0 ? (width - pass.x0 + pass.dx - 1) / pass.dx : 0;
        const u32 ph = height > pass.y0 ? (height - pass.y0 + pass.dy - 1) / pass.dy : 0;
        if (pw == 0 || ph == 0) {
            continue;
        }
        const uint64_t rowBytes = (static_cast<uint64_t>(pw) * bitsPerPixel + 7) / 8;
        if (rowBytes >= maxExpected || static_cast<uint64_t>(ph) > maxExpected / (rowBytes + 1u)) {
            return Complain(file, "this .png file is too large");
        }
        const uint64_t passBytes = (rowBytes + 1u) * static_cast<uint64_t>(ph);
        if (passBytes > maxExpected - expectedSize64 || passBytes > std::numeric_limits<size_t>::max() - expectedSize64) {
            return Complain(file, "this .png file is too large");
        }
        expectedSize64 += passBytes;
    }

    const size_t expectedSize = static_cast<size_t>(expectedSize64);
    std::vector<u8> raw(expectedSize);
    ZlibInflateGuard guard;
    if (inflateInit(&guard.stream) != Z_OK) {
        return Complain(file, "this picture can't be read");
    }
    guard.initialized = true;

    size_t inOffset = 0;
    size_t outOffset = 0;
    u8 extra = 0;
    for (;;) {
        if (guard.stream.avail_in == 0 && inOffset < idat.size()) {
            const uInt chunk = static_cast<uInt>(std::min<size_t>(idat.size() - inOffset, 0x40000000u));
            guard.stream.next_in = const_cast<Bytef*>(idat.data() + inOffset);
            guard.stream.avail_in = chunk;
            inOffset += chunk;
        }
        int zret;
        if (outOffset < raw.size()) {
            const uInt chunk = static_cast<uInt>(std::min<size_t>(raw.size() - outOffset, 0x40000000u));
            guard.stream.next_out = raw.data() + outOffset;
            guard.stream.avail_out = chunk;
            zret = inflate(&guard.stream, Z_NO_FLUSH);
            outOffset += chunk - guard.stream.avail_out;
        } else {
            guard.stream.next_out = &extra;
            guard.stream.avail_out = 1;
            zret = inflate(&guard.stream, Z_NO_FLUSH);
            if (guard.stream.avail_out == 0) {
                return Complain(file, "this .png file has too much image data");
            }
        }
        if (zret == Z_STREAM_END) {
            break;
        }
        if (zret != Z_OK) {
            return Complain(file, "this .png file is corrupted");
        }
    }
    if (outOffset != raw.size()) {
        return Complain(file, "this .png file is incomplete");
    }

    const uint64_t pixelCount64 = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
    if (pixelCount64 > std::numeric_limits<size_t>::max() / 4u) {
        return Complain(file, "this .png file is too large");
    }
    std::vector<u8> pixels(static_cast<size_t>(pixelCount64 * 4u));

    size_t rawOffset = 0;
    for (int p = 0; p < passCount; p++) {
        const Pass& pass = passes[p];
        const u32 pw = width > pass.x0 ? (width - pass.x0 + pass.dx - 1) / pass.dx : 0;
        const u32 ph = height > pass.y0 ? (height - pass.y0 + pass.dy - 1) / pass.dy : 0;
        if (pw == 0 || ph == 0) {
            continue;
        }
        const size_t rowBytes = static_cast<size_t>((static_cast<uint64_t>(pw) * bitsPerPixel + 7) / 8);
        const u8* prevRow = nullptr;
        for (u32 y = 0; y < ph; y++) {
            const u8 filter = raw[rawOffset++];
            u8* curRow = &raw[rawOffset];
            rawOffset += rowBytes;
            switch (filter) {
            case 0: break;
            case 1:
                for (size_t i = filterBpp; i < rowBytes; i++) {
                    curRow[i] = static_cast<u8>(curRow[i] + curRow[i - filterBpp]);
                }
                break;
            case 2:
                if (prevRow != nullptr) {
                    for (size_t i = 0; i < rowBytes; i++) {
                        curRow[i] = static_cast<u8>(curRow[i] + prevRow[i]);
                    }
                }
                break;
            case 3:
                for (size_t i = 0; i < rowBytes; i++) {
                    const u32 a = i >= filterBpp ? curRow[i - filterBpp] : 0u;
                    const u32 b = prevRow != nullptr ? prevRow[i] : 0u;
                    curRow[i] = static_cast<u8>(curRow[i] + ((a + b) >> 1));
                }
                break;
            case 4:
                for (size_t i = 0; i < rowBytes; i++) {
                    const int a = i >= filterBpp ? static_cast<int>(curRow[i - filterBpp]) : 0;
                    const int b = prevRow != nullptr ? static_cast<int>(prevRow[i]) : 0;
                    const int c = (prevRow != nullptr && i >= filterBpp) ? static_cast<int>(prevRow[i - filterBpp]) : 0;
                    const int pred = a + b - c;
                    const int pa = abs(pred - a);
                    const int pb = abs(pred - b);
                    const int pc = abs(pred - c);
                    const int pr = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                    curRow[i] = static_cast<u8>(curRow[i] + static_cast<u8>(pr));
                }
                break;
            default: return Complain(file, "this .png file has an invalid scanline filter");
            }
            prevRow = curRow;

            const size_t dstY = static_cast<size_t>(pass.y0 + y * pass.dy);
            for (u32 x = 0; x < pw; x++) {
                const size_t dstX = static_cast<size_t>(pass.x0 + x * pass.dx);
                u8* out = &pixels[(dstY * width + dstX) * 4u];
                switch (colorType) {
                case 0: {
                    const u32 g = bitDepth == 16 ? ReadBe16(&curRow[static_cast<size_t>(x) * 2u]) : ReadPackedSample(curRow, x, bitDepth);
                    const u8 g8 = ScaleSampleTo8(g, bitDepth);
                    out[0] = g8;
                    out[1] = g8;
                    out[2] = g8;
                    out[3] = (hasTrns && g == trnsGray) ? 0 : 255;
                    break;
                }
                case 2: {
                    const size_t src = static_cast<size_t>(x) * (bitDepth == 16 ? 6u : 3u);
                    const u32 r = bitDepth == 16 ? ReadBe16(&curRow[src]) : curRow[src];
                    const u32 g = bitDepth == 16 ? ReadBe16(&curRow[src + 2u]) : curRow[src + 1u];
                    const u32 b = bitDepth == 16 ? ReadBe16(&curRow[src + 4u]) : curRow[src + 2u];
                    out[0] = ScaleSampleTo8(r, bitDepth);
                    out[1] = ScaleSampleTo8(g, bitDepth);
                    out[2] = ScaleSampleTo8(b, bitDepth);
                    out[3] = (hasTrns && r == trnsR && g == trnsG && b == trnsB) ? 0 : 255;
                    break;
                }
                case 3: {
                    const u32 idx = ReadPackedSample(curRow, x, bitDepth);
                    if (idx >= paletteCount) {
                        return Complain(file, "this .png file has an invalid palette index");
                    }
                    out[0] = palette[idx * 3u];
                    out[1] = palette[idx * 3u + 1u];
                    out[2] = palette[idx * 3u + 2u];
                    out[3] = paletteAlpha[idx];
                    break;
                }
                case 4: {
                    const size_t src = static_cast<size_t>(x) * (bitDepth == 16 ? 4u : 2u);
                    const u32 g = bitDepth == 16 ? ReadBe16(&curRow[src]) : curRow[src];
                    const u32 a = bitDepth == 16 ? ReadBe16(&curRow[src + 2u]) : curRow[src + 1u];
                    const u8 g8 = ScaleSampleTo8(g, bitDepth);
                    out[0] = g8;
                    out[1] = g8;
                    out[2] = g8;
                    out[3] = ScaleSampleTo8(a, bitDepth);
                    break;
                }
                case 6: {
                    const size_t src = static_cast<size_t>(x) * (bitDepth == 16 ? 8u : 4u);
                    const u32 r = bitDepth == 16 ? ReadBe16(&curRow[src]) : curRow[src];
                    const u32 g = bitDepth == 16 ? ReadBe16(&curRow[src + 2u]) : curRow[src + 1u];
                    const u32 b = bitDepth == 16 ? ReadBe16(&curRow[src + 4u]) : curRow[src + 2u];
                    const u32 a = bitDepth == 16 ? ReadBe16(&curRow[src + 6u]) : curRow[src + 3u];
                    out[0] = ScaleSampleTo8(r, bitDepth);
                    out[1] = ScaleSampleTo8(g, bitDepth);
                    out[2] = ScaleSampleTo8(b, bitDepth);
                    out[3] = ScaleSampleTo8(a, bitDepth);
                    break;
                }
                default: return false;
                }
            }
        }
    }

    picture->channels = RGBA8;
    picture->width = width;
    picture->height = height;
    picture->levels.push_back(std::move(pixels));
    AddLevels(picture);
    return true;
}
#endif

/** Reads a .dds: a header of 128 bytes, for newer formats 20 more, then the sizes one after the other. */
bool ReadDds(const stdfs::path& file, Picture* picture) {
    std::ifstream stream(file, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    const auto number = [&bytes](size_t at) {
        u32 value;
        memcpy(&value, &bytes[at], sizeof(value));
        return value;
    };
    if (bytes.size() < 128 || memcmp(bytes.data(), "DDS ", 4) != 0) {
        return Complain(file, "this is no .dds file");
    }
    const u32 height = number(12), width = number(16), code = number(84);
    const auto isCode = [code](const char* name) { return memcmp(&code, name, 4) == 0; };
    size_t at = 128;
    u32 channels = 0;
    if (isCode("DX10") && bytes.size() >= 148) {
        at = 148;
        switch (number(128)) {  // DXGI_FORMAT
        case 28: case 29: channels = RGBA8; break;
        case 87: case 91: channels = BGRA8; break;
        case 71: case 72: channels = BC1; break;
        case 74: case 75: channels = BC2; break;
        case 77: case 78: channels = BC3; break;
        case 80: channels = BC4; break;
        case 83: channels = BC5; break;
        case 98: case 99: channels = BC7; break;
        case 134: case 135: channels = ASTC_4X4; break;
        default: break;
        }
    } else if (isCode("DXT1")) {
        channels = BC1;
    } else if (isCode("DXT3")) {
        channels = BC2;
    } else if (isCode("DXT5")) {
        channels = BC3;
    } else if (isCode("ATI1") || isCode("BC4U")) {
        channels = BC4;
    } else if (isCode("ATI2") || isCode("BC5U")) {
        channels = BC5;
    } else if (number(88) == 32) {
        channels = number(92) == 0xff ? RGBA8 : BGRA8;  // where red is
    }
    if (channels == 0 || width == 0 || height == 0 || width > SIZE_MAX_PICTURE || height > SIZE_MAX_PICTURE) {
        return Complain(file, "this kind of .dds file isn't known");
    }
    picture->channels = channels;
    picture->width = width;
    picture->height = height;
    picture->blockSize = channels >= BC1 ? 4 : 1;
    picture->blockBytes = channels < BC1 ? 4 : channels == BC1 || channels == BC4 ? 8 : 16;
    for (u32 level = 0; level < std::max(number(28), 1u) && (level == 0 || width >> level != 0 || height >> level != 0); level++) {
        const size_t columns = (std::max(width >> level, 1u) + picture->blockSize - 1) / picture->blockSize;
        const size_t rows = (std::max(height >> level, 1u) + picture->blockSize - 1) / picture->blockSize;
        const size_t size = columns * rows * picture->blockBytes;
        if (bytes.size() - at < size) {
            break;
        }
        picture->levels.emplace_back(bytes.begin() + at, bytes.begin() + at + size);
        at += size;
    }
    return !picture->levels.empty() || Complain(file, "this .dds file is too short");
}

std::string GetEnding(const stdfs::path& file) {
    std::string ending = file.extension().u8string();
    std::transform(ending.begin(), ending.end(), ending.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return ending;
}

}  // namespace

bool IsPicture(const stdfs::path& file) {
    const std::string ending = GetEnding(file);
    return ending == ".png" || ending == ".dds";
}

bool ReadPicture(const stdfs::path& file, Picture* picture) {
    return GetEnding(file) == ".dds" ? ReadDds(file, picture) : ReadPng(file, picture);
}

}  // namespace mods
}  // namespace pce
