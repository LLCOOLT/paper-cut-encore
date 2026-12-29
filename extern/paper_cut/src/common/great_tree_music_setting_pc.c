/* The Great Tree's music: the setting alone (port/include/port/great_tree_music.h). Nothing of the game: cut out of
 * port/src/common/great_tree_music_pc.c, unchanged. */
#include "port/great_tree_music.h"
#include "port/settings.h"

#include <stddef.h>

static const char kKey[] = "remake_great_tree_music";
static int* sOn;

int portGreatTreeMusic(void) {
    if (sOn == NULL) {
        sOn = portSettingsDeclare(kKey, 0, 0, 1);
    }
    return *sOn;
}

const char* portGreatTreeMusicKey(void) {
    return kKey;
}
