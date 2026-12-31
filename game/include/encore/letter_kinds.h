#pragma once
// What kind of letter a UTF-16 unit is, for the game's texts. The game asks the C library (iswgraph and the like). The console's and
// Windows' know every script, but those of Linux and Apple know only English until a program sets a language of the system's. Then
// the keyboard at Creepy Steeple had no keys for Japanese, Korean or Chinese. So there they are answered here.
#include <wctype.h>

#ifndef _WIN32

inline int pce_iswspace(wint_t c) {
    return (c >= 9 && c <= 13) || c == ' ' || c == 0x85 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 ||
           c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}
/** As on Windows, apart from scripts that the game has none of: no pictures, no private letters. */
inline int pce_iswprint(wint_t c) {
    return (c >= 0x20 && c < 0x7f) || (c > 0xa0 && c != 0x2028 && c != 0x2029 && !(c >= 0xd800 && c < 0xf900) &&
                                       !(c >= 0x2189 && c < 0x2c00) && !(c >= 0x3200 && c < 0x3400) && c < 0xfffd);
}
inline int pce_iswgraph(wint_t c) { return pce_iswprint(c) && !pce_iswspace(c); }
/** Letters, syllables and ideographs; no digits, no marks. */
inline int pce_iswalpha(wint_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == 0xaa || c == 0xb5 || c == 0xba ||
           (c >= 0xc0 && c < 0x2b0 && c != 0xd7 && c != 0xf7) || (c >= 0x370 && c < 0x530 && c != 0x37e && c != 0x387 && !(c >= 0x482 && c <= 0x489)) ||
           (c >= 0x1e00 && c < 0x2000) || c == 0x3005 || (c >= 0x3041 && c < 0x30ff && c != 0x30fb && !(c >= 0x3097 && c <= 0x309c) && c != 0x30a0) ||
           (c >= 0x3400 && c < 0xa000 && !(c >= 0x4dc0 && c < 0x4e00)) || (c >= 0xac00 && c < 0xd7a4) || (c >= 0xf900 && c < 0xfb00) ||
           (c >= 0xff21 && c <= 0xff3a) || (c >= 0xff41 && c <= 0xff5a) || (c >= 0xff66 && c < 0xffbf);
}

#define iswspace pce_iswspace
#define iswprint pce_iswprint
#define iswgraph pce_iswgraph
#define iswalpha pce_iswalpha

#endif
