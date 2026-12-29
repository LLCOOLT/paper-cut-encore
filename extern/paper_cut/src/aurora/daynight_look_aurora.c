/* Day and night (core/include/port/daynight.h), what no game's drawing is in: which rooms take the time of day, which
 * places keep an hour of their own, the hour now, and the look of each hour. Paper Cut's drawing by it is
 * port/src/aurora/daynight_aurora.c, Paper Cut Encore's features/day_night: both games name their maps alike. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "port/daynight.h"
#include "port/settings.h"

/* ---- the rooms ---- */

enum {
    ROOM_NONE = PORT_DAYNIGHT_NONE,
    ROOM_OUTDOOR = PORT_DAYNIGHT_OUTDOOR,
    ROOM_WINDOWS = PORT_DAYNIGHT_WINDOWS,
    ROOM_SHAFTS = PORT_DAYNIGHT_SHAFTS,
    ROOM_INDOOR = PORT_DAYNIGHT_INDOOR
};

/* The field's outdoor rooms (ROOM_OUTDOOR: the whole picture), and the indoor ones whose windows, gaps or open
 * ends show the sky (ROOM_WINDOWS: the far layer seen through them, the room itself the softer indoor look). Each checked
 * against a capture of the room at noon, sunset and night (every room of these areas was looked at). */
typedef struct Room {
    const char* map;
    int kind;
} Room;
static const Room kRooms[] = {
    /* Rogueport: the harbour, the plaza, the east and west sides, the station (not its sewers, houses or shops) */
    {"gor_00", ROOM_OUTDOOR}, {"gor_01", ROOM_OUTDOOR}, {"gor_02", ROOM_OUTDOOR}, {"gor_03", ROOM_OUTDOOR},
    {"gor_04", ROOM_OUTDOOR},
    /* Petal Meadows, Petalburg and the road east (not Shhwonk Fortress's halls and courts: hei_03, hei_05,
       hei_07 to hei_12) */
    {"hei_00", ROOM_OUTDOOR}, {"hei_13", ROOM_OUTDOOR}, {"hei_01", ROOM_OUTDOOR}, {"nok_00", ROOM_OUTDOOR},
    {"nok_01", ROOM_OUTDOOR}, {"hei_02", ROOM_OUTDOOR}, {"hei_04", ROOM_OUTDOOR}, {"hei_06", ROOM_OUTDOOR},
    /* Hooktail Castle: the moat outside its wall and the tower's rampart (gon_10) outdoors; the windows of the
       entrance hall, the long halls (gon_02, gon_09), the stair rooms (gon_04, gon_05), the armoury (gon_12) and
       the tower top's hall (gon_11), the cells (gon_03, gon_06, their barred windows). Its pit, crushers and the rooms with no window keep the game's
       (gon_07, gon_08, gon_13); Hooktail's battle its own. */
    {"gon_01", ROOM_OUTDOOR}, {"gon_10", ROOM_OUTDOOR}, {"gon_00", ROOM_WINDOWS}, {"gon_02", ROOM_WINDOWS},
    {"gon_04", ROOM_WINDOWS}, {"gon_05", ROOM_WINDOWS}, {"gon_09", ROOM_WINDOWS}, {"gon_11", ROOM_WINDOWS},
    {"gon_12", ROOM_WINDOWS}, {"gon_03", ROOM_WINDOWS}, {"gon_06", ROOM_WINDOWS},
    /* Shhwonk Fortress's halls with a shaft of sun from a window out of the picture (hei_03, hei_05, hei_07) */
    {"hei_03", ROOM_SHAFTS}, {"hei_05", ROOM_SHAFTS}, {"hei_07", ROOM_SHAFTS},
    /* the Great Tree (open to the sky between its trunks: the whole room takes the hour, inGreatTree) */
    {"mri_01", ROOM_WINDOWS}, {"mri_02", ROOM_WINDOWS}, {"mri_03", ROOM_WINDOWS},
    {"mri_04", ROOM_WINDOWS}, {"mri_05", ROOM_WINDOWS}, {"mri_06", ROOM_WINDOWS}, {"mri_07", ROOM_WINDOWS},
    {"mri_08", ROOM_WINDOWS}, {"mri_09", ROOM_WINDOWS}, {"mri_10", ROOM_WINDOWS}, {"mri_11", ROOM_WINDOWS},
    {"mri_12", ROOM_WINDOWS}, {"mri_13", ROOM_WINDOWS}, {"mri_14", ROOM_WINDOWS}, {"mri_15", ROOM_WINDOWS},
    {"mri_16", ROOM_WINDOWS}, {"mri_17", ROOM_WINDOWS}, {"mri_18", ROOM_WINDOWS}, {"mri_19", ROOM_WINDOWS},
    {"mri_20", ROOM_WINDOWS},
    /* Boggly Woods and the Great Tree's outside; Flurrie's house (win_04, win_05) has the sky in its windows */
    {"win_00", ROOM_OUTDOOR}, {"win_01", ROOM_OUTDOOR}, {"win_02", ROOM_OUTDOOR}, {"win_03", ROOM_OUTDOOR},
    {"win_06", ROOM_OUTDOOR}, {"mri_00", ROOM_OUTDOOR}, {"win_04", ROOM_WINDOWS}, {"win_05", ROOM_WINDOWS},
    /* the blimp's flight and Glitzville's plaza */
    {"tou_00", ROOM_OUTDOOR}, {"tou_01", ROOM_OUTDOOR},
    /* Keelhaul Key's shore, jungle and bridge; the grotto's mouth onto the sea */
    {"muj_00", ROOM_OUTDOOR}, {"muj_01", ROOM_OUTDOOR}, {"muj_02", ROOM_OUTDOOR}, {"muj_03", ROOM_OUTDOOR},
    {"muj_04", ROOM_OUTDOOR}, {"muj_05", ROOM_OUTDOOR}, {"muj_10", ROOM_WINDOWS},
    /* Mario Bros.' house, outside and in (its prologue and epilogue scenes keep the story's own time: kSceneHeld) */
    {"aaa_00", ROOM_OUTDOOR},
    /* Poshley Heights, the Sanctum indoors */
    {"pik_00", ROOM_OUTDOOR}, {"pik_01", ROOM_OUTDOOR}, {"pik_04", ROOM_OUTDOOR}, {"pik_02", ROOM_INDOOR},
    {"pik_03", ROOM_INDOOR},
    /* Fahr Outpost and its fields */
    {"bom_00", ROOM_OUTDOOR}, {"bom_01", ROOM_OUTDOOR}, {"bom_02", ROOM_OUTDOOR}, {"bom_03", ROOM_OUTDOOR},
    {"bom_04", ROOM_OUTDOOR},
};

