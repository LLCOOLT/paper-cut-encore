#ifndef PORT_POU_FEATURES_H
#define PORT_POU_FEATURES_H
/* The features that have an Options window (port/pou.h: portPouOpenFor): each one's name and its rows, by the tab its
 * feature names and its English label. A row that Settings doesn't show now is left out of the window. */
#include "port/pou.h"

typedef struct PortPouFeature {
    const char* id;
    const char* title;
    PortPouRow rows[5];
    int count;
} PortPouFeature;

static const PortPouFeature kPortPouFeatures[] = {
    {"item_wheel", "Item wheel", {{"Controls", "Item wheel"}}, 1},
    {"partner_wheel",
     "Partner wheel",
     {{"Controls", "Partner wheel"}, {"Enhancements", "Partner quick-swap"}, {"Controls", "Wheel abilities"}},
     3},
    /* (the corner map: a click or a tap on it, port/include/port/explore_aids.h) */
    {"corner_map", "Corner map", {{"Accessibility", "Corner map"}, {"Accessibility", "Signposts"}}, 2},
    /* (met on the battle's end card: the card's own switch first) */
    {"battle_popups",
     "Battle pop-ups",
     {{"Enhancements", "Battle recap"}, {"Enhancements", "Battle grades"}, {"Enhancements", "Battle pop-ups"}},
     3},
    {"story_recap", "Story recap", {{"Interface", "Story recap"}}, 1},
    {"achievements", "Achievements", {{"Achievements", "Achievements"}}, 1},
    {"overlay",
     "Overlays",
     {{"Interface", "Performance overlay"}, {"Interface", "Overlay corner"}, {"Interface", "Input display"}},
     3},
    {"timer",
     "Speedrun timer",
     {{"Practice", "Speedrun timer"},
      {"Practice", "Load removal"},
      {"Practice", "Start with a new file"},
      {"Practice", "Splits"}},
     4},
    {"notes", "Paper notes", {{"Multiplayer", "Paper notes"}}, 1},
    {"echoes", "Paper echoes", {{"Multiplayer", "Paper echoes"}}, 1},
    {"pings", "Co-op pings", {{"Multiplayer", "Co-op pings"}}, 1},
    {"retry", "Retry on Game Over", {{"Enhancements", "Retry on Game Over"}}, 1},
    {"pm64_bosses",
     "Paper Mario 64 bosses",
     {{"Enhancements", "Paper Mario 64 bosses"}, {"Enhancements", "Paper Mario 64 enemies"}},
     2},
    {"specials", "Daily shop specials", {{"Modes", "Daily shop specials"}}, 1},
};

#endif
