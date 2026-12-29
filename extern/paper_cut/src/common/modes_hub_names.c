/* The Start menu's Modes hub (port/include/port/modes_hub.h): which hub button each group of the Modes tab is under,
 * and the buttons' names. The buttons' pictures are the menu's own that draws them (modes_hub_aurora.c). */
#include "port/modes_hub.h"
#include <stddef.h>
#include <string.h>

/* The hub's buttons, by the Modes tab's groups (port/settings/settings_layout.cpp), in its order.
 * fold: the group's rows go under another group's button (a group too small for a button of its
 * own); name: a shorter name for the button (NULL: the group's).
 * New groups (a new mode's) add a line here; without one they still get a button. */
static const struct {
    const char* group;
    const char* fold;
    const char* name;
} kButtons[] = {
    /* the strip's six pages, in its order */
    {"Party", NULL, NULL},
    {"Battles", NULL, NULL},
    {"Runs", NULL, NULL},
    {"Story", NULL, NULL},
    {"Daily", NULL, NULL},
    /* every mode's own on/off and Modes in the world */
    {"Shown", NULL, NULL},
    /* a group still under its 0.5 name: under its page's button */
    {"Party games", "Party", NULL},
    {"After the story", "Story", NULL},
    {"Every day", "Daily", NULL},
    {"Modes shown", "Shown", NULL},
    /* rows that are no modes (they moved to Settings in 0.6.0: Adventure > Twists, Extras, Tools): a button of
       their own, last, only while the Modes tab's layout still lists their group */
    {"Story twists", NULL, NULL},
    {"Just for fun", NULL, NULL},
    /* the Director's Cut journal: with the Director's Cut itself */
    {"Journal", "Story twists", NULL},
};
#define BUTTONS ((int)(sizeof(kButtons) / sizeof(kButtons[0])))

static int entry(const char* group) {
    int i;
    for (i = 0; group != NULL && i < BUTTONS; i++) {
        if (strcmp(kButtons[i].group, group) == 0) {
            return i;
        }
    }
    return -1;
}

const char* portModesHubButton(const char* group) {
    const int i = entry(group);
    return i >= 0 && kButtons[i].fold != NULL ? kButtons[i].fold : group;
}

const char* portModesHubName(const char* button) {
    const int i = entry(button);
    return i >= 0 && kButtons[i].name != NULL ? kButtons[i].name : button;
}
