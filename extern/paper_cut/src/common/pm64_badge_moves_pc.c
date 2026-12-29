/* Paper Mario 64's badges, each by the move it gives, by which the linked ROM's own data of it is found
 * (core/include/port/pm64_media.h). The badges' order is the one saves and codes hold. */
#include "port/pm64_media.h"

const short gPortPm64BadgeMoves[PORT_PM64_BADGE_MOVES] = {
    84, /* Attack FX A */
    86, /* Attack FX B */
    88, /* Attack FX C */
    85, /* Attack FX D */
    87, /* Attack FX E */
    34, /* Dizzy Stomp */
    45, /* Mega Jump */
    23, /* Mega Smash */
    20, /* Power Quake */
    14, /* Mega Quake */
    54, /* Triple Dip */
    51, /* Damage Dodge */
    118, /* Peekaboo */
    99, /* Pay-Off */
    109, /* Speedy Spin */
    106, /* Spin Attack */
    107, /* Dizzy Attack */
};

int portPm64BadgeByMove(int move) {
    int i;
    for (i = 0; i < PORT_PM64_BADGE_MOVES; i++) {
        if (gPortPm64BadgeMoves[i] == move) {
            return i;
        }
    }
    return -1;
}
