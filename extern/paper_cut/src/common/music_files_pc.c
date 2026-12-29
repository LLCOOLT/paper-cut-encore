/* Reading a plain music file: core/include/port/music_files.h. */
#include "port/music_files.h"

#include <stdlib.h>
#include <string.h>

#include "port/music.h"
#include "port/ogg_opus.h"
#include "port/remake_music.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#else
#include <strings.h>
#endif

#if defined(__has_include)
#if __has_include("../../../libs/audio_decoders/stb_vorbis.c")
#define MUSIC_OGG 1
#endif
#if __has_include("../../../libs/audio_decoders/dr_mp3.h")
#define MUSIC_MP3 1
#endif
#if __has_include("../../../libs/audio_decoders/dr_flac.h")
#define MUSIC_FLAC 1
#endif
#endif

#ifdef MUSIC_OGG
#include "../../../libs/audio_decoders/stb_vorbis.c"
#endif
#ifdef MUSIC_MP3
#define DR_MP3_IMPLEMENTATION
#include "../../../libs/audio_decoders/dr_mp3.h"
#endif
#ifdef MUSIC_FLAC
#define DR_FLAC_IMPLEMENTATION
#include "../../../libs/audio_decoders/dr_flac.h"
#endif

#define BLOCK 1024 /* frames decoded at a time */

static const char* baseName(const char* path) {
    const char* slash = strrchr(path, '/');
    return slash != NULL ? slash + 1 : path;
}

FILE* portMusicFileOpen(const char* path) {
    if (strncmp(path, "content://", 10) == 0) {
        return portRemakeOpenRead(path); /* (an Android document URI: the remake folder's WAV, OGG, FLAC, MP3) */
    }
#ifdef _WIN32
    wchar_t w[1024];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024) <= 0) {
        return NULL;
    }
    return _wfopen(w, L"rb");
#else
    return fopen(path, "rb");
#endif
}

