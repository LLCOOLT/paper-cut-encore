// A key's name as the player's keyboard layout prints it (core/include/port/bindings.h).
#include "port/bindings.h"

#include <SDL3/SDL.h>

extern "C" int portKeyLayoutName(int sc, int latin1, char* out, int size) {
  // (only the keys that type a character: letters, digits, the symbols' row and the ISO key beside Shift)
  const bool typing = (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_0) ||
                      (sc >= SDL_SCANCODE_MINUS && sc <= SDL_SCANCODE_SLASH) || sc == SDL_SCANCODE_NONUSBACKSLASH;
  if (!typing || out == nullptr || size < 5) {
    return 0;
  }
  // SDL's key for it on the layout in use: a printable one is its own code point (lower case)
  Uint32 cp = SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(sc), SDL_KMOD_NONE, false);
  if (cp <= 0x20 || cp == 0x7F || (cp & SDLK_SCANCODE_MASK) != 0 || cp > 0x10FFFF || (cp >= 0x80 && cp < 0xA0)) {
    return 0;
  }
  if (cp >= 'a' && cp <= 'z') {
    cp -= 0x20;
  } else if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) { // (Latin-1's small letters: a German ö as Ö)
    cp -= 0x20;
  }
  if (latin1 != 0) {
    if (cp > 0xFF) {
      return 0;
    }
    out[0] = static_cast<char>(cp);
    out[1] = '\0';
    return 1;
  }
  int n = 0;
  if (cp < 0x80) {
    out[n++] = static_cast<char>(cp);
  } else if (cp < 0x800) {
    out[n++] = static_cast<char>(0xC0 | (cp >> 6));
    out[n++] = static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out[n++] = static_cast<char>(0xE0 | (cp >> 12));
    out[n++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out[n++] = static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out[n++] = static_cast<char>(0xF0 | (cp >> 18));
    out[n++] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out[n++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out[n++] = static_cast<char>(0x80 | (cp & 0x3F));
  }
  out[n] = '\0';
  return 1;
}
