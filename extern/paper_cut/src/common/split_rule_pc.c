/* Split screen's rule (core/include/port/split_rule.h). */
#include <math.h>
#include <string.h>
#include "port/split_rule.h"

#define SPLIT_ON 1.1f        /* the group needs this much of the picture's share: split */
#define SPLIT_OFF 0.8f       /* and back under this: the views merge */
#define SPLIT_K 0.02f        /* the split's spring: about half a second */
#define SPLIT_FOLLOW_K 0.06f /* the second view's spring after its players */

void portSplitSpring(PortSplitSpring* s, float want, float k) {
    const float c = 2.0f * sqrtf(k); /* critically damped: no overshoot */
    s->v += k * (want - s->x) - c * s->v;
    s->x += s->v;
}

void portSplitFollow(PortSplitSpring off[3], const float want[3]) {
    int k;
    for (k = 0; k < 3; k++) {
        portSplitSpring(&off[k], want[k], SPLIT_FOLLOW_K);
    }
}

void portSplitRuleOff(PortSplitRule* rule) {
    memset(&rule->s, 0, sizeof(rule->s));
    memset(rule->off, 0, sizeof(rule->off));
    rule->want = 0;
}

/* How much of the picture's share the group (feet and heads) takes around its own middle, at the camera's
 * distance before it is pulled back: so it doesn't change with where the camera has panned. */
static float groupShare(const PortSplitView* view, float distance, float gx, float gy, float gz) {
    float c[3] = {view->lead[0], view->lead[1], view->lead[2]}, m = 0.0f;
    float ux = -gz, uz = gx; /* the picture's sideways (on the ground) */
    float hu = sqrtf(ux * ux + uz * uz), vx, vy, vz;
    int i, k;
    for (i = 0; i < view->count; i++) {
        for (k = 0; k < 3; k++) {
            c[k] += view->pts[i][k];
        }
    }
    for (k = 0; k < 3; k++) {
        c[k] /= (float)(view->count + 1);
    }
    if (hu < 0.001f) {
        ux = 1.0f, uz = 0.0f, hu = 1.0f; /* (straight down) */
    }
    ux /= hu, uz /= hu;
    vx = -uz * gy, vy = uz * gx - ux * gz, vz = ux * gy; /* up the picture */
    for (i = -1; i < view->count; i++) {
        const float* p = i < 0 ? view->lead : view->pts[i];
        for (k = 0; k < 2; k++) {
            const float dx = p[0] - c[0], dy = p[1] + (k ? view->head : 0.0f) - c[1], dz = p[2] - c[2];
            const float depth = distance + dx * gx + dy * gy + dz * gz;
            if (depth < view->unit) {
                m = 100.0f;
                continue;
            }
            m = fmaxf(m, fmaxf(fabsf(dx * ux + dz * uz) / depth / (view->tanX * view->share),
                               fabsf(dx * vx + dy * vy + dz * vz) / depth / (view->tanY * view->share)));
        }
    }
    return m;
}

int portSplitRuleStep(PortSplitRule* rule, const PortSplitView* view) {
    float want[3] = {0.0f, 0.0f, 0.0f};
    int i, k, says = PORT_SPLIT_NOTHING;
    if (view->follows && view->count > 0) {
        float gx = view->at[0] - view->eye[0], gy = view->at[1] - view->eye[1], gz = view->at[2] - view->eye[2];
        const float g = sqrtf(gx * gx + gy * gy + gz * gz);
        for (i = 0; i < view->count; i++) {
            for (k = 0; k < 3; k++) {
                want[k] += view->pts[i][k] / (float)view->count;
            }
        }
        for (k = 0; k < 3; k++) {
            want[k] -= view->lead[k];
        }
        if (g > view->unit) {
            const float m = groupShare(view, g / view->pulledBack, gx / g, gy / g, gz / g);
            if (!rule->want && m > SPLIT_ON) {
                if (rule->s.x <= 0.0f) {
                    /* the halves, kept until the views merge: side by side on a picture wider than 4:3. Player
                       1's view always the left or the top one, in the players' bars' order (once chosen by where
                       the others went, 2P's view sat left of 1P's while the bars read 1P, 2P from the left) */
                    rule->vertical = view->wide;
                    rule->sideB = rule->vertical ? 1 : -1;
                    memset(rule->off, 0, sizeof(rule->off)); /* (the second view starts as the picture) */
                    says = PORT_SPLIT_PARTS;
                }
                rule->want = 1;
            } else if (rule->want && m < SPLIT_OFF) {
                rule->want = 0;
                says = PORT_SPLIT_MEETS;
            }
        }
    } else {
        rule->want = 0; /* (a scene, a talk: one picture again) */
    }
    if (rule->s.x <= 0.0f && !rule->want) {
        return says;
    }
    portSplitFollow(rule->off, want);
    portSplitSpring(&rule->s, rule->want ? 1.0f : 0.0f, SPLIT_K);
    if (rule->s.x > 1.0f) {
        rule->s.x = 1.0f, rule->s.v = 0.0f;
    }
    if (!rule->want && rule->s.x < 0.002f) {
        portSplitRuleOff(rule);
        return PORT_SPLIT_JOINED;
    }
    return says;
}
