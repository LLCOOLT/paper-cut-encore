#ifndef PORT_MUSIC_FILES_H
#define PORT_MUSIC_FILES_H

/* Reading a plain music file (core/src/common/music_files_pc.c): the player's own and the mods' WAV, OGG, MP3, FLAC and
 * Ogg Opus files, with the loop their tags, a WAV's sampler chunk or a .loop file beside them give. Interleaved stereo
 * s16 out, mono doubled, past two channels dropped. No game state. */

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortMusicDecoder {
    void* d;
    int (*read)(void* d, short* out, int frames); /* frames read, 0 at the end */
    int (*seek)(void* d, unsigned frame);
    void (*close)(void* d);
    int rate;
    unsigned length;    /* frames, 0 unknown */
    unsigned loopStart; /* frames */
    unsigned loopEnd;   /* frames, 0: the end */
    unsigned loopLength; /* a LOOPLENGTH tag's, made an end by loopDone */
    int once;            /* the file's own word that it plays once (the remake's sound archive: a jingle, an intro) */
} PortMusicDecoder;

/* fopen for reading, path in UTF-8 (on Android a document's content:// address too) */
FILE* portMusicFileOpen(const char* path);
/* 0 .wav, 1 .ogg, 2 .mp3, 3 .flac, 4 .opus, -1 none of them */
int portMusicFileExt(const char* name);
/* 1 if the file starts as an Ogg file does */
int portMusicFileIsOgg(const char* path);
/* The file by its extension into dec (zeroed before): 1 done. Its loop is as its tags say it: loopSidecar and loopDone
 * come after. */
int portMusicFileOpenPlain(const char* path, PortMusicDecoder* dec);
/* The .loop file beside it, over its own tags */
void portMusicFileLoopSidecar(const char* path, PortMusicDecoder* dec);
/* A loop length made an end; a loop past the file's end dropped */
void portMusicFileLoopDone(PortMusicDecoder* dec);

#ifdef __cplusplus
}
#endif

#endif
