#ifndef PORT_SPM_PLAYAS_MAKE_H
#define PORT_SPM_PLAYAS_MAKE_H

/* Luigi, Peach and Bowser as Super Paper Mario draws them, for Play as (the setting "spm_playas"): that game's model of the
 * pick from the player's own disc, with each of Mario's animations made on it by its recipe (core/src/common/
 * spm_playas_*.inc) under Mario's name for it ("M_H_1A"; a battle's own "M_H_1A@b"). Made in memory, never written. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The name the pick chr's made model goes by (port/luigi.h's PORT_PLAY_AS_LUIGI .. BOWSER), NULL for another; and whose a
 * name is, 0 nobody's. Luigi has two more in the GameCube game, one for each better hammer. */
const char* portSpmPlayAsName(int chr);
int portSpmPlayAsOfName(const char* name);
/* its size beside the GameCube game's model of him (standing heights measured on the US discs) */
float portSpmPlayAsScale(int chr);
/* The model made, to be freed; its name in it is that game's own still. NULL: why. */
uint8_t* portSpmPlayAsMake(int chr, uint32_t* size, char* why, size_t whySize);

#ifdef __cplusplus
}
#endif

#endif /* PORT_SPM_PLAYAS_MAKE_H */
