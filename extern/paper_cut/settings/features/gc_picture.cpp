// A texture of the GameCube game as rows of 8 bits a channel (PortTexInfo, core/include/port/cosmetics.h): every format
// the game has its pictures in.
#include "port/cosmetics.h"

#include <cstddef>
#include <cstdint>
#include <vector>

bool portCosmeticsDecode(const PortTexInfo& t, std::vector<uint8_t>& out);

namespace {

// the formats, by the numbers the files have
enum { kI4 = 0, kI8 = 1, kIA4 = 2, kIA8 = 3, kRGB565 = 4, kRGB5A3 = 5, kRGBA8 = 6, kC4 = 8, kC8 = 9, kC14X2 = 10, kCMPR = 14 };

inline uint16_t be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }

inline void rgb565(uint16_t v, uint8_t* o) {
  const int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
  o[0] = uint8_t(r << 3 | r >> 2);
  o[1] = uint8_t(g << 2 | g >> 4);
  o[2] = uint8_t(b << 3 | b >> 2);
  o[3] = 255;
}

inline void rgb5a3(uint16_t v, uint8_t* o) {
  if (v & 0x8000) {
    const int r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31;
    o[0] = uint8_t(r << 3 | r >> 2);
    o[1] = uint8_t(g << 3 | g >> 2);
    o[2] = uint8_t(b << 3 | b >> 2);
    o[3] = 255;
  } else {
    const int a = (v >> 12) & 7;
    o[0] = uint8_t(((v >> 8) & 15) * 17);
    o[1] = uint8_t(((v >> 4) & 15) * 17);
    o[2] = uint8_t((v & 15) * 17);
    o[3] = uint8_t(a << 5 | a << 2 | a >> 1);
  }
}

void paletteEntry(const PortTexInfo& t, unsigned i, uint8_t* o) {
  if (t.tlut == nullptr || i >= unsigned(t.tlutCount)) {
    o[0] = o[1] = o[2] = o[3] = 0;
    return;
  }
  const uint16_t v = be16(static_cast<const uint8_t*>(t.tlut) + i * 2);
  switch (t.tlutFormat) {
  case 0: // IA8
    o[0] = o[1] = o[2] = uint8_t(v & 0xFF);
    o[3] = uint8_t(v >> 8);
    break;
  case 1: rgb565(v, o); break;
  default: rgb5a3(v, o); break;
  }
}

} // namespace

// t's level 0 as RGBA8 rows; false for a format not read here
bool portCosmeticsDecode(const PortTexInfo& t, std::vector<uint8_t>& out) {
  const int w = t.width, h = t.height;
  if (t.data == nullptr || w <= 0 || h <= 0 || w > 1024 || h > 1024) {
    return false;
  }
  out.assign(size_t(w) * h * 4, 0);
  const uint8_t* src = static_cast<const uint8_t*>(t.data);
  auto px = [&](int x, int y) -> uint8_t* { return (x < w && y < h) ? &out[(size_t(y) * w + x) * 4] : nullptr; };
  int bw, bh;
  switch (t.format) {
  case kI4: case kC4: case kCMPR: bw = 8; bh = 8; break;
  case kI8: case kIA4: case kC8: bw = 8; bh = 4; break;
  case kIA8: case kRGB565: case kRGB5A3: case kRGBA8: case kC14X2: bw = 4; bh = 4; break;
  default: return false;
  }
  for (int by = 0; by < h; by += bh) {
    for (int bx = 0; bx < w; bx += bw) {
      switch (t.format) {
      case kCMPR:
        for (int sub = 0; sub < 4; sub++) {
          const uint8_t* b = src;
          src += 8;
          uint8_t pal[4][4];
          const uint16_t c0 = be16(b), c1 = be16(b + 2);
          rgb565(c0, pal[0]);
          rgb565(c1, pal[1]);
          for (int k = 0; k < 3; k++) {
            if (c0 > c1) {
              pal[2][k] = uint8_t((2 * pal[0][k] + pal[1][k]) / 3);
              pal[3][k] = uint8_t((pal[0][k] + 2 * pal[1][k]) / 3);
            } else {
              pal[2][k] = uint8_t((pal[0][k] + pal[1][k]) / 2);
              pal[3][k] = 0;
            }
          }
          pal[2][3] = 255;
          pal[3][3] = c0 > c1 ? 255 : 0;
          const int ox = bx + (sub & 1) * 4, oy = by + (sub >> 1) * 4;
          for (int y = 0; y < 4; y++) {
            const uint8_t bits = b[4 + y];
            for (int x = 0; x < 4; x++) {
              if (uint8_t* o = px(ox + x, oy + y)) {
                std::memcpy(o, pal[(bits >> (6 - 2 * x)) & 3], 4);
              }
            }
          }
        }
        break;
      case kRGBA8:
        for (int i = 0; i < 16; i++) {
          if (uint8_t* o = px(bx + (i & 3), by + (i >> 2))) {
            o[3] = src[i * 2];
            o[0] = src[i * 2 + 1];
            o[1] = src[32 + i * 2];
            o[2] = src[32 + i * 2 + 1];
          }
        }
        src += 64;
        break;
      default:
        for (int y = 0; y < bh; y++) {
          for (int x = 0; x < bw; x++) {
            uint8_t* o = px(bx + x, by + y);
            uint8_t tmp[4];
            if (o == nullptr) {
              o = tmp;
            }
            switch (t.format) {
            case kI4: {
              const uint8_t v = src[(y * bw + x) / 2];
              const uint8_t i = uint8_t(((x & 1) ? v & 15 : v >> 4) * 17);
              o[0] = o[1] = o[2] = o[3] = i;
              break;
            }
            case kC4: {
              const uint8_t v = src[(y * bw + x) / 2];
              paletteEntry(t, (x & 1) ? v & 15 : v >> 4, o);
              break;
            }
            case kI8: o[0] = o[1] = o[2] = o[3] = src[y * bw + x]; break;
            case kIA4: {
              const uint8_t v = src[y * bw + x];
              o[0] = o[1] = o[2] = uint8_t((v & 15) * 17);
              o[3] = uint8_t((v >> 4) * 17);
              break;
            }
            case kC8: paletteEntry(t, src[y * bw + x], o); break;
            case kIA8: {
              const uint8_t* v = src + (y * bw + x) * 2;
              o[0] = o[1] = o[2] = v[1];
              o[3] = v[0];
              break;
            }
            case kRGB565: rgb565(be16(src + (y * bw + x) * 2), o); break;
            case kRGB5A3: rgb5a3(be16(src + (y * bw + x) * 2), o); break;
            case kC14X2: paletteEntry(t, be16(src + (y * bw + x) * 2) & 0x3FFF, o); break;
            default: break;
            }
          }
        }
        src += 32; // (every block of these is 32 bytes)
        break;
      }
    }
  }
  return true;
}
