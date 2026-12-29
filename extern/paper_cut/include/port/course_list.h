#ifndef PORT_COURSE_LIST_H
#define PORT_COURSE_LIST_H

/* The time trials' list and files (core/src/aurora/course_list_aurora.c) for the game's side, which runs them (Paper Cut's
 * port/src/aurora/courses_aurora.c). */
#include "port/courses.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_COURSES 8

typedef struct PortCourse {
    const char* key;
    const char* name;
    const char* start;  /* the start room (its safe spawn) */
    const char* finish; /* the finish room */
    int story;          /* the story at least this far (the chapter after the one that opens it) */
    unsigned par;       /* frames: the par run's (PROVISIONAL until recorded in real play) */
} PortCourse;

typedef struct PortCourseRoute {
    int ready;
    int count; /* rooms after the start, the finish the last */
    char room[PORT_COURSE_ROOMS][8];
} PortCourseRoute;

typedef struct PortCourseRecord {
    unsigned best; /* 0 none */
    int count;
    unsigned at[PORT_COURSE_ROOMS];
} PortCourseRecord;

extern const PortCourse gPortCourses[PORT_COURSES];
/* the rooms on the way, by the game's own exits (area_maps.h); count 0: no way */
const PortCourseRoute* portCourseRoute(int course);

/* the best and the last runs and the ghosts beaten in all, once portCourseRecords ran; written with the second */
extern PortCourseRecord gPortCourseBests[PORT_COURSES], gPortCourseLasts[PORT_COURSES];
extern int gPortCourseBeaten;
void portCourseRecords(void);
void portCourseWriteRecords(void);
void portCourseGhostPath(int course, int last, char* out, size_t size);

/* the game's side: a file is in play and its story is past this moment (PortCourse.story, the GameCube game's number) */
int portCourseStoryPast(int story);

#ifdef __cplusplus
}
#endif

#endif
