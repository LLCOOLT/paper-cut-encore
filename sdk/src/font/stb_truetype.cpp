// stb_truetype (public domain or MIT, extern/stb) draws the outlines, both TrueType's and CFF's.

#include <stdlib.h>

// A font with outlines it does not expect must not end the game.
#define STBTT_assert(condition) ((void)0)
#define STBTT_malloc(size, user) ((void)(user), malloc(size))
#define STBTT_free(pointer, user) ((void)(user), free(pointer))
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb/stb_truetype.h"
