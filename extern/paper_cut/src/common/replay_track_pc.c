/* A replay's track (core/include/port/replay_track.h, replay.h): what every controller gave in each step, run-length, and
 * the game's fingerprint every PORT_REPLAY_CHECK_EVERY steps. The controllers come and go as PORT_REPLAY_PAD_BYTES bytes
 * each, packed by the game's own side (Paper Cut's: replay_pc.c).
 *
 * Recording: each step's input is kept. Playback: it is given back step by step, the fingerprints compared as the same
 * steps come: one that differs means the game went out of step (another version, other mods, a setting...), said once
 * and kept for the label. Past the end there is no input any more. */
#include "port/online.h"
#include "port/replay.h"
#include "port/replay_track.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { IDLE, RECORDING, PLAYING };

static int sMode;
static unsigned sFrame;
static PortReplayRun* sRuns;
static size_t sRunCount, sRunCap;
static PortReplayCheck* sChecks;
static size_t sCheckCount, sCheckCap;
/* playback */
static unsigned sLength, sChecked, sInStep;
static size_t sRunAt, sCheckAt;
static unsigned sInRun; /* frames of sRuns[sRunAt] played */
static long sOutOfStep = -1;
static int sStopAsked, sFinished;
static unsigned char* sChapters; /* each file loaded: the chapter played again it went on in, 0 none */
static size_t sChapterCount, sChapterCap, sChapterAt;

static void* grow(void* p, size_t* cap, size_t need, size_t size) {
    if (need <= *cap) {
        return p;
    }
    size_t nextCap = *cap < 64 ? 64 : *cap * 2;
    if (nextCap < need) {
        nextCap = need;
    }
    void* next = realloc(p, nextCap * size);
    if (next == NULL) {
        fprintf(stdout, "[replay] out of memory\n");
        abort();
    }
    *cap = nextCap;
    return next;
}

static void clearAll(void) {
    sRunCount = sCheckCount = 0;
    sFrame = sLength = sChecked = sInStep = 0;
    sRunAt = sCheckAt = 0;
    sInRun = 0;
    sOutOfStep = -1;
    sStopAsked = sFinished = 0;
    sChapterCount = sChapterAt = 0;
}

void portReplayRecordBegin(void) {
    clearAll();
    sMode = RECORDING;
    printf("[replay] recording begins\n");
    fflush(stdout);
}

void portReplayRecordEnd(void) {
    if (sMode == RECORDING) {
        sMode = IDLE;
        printf("[replay] recording ends: %u frames, %u runs, %u checks\n", sFrame, (unsigned)sRunCount,
               (unsigned)sCheckCount);
        fflush(stdout);
    }
}

int portReplayRecording(void) {
    return sMode == RECORDING;
}

const PortReplayRun* portReplayRuns(size_t* count) {
    *count = sRunCount;
    return sRuns;
}

const PortReplayCheck* portReplayChecks(size_t* count) {
    *count = sCheckCount;
    return sChecks;
}

void portReplayPlayBegin(const PortReplayRun* runs, size_t runCount, const PortReplayCheck* checks,
                         size_t checkCount) {
    size_t i;
    clearAll();
    sRuns = grow(sRuns, &sRunCap, runCount, sizeof(*sRuns));
    sChecks = grow(sChecks, &sCheckCap, checkCount, sizeof(*sChecks));
    if (runCount > 0) {
        memcpy(sRuns, runs, runCount * sizeof(*sRuns));
    }
    if (checkCount > 0) {
        memcpy(sChecks, checks, checkCount * sizeof(*sChecks));
    }
    sRunCount = runCount;
    sCheckCount = checkCount;
    for (i = 0; i < runCount; i++) {
        sLength += runs[i].frames;
    }
    sMode = PLAYING;
    printf("[replay] playback begins: %u frames, %u checks\n", sLength, (unsigned)checkCount);
    fflush(stdout);
}

void portReplayChapterNote(int chapter) {
    if (sMode == RECORDING) {
        sChapters = grow(sChapters, &sChapterCap, sChapterCount + 1, 1);
        sChapters[sChapterCount++] = (unsigned char)chapter;
    }
}

void portReplayChapterNoteIs(int chapter) {
    if (sMode == RECORDING && sChapterCount > 0) {
        sChapters[sChapterCount - 1] = (unsigned char)chapter;
    }
}

int portReplayChapterNext(void) {
    return sMode == PLAYING && sChapterAt < sChapterCount ? sChapters[sChapterAt++] : 0;
}

