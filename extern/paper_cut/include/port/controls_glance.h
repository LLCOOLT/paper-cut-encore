/* Controls at a glance (the Start menu's page of the Controls settings): a game with key and button settings of its own
 * lists them itself. NULL (Paper Cut): the rows come from port/bindings.h. */
#ifndef PORT_CONTROLS_GLANCE_H
#define PORT_CONTROLS_GLANCE_H

#include "port/pause_forms.h"

#ifdef __cplusplus
extern "C" {
#endif

extern int (*gPortControlsGlanceRows)(PortPauseRow* out, int max);

#ifdef __cplusplus
}
#endif

#endif
