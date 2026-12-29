/* Whether a path kept from before is the folder picked now (port/include/port/remake_music.h). Nothing of the game: cut
 * out of port/src/common/remake_music_pc.c, unchanged. */
#include "port/remake_music.h"

#include <string.h>

/* (a path without /private in front, and its part after the app container's id: NULL when it has none) */
static const char* afterContainer(const char* p) {
    const char* at = strstr(p, "/Data/Application/");
    return at != NULL ? strchr(at + 18, '/') : NULL;
}

int portRemakeSameFolder(const char* before, const char* now) {
    const char* a;
    const char* b;
    if (before == NULL || now == NULL || now[0] == '\0') {
        return 0;
    }
    if (strcmp(before, now) == 0) {
        return 1;
    }
    a = strncmp(before, "/private/", 9) == 0 ? before + 8 : before;
    b = strncmp(now, "/private/", 9) == 0 ? now + 8 : now;
    if (strcmp(a, b) == 0) {
        return 1;
    }
    {
        const char* ra = afterContainer(a);
        const char* rb = afterContainer(b);
        const char* ca = strstr(a, "/Data/Application/");
        const char* cb = strstr(b, "/Data/Application/");
        return ra != NULL && rb != NULL && ca - a == cb - b && strncmp(a, b, (size_t)(ca - a)) == 0 &&
               strcmp(ra, rb) == 0;
    }
}