const unsigned char* portReplayChapters(size_t* count) {
    size_t i;
    *count = 0;
    for (i = 0; i < sChapterCount; i++) {
        if (sChapters[i] != 0) {
            *count = i + 1;
        }
    }
    return *count > 0 ? sChapters : (const unsigned char*)"";
}

void portReplayChaptersSet(const unsigned char* chapters, size_t count) {
    sChapters = grow(sChapters, &sChapterCap, count, 1);
    if (count > 0) {
        memcpy(sChapters, chapters, count);
    }
    sChapterCount = count;
}

int portReplayPlaying(void) {
    return sMode == PLAYING;
}

static int sApart;

void portReplayApartBegin(void) {
    sApart = 1;
}

int portReplayApart(void) {
    return sApart || sMode == PLAYING;
}

int portReplayFinished(void) {
    return sMode == PLAYING && sFinished;
}

int portReplayStopAsked(void) {
    return sStopAsked;
}

long portReplayOutOfStep(void) {
    return sOutOfStep;
}

int portReplayActive(void) {
    return sMode != IDLE;
}

unsigned portReplayFrame(void) {
    return sFrame;
}

unsigned portReplayLength(void) {
    return sMode == PLAYING ? sLength : sFrame;
}

static void record(const unsigned char pads[PORT_REPLAY_PADS][PORT_REPLAY_PAD_BYTES]) {
    if (sRunCount > 0 && sRuns[sRunCount - 1].frames < 0xFFFFFFFFu &&
        memcmp(sRuns[sRunCount - 1].pads, pads, sizeof(sRuns[0].pads)) == 0) {
        sRuns[sRunCount - 1].frames++;
        return;
    }
    sRuns = grow(sRuns, &sRunCap, sRunCount + 1, sizeof(*sRuns));
    sRuns[sRunCount].frames = 1;
    memcpy(sRuns[sRunCount].pads, pads, sizeof(sRuns[0].pads));
    sRunCount++;
}

static void check(unsigned frame) {
    const unsigned long long hash = portOnlineFingerprint();
    if (sMode == RECORDING) {
        sChecks = grow(sChecks, &sCheckCap, sCheckCount + 1, sizeof(*sChecks));
        sChecks[sCheckCount].frame = frame;
        sChecks[sCheckCount].hash = hash;
        sCheckCount++;
        return;
    }
    while (sCheckAt < sCheckCount && sChecks[sCheckAt].frame < frame) {
        sCheckAt++;
    }
    if (sCheckAt >= sCheckCount || sChecks[sCheckAt].frame != frame) {
        return;
    }
    sChecked++;
    if (sChecks[sCheckAt].hash != hash) {
        if (sOutOfStep < 0) {
            sOutOfStep = (long)frame;
            printf("[replay] out of step at frame %u: %016llx here, %016llx recorded\n", frame, hash,
                   sChecks[sCheckAt].hash);
            fflush(stdout);
        }
    } else {
        sInStep++;
        printf("[replay] in step at frame %u\n", frame);
        fflush(stdout);
    }
    sCheckAt++;
}

void portReplayAskStop(void) {
    if (sMode == PLAYING && !sStopAsked) {
        printf("[replay] stop asked at frame %u\n", sFrame);
        fflush(stdout);
        sStopAsked = 1;
    }
}

void portReplayTrackEnd(void) {
    clearAll();
    sMode = IDLE;
}

void portReplayTrackCheck(void) {
    if (sMode != IDLE && sFrame > 0 && sFrame % PORT_REPLAY_CHECK_EVERY == 0) {
        check(sFrame);
    }
}

int portReplayTrackStep(unsigned char pads[PORT_REPLAY_PADS][PORT_REPLAY_PAD_BYTES]) {
    if (sMode == RECORDING) {
        record((const unsigned char(*)[PORT_REPLAY_PAD_BYTES])pads);
        sFrame++;
        return 1;
    }
    if (sMode != PLAYING) {
        return 0;
    }
    while (sRunAt < sRunCount && sInRun >= sRuns[sRunAt].frames) {
        sRunAt++;
        sInRun = 0;
    }
    sFrame++;
    if (sRunAt >= sRunCount) {
        if (!sFinished) {
            sFinished = 1;
            printf("[replay] playback finished at frame %u: %u of %u checks in step\n", sFrame - 1, sInStep, sChecked);
            fflush(stdout);
        }
        return 0;
    }
    memcpy(pads, sRuns[sRunAt].pads, sizeof(sRuns[0].pads));
    sInRun++;
    return 1;
}