int portMusicFileExt(const char* name) {
    static const char* const kExt[] = {".wav", ".ogg", ".mp3", ".flac", ".opus"};
    const char* dot = strrchr(name, '.');
    int i;
    if (dot == NULL) {
        return -1;
    }
    for (i = 0; i < 5; i++) {
#ifdef _WIN32
        if (_stricmp(dot, kExt[i]) == 0) {
#else
        if (strcasecmp(dot, kExt[i]) == 0) {
#endif
            return i;
        }
    }
    return -1;
}

/* ---- Decoders ---- */

/* LOOPSTART=n, LOOPLENGTH=n or LOOPEND=n (in frames), as RPG Maker's and
 * many game rips' Vorbis comments have them */
static void loopTag(PortMusicDecoder* dec, const char* tag, int len) {
    char key[16], val[24];
    int i, eq = -1;
    unsigned v;
    for (i = 0; i < len; i++) {
        if (tag[i] == '=') {
            eq = i;
            break;
        }
    }
    if (eq <= 0 || eq >= (int)sizeof(key) || len - eq - 1 >= (int)sizeof(val)) {
        return;
    }
    for (i = 0; i < eq; i++) {
        key[i] = (char)(tag[i] >= 'a' && tag[i] <= 'z' ? tag[i] - 32 : tag[i]);
    }
    key[eq] = '\0';
    memcpy(val, tag + eq + 1, (size_t)(len - eq - 1));
    val[len - eq - 1] = '\0';
    v = (unsigned)strtoul(val, NULL, 10);
    if (strcmp(key, "LOOPSTART") == 0) {
        dec->loopStart = v;
    } else if (strcmp(key, "LOOPLENGTH") == 0) {
        dec->loopLength = v;
    } else if (strcmp(key, "LOOPEND") == 0) {
        dec->loopEnd = v;
    }
}

void portMusicFileLoopDone(PortMusicDecoder* dec) {
    if (dec->loopLength != 0) {
        dec->loopEnd = dec->loopStart + dec->loopLength;
    }
    if (dec->length != 0 && (dec->loopEnd > dec->length || dec->loopStart >= dec->length)) {
        dec->loopStart = 0;
        dec->loopEnd = 0;
    }
    if (dec->loopEnd != 0 && dec->loopEnd <= dec->loopStart) {
        dec->loopStart = 0;
        dec->loopEnd = 0;
    }
}

/* WAV: PCM 8/16/24/32-bit or 32-bit float, its sampler chunk's first loop */
typedef struct Wav {
    FILE* f;
    long data;      /* offset of the samples */
    unsigned bytes; /* their size */
    int channels, bits, isFloat, frameBytes;
    unsigned pos;
    unsigned char buf[BLOCK * 32];
} Wav;

static unsigned le32(const unsigned char* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}

static int wavRead(void* d, short* out, int frames) {
    Wav* w = d;
    unsigned left = w->bytes / w->frameBytes - w->pos;
    int n, i, c;
    if ((unsigned)frames > left) {
        frames = (int)left;
    }
    if (frames > (int)(sizeof(w->buf) / w->frameBytes)) {
        frames = (int)(sizeof(w->buf) / w->frameBytes);
    }
    n = (int)fread(w->buf, (size_t)w->frameBytes, (size_t)frames, w->f);
    for (i = 0; i < n; i++) {
        const unsigned char* p = w->buf + i * w->frameBytes;
        int s[2];
        for (c = 0; c < 2; c++) {
            const unsigned char* q = p + (c < w->channels ? c : 0) * (w->bits / 8);
            if (w->isFloat) {
                union {
                    unsigned u;
                    float f;
                } u;
                float v;
                u.u = le32(q);
                v = u.f * 32767.f;
                s[c] = v > 32767.f ? 32767 : v < -32768.f ? -32768 : (int)v;
            } else if (w->bits == 8) {
                s[c] = (q[0] - 128) << 8;
            } else if (w->bits == 16) {
                s[c] = (short)(q[0] | (q[1] << 8));
            } else if (w->bits == 24) {
                s[c] = (short)(q[1] | (q[2] << 8));
            } else {
                s[c] = (short)(q[2] | (q[3] << 8));
            }
        }
        out[i * 2] = (short)s[0];
        out[i * 2 + 1] = (short)s[1];
    }
    w->pos += (unsigned)n;
    return n;
}

static int wavSeek(void* d, unsigned frame) {
    Wav* w = d;
    if (frame > w->bytes / w->frameBytes) {
        frame = w->bytes / w->frameBytes;
    }
    w->pos = frame;
    return fseek(w->f, w->data + (long)frame * w->frameBytes, SEEK_SET) == 0;
}

static void wavClose(void* d) {
    fclose(((Wav*)d)->f);
    free(d);
}

static int wavOpen(const char* path, PortMusicDecoder* dec) {
    unsigned char h[12], ch[8], fmt[40], smpl[60];
    Wav* w;
    FILE* f = portMusicFileOpen(path);
    int haveFmt = 0, format = 0;
    long end;
    if (f == NULL) {
        return 0;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (end = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return 0;
    }
    w = calloc(1, sizeof(Wav));
    if (w == NULL || fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) != 0 || memcmp(h + 8, "WAVE", 4) != 0) {
        free(w);
        fclose(f);
        return 0;
    }
    w->f = f;
    while (fread(ch, 1, 8, f) == 8) {
        const long at = ftell(f);
        /* (a chunk never runs past the file: a data chunk cut short is what is there, and the sum below can't wrap) */
        const unsigned rest = at >= 0 && at < end ? (unsigned)(end - at) : 0;
        const unsigned size = le32(ch + 4) < rest ? le32(ch + 4) : rest;
        const long next = size < rest ? at + (long)size + (long)(size & 1) : end;
        if (memcmp(ch, "fmt ", 4) == 0 && size >= 16) {
            memset(fmt, 0, sizeof(fmt));
            if (fread(fmt, 1, size < sizeof(fmt) ? size : sizeof(fmt), f) < 16) {
                break;
            }
            format = fmt[0] | (fmt[1] << 8);
            if (format == 0xFFFE && size >= 40) {
                format = fmt[24] | (fmt[25] << 8); /* WAVE_FORMAT_EXTENSIBLE: its sub-format */
            }
            w->channels = fmt[2] | (fmt[3] << 8);
            dec->rate = (int)le32(fmt + 4);
            w->bits = fmt[14] | (fmt[15] << 8);
            haveFmt = 1;
        } else if (memcmp(ch, "smpl", 4) == 0 && size >= 60) {
            if (fread(smpl, 1, 60, f) == 60 && le32(smpl + 28) > 0) {
                dec->loopStart = le32(smpl + 44);
                dec->loopEnd = le32(smpl + 48) + 1; /* its last frame is in the loop */
            }
        } else if (memcmp(ch, "data", 4) == 0) {
            w->data = ftell(f);
            w->bytes = size;
        }
        if (fseek(f, next, SEEK_SET) != 0) {
            break;
        }
    }
    w->isFloat = format == 3;
    if (!haveFmt || w->data == 0 || w->channels < 1 || dec->rate < 4000 || dec->rate > 192000 ||
        !(format == 1 || (format == 3 && w->bits == 32)) ||
        !(w->bits == 8 || w->bits == 16 || w->bits == 24 || w->bits == 32) ||
        (size_t)w->channels * (size_t)w->bits / 8 > sizeof(w->buf)) {
        wavClose(w);
        return 0;
    }
    w->frameBytes = w->channels * w->bits / 8;
    dec->length = w->bytes / w->frameBytes;
    dec->d = w;
    dec->read = wavRead;
    dec->seek = wavSeek;
    dec->close = wavClose;
    wavSeek(w, 0);
    return 1;
}

#ifdef MUSIC_OGG
typedef struct Ogg {
    stb_vorbis* v;
    int channels;
    short buf[BLOCK * 8];
} Ogg;

static int oggRead(void* d, short* out, int frames) {
    Ogg* o = d;
    int n, i;
    if (o->channels <= 2) {
        n = stb_vorbis_get_samples_short_interleaved(o->v, 2, out, frames * 2);
        return n;
    }
    /* stb_vorbis allows up to 16 channels; buf holds BLOCK * 8 shorts, so a 9-16 channel file
       decodes fewer frames per call instead of writing past it. */
    if (frames > BLOCK * 8 / o->channels) {
        frames = BLOCK * 8 / o->channels;
    }
    n = stb_vorbis_get_samples_short_interleaved(o->v, o->channels, o->buf, frames * o->channels);
    for (i = 0; i < n; i++) {
        out[i * 2] = o->buf[i * o->channels];
        out[i * 2 + 1] = o->buf[i * o->channels + 1];
    }
    return n;
}

static int oggSeek(void* d, unsigned frame) {
    return stb_vorbis_seek(((Ogg*)d)->v, frame);
}

static void oggClose(void* d) {
    stb_vorbis_close(((Ogg*)d)->v);
    free(d);
}

static int oggOpen(const char* path, PortMusicDecoder* dec) {
    FILE* f = portMusicFileOpen(path);
    int err = 0, i;
    stb_vorbis_info info;
    stb_vorbis_comment com;
    Ogg* o;
    if (f == NULL) {
        return 0;
    }
    o = calloc(1, sizeof(Ogg));
    if (o == NULL || (o->v = stb_vorbis_open_file(f, 1, &err, NULL)) == NULL) {
        if (o == NULL) {
            fclose(f);
        }
        free(o);
        return 0;
    }
    info = stb_vorbis_get_info(o->v);
    o->channels = info.channels;
    dec->rate = (int)info.sample_rate;
    dec->length = stb_vorbis_stream_length_in_samples(o->v);
    com = stb_vorbis_get_comment(o->v);
    for (i = 0; i < com.comment_list_length; i++) {
        loopTag(dec, com.comment_list[i], (int)strlen(com.comment_list[i]));
    }
    dec->d = o;
    dec->read = oggRead;
    dec->seek = oggSeek;
    dec->close = oggClose;
    return 1;
}
#endif

#ifdef MUSIC_MP3
static int mp3Read(void* d, short* out, int frames) {
    drmp3* m = d;
    if (m->channels == 1) {
        int n = (int)drmp3_read_pcm_frames_s16(m, (drmp3_uint64)frames, out), i;
        for (i = n - 1; i >= 0; i--) {
            out[i * 2 + 1] = out[i * 2] = out[i];
        }
        return n;
    }
    return (int)drmp3_read_pcm_frames_s16(m, (drmp3_uint64)frames, out); /* MP3 has at most two */
}

static int mp3Seek(void* d, unsigned frame) {
    return drmp3_seek_to_pcm_frame((drmp3*)d, frame);
}

/* (an Android document URI's file, read through its FILE: the remake folder's MP3s) */
typedef struct Mp3 {
    drmp3 m; /* (first: the decoder's calls take the Mp3 as its drmp3) */
    FILE* f;
} Mp3;

static size_t mp3FileRead(void* user, void* out, size_t n) {
    return fread(out, 1, n, (FILE*)user);
}

static drmp3_bool32 mp3FileSeek(void* user, int offset, drmp3_seek_origin origin) {
    return fseek((FILE*)user, offset, origin == DRMP3_SEEK_SET ? SEEK_SET : origin == DRMP3_SEEK_END ? SEEK_END
                                                                                                    : SEEK_CUR) == 0;
}

static drmp3_bool32 mp3FileTell(void* user, drmp3_int64* at) {
    const long p = ftell((FILE*)user);
    *at = p;
    return p >= 0;
}

static void mp3Close(void* d) {
    Mp3* m = (Mp3*)d;
    drmp3_uninit(&m->m);
    if (m->f != NULL) {
        fclose(m->f);
    }
    free(d);
}

static int mp3Open(const char* path, PortMusicDecoder* dec) {
    Mp3* mp = calloc(1, sizeof(Mp3));
    drmp3* m = mp != NULL ? &mp->m : NULL;
    int ok;
    if (mp != NULL && strncmp(path, "content://", 10) == 0) {
        mp->f = portMusicFileOpen(path);
        ok = mp->f != NULL && drmp3_init(m, mp3FileRead, mp3FileSeek, mp3FileTell, NULL, mp->f, NULL);
        if (!ok && mp->f != NULL) {
            fclose(mp->f);
        }
    } else {
#ifdef _WIN32
        wchar_t w[1024];
        ok = m != NULL && MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024) > 0 && drmp3_init_file_w(m, w, NULL);
#else
        ok = m != NULL && drmp3_init_file(m, path, NULL);
#endif
    }
    if (!ok) {
        free(mp);
        return 0;
    }
    dec->rate = (int)m->sampleRate;
    dec->length = 0;
    dec->d = m;
    dec->read = mp3Read;
    dec->seek = mp3Seek;
    dec->close = mp3Close;
    return 1;
}
#endif

