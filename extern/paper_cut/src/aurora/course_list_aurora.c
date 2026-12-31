/* Time trials (core/include/port/courses.h): the courses, the rooms on the way, the medals and the files. The runs:
 * the game's side (core/include/port/course_list.h; Paper Cut's: port/src/aurora/courses_aurora.c). */
#include "port/course_list.h"

#include "port/area_maps.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/gc_numbers.h"
#include "port/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Only ever grows at its end (a race room sends a course's index; files keep its key). */
const PortCourse gPortCourses[PORT_COURSES] = {
    {"petal_dash", "Petal Meadows Dash", "hei_00", "nok_00", GC_STORY_STG2_00_BOGGLY_WOODS, 30 * 60},
    {"shhwonk_road", "Shhwonk Road", "nok_01", "hei_07", GC_STORY_STG2_00_BOGGLY_WOODS, 50 * 60},
    {"rogueport_rush", "Rogueport Rush", "gor_00", "gor_04", GC_STORY_STG2_00_BOGGLY_WOODS, 25 * 60},
    {"boggly_run", "Boggly Woods Run", "win_06", "win_03", GC_STORY_STG3_00_WELCOME_TO_GLITZVILLE, 45 * 60},
    {"twilight_trail", "Twilight Trail", "usu_01", "gra_06", GC_STORY_STG5_00_LOGBOOK, 70 * 60},
    {"keelhaul_jungle", "Keelhaul Jungle", "muj_01", "muj_05", GC_STORY_STG6_00_START, 50 * 60},
    {"fahr_loop", "Fahr Outpost Loop", "bom_00", "bom_02", GC_STORY_STG8_00_START, 45 * 60},
    {"sewer_sprint", "Sewer Sprint", "tik_01", "tik_04", GC_STORY_STG8_00_START, 35 * 60},
};

#define COURSES PORT_COURSES

/* --- the routes: the rooms on the way, by the game's own exits --- */

PortCourseRoute sRoutes[COURSES];

static int roomIndex(const char* map) {
    int i;
    for (i = 0; i < portAreaRoomCount; i++) {
        if (strncmp(portAreaRooms[i].map, map, 6) == 0) {
            return i;
        }
    }
    return -1;
}

const PortCourseRoute* portCourseRoute(int c) {
    PortCourseRoute* r = &sRoutes[c];
    if (!r->ready) {
        const int from = roomIndex(gPortCourses[c].start), to = roomIndex(gPortCourses[c].finish);
        int* prev = (int*)malloc(sizeof(int) * (size_t)portAreaRoomCount);
        int* queue = (int*)malloc(sizeof(int) * (size_t)portAreaRoomCount);
        r->ready = 1;
        r->count = 0;
        if (prev != NULL && queue != NULL && from >= 0 && to >= 0) {
            int head = 0, tail = 0, i;
            for (i = 0; i < portAreaRoomCount; i++) {
                prev[i] = -2;
            }
            prev[from] = -1;
            queue[tail++] = from;
            while (head < tail && prev[to] == -2) {
                const int at = queue[head++];
                for (i = 0; i < portAreaExitCount; i++) {
                    const int next = portAreaExits[i].toRoom;
                    if (portAreaExits[i].room == at && next >= 0 && next < portAreaRoomCount && prev[next] == -2) {
                        prev[next] = at;
                        queue[tail++] = next;
                    }
                }
            }
            if (prev[to] != -2) {
                int path[64], n = 0, at = to;
                while (at != from && at >= 0 && n < 64) {
                    path[n++] = at;
                    at = prev[at];
                }
                for (i = n - 1; i >= 0 && r->count < PORT_COURSE_ROOMS; i--) {
                    snprintf(r->room[r->count++], sizeof(r->room[0]), "%.6s", portAreaRooms[path[i]].map);
                }
            }
        }
        free(prev);
        free(queue);
        printf("[course] %s: %d rooms\n", gPortCourses[c].key, r->count);
        fflush(stdout);
    }
    return r;
}

/* --- the files --- */

PortCourseRecord gPortCourseBests[COURSES], gPortCourseLasts[COURSES];
int gPortCourseBeaten; /* ghosts beaten in all (a finish ahead of the raced ghost): the Playbill's rank */
static int sRead;

static void filePath(char* out, size_t size) {
    snprintf(out, size, "%s/courses.txt", portSettingsUserPath());
}

void portCourseGhostPath(int c, int last, char* out, size_t size) {
    snprintf(out, size, "%s/course_%s_%s.ghost", portSettingsUserPath(), gPortCourses[c].key, last ? "last" : "best");
}

