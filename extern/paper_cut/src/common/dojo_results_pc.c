/* The action-command dojo (core/include/port/dojo.h): the command types, the settings, the kept results and what they
 * suggest. The judging and its window over the battle: port/src/common/dojo_pc.c. */
#include "port/dojo.h"
#include "port/dojo_results.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char* const kKeys[PORT_DOJO_TYPES] = {
    "jump",   "hammer",  "special", "goombella", "koops", "flurrie",    "yoshi",
    "vivian", "bobbery", "mowz",    "guard",     "superguard", "stylish", "team",
};

static const char* const kNames[PORT_DOJO_TYPES] = {
    "Jump",   "Hammer",  "Special moves", "Goombella", "Koops",      "Flurrie", "Yoshi",
    "Vivian", "Bobbery", "Ms. Mowz",      "Guard",     "Superguard", "Stylish", "Team attacks",
};

const char* portDojoTypeKey(int type) {
    return type >= 0 && type < PORT_DOJO_TYPES ? kKeys[type] : "";
}

const char* portDojoTypeName(int type) {
    return type >= 0 && type < PORT_DOJO_TYPES ? kNames[type] : "";
}

int portDojoTypeGroup(int type) {
    return type == PORT_DOJO_GUARD || type == PORT_DOJO_SUPERGUARD ? 1 : 0;
}

int* gPortDojoAssist[PORT_DOJO_TYPES]; /* "ac_assist_<key>": 0 off .. 3 most */
int* gPortDojoFeedback;                /* "dojo_feedback": the judging's window in every battle */

void portDojoDeclare(void) {
    int i;
    if (gPortDojoFeedback != NULL) {
        return;
    }
    for (i = 0; i < PORT_DOJO_TYPES; i++) {
        char key[48];
        snprintf(key, sizeof(key), "ac_assist_%s", kKeys[i]);
        gPortDojoAssist[i] = portSettingsDeclare(key, 0, 0, 3);
    }
    gPortDojoFeedback = portSettingsDeclare("dojo_feedback", 0, 0, 1);
}

/* --- results --- */

PortDojoStats gPortDojoLife[PORT_DOJO_TYPES], gPortDojoSession[PORT_DOJO_TYPES];
int sLifeRead, gPortDojoLifeDirty;

static void statsPath(char* out, size_t size) {
    snprintf(out, size, "%s/dojo.txt", portSettingsUserPath());
}

/* (again: it couldn't be read before, and what was tried meanwhile is added to it) */
void portDojoReadLife(void) {
    char path[1024], line[160];
    int again;
    FILE* f;
    if (sLifeRead) {
        return;
    }
    sLifeRead = 1;
    statsPath(path, sizeof(path));
    again = portKeptHeld(path);
    f = portKeptOpen(path, "r", &sLifeRead);
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char key[32];
        PortDojoStats s;
        int i;
        memset(&s, 0, sizeof(s));
        if (sscanf(line, "%31s %d %d %d %d %d %f", key, &s.attempts, &s.hits, &s.measured, &s.early, &s.late,
                   &s.offsetSum) < 3) {
            continue;
        }
        for (i = 0; i < PORT_DOJO_TYPES; i++) {
            if (strcmp(key, kKeys[i]) == 0) {
                gPortDojoLife[i].attempts += s.attempts;
                gPortDojoLife[i].hits += s.hits;
                gPortDojoLife[i].measured += s.measured;
                gPortDojoLife[i].early += s.early;
                gPortDojoLife[i].late += s.late;
                gPortDojoLife[i].offsetSum += s.offsetSum;
            }
        }
    }
    fclose(f);
    gPortDojoLifeDirty |= again;
}

void portDojoWriteLife(void) {
    char path[1024];
    FILE* f;
    int i;
    if (!gPortDojoLifeDirty) {
        return;
    }
    gPortDojoLifeDirty = 0;
    statsPath(path, sizeof(path));
    f = portFileWriteOpen(path, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "# Paper Cut's action-command dojo: type attempts hits measured early late offset-sum (frames)\n");
    for (i = 0; i < PORT_DOJO_TYPES; i++) {
        const PortDojoStats* s = &gPortDojoLife[i];
        fprintf(f, "%s %d %d %d %d %d %.1f\n", kKeys[i], s->attempts, s->hits, s->measured, s->early, s->late,
                (double)s->offsetSum);
    }
    portFileWriteClose(f, path);
}

void portDojoGetStats(int type, int session, PortDojoStats* out) {
    portDojoReadLife();
    memset(out, 0, sizeof(*out));
    if (type >= 0 && type < PORT_DOJO_TYPES) {
        *out = session ? gPortDojoSession[type] : gPortDojoLife[type];
    }
}

void portDojoResetStats(void) {
    portDojoReadLife();
    memset(gPortDojoLife, 0, sizeof(gPortDojoLife));
    memset(gPortDojoSession, 0, sizeof(gPortDojoSession));
    gPortDojoLifeDirty = 1;
    portDojoWriteLife();
}

int portDojoSuggest(int type) {
    PortDojoStats s;
    int pct;
    portDojoGetStats(type, 0, &s);
    if (s.attempts < 5) {
        return -1;
    }
    pct = s.hits * 100 / s.attempts;
    return pct >= 85 ? 0 : pct >= 65 ? 1 : pct >= 45 ? 2 : 3;
}

int portDojoApplySuggestions(void) {
    int i, changed = 0;
    portDojoDeclare();
    for (i = 0; i < PORT_DOJO_TYPES; i++) {
        const int s = portDojoSuggest(i);
        char key[48], value[8];
        if (s < 0 || s == *gPortDojoAssist[i]) {
            continue;
        }
        snprintf(key, sizeof(key), "ac_assist_%s", kKeys[i]);
        snprintf(value, sizeof(value), "%d", s);
        portSettingsSetKey(key, value);
        changed++;
    }
    portSettingsSetKey("ac_attack_assist", "3");
    portSettingsSetKey("ac_guard_assist", "3");
    portSettingsSave();
    return changed;
}

void portDojoAddTo(PortDojoStats* s, int hit, int measured, float offset) {
    s->attempts++;
    s->hits += hit ? 1 : 0;
    if (measured) {
        s->measured++;
        s->offsetSum += offset;
        s->early += offset < 0.0f && !hit ? 1 : 0;
        s->late += offset > 0.0f && !hit ? 1 : 0;
    }
}

int gPortDojoAttacks;            /* PORT_DOJO_DUMMY_* */

void portDojoSetAttacks(int attacks) {
    gPortDojoAttacks = attacks;
}

int portDojoAttacks(void) {
    return gPortDojoAttacks;
}