#ifdef MUSIC_FLAC
typedef struct Flac {
    drflac* f;
    FILE* file; /* (an Android document URI's, read through it; else NULL: dr_flac's own) */
    PortMusicDecoder* dec; /* (its tags' loop goes here while it opens) */
    short buf[BLOCK * 8];
} Flac;

static size_t flacFileRead(void* user, void* out, size_t n) {
    return fread(out, 1, n, ((Flac*)user)->file);
}

static drflac_bool32 flacFileSeek(void* user, int offset, drflac_seek_origin origin) {
    return fseek(((Flac*)user)->file, offset,
                 origin == DRFLAC_SEEK_SET ? SEEK_SET : origin == DRFLAC_SEEK_END ? SEEK_END : SEEK_CUR) == 0;
}

static drflac_bool32 flacFileTell(void* user, drflac_int64* at) {
    const long p = ftell(((Flac*)user)->file);
    *at = p;
    return p >= 0;
}

static void flacMeta(void* user, drflac_metadata* meta);

static void flacFileMeta(void* user, drflac_metadata* meta) {
    flacMeta(((Flac*)user)->dec, meta);
}

static void flacMeta(void* user, drflac_metadata* meta) {
    if (meta->type == DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) {
        drflac_vorbis_comment_iterator it;
        drflac_uint32 len;
        const char* c;
        drflac_init_vorbis_comment_iterator(&it, meta->data.vorbis_comment.commentCount,
                                            meta->data.vorbis_comment.pComments);
        while ((c = drflac_next_vorbis_comment(&it, &len)) != NULL) {
            loopTag((PortMusicDecoder*)user, c, (int)len);
        }
    }
}