/* (again: it couldn't be read before, and what was run meanwhile stands beside it: the better time of each course) */
static void readRecords(void) {
    char p[1024], line[512];
    FILE* f;
    int again;
    sRead = 1;
    filePath(p, sizeof(p));
    again = portKeptHeld(p);
    f = portKeptOpen(p, "r", &sRead);
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char key[64];
        int c, used = 0;
        const char* at;
        if (line[0] == '#' || sscanf(line, "%63s%n", key, &used) != 1) {
            continue;
        }
        if (strcmp(key, "_beaten") == 0) {
            gPortCourseBeaten += atoi(line + used);
            continue;
        }
        for (c = 0; c < COURSES; c++) {
            const size_t n = strlen(gPortCourses[c].key);
            PortCourseRecord got;
            PortCourseRecord* rec = NULL;
            if (strcmp(key, gPortCourses[c].key) == 0) {
                rec = &gPortCourseBests[c];
            } else if (strncmp(key, gPortCourses[c].key, n) == 0 && strcmp(key + n, "_last") == 0) {
                rec = &gPortCourseLasts[c];
            }
            if (rec != NULL) {
                unsigned v;
                int more = 0;
                at = line + used;
                memset(&got, 0, sizeof(got));
                if (sscanf(at, "%u%n", &got.best, &more) == 1) {
                    at += more;
                    while (got.count < PORT_COURSE_ROOMS && sscanf(at, "%u%n", &v, &more) == 1) {
                        got.at[got.count++] = v;
                        at += more;
                    }
                }
                if (rec->best == 0 || (rec == &gPortCourseBests[c] && got.best != 0 && got.best < rec->best)) {
                    *rec = got;
                }
                break;
            }
        }
    }
    fclose(f);
    if (again) {
        portCourseWriteRecords();
    }
}

void portCourseWriteRecords(void) {
    char p[1024];
    FILE* f;
    int c, i;
    filePath(p, sizeof(p));
    f = portFileWriteOpen(p, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "# Paper Cut's time trials: course, frames, then each checkpoint's frames\n");
    fprintf(f, "_beaten %d\n", gPortCourseBeaten);
    for (c = 0; c < COURSES; c++) {
        const PortCourseRecord* recs[2] = {&gPortCourseBests[c], &gPortCourseLasts[c]};
        int k;
        for (k = 0; k < 2; k++) {
            if (recs[k]->best == 0) {
                continue;
            }
            fprintf(f, "%s%s %u", gPortCourses[c].key, k ? "_last" : "", recs[k]->best);
            for (i = 0; i < recs[k]->count; i++) {
                fprintf(f, " %u", recs[k]->at[i]);
            }
            fprintf(f, "\n");
        }
    }
    portFileWriteClose(f, p);
}

void portCourseRecords(void) {
    if (!sRead) {
        readRecords();
    }
}

/* --- the API: the list --- */

int portCourseCount(void) {
    return COURSES;
}

const char* portCourseKey(int i) {
    return i >= 0 && i < COURSES ? gPortCourses[i].key : "";
}

const char* portCourseName(int i) {
    return i >= 0 && i < COURSES ? gPortCourses[i].name : "";
}

int portCourseOpen(int i) {
    if (i < 0 || i >= COURSES) {
        return 0;
    }
    /* (the table's values are the next chapter's first: in an open-world file, the chapter before it done) */
    return portCourseStoryPast(gPortCourses[i].story) && portCourseRoute(i)->count > 0;
}

int portCourseRoomCount(int i) {
    return i >= 0 && i < COURSES ? portCourseRoute(i)->count : 0;
}

unsigned portCourseParFrames(int i) {
    return i >= 0 && i < COURSES ? gPortCourses[i].par : 0;
}

unsigned portCourseBest(int i) {
    portCourseRecords();
    return i >= 0 && i < COURSES ? gPortCourseBests[i].best : 0;
}

int portCourseMedalFor(int i, unsigned frames) {
    const double par = (double)portCourseParFrames(i);
    if (frames == 0 || par <= 0.0) {
        return PORT_MEDAL_NONE;
    }
    if (frames <= par) {
        return PORT_MEDAL_CRYSTAL_STAR;
    }
    if (frames <= par * 1.15) {
        return PORT_MEDAL_SHINE_SPRITE;
    }
    if (frames <= par * 1.4) {
        return PORT_MEDAL_STAR_PIECE;
    }
    return PORT_MEDAL_NONE;
}

int portCourseBestMedal(int i) {
    return portCourseMedalFor(i, portCourseBest(i));
}

const char* portMedalName(int medal) {
    switch (medal) {
    case PORT_MEDAL_STAR_PIECE: return "Star Piece";
    case PORT_MEDAL_SHINE_SPRITE: return "Shine Sprite";
    case PORT_MEDAL_CRYSTAL_STAR: return "Crystal Star";
    default: return "No medal";
    }
}

int portCourseHasGhost(int i, int ghost) {
    char p[1024];
    if (i < 0 || i >= COURSES || ghost == PORT_COURSE_GHOST_NONE) {
        return 0;
    }
    portCourseGhostPath(i, ghost == PORT_COURSE_GHOST_LAST, p, sizeof(p));
    return portPathKind(p) == 1;
}