/* The places whose story fixes the time of day, held at it whatever the hour (a playtester's ask): no look is
 * drawn and the on-screen time steps aside there (daynight_clock_aurora.c), the place being at its own hour. Held
 * ahead of everything, the tests' every-room switch too. By area (the map's prefix), each checked at noon and
 * midnight on the clock. The rest of the field's areas are the clock's (kRooms) or indoors, the game's own picture
 * (and the clock shown: indoors keeps the day's hour). */
typedef struct Held {
    const char* prefix;
    const char* what; /* for the log */
} Held;
static const Held kHeld[] = {
    {"usu_", "Twilight Town's twilight"},
    {"gra_", "Twilight Trail's twilight"},
    {"jin_", "Creepy Steeple's twilight"},
    {"hom_", "Riverside Station's dusk"},
    {"eki_", "Riverside Station's dusk"},
    {"rsh_", "the Excess Express's own cars"},
    {"moo_", "the Moon: space"},
    {"aji_", "the X-Naut Fortress: space"},
    {"las_", "the Palace of Shadow's dark"},
    {"end_", "the ending's staff roll"},
    {"jon_", "the Pit of 100 Trials: no sky"},
    {"gor_11", "Rogueport's sea approach: the story's dusk"},
    {"gor_12", "Rogueport's sea approach: the story's sunset"},
};

