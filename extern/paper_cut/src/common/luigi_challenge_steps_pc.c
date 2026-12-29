/* Luigi's challenge (core/include/port/luigi_challenge.h): the BP each step of its setting starts with. The rest is
 * port/src/common/luigi_challenge_pc.c. */
#include "port/luigi_challenge.h"

int portLuigiChallengeStep(int step) {
    /* (16: the badges Paper Mario 64's Pro Mode and Master Quest let Mario wear in their Luigi's Challenge) */
    static const int kBp[] = {8, 12, 16, 24, 32};
    return step >= 0 && step < (int)(sizeof(kBp) / sizeof(kBp[0])) ? kBp[step] : 0;
}
