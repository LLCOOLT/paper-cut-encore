/* What the Paper Cut guide tells (core/include/port/pc_guide_talk.h): the features ready to try, and which modes were run
 * on this device. Who he is and where he stands are the game's own (this one: port/src/aurora/pc_guide_aurora.c). */
#include "port/pc_guide_talk.h"
#include "port/discover.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/postgame_extra.h"
#include "port/practice.h"
#include "port/record_file.h"
#include <stdio.h>
#include <string.h>

#define TOLD_MAX 4 /* the features a "What's new?" tells at most */

/* --- the modes run on this device (portModeLeaveName's names) ------------------------------------------------- */

#define TRIED 48
static char sTried[TRIED][48];
static int sTriedCount, sTriedRead;

static void triedPath(char* out, size_t size) {
    snprintf(out, size, "%s/guide.txt", portPracticeUserDir());
}

static void triedWrite(void) {
    char path[1024];
    FILE* f;
    int i, ok = 0;
    triedPath(path, sizeof(path));
    if ((f = portFileWriteOpen(path, "w")) != NULL) { /* (to .tmp, renamed over it once whole) */
        fprintf(f, "# Paper Cut's guide in Rogueport: the modes run on this device\n");
        for (i = 0; i < sTriedCount; i++) {
            fprintf(f, "tried %s\n", sTried[i]);
        }
        ok = portFileWriteClose(f, path);
    }
    if (!ok) {
        portRecordOwedDevice(triedWrite);
    }
}

/* (one that is there and can't be read now, another program holds it, is asked for again, and nothing goes over it) */
static void triedRead(void) {
    char path[1024], line[96];
    FILE* f;
    int again, i;
    if (sTriedRead) {
        return;
    }
    triedPath(path, sizeof(path));
    again = portKeptHeld(path);
    if ((f = portKeptOpen(path, "r", &sTriedRead)) == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL && sTriedCount < TRIED) {
        if (strncmp(line, "tried ", 6) == 0) {
            line[strcspn(line, "\r\n")] = '\0';
            for (i = 0; i < sTriedCount && strcmp(sTried[i], line + 6) != 0; i++) {
            }
            if (i == sTriedCount) {
                snprintf(sTried[sTriedCount++], sizeof(sTried[0]), "%s", line + 6);
            }
        }
    }
    fclose(f);
    if (again) {
        triedWrite();
    }
}

