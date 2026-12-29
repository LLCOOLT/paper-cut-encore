// The remake's music and menu sounds, which here are the game's own.
#include "port/gameplus.h"
#include "port/remake_music.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "snd/snd.h"

extern "C" {

// It is no other soundtrack than the game's: the jukebox lists every track once, by the title that the Sound Gallery has.
int portRemakeMusicOn(void) { return 0; }

const char* portJukeboxName(int id) {
    const int first = portBgmCount() - portRemakeMusicTrackCount();
    return id >= first ? portRemakeMusicTrackName(id - first) : portBgmName(id);
}

// This game's tracks are the last of all numbers (sound_state.cpp).
int portRemakeMusicTrackBgm(int i) {
    const int count = portRemakeMusicTrackCount();
    return i >= 0 && i < count ? portBgmCount() - count + i : 0;
}

void portRemakeMusicJukeboxPlay(int i) {
    if (i >= 0 && i < portRemakeMusicTrackCount()) {
        portJukeboxPlay(portRemakeMusicTrackBgm(i));
    }
}

/**
 * The game's sound by its name, which is found from Paper Cut's key in the game's files. Until they have been read it is
 * silent: `gcSound` is a sound of the GameCube's disc.
 */
int portRemakeUiSfx(const char* key, int) {
    const char* name = rtNameOf(key);
    if (name == nullptr || name[0] == '\0' || rtNameHasKey(name)) {
        return 0;
    }
    snd::se::Play("", name, snd::Fade(0.0f), 0.0f, 1.0f);
    return 1;
}

}  // extern "C"
