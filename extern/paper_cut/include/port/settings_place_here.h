#ifndef PORT_SETTINGS_PLACE_HERE_H
#define PORT_SETTINGS_PLACE_HERE_H
#include "port/settings.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The place of a row that only the game this code runs in has, which settings_layout.cpp can't list: 1, with out's tab,
 * group and order set (the rest is 0 already), or 0 for a row that isn't its own. Asked with the row's English label, only
 * for rows that aren't listed. Set before the settings are first shown. NULL, as in Paper Cut: every row is listed. */
extern int (*gPortSettingPlaceHere)(const char* tab, const char* label, PortSettingsPlaceInfo* out);

/* 1 for a listed row that this game tags "Experimental" beside its name (its English tab, page and label), beside the ones
 * whose lab does. NULL, as in Paper Cut: only the labs'. */
extern int (*gPortExperimentalHere)(const char* tab, const char* group, const char* label);

#ifdef __cplusplus
}
#endif

#endif