int portGuideTried(const char* name) {
    int i;
    triedRead();
    for (i = 0; i < sTriedCount; i++) {
        if (strcmp(sTried[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

void portGuideTriedAdd(const char* name) {
    if (name == NULL || portGuideTried(name) || sTriedCount >= TRIED) {
        return;
    }
    snprintf(sTried[sTriedCount++], sizeof(sTried[0]), "%s", name);
    triedWrite();
    printf("[guide] mode run: %s\n", name);
    fflush(stdout);
}

/* --- the talk ------------------------------------------------------------------------------------------------ */

void portGuideAdd(char* line, int size, const char* gameText) {
    const size_t n = strlen(line);
    snprintf(line + n, (size_t)size - n, "%s%s", n > 0 ? "<p>" : "", gameText);
}

/* A Things to try line as the guide says it: its menu path ("...: Settings, Adventure, Style and hero, Play as.")
 * read out by a Toad was a list of menu words; he says the line, then where in short, the path's first and last
 * ("Play as Luigi, Peach or Bowser. (Settings, Play as)"). The path is found in the English line and cut from its
 * translation by the same count of parts; a line without one, or a translation not cut alike, is said whole. */

/* the separator ending just before said[i]: its length and kind (1 a comma: ", " or the JP one; 2 the path's start:
   ": ", ":", the JP colon or ". "), 0 none */
static int pathSep(const char* said, size_t i, int* kind) {
    if (i >= 2 && said[i - 2] == ',' && said[i - 1] == ' ') {
        *kind = 1;
        return 2;
    }
    if (i >= 3 && memcmp(said + i - 3, "\xE3\x80\x81", 3) == 0) { /* font_chars: not drawn */
        *kind = 1;
        return 3;
    }
    if (i >= 2 && (said[i - 2] == ':' || said[i - 2] == '.') && said[i - 1] == ' ') {
        *kind = 2;
        return 2;
    }
    if (i >= 1 && said[i - 1] == ':') {
        *kind = 2;
        return 1;
    }
    if (i >= 3 && memcmp(said + i - 3, "\xEF\xBC\x9A", 3) == 0) {
        *kind = 2;
        return 3;
    }
    return 0;
}

/* (the menus' Japanese 。, as bytes: looked for, never drawn with the game's font) font_chars: off */
static int endsSentence(const char* s, size_t n) {
    return (n > 0 && strchr(".!?", s[n - 1]) != NULL) ||
           (n >= 3 && (memcmp(s + n - 3, "\xE3\x80\x82", 3) == 0 || memcmp(s + n - 3, "\xEF\xBC\x81", 3) == 0 ||
                       memcmp(s + n - 3, "\xEF\xBC\x9F", 3) == 0));
}
/* font_chars: on */

static const char* spoken(const char* english) {
    static char out[2][600];
    static int which;
    char* o = out[which ^= 1];
    const char* said = portPgTr(english);
    const char* path = strstr(english, ": Settings, ");
    const char* p;
    char first[96], last[160], body[400];
    size_t cut, n;
    int parts = 1, k, jp;
    if (path == NULL) {
        path = strstr(english, ". Settings, ");
    }
    snprintf(o, sizeof(out[0]), "%s", said);
    if (path == NULL) {
        return o;
    }
    for (p = path + 2; (p = strstr(p, ", ")) != NULL; p += 2) {
        parts++;
    }
    /* the translation's path: its parts back from the end, the first one after the path's start */
    cut = strlen(said);
    for (k = 0; k < parts; k++) {
        size_t i = cut;
        int kind = 0, len = 0;
        while (i > 0 && (len = pathSep(said, i, &kind)) == 0) {
            i--;
        }
        if (i == 0 || kind != (k == parts - 1 ? 2 : 1)) {
            return o;
        }
        if (k == 0) {
            snprintf(last, sizeof(last), "%.*s", (int)(cut - i), said + i);
        }
        if (k == parts - 1) {
            snprintf(first, sizeof(first), "%.*s", (int)(cut - i), said + i);
        }
        cut = i - (size_t)len;
    }
    /* the line's end mark (the path's: "." or the JP full stop) closes what he says */
    n = strlen(last);
    jp = n >= 3 && memcmp(last + n - 3, "\xE3\x80\x82", 3) == 0; /* font_chars: not drawn */
    if (jp) {
        last[n - 3] = '\0';
    } else if (n > 0 && last[n - 1] == '.') {
        last[n - 1] = '\0';
    }
    snprintf(body, sizeof(body), "%.*s", (int)cut, said);
    n = strlen(body);
    while (n > 0 && body[n - 1] == ' ') {
        body[--n] = '\0';
    }
    if (n == 0 || first[0] == '\0' || last[0] == '\0') {
        return o;
    }
    if (!endsSentence(body, n)) {
        snprintf(body + n, sizeof(body) - n, "%s", jp ? "\xE3\x80\x82" : "."); /* font_chars: not drawn */
    }
    /* (", " between them: the game's font has no '>', drawn as its replacement box, ideasm1_guide_on) */
    snprintf(o, sizeof(out[0]), "%s (%s, %s)", body, first, last);
    return o;
}

void portGuideWhatsNew(char* line, int size) {
    int i, told = 0;
    for (i = 0; i < portDiscoverCount() && told < TOLD_MAX; i++) {
        const PortDiscoverInfo* d = portDiscoverAt(i);
        if (portDiscoverIsReady(i) && !portDiscoverIsUsed(i) && !portDiscoverIsLooked(i)) {
            if (told == 0) {
                portGuideAdd(line, size, portPgTr("Here's what's new since we last talked."));
            }
            portGuideAdd(line, size, spoken(d->line));
            portDiscoverLooked(d->id);
            told++;
            printf("[guide] told: %s\n", d->id);
        }
    }
    if (told == 0) {
        portGuideAdd(line, size, portPgTr("Nothing new since we last talked. I'll keep my ears open!"));
    }
}

void portGuideWhatsReady(char* line, int size) {
    static int sFrom; /* (each ask starts further down the list: a few different ones each time) */
    char n[160];
    int i, ready = 0, told = 0;
    for (i = 0; i < portDiscoverCount(); i++) {
        ready += portDiscoverIsReady(i) && !portDiscoverIsUsed(i);
    }
    if (ready == 0) {
        portGuideAdd(line, size, portPgTr("You've tried everything that's ready. Come back as the adventure goes on!"));
        return;
    }
    snprintf(n, sizeof(n), portPgTr("%d things are ready for you to try. Here are a few."), ready);
    portGuideAdd(line, size, n);
    for (i = 0; i < portDiscoverCount() && told < 3; i++) {
        const int k = (sFrom + i) % portDiscoverCount();
        if (portDiscoverIsReady(k) && !portDiscoverIsUsed(k)) {
            portGuideAdd(line, size, spoken(portDiscoverAt(k)->line));
            told++;
            sFrom = k + 1;
        }
    }
}
