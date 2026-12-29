#ifndef PORT_GC_MUSIC_FILES_H
#define PORT_GC_MUSIC_FILES_H

#ifdef __cplusplus
extern "C" {
#endif

/* The name of the file (in the disc's sound/stream folder, without ".stm") that a track of the GameCube game's plays
 * ("BGM_STG0_GOR1"), and how loud it is there, 0..127 (volume may be NULL). NULL: no such track. */
const char* portGcMusicFile(const char* bgm, int* volume);

#ifdef __cplusplus
}
#endif

#endif /* PORT_GC_MUSIC_FILES_H */
