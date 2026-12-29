/* The fixed fields of the settings (PortSettings) by key, and settings.txt's text: read, made and looked into
 * (core/include/port/settings_fields.h). No file and no backend: who holds the file reads and writes the text
 * (settings_aurora.c; another game's own). The features' own settings: settings_extra.c. */
#include "port/settings_fields.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/settings.h"
#include "port/soft_crash.h" /* portSettingsFieldValue */
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

static PortSettings sSettings = {
    "60", /* framerate */
    1,    /* vsync */
    0,    /* fullscreen */
    -1,   /* widescreen: not in the file yet */
    0,    /* resolution */
    0,    /* fps */
    1,    /* overlayFps */
    0,    /* overlayClock */
    0,    /* overlayBattery */
    1,    /* noPopIn */
    0,    /* texFilter */
    0,    /* msaa */
    0,    /* sideBars */
    1,    /* wideHud: the HUD at a wide frame's edges */
    100,  /* volume */
    0,    /* muteUnfocused */
    0,    /* pauseUnfocused */
    0,    /* backgroundInput */
    0,    /* cloudSync */
    1,    /* rumble */
    100,  /* rumbleStrength */
    1,    /* phoneRumble */
    1,    /* touchHaptics */
    100,  /* touchOpacity */
    100,  /* touchSize */
    0,    /* autoRun */
    0,    /* stickFixed */
    0,    /* tapA */
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    1,    /* orientation: landscape on phones and tablets (Settings > Display turns it) */
#else
    0,    /* orientation */
#endif
    0,    /* safeArea */
    3,    /* ffSpeed */
    0,    /* ffToggle */
    0,    /* textSpeed */
    0,    /* skipIntro */
    100,  /* runSpeed */
    0,    /* acCue */
    0,    /* language */
    0,    /* pal50Hz */
    0,    /* launcherSkip */
    0,    /* dumpTextures */
};

typedef PortSettingsField Field;

static const Field kFields[] = {
    {"framerate", NULL, 0, 0},
    {"vsync", &sSettings.vsync, 0, 1},
    {"fullscreen", &sSettings.fullscreen, 0, 2}, /* 0 a window, 1 borderless, 2 full screen (window.cpp) */
    {"widescreen", &sSettings.widescreen, 0, 1},
    {"resolution", &sSettings.resolution, 0, 8},
    {"fps", &sSettings.fps, 0, 4},
    {"overlay_fps", &sSettings.overlayFps, 0, 1},
    {"overlay_clock", &sSettings.overlayClock, 0, 1},
    {"overlay_battery", &sSettings.overlayBattery, 0, 1},
    {"no_pop_in", &sSettings.noPopIn, 0, 1},
    {"tex_filter", &sSettings.texFilter, 0, 1},
    {"msaa", &sSettings.msaa, 0, 1},
    {"side_bars", &sSettings.sideBars, 0, 1},
    {"wide_hud", &sSettings.wideHud, 0, 1},
    {"volume", &sSettings.volume, 0, 100},
    {"mute_unfocused", &sSettings.muteUnfocused, 0, 1},
    {"pause_unfocused", &sSettings.pauseUnfocused, 0, 1},
    {"background_input", &sSettings.backgroundInput, 0, 1},
    {"cloud_sync", &sSettings.cloudSync, 0, 1},
    {"rumble", &sSettings.rumble, 0, 1},
    {"rumble_strength", &sSettings.rumbleStrength, 0, 100},
    {"phone_rumble", &sSettings.phoneRumble, 0, 1},
    {"touch_haptics", &sSettings.touchHaptics, 0, 1},
    {"touch_opacity", &sSettings.touchOpacity, 20, 100},
    {"touch_size", &sSettings.touchSize, 50, 200},
    {"auto_run", &sSettings.autoRun, 0, 1},
    {"stick_fixed", &sSettings.stickFixed, 0, 1},
    {"tap_a", &sSettings.tapA, 0, 1},
    {"orientation", &sSettings.orientation, 0, 2},
    {"safe_area", &sSettings.safeArea, 0, 1},
    {"ff_speed", &sSettings.ffSpeed, 2, 8},
    {"ff_toggle", &sSettings.ffToggle, 0, 1},
    {"text_speed", &sSettings.textSpeed, 0, 3},
    {"skip_intro", &sSettings.skipIntro, 0, 1},
    {"run_speed", &sSettings.runSpeed, 100, 150},
    {"ac_cue", &sSettings.acCue, 0, 2},
    {"language", &sSettings.language, 0, 5},
    {"pal_50hz", &sSettings.pal50Hz, 0, 1},
    {"launcher_skip", &sSettings.launcherSkip, 0, 1},
    {"dump_textures", &sSettings.dumpTextures, 0, 1},
};
#define FIELD_COUNT (sizeof(kFields) / sizeof(kFields[0]))

PortSettings* portSettings(void) {
    return &sSettings;
}

static void set(const Field* f, const char* value) {
    if (f->value == NULL) {
        snprintf(sSettings.framerate, sizeof(sSettings.framerate), "%s", value);
    } else {
        int v = atoi(value);
        *f->value = v < f->min ? f->min : v > f->max ? f->max : v;
    }
}