static int flacRead(void* d, short* out, int frames) {
    Flac* fl = d;
    const int ch = fl->f->channels;
    int n, i;
    if (ch == 2) {
        return (int)drflac_read_pcm_frames_s16(fl->f, (drflac_uint64)frames, out);
    }
    if (frames > BLOCK) {
        frames = BLOCK;
    }
    n = (int)drflac_read_pcm_frames_s16(fl->f, (drflac_uint64)frames, fl->buf);
    for (i = 0; i < n; i++) {
        out[i * 2] = fl->buf[i * ch];
        out[i * 2 + 1] = fl->buf[i * ch + (ch > 1 ? 1 : 0)];
    }
    return n;
}

static int flacSeek(void* d, unsigned frame) {
    return drflac_seek_to_pcm_frame(((Flac*)d)->f, frame);
}

static void flacClose(void* d) {
    drflac_close(((Flac*)d)->f);
    if (((Flac*)d)->file != NULL) {
        fclose(((Flac*)d)->file);
    }
    free(d);
}

static int flacOpen(const char* path, PortMusicDecoder* dec) {
    Flac* fl = calloc(1, sizeof(Flac));
    if (fl == NULL) {
        return 0;
    }
    if (strncmp(path, "content://", 10) == 0) {
        fl->file = portMusicFileOpen(path);
        fl->dec = dec;
        fl->f = fl->file != NULL
                    ? drflac_open_with_metadata(flacFileRead, flacFileSeek, flacFileTell, flacFileMeta, fl, NULL)
                    : NULL;
        if (fl->f == NULL && fl->file != NULL) {
            fclose(fl->file);
        }
    } else
#ifdef _WIN32
    {
        wchar_t w[1024];
        if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024) > 0) {
            fl->f = drflac_open_file_with_metadata_w(w, flacMeta, dec, NULL);
        }
    }
