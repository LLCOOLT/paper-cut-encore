/* The theatre frame (core/include/port/theatre_frame.h): its setting and the pieces' places on a side. The pictures
 * and the bars drawn in the picture are the game's (Paper Cut's: port/src/aurora/theatre_frame_aurora.c). */
#include "port/theatre_frame.h"
#include "port/labs.h"
#include "port/settings.h"
#include <math.h>
#include <stddef.h>

int portTheatreFrameOn(void) {
    static int* sKey;
    if (sKey == NULL) {
        sKey = portSettingsDeclare("theatre_frame", 0, 0, 1);
    }
    return portLabOn("theatre_frame") && sKey != NULL && *sKey != 0;
}

/* --- the pieces on one side --- */

/* the swag's height and the trim's width on a side w wide and height high (the caller's units) */
static void pieceSizes(float w, float height, float unit, float* valanceOut, float* trimOut) {
    float valance = w * 0.8f, trim = w * 0.1f;
    if (valance < 36.0f * unit) {
        valance = 36.0f * unit;
    }
    if (valance > 110.0f * unit) {
        valance = 110.0f * unit;
    }
    if (valance > height * 0.3f) {
        valance = height * 0.3f;
    }
    if (trim < 5.0f * unit) {
        trim = 5.0f * unit;
    }
    if (trim > 12.0f * unit) {
        trim = 12.0f * unit;
    }
    if (trim > w * 0.5f) {
        trim = w * 0.5f;
    }
    *valanceOut = valance;
    *trimOut = trim;
}

void portTheatreFrameInsets(float w, float height, float unit, float* top, float* inner) {
    float valance = 0.0f, trim = 0.0f;
    if (w >= 1.0f && height >= 1.0f) {
        pieceSizes(w, height, unit, &valance, &trim);
    }
    *top = valance;
    *inner = trim;
}

void portTheatreFrameSide(float inner, float outer, float top, float bottom, float unit, PortTheatreQuad fn,
                          void* user) {
    const float dir = outer >= inner ? 1.0f : -1.0f;  /* outwards */
    const float down = bottom >= top ? 1.0f : -1.0f;  /* (the caller's y: up in the 2D camera, down in a window) */
    const float w = fabsf(outer - inner), height = fabsf(bottom - top);
    float valance, trim, len, at;
    if (w < 1.0f || height < 1.0f) {
        return;
    }
    pieceSizes(w, height, unit, &valance, &trim);
    {
        /* the curtain: lit from the stage (lighter at the inner edge), the footlights warm at its foot */
        const float xy[8] = {inner, top, outer, top, outer, bottom, inner, bottom};
        const float uv[8] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
        const unsigned col[4] = {0xE6E6E6FFu, 0x8C8C8CFFu, 0xA48A6CFFu, 0xFFE2AEFFu};
        fn(user, 0, xy, uv, col);
    }
    {
        /* the footlights' glow up from the foot (no picture: shading only) */
        const float glow = height * 0.18f;
        const float xy[8] = {inner, bottom - down * glow, outer, bottom - down * glow, outer, bottom, inner, bottom};
        const float uv[8] = {0};
        const unsigned col[4] = {0xFFD27800u, 0xFFD27800u, 0xFFD27838u, 0xFFD27870u};
        fn(user, -1, xy, uv, col);
    }
    /* the trim down the inner edge: the fringe band turned upright, its tassels toward the picture, tiled */
    len = trim * 120.0f / 28.0f;
    for (at = 0.0f; at < height - 0.01f; at += len) {
        const float end = at + len < height ? at + len : height;
        const float u1 = (end - at) / len;
        const float y0 = top + down * at, y1 = top + down * end;
        const float xo = inner + dir * trim;
        const float xy[8] = {inner, y0, xo, y0, xo, y1, inner, y1};
        const float uv[8] = {0.0f, 1.0f, 0.0f, 0.0f, u1, 0.0f, u1, 1.0f};
        const unsigned col[4] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
        fn(user, 2, xy, uv, col);
    }
    {
        /* the swag over the top, a little past the trim */
        const float xy[8] = {inner - dir * trim * 0.2f, top, outer, top, outer, top + down * valance,
                             inner - dir * trim * 0.2f, top + down * valance};
        const float uv[8] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
        const unsigned col[4] = {0xFFFFFFFFu, 0xD0D0D0FFu, 0xD0D0D0FFu, 0xFFFFFFFFu};
        fn(user, 1, xy, uv, col);
    }
}
