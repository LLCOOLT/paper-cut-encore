#ifndef PORT_AC_AUTO_H
#define PORT_AC_AUTO_H

/* The "Automatic action commands (on, off)" binding (GitHub #89), shared by both games: core/src/common/ac_auto_pc.c.
 * portAcAutoToggle, portAcAutoOn and portAcAssistsDojoNotice are in core/include/port/gameplus.h. */

#ifdef __cplusplus
extern "C" {
#endif

/* each game frame: the binding's notice */
void portAcAutoFrame(void);

/* The game's side: where Mario is (0 nowhere the binding counts, such as the title or a load; 1 the field; 2 a battle)... */
int portAcAutoPlace(void);
/* ...and whether a mode has action commands automatic by itself now. */
int portAcAutoMode(void);

#ifdef __cplusplus
}
#endif

#endif