#else
    fl->f = drflac_open_file_with_metadata(path, flacMeta, dec, NULL);
#endif
    if (fl->f == NULL) {
        free(fl);
        return 0;
    }
    dec->rate = (int)fl->f->sampleRate;
    dec->length = (unsigned)fl->f->totalPCMFrameCount;
    dec->d = fl;
    dec->read = flacRead;
    dec->seek = flacSeek;
    dec->close = flacClose;
    return 1;
}
#endif

/* Ogg Opus (port/include/port/ogg_opus.h): a .opus file in Ogg, its LOOPSTART/LOOPLENGTH/LOOPEND comments in 48 kHz
 * samples (as Opus decodes) */
static void oggOpusTag(void* user, const char* text, int len) {
    loopTag((PortMusicDecoder*)user, text, len);
}

static int oggOpusRead(void* d, short* out, int frames) {
    return portNxOpusRead((NxOpus*)d, out, frames);
}

static int oggOpusSeek(void* d, unsigned frame) {
    return portNxOpusSeek((NxOpus*)d, frame);
}

static void oggOpusClose(void* d) {
    portNxOpusClose((NxOpus*)d);
}

static int oggOpusOpen(const char* path, PortMusicDecoder* dec) {
    NxOpusInfo info;
    char why[96];
    NxOpus* o = portOggOpusOpen(portMusicFileOpen(path), &info, oggOpusTag, dec, why, sizeof(why));
    if (o == NULL) {
        printf("[music] %s can't be played: %s\n", path, why);
        fflush(stdout);
        return 0;
    }
    dec->rate = info.rate;
    dec->length = info.length;
    dec->d = o;
    dec->read = oggOpusRead;
    dec->seek = oggOpusSeek;
    dec->close = oggOpusClose;
    return 1;
}

/* 1 if the file at path starts as an Ogg file does (an .opus that is Ogg Opus, not the remake's Switch Opus) */
int portMusicFileIsOgg(const char* path) {
    unsigned char head[4];
    FILE* f = portMusicFileOpen(path);
    int ok;
    if (f == NULL) {
        return 0;
    }
    ok = fread(head, 1, 4, f) == 4 && portOggOpusProbe(head, 4);
    fclose(f);
    return ok;
}