const char* portDayNightHeldMap(const char* map) {
    size_t i;
    for (i = 0; map != NULL && i < sizeof(kHeld) / sizeof(kHeld[0]); i++) {
        if (strncmp(map, kHeld[i].prefix, strlen(kHeld[i].prefix)) == 0) {
            return kHeld[i].what;
        }
    }
    return NULL;
}

int portDayNightRoomKind(const char* map) {
    size_t i;
    if (map == NULL || map[0] == '\0' || portDayNightHeldMap(map) != NULL) {
        return ROOM_NONE;
    }
    {
        /* tests: $TTYD_DAYNIGHT_ROOMS=all takes every field room as outdoor, =windows as its windows only (the
           classification's captures) */
        static int sAll = -1;
        if (sAll < 0) {
            const char* e = getenv("TTYD_DAYNIGHT_ROOMS");
            sAll = e == NULL ? 0 : strcmp(e, "all") == 0 ? ROOM_OUTDOOR : strcmp(e, "windows") == 0 ? ROOM_WINDOWS : 0;
        }
        if (sAll) {
            return sAll;
        }
    }
    for (i = 0; i < sizeof(kRooms) / sizeof(kRooms[0]); i++) {
        if (strcmp(map, kRooms[i].map) == 0) {
            return kRooms[i].kind;
        }
    }
    return ROOM_NONE;
}

/* ---- the day ---- */

typedef struct Key {
    float hour;
    float light[3], shadow[3], lift[3];
    float saturation;
    float glow[3], glowAmount;
    float sky[3], skyAmount;
    float haze, keep, stars;
} Key;

#define NIGHT                                                                                                     \
    {0.40f, 0.47f, 0.70f}, {0.86f, 0.90f, 1.16f}, {0.014f, 0.020f, 0.042f}, 0.62f, {0.0f, 0.0f, 0.0f}, 0.0f,       \
        {0.045f, 0.070f, 0.170f}, 0.86f, 0.38f, 0.55f, 1.0f