/* the settings changed for this run only ($TTYD_SET_<key>, portSettingsSetForRun), their saved values and the
 * run's: settings.txt keeps the saved one while the setting is still at the run's (the player changing it makes
 * their value theirs, saved from then on). The frame rate, a string, alike. */
static char sOverridden[FIELD_COUNT];
static int sFileValue[FIELD_COUNT];
static int sRunValue[FIELD_COUNT];
static char sFramerateOverridden;
static char sFramerateFile[16];
static char sFramerateRun[16];

/* what settings.txt (and the iOS Settings app) gets for field i */
static int savedValue(size_t i) {
    if (sOverridden[i] && *kFields[i].value != sRunValue[i]) {
        sOverridden[i] = 0; /* (the player's own now) */
    }
    return sOverridden[i] ? sFileValue[i] : *kFields[i].value;
}

static const char* savedFramerate(void) {
    if (sFramerateOverridden && strcmp(sSettings.framerate, sFramerateRun) != 0) {
        sFramerateOverridden = 0;
    }
    return sFramerateOverridden ? sFramerateFile : sSettings.framerate;
}

/* tests: $TTYD_SETTINGS_DUMP's fixed fields (core/src/common/settings_extra.c) */
void portSettingsDumpFields(void* file) {
    size_t i;
    for (i = 0; i < FIELD_COUNT; i++) {
        if (kFields[i].value != NULL) {
            fprintf((FILE*)file, "field\t%s\t%d\t%d\t%d\n", kFields[i].key, *kFields[i].value, kFields[i].min,
                    kFields[i].max);
        }
    }
}

static const Field* field(const char* key) {
    size_t i;
    for (i = 0; i < FIELD_COUNT; i++) {
        if (strcmp(key, kFields[i].key) == 0) {
            return &kFields[i];
        }
    }
    return NULL;
}