/* A loop beside the file: <its name>.loop (the same name, ".loop" in place of its extension), a few lines of
 * LOOPSTART=n and LOOPLENGTH=n or LOOPEND=n in the file's own samples, as its tags would say (# starts a comment).
 * Over the file's own tags. Strict: at most 1 KB, numbers only; anything else leaves the file's own loop. */
void portMusicFileLoopSidecar(const char* path, PortMusicDecoder* dec) {
    char side[1100], text[1025];
    const char* dot = strrchr(path, '.');
    const char* slash = strrchr(path, '/');
    PortMusicDecoder tags;
    FILE* f;
    size_t n, len;
    char* line;
    if (dot == NULL || (slash != NULL && dot < slash) || (size_t)(dot - path) + 6 > sizeof(side)) {
        return;
    }
    len = (size_t)(dot - path);
    memcpy(side, path, len);
    memcpy(side + len, ".loop", 6);
    f = portMusicFileOpen(side);
    if (f == NULL) {
        return;
    }
    n = fread(text, 1, sizeof(text), f);
    fclose(f);
    if (n == 0 || n >= sizeof(text)) {
        printf("[music] %s: its loop file is %s: the file's own loop\n", baseName(path), n == 0 ? "empty" : "over 1 KB");
        fflush(stdout);
        return;
    }
    text[n] = '\0';
    memset(&tags, 0, sizeof(tags));
    for (line = text; line != NULL && *line != '\0';) {
        char* next = strpbrk(line, "\r\n");
        char clean[48];
        size_t k = 0;
        if (next != NULL) {
            *next++ = '\0';
        }
        for (; *line != '\0' && *line != '#' && k + 1 < sizeof(clean); line++) {
            if (*line != ' ' && *line != '\t') {
                clean[k++] = *line;
            }
        }
        clean[k] = '\0';
        if (*line != '\0' && *line != '#') {
            printf("[music] %s: its loop file has a line too long: the file's own loop\n", baseName(path));
            fflush(stdout);
            return;
        }
        if (k > 0) {
            const char* eq = strchr(clean, '=');
            const char* d = eq != NULL ? eq + 1 : NULL;
            if (d == NULL || *d == '\0' || strspn(d, "0123456789") != strlen(d) || strlen(d) > 10) {
                printf("[music] %s: its loop file's line \"%s\" isn't KEY=number: the file's own loop\n", baseName(path),
                       clean);
                fflush(stdout);
                return;
            }
            loopTag(&tags, clean, (int)k);
        }
        line = next;
    }
    if (tags.loopStart == 0 && tags.loopEnd == 0 && tags.loopLength == 0) {
        return;
    }
    dec->loopStart = tags.loopStart;
    dec->loopEnd = tags.loopEnd;
    dec->loopLength = tags.loopLength;
    if (dec->loopEnd == 0 && dec->loopLength == 0) {
        dec->loopEnd = dec->length; /* (a start alone: to the file's end) */
    }
    printf("[music] %s: its loop from %s\n", baseName(path), baseName(side));
    fflush(stdout);
}

int portMusicFormats(void) {
    int f = 0;
#ifdef MUSIC_OGG
    f |= 1;
#endif
#ifdef MUSIC_MP3
    f |= 2;
#endif
#ifdef MUSIC_FLAC
    f |= 4;
#endif
    f |= 8; /* (Ogg Opus: libs/opus_rfc6716, always built) */
    return f;
}

int portMusicFileOpenPlain(const char* path, PortMusicDecoder* dec) {
    int ok = 0;
    switch (portMusicFileExt(path)) {
    case 0:
        return wavOpen(path, dec);
    case 1:
#ifdef MUSIC_OGG
        ok = oggOpen(path, dec);
#endif
        if (!ok && portMusicFileIsOgg(path)) {
            memset(dec, 0, sizeof(*dec));
            ok = oggOpusOpen(path, dec); /* (Opus in a file named .ogg) */
        }
        return ok;
#ifdef MUSIC_MP3
    case 2:
        return mp3Open(path, dec);
#endif
#ifdef MUSIC_FLAC
    case 3:
        return flacOpen(path, dec);
#endif
    case 4:
        return portMusicFileIsOgg(path) ? oggOpusOpen(path, dec) : 0;
    default:
        return 0;
    }
}