#define DAY                                                                                                       \
    {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, 1.0f, {0.0f, 0.0f, 0.0f}, 0.0f,                   \
        {0.80f, 0.84f, 0.95f}, 0.0f, 0.0f, 0.0f, 0.0f

static const Key kKeys[] = {
    {0.0f, NIGHT},
    {4.5f, NIGHT},
    /* dawn: a low rose light, the horizon glowing, the last stars */
    {5.75f, {0.86f, 0.76f, 0.78f}, {0.90f, 0.88f, 1.10f}, {0.016f, 0.012f, 0.026f}, 0.90f, {1.0f, 0.62f, 0.55f},
     0.45f, {0.62f, 0.52f, 0.66f}, 0.32f, 0.30f, 0.30f, 0.06f},
    /* morning: a touch of gold and mist */
    {7.0f, {1.02f, 0.99f, 0.94f}, {0.98f, 0.98f, 1.03f}, {0.0f, 0.0f, 0.0f}, 1.02f, {1.0f, 0.86f, 0.70f}, 0.12f,
     {0.86f, 0.88f, 0.95f}, 0.0f, 0.12f, 0.0f, 0.0f},
    {9.0f, DAY},
    {16.0f, DAY},
    /* the golden hour */
    {17.5f, {1.05f, 0.96f, 0.84f}, {0.96f, 0.94f, 1.04f}, {0.0f, 0.0f, 0.0f}, 1.08f, {1.0f, 0.75f, 0.45f}, 0.25f,
     {0.86f, 0.78f, 0.72f}, 0.12f, 0.10f, 0.0f, 0.0f},
    /* sunset: orange light, violet shadows, the horizon aflame */
    {18.75f, {0.92f, 0.68f, 0.50f}, {0.80f, 0.74f, 1.12f}, {0.010f, 0.005f, 0.020f}, 0.95f, {1.0f, 0.55f, 0.28f},
     0.55f, {0.98f, 0.56f, 0.42f}, 0.62f, 0.25f, 0.25f, 0.0f},
    /* the blue hour: the sun gone, the lamps coming on, the first stars */
    {19.75f, {0.56f, 0.58f, 0.78f}, {0.90f, 0.88f, 1.12f}, {0.018f, 0.018f, 0.040f}, 0.76f, {0.85f, 0.45f, 0.45f},
     0.22f, {0.15f, 0.17f, 0.37f}, 0.60f, 0.30f, 0.45f, 0.30f},
    {21.0f, NIGHT},
    {24.0f, NIGHT},
};

static float smooth01(float t) {
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

/* the look at an hour (0-24) as a flat list of the key's numbers (Key minus its hour): light 0-2, shadow 3-5,
 * lift 6-8, saturation 9, glow 10-12, its amount 13, sky 14-16, its amount 17, haze 18, keep 19, stars 20 */
#define LOOK_N PORT_DAYNIGHT_LOOK
typedef char KeyIsFlat[sizeof(Key) == sizeof(float) * (LOOK_N + 1) ? 1 : -1];
void portDayNightLookAt(float hour, float* out) {
    size_t i;
    hour = fmodf(hour, 24.0f);
    if (hour < 0.0f) {
        hour += 24.0f;
    }
    for (i = 0; i + 1 < sizeof(kKeys) / sizeof(kKeys[0]); i++) {
        const Key* a = &kKeys[i];
        const Key* b = &kKeys[i + 1];
        if (hour >= a->hour && hour <= b->hour) {
            const float t = smooth01((hour - a->hour) / (b->hour - a->hour));
            const float* fa = &a->light[0];
            const float* fb = &b->light[0];
            int k;
            for (k = 0; k < LOOK_N; k++) {
                out[k] = fa[k] + (fb[k] - fa[k]) * t;
            }
            return;
        }
    }
    memcpy(out, &kKeys[0].light[0], sizeof(float) * LOOK_N);
}

/* a look is the game's own picture */
int portDayNightLookIsDay(const float* look) {
    float day[LOOK_N];
    int i;
    portDayNightLookAt(12.0f, day);
    for (i = 0; i < LOOK_N; i++) {
        /* (the sky's colour counts only with its amount, and the haze's) */
        if (i >= 14 && i <= 16) {
            continue;
        }
        if (fabsf(look[i] - day[i]) > 0.004f) {
            return 0;
        }
    }
    return 1;
}

/* ---- the settings and the hour ---- */

static int *sMode, *sTestHour;

static void declare(void) {
    if (sMode != NULL) {
        return;
    }
    sMode = portSettingsDeclare("daynight", 0, 0, 2);
    sTestHour = portSettingsDeclare("daynight_test_hour", 0, 0, 97);
}

/* the hour now, 0-24 */
float portDayNightHourNow(int held) {
    static int sEnvRead;
    static float sEnvHour = -1.0f;
    declare();
    if (!sEnvRead) {
        const char* e = getenv("TTYD_DAYNIGHT_HOUR");
        sEnvRead = 1;
        if (e != NULL && e[0] != '\0') {
            sEnvHour = (float)atof(e);
        }
    }
    if (*sTestHour > 0) {
        return (float)(*sTestHour - 1) / 4.0f;
    }
    if (sEnvHour >= 0.0f) {
        return fmodf(sEnvHour, 24.0f);
    }
    if (*sMode == 1) {
        const time_t t = time(NULL);
        struct tm lt;
#ifdef _WIN32
        localtime_s(&lt, &t);
#else
        localtime_r(&t, &lt);
#endif
        return (float)lt.tm_hour + (float)lt.tm_min / 60.0f + (float)lt.tm_sec / 3600.0f;
    }
    /* Cycle stands still while the game is paused or a menu is up (Start menu, items, map...) */
    portDayNightCycleHold(held);
    /* Cycle: the clock's share of its day, moved on by a night's sleep (core/src/common/daynight_sleep_pc.c) */
    return portDayNightCycleHour();
}

void portDayNightSofter(float* look, float share, float lift, float sky) {
    float day[LOOK_N];
    int i;
    portDayNightLookAt(12.0f, day);
    for (i = 0; i <= 9; i++) {
        look[i] = i >= 6 && i <= 8 ? look[i] * lift : day[i] + (look[i] - day[i]) * share;
    }
    look[13] *= sky;
    look[17] *= sky;
    look[18] *= sky;
    look[20] *= sky;
}
