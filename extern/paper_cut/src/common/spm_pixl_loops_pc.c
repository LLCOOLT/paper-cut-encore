/* How fast a Pixl's stand and move loops play (core/include/port/spm.h), for the game's drawing and for the launcher's
 * stage. */
#include "port/spm.h"

#include <math.h>
#include <string.h>

#include "port/anim_model.h"

/* --- the Pixls' animation speed
 *
 * Super Paper Mario's Pixls beat and flutter fast: Tippi's wings beat 4 times a second standing (S_2: 60 frames, 4
 * beats), 5 walking and nearly 7 running; Piccolo's, Carrie's, Cudge's and Slim's wings 6 to 7.5 standing and walking
 * and 15 running. The game's animation driver plays them at exactly that speed (SPM's files are TTYD's format and
 * clock: its Goomba's loops are frame for frame TTYD's; nothing ticks twice), and on a model the size of Mario's head
 * under TTYD's camera that reads as a blur, Tippi's beat not seen at all (a playtest: "too fast or don't
 * have enough frames"; as the PM64 partners, 4f9396f53). So their stand and move loops (S_, W_, R_, N_, T_: idle,
 * walk, run, the tattle and talk) play at PORT_SPM_PIXL_LOOP_RATE, and a loop whose beat would still be over in fewer
 * than PORT_SPM_PIXL_BEAT drawn frames (3.3 a second) slower again, to that (portSpmPixlLoopRate; never under a
 * quarter). The driver's Hermite in-betweens fill the frames between keys, every beat still at its full reach. A
 * move's own animation (a script's override, an A_/M_/O_ row, anything played once) keeps SPM's timing: the battle
 * scripts time their hits to it. And a loop never begins again when another takes over: the stand, walk and run
 * loops each hold whole beats (Tippi's 4 in 60, 48 and 36 frames), so the next goes on from the same point of its own
 * (portSpmPixlSetAnim). */
int portSpmPixlLoopSlowed(const char* name, int loops) {
    return loops && name != NULL && name[0] != '\0' && strchr("SWRNT", name[0]) != NULL && name[1] == '_';
}

/* its beats a loop: the turns (two a beat) of the rotation that swings furthest, read at the keys (a key's deltas:
   an index step and a value in 1/16, as animPoseMain applies them) */
#define BEAT_NODES 2048
static int loopBeats(const AnimationPoseData* d, const AnimData* a) {
    static float v[BEAT_NODES], was[BEAT_NODES], lo[BEAT_NODES], hi[BEAT_NODES];
    static signed char dir[BEAT_NODES];
    static short turns[BEAT_NODES];
    const unsigned n = d->bufferNodeNum;
    unsigned i;
    int k, j, g, c, best = -1;
    if (n == 0 || n > BEAT_NODES || a->keyframes == NULL || a->nodeDeltas == NULL || d->groups == NULL) {
        return 1;
    }
    memset(v, 0, sizeof(float) * n);
    memset(lo, 0, sizeof(float) * n);
    memset(hi, 0, sizeof(float) * n);
    memset(dir, 0, n);
    memset(turns, 0, sizeof(short) * n);
    for (k = 0; k < a->keyframeCount; k++) {
        const AnimKeyframe* kf = &a->keyframes[k];
        const u8* e = a->nodeDeltas + kf->nodeStart * 4;
        memcpy(was, v, sizeof(float) * n);
        for (j = 0, i = 0; j < kf->nodeCount && i < n; j++, e += 4) {
            i += e[0];
            if (i < n) {
                v[i] += (float)(s8)e[1] * 0.0625f;
            }
        }
        for (i = 0; i < n; i++) {
            const float dv = v[i] - was[i];
            if (fabsf(dv) > 0.05f) {
                const signed char sg = dv > 0.0f ? 1 : -1;
                turns[i] += dir[i] != 0 && sg != dir[i];
                dir[i] = sg;
            }
            lo[i] = fminf(lo[i], v[i]);
            hi[i] = fmaxf(hi[i], v[i]);
        }
    }
    for (g = 0; g < d->groupCount; g++) {
        for (c = 6; c < 9; c++) {
            const int at = d->groups[g].nodeId + c;
            if (at >= 0 && (unsigned)at < n && (best < 0 || hi[at] - lo[at] > hi[best] - lo[best])) {
                best = at;
            }
        }
    }
    return best < 0 || turns[best] < 2 ? 1 : (turns[best] + 1) / 2;
}

float portSpmPixlLoopRate(const struct AnimationPoseData* d, int anim) {
    /* (a few remembered: each read through once; by its place and shape, a pool's freed file's place reused) */
    static struct {
        const AnimData* a;
        s32 keys, nodes;
        float end, rate;
    } sKnown[64];
    static int sNext;
    const AnimData* a;
    float len, rate;
    int i;
    if (d == NULL || anim < 0 || anim >= d->animCount || (a = d->anims[anim].data) == NULL || a->loopInfo == NULL ||
        !portSpmPixlLoopSlowed(d->anims[anim].name, *(const s32*)a->loopInfo != 0)) {
        return 1.0f;
    }
    for (i = 0; i < 64; i++) {
        if (sKnown[i].a == a && sKnown[i].keys == a->keyframeCount && sKnown[i].nodes == a->nodeDeltaCount &&
            sKnown[i].end == a->loopInfo[2]) {
            return sKnown[i].rate;
        }
    }
    len = a->loopInfo[2] - a->loopInfo[1];
    rate = PORT_SPM_PIXL_LOOP_RATE;
    if (len > 0.0f) {
        const float beat = len / (float)loopBeats(d, a); /* (frames a beat at SPM's speed) */
        rate = fminf(rate, beat / PORT_SPM_PIXL_BEAT);
        rate = rate < 0.25f ? 0.25f : rate;
    }
    sKnown[sNext].a = a;
    sKnown[sNext].keys = a->keyframeCount;
    sKnown[sNext].nodes = a->nodeDeltaCount;
    sKnown[sNext].end = a->loopInfo[2];
    sKnown[sNext].rate = rate;
    sNext = (sNext + 1) % 64;
    return rate;
}