/* key=value lines (settings.txt's), each set: a fixed field or a feature's own */
void portSettingsTextRead(char* text) {
    char* line = text;
    /* (a UTF-8 byte-order mark first, as some editors save one: skipped, else the first line's key was the mark and
       its key, and that setting was lost: skip_intro in a file written by PowerShell's Set-Content, gw12 11-21) */
    if ((unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) {
        line += 3;
    }
    while (*line != '\0') {
        char* end = line + strcspn(line, "\r\n");
        char* eq = strchr(line, '=');
        char saved = *end;
        *end = '\0';
        if (eq != NULL && eq < end) {
            const Field* f;
            *eq = '\0';
            if ((f = field(line)) != NULL) {
                set(f, eq + 1);
            } else {
                portSettingsExtraSet(line, eq + 1); /* a feature's own (settings_extra.c) */
            }
        }
        *end = saved;
        line = end + strspn(end, "\r\n");
    }
}

/* the fixed fields' values before settings.txt: their defaults (settings presets) */
static PortSettings sDefaults;
static int sDefaultsTaken;

int portSettingsDefault(const char* key, int* value) {
    const Field* f = field(key);
    if (f == NULL) {
        return portSettingsExtraDefault(key, value);
    }
    if (f->value == NULL || !sDefaultsTaken) {
        return 0;
    }
    *value = *(const int*)((const char*)&sDefaults + ((const char*)f->value - (const char*)&sSettings));
    return 1;
}

/* a setting changed by key, kept (settings presets): a field's or a declared one's */
int portSettingsSetKey(const char* key, const char* value) {
    const Field* f = field(key);
    if (f != NULL) {
        set(f, value);
        sOverridden[f - kFields] = 0;
        if (f->value == NULL) {
            sFramerateOverridden = 0;
        }
        return 1;
    }
    return portSettingsExtraSet(key, value);
}

void portSettingsDefaultsTake(void) {
    if (!sDefaultsTaken) {
        sDefaults = sSettings;
        sDefaultsTaken = 1;
    }
}

/* text put at the end of a string that grows; 0: no memory */
typedef struct Text {
    char* text;
    size_t size, room;
} Text;

static int put(Text* t, const char* format, ...) {
    va_list args;
    int n;
    va_start(args, format);
    n = vsnprintf(NULL, 0, format, args);
    va_end(args);
    if (n <= 0) {
        return 0;
    }
    if (t->size + (size_t)n + 1 > t->room) {
        const size_t room = t->room * 2 + (size_t)n + 4096;
        char* more = (char*)realloc(t->text, room);
        if (more == NULL) {
            return 0;
        }
        t->text = more;
        t->room = room;
    }
    va_start(args, format);
    vsnprintf(t->text + t->size, (size_t)n + 1, format, args);
    va_end(args);
    t->size += (size_t)n;
    return 1;
}

/* settings.txt's lines into io: 1 when all were put */
static int writeLines(Text* io) {
    size_t i;
    int ok = 1;
    for (i = 0; i < FIELD_COUNT; i++) {
        if (kFields[i].value == NULL) {
            ok = ok && put(io, "%s=%s\n", kFields[i].key, savedFramerate());
        } else {
            ok = ok && put(io, "%s=%d\n", kFields[i].key, savedValue(i));
        }
    }
    for (i = 0; i < (size_t)portSettingsExtraCount(); i++) {
        int value;
        const char* key = portSettingsExtraAt((int)i, &value);
        if (portSettingsExtraWritten((int)i)) { /* the changed ones (settings.h) */
            ok = ok && put(io, "%s=%d\n", key, value);
        }
    }
    return ok;
}

/* the text a write would make now (malloc'd), or NULL: what the changes are told against, so a value the
   file left out or the load put in place (a first start's, an upgrade's) is never taken for the player's */
char* portSettingsTextMake(void) {
    Text t = {NULL, 0, 0};
    if (!writeLines(&t)) {
        free(t.text);
        return NULL;
    }
    return t.text;
}

int portSettingsTextValue(const char* text, const char* key, int def) {
    const size_t keyLen = strlen(key);
    const char* line = text;
    int value = def;
    while (line != NULL && *line != '\0') {
        if (strncmp(line, key, keyLen) == 0 && line[keyLen] == '=') {
            value = atoi(line + keyLen + 1);
        }
        line += strcspn(line, "\n");
        line += *line == '\n';
    }
    return value;
}

/* a fixed field's value address (soft_crash.h), NULL for the frame rate or another key */
int* portSettingsFieldValue(const char* key) {
    const Field* f = field(key);
    return f != NULL ? f->value : NULL;
}

static int sHoldSaves;

/* each holder its own bit (port/settings.h's PORT_HOLD_SAVES_*): one holder's release never lets another's held
   values be written (a shared battle's end released a replay's or the device check's hold, whose for-the-run values
   then went to settings.txt as the player's) */
void portSettingsHoldSavesFor(int who, int hold) {
    if (hold) {
        sHoldSaves |= who;
    } else {
        sHoldSaves &= ~who;
    }
}

void portSettingsHoldSaves(int hold) {
    portSettingsHoldSavesFor(PORT_HOLD_SAVES_ANY, hold);
}

/* the fixed fields one by one ("sync what matters" online's battle settings, statesync_battle_pc.c):
 * key i and its value now, "" for one with no number (the frame rate), NULL past the last */
const char* portSettingsFieldAt(int i, int* value) {
    if (i < 0 || i >= (int)FIELD_COUNT) {
        return NULL;
    }
    if (kFields[i].value == NULL) {
        *value = 0;
        return "";
    }
    *value = *kFields[i].value;
    return kFields[i].key;
}

/* a setting's value for this run, never saved (online co-op's guest, a replay, the graphics watchdog):
 * settings.txt keeps the player's value until they change the setting themselves */
void portSettingsSetForRun(const char* key, const char* value) {
    const Field* f = field(key);
    if (f != NULL) {
        const size_t i = (size_t)(f - kFields);
        if (f->value == NULL) {
            if (!sFramerateOverridden) {
                snprintf(sFramerateFile, sizeof(sFramerateFile), "%s", sSettings.framerate);
                sFramerateOverridden = 1;
            }
            set(f, value);
            snprintf(sFramerateRun, sizeof(sFramerateRun), "%s", sSettings.framerate);
            return;
        }
        if (!sOverridden[i]) {
            sFileValue[i] = *f->value;
            sOverridden[i] = 1;
        }
        set(f, value);
        sRunValue[i] = *f->value;
    } else {
        portSettingsExtraForce(key, value);
    }
}

int portSettingsSavesHeld(void) {
    return sHoldSaves;
}

/* this run's overrides: $TTYD_SET_<key> for any setting (tests, as the
 * features' own take it, settings_extra.c), kept out of settings.txt */
void portSettingsRunOverridesTake(void) {
    size_t i;
    const char* over;
    for (i = 0; i < FIELD_COUNT; i++) {
        if (kFields[i].value != NULL && (over = portSettingsRunOverride(kFields[i].key)) != NULL) {
            sFileValue[i] = *kFields[i].value;
            sOverridden[i] = 1;
            set(&kFields[i], over);
            sRunValue[i] = *kFields[i].value;
        }
    }
}

const PortSettingsField* portSettingsFields(int* count) {
    *count = (int)FIELD_COUNT;
    return kFields;
}

void portSettingsFieldSet(int i, const char* value) {
    set(&kFields[i], value);
}

int portSettingsFieldSaved(int i) {
    return savedValue((size_t)i);
}

int portSettingsFieldHeld(int i) {
    if (kFields[i].value == NULL) {
        savedFramerate(); /* (the player's own since: no longer held) */
        return sFramerateOverridden;
    }
    savedValue((size_t)i);
    return sOverridden[i];
}

int portSettingsFieldHeldIs(int i, const char* text) {
    return kFields[i].value == NULL ? sFramerateOverridden && strcmp(text, sFramerateFile) == 0
                                    : sOverridden[i] && atoi(text) == sFileValue[i];
}

const char* portSettingsFramerateSaved(void) {
    return savedFramerate();
}
