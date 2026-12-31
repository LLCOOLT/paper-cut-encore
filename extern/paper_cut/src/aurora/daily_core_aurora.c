/* The daily seed's game side (core/include/port/party.h, docs/MODES.md): a
 * daily file is one of Paper Cut's open-world files stamped with the day's
 * seed ("DAILY-YYYYMMDD", core/settings/features/daily.cpp puts it in the
 * randomizer's settings) and the day's choices; that seed with any other is
 * no daily file (portDailyFileOther). While one is in play its frames are counted (every
 * game frame, menus too, in 60ths: the clock a race would keep) and kept in
 * <user>/daily_YYYYMMDD.txt (daily_YYYYMMDD_logic3.txt from logic 3 on: other places, another game), so a restart or a load goes on from there; the
 * goal is portDailyGoalStars() Crystal Stars of any of the open world's
 * chapters (it follows PORT_OPEN_STAGE), and the frame it's reached is
 * kept as the result. Only reads the game (port/runs_game.h). */
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/party.h"
#include "port/date_seed.h"
#include "port/open_world.h"
#include "port/replay.h"
#include "port/runs_game.h"
#include "port/settings.h"
#include "port/statesync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int sDate, sLogic;    /* the file whose clock is loaded */
static unsigned sFrames, sDone;
static unsigned sUnsaved;

/* the lockstep clock's day (date_seed.h): online the host's, in a replay the recording's */
int portDailyToday(void) {
    const time_t now = (time_t)portDateDay() * 86400;
    struct tm t;
#ifdef _WIN32
    gmtime_s(&t, &now);
#else
    gmtime_r(&now, &t);
#endif
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}

static int seedDate(int* same) {
    int logic = 0;
    return portDailyGameFile(same, &logic);
}

int portDailyFileDate(void) {
    int same = 0;
    const int date = seedDate(&same);
    return same ? date : 0;
}

int portDailyFileOther(void) {
    int same = 0;
    const int date = seedDate(&same);
    return same ? 0 : date;
}

int portDailyFileLogic(void) {
    int same = 0, logic = 0;
    return portDailyGameFile(&same, &logic) != 0 && same ? logic : 0;
}

/* (logic 2 and older: the name every earlier version keeps the day's clock under) */
static void path(char* out, size_t size, int date, int logic) {
    if (logic >= 3) {
        snprintf(out, size, "%s/daily_%08d_logic%d.txt", portSettingsUserPath(), date, logic);
    } else {
        snprintf(out, size, "%s/daily_%08d.txt", portSettingsUserPath(), date);
    }
}

/* the frames the day was done in on this device, whatever its logic (0 not done) */
static unsigned dayDone(int date) {
    int logic;
    for (logic = 2; logic <= PORT_OPEN_LOGIC_VERSION; logic++) {
        char p[1024];
        unsigned frames = 0, done = 0;
        int read;
        FILE* f;
        path(p, sizeof(p), date, logic);
        f = portFopen(p, "r");
        if (f == NULL) {
            continue;
        }
        read = fscanf(f, "frames %u done %u", &frames, &done);
        fclose(f);
        if (read == 2 && done != 0) {
            return done;
        }
    }
    return 0;
}

static void save(void) {
    char p[1024];
    FILE* f;
    if (sDate == 0) {
        return;
    }
    path(p, sizeof(p), sDate, sLogic);
    f = portFileWriteOpen(p, "w");
    if (f != NULL) {
        fprintf(f, "frames %u\ndone %u\n", sFrames, sDone);
        portFileWriteClose(f, p);
    }
    sUnsaved = 0;
}

static void load(int date, int logic) {
    static int sHeldDate, sHeldLogic; /* (the day whose file couldn't be read: what is played meanwhile is added to it) */
    char p[1024];
    unsigned frames, done;
    int read;
    FILE* f;
    if (sDate == date && sLogic == logic) {
        return;
    }
    if (sUnsaved) {
        save();
    }
    sDate = date;
    sLogic = logic;
    if (sHeldDate != date || sHeldLogic != logic) {
        sFrames = sDone = 0;
    }
    sHeldDate = 0;
    path(p, sizeof(p), date, logic);
    f = portKeptOpen(p, "r", &read);
    if (!read) {
        sDate = 0; /* (there, but it can't be read now: asked for again) */
        sHeldDate = date;
        sHeldLogic = logic;
    }
    if (f != NULL) {
        if (fscanf(f, "frames %u done %u", &frames, &done) == 2) {
            sFrames += frames;
            sDone = done != 0 ? done : sDone != 0 ? sFrames : 0;
        }
        fclose(f);
    }
}

unsigned portDailyFrames(void) {
    return portDailyFileDate() != 0 && portDailyFileDate() == sDate && portDailyFileLogic() == sLogic ? sFrames : 0;
}

unsigned portDailyDoneFrames(void) {
    return portDailyFileDate() != 0 && portDailyFileDate() == sDate && portDailyFileLogic() == sLogic ? sDone : 0;
}

/* YYYYMMDD's day before (the proleptic Gregorian calendar) */
static int dayBefore(int date) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int y = date / 10000, m = date / 100 % 100, d = date % 100;
    if (--d < 1) {
        if (--m < 1) {
            m = 12;
            y--;
        }
        d = kDays[m - 1] + (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 1 : 0);
    }
    return y * 10000 + m * 100 + d;
}

int portDailyStreak(void) {
    int date = portDailyFileDate(), n = 0;
    if (date == 0 || portDailyDoneFrames() == 0) {
        return 0;
    }
    for (n = 1, date = dayBefore(date); n < 366; n++, date = dayBefore(date)) {
        if (dayDone(date) == 0) {
            break;
        }
    }
    return n;
}

/* the Crystal Stars this build's open world has: its stage's chapters (stage
 * 1: chapters 1 and 2, 2: 1 to 5, 3 on: all 8), chapter 8 giving none */
int portDailyStageStars(void) {
    return PORT_OPEN_STAGE >= 3 ? 7 : PORT_OPEN_STAGE == 2 ? 5 : 2; /* (daily_day.h's kDayStageStars) */
}

int portDailyGoalStars(void) {
    return portDailyStageStars() < 3 ? portDailyStageStars() : 3;
}

void portDailyFrame(void) {
    PortRunPlace now;
    int date;
    if (!portDailyGameCounts()) {
        if (sUnsaved) {
            save();
        }
        return;
    }
    date = portDailyFileDate();
    if (date == 0 || portReplayApart()) {
        if (sUnsaved && portStateSyncCopyHeld()) {
            save(); /* (from the day's file into a friend's adventure) */
        }
        return; /* (a playback: not this player's own day) */
    }
    load(date, portDailyFileLogic());
    if (sDone != 0) {
        return;
    }
    portRunPlace(&now);
    sFrames += (unsigned)now.frames;
    if (++sUnsaved >= 600) {
        save();
    }
    if ((sFrames & 15) == 0 && portDailyGameStars() >= portDailyGoalStars()) {
        sDone = sFrames;
        save();
        printf("[daily] %08d done in %u frames\n", date, sDone);
        fflush(stdout);
    }
}
