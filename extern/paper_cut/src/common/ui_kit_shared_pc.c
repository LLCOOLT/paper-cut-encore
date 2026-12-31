/* Paper Cut's UI in the game's own look (port/include/port/ui_kit.h), the part that needs nothing of a game: where
 * things stand on the picture, the window of each role, text broken into lines, dialogs, and what is posted from frame
 * to frame with its opening, closing, stacking and gliding. What it is drawn with and what the game shows meanwhile
 * comes from port/ui_kit_draw.h, which each game answers (this one: ui_kit_pc.c). */
#include "port/ui_kit.h"
#include "port/large_text.h"
#include "port/ui_kit_draw.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* the game's curve 12 (intplGetValue): from `from` to `to`, quick at first and slowing to its end */
static float ease(float from, float to, int step, int total) {
    return from + (to - from) * (float)sin((1.570796f * (float)step) / (float)total); /* (its own half pi) */
}

/* --- the open/close animation ---------------------------------------------------------------------- */

/* Opening: the window whole on its last frame (age PORT_UI_OPEN_FRAMES - 1) and its contents with it. It reached
   full size a frame before the contents came: an empty window for one frame (the result cards, the toasts) */
float portUiOpenScale(int age, int closing) {
    if (!closing) {
        age++;
    }
    if (age >= PORT_UI_OPEN_FRAMES) {
        return closing ? 0.0f : 1.0f;
    }
    return closing ? ease(1.0f, 0.0f, age, PORT_UI_OPEN_FRAMES)
                   : ease(0.0f, 1.0f, age, PORT_UI_OPEN_FRAMES);
}

float portUiOpenTurn(int age, int closing) {
    if (!closing) {
        age++;
    }
    if (age >= PORT_UI_OPEN_FRAMES) {
        return closing ? 30.0f : 0.0f;
    }
    return closing ? ease(0.0f, 30.0f, age, PORT_UI_OPEN_FRAMES)
                   : ease(30.0f, 0.0f, age, PORT_UI_OPEN_FRAMES);
}

int portUiOpenStill(int age, int closing) {
    return !closing && age + 1 >= PORT_UI_OPEN_FRAMES;
}

/* --- the picture and the screen ----------------------------------------------------------------- */

float portUiHalfWidth(void) {
    const float wide = portKitWideScale();
    return wide > 1.0f ? 304.0f * wide : 304.0f; /* (the 2D camera: 608 wide at 4:3) */
}

static void safeInsets(float in[4]) {
    PortKitScreen s;
    in[0] = in[1] = in[2] = in[3] = 0.0f;
    s.want = PORT_KIT_SCREEN_INSETS;
    if (portKitScreen(&s)) {
        memcpy(in, s.insets, sizeof(s.insets));
    }
}

int portUiHitRect(float x, float y, float w, float h, float out[4]) {
    PortKitScreen s;
    float sx, sy, min, grow;
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    s.want = PORT_KIT_SCREEN_PICTURE | PORT_KIT_SCREEN_POINTS;
    if (!portKitScreen(&s) || s.picW <= 0.0f || s.picH <= 0.0f) {
        return 0;
    }
    sx = s.picW / (2.0f * portUiHalfWidth());
    sy = s.picH / 480.0f;
    out[0] = s.picX + (x + portUiHalfWidth()) * sx;
    out[1] = s.picY + (240.0f - y) * sy;
    out[2] = out[0] + w * sx;
    out[3] = out[1] + h * sy;
    min = PORT_UI_TOUCH_MM * s.pointsPerMm;
    if (min > 0.0f && out[2] - out[0] < min) {
        grow = (min - (out[2] - out[0])) * 0.5f;
        out[0] -= grow;
        out[2] += grow;
    }
    if (min > 0.0f && out[3] - out[1] < min) {
        grow = (min - (out[3] - out[1])) * 0.5f;
        out[1] -= grow;
        out[3] += grow;
    }
    return 1;
}

/* --- the touch-safe area ------------------------------------------------------------------------------- */

#define TOUCH_DISCS 96
#define TOUCH_GAP 6.0f /* kept between a piece and a control's circle (2D units) */

/* the controls' circles in 2D units (x, y up, r), as drawn last; the count */
static int touchDiscs(float d[TOUCH_DISCS][3]) {
    PortKitScreen s;
    float pts[TOUCH_DISCS][3], sx, sy, hw;
    int i;
    const int n = portKitTouchDiscs(&pts[0][0], TOUCH_DISCS);
    if (n <= 0) {
        return 0;
    }
    s.want = PORT_KIT_SCREEN_PICTURE;
    if (!portKitScreen(&s) || s.picW <= 0.0f || s.picH <= 0.0f) {
        return 0;
    }
    hw = portUiHalfWidth();
    sx = s.picW / (2.0f * hw);
    sy = s.picH / 480.0f;
    for (i = 0; i < n; i++) {
        d[i][0] = (pts[i][0] - s.picX) / sx - hw;
        d[i][1] = 240.0f - (pts[i][1] - s.picY) / sy;
        d[i][2] = pts[i][2] / (sx > sy ? sx : sy) + TOUCH_GAP; /* (the picture is scaled alike both ways) */
    }
    return n;
}

float portUiReadScale(void) {
    return portUiReadScaleMm(PORT_UI_READ_MM);
}

float portUiReadScaleMm(float mm) {
    PortKitScreen s;
    float mmPerUnit, k;
    s.want = PORT_KIT_SCREEN_PICTURE | PORT_KIT_SCREEN_POINTS;
    if (!portKitScreen(&s) || s.picH <= 0.0f || s.pointsPerMm <= 0.0f) {
        return portKitScreenless() ? portLargeTextScale() : 1.0f;
    }
    mmPerUnit = s.picH / s.pointsPerMm / 480.0f;
    k = mm / (16.0f * 0.8f * mmPerUnit); /* (a notice's capitals: 16 units at scale 1, notices ~0.8) */
    k = k < 1.0f ? 1.0f : k > 1.6f ? 1.6f : k;
    /* times Large text (Accessibility, 1 to 2: port/include/port/text_scale.h), no more than twice in all
       unless Large text alone asks more */
    {
        const float large = portLargeTextScale(), most = large > 2.0f ? large : 2.0f;
        k *= large;
        return k > most ? most : k;
    }
}

int portUiTouchOn(void) {
    float d[TOUCH_DISCS][3];
    return touchDiscs(d) > 0;
}

/* the circles the layout helpers (Right/Left/RightFrom/LeftFrom, ShiftX, Lift, Drop, so Place, ColumnX and
   BookArrowsX) give way to: none. Content never moves, shrinks or rewraps for the touch controls, and they never
   move for it (the per-frame moves flickered on the phone); every one of them answers as with
   no controls. Taps and hit tests (portUiTouchOn, portUiTouchUnder, portUiHitRect) still see the real ones. */
static int layoutDiscs(float d[TOUCH_DISCS][3]) {
    (void)d;
    return 0;
}

/* a circle's half width across the band y - h .. y (0: it doesn't reach the band) */
static float discChord(const float c[3], float y, float h) {
    const float dy = c[1] > y ? c[1] - y : c[1] < y - h ? (y - h) - c[1] : 0.0f;
    return dy >= c[2] ? 0.0f : sqrtf(c[2] * c[2] - dy * dy);
}

float portUiTouchRight(float x, float y, float w, float h) {
    return portUiTouchRightFrom(x, y, w, h, x + w * 0.5f);
}

float portUiTouchLeft(float x, float y, float w, float h) {
    return portUiTouchLeftFrom(x, y, w, h, x + w * 0.5f);
}

float portUiTouchRightFrom(float x, float y, float w, float h, float from) {
    float d[TOUCH_DISCS][3], right = x + w;
    const int n = layoutDiscs(d);
    int i;
    for (i = 0; i < n; i++) {
        const float hc = discChord(d[i], y, h);
        if (hc > 0.0f && d[i][0] >= from && d[i][0] - hc < right) {
            right = d[i][0] - hc;
        }
    }
    return right < x ? x : right;
}

float portUiTouchLeftFrom(float x, float y, float w, float h, float from) {
    float d[TOUCH_DISCS][3], left = x;
    const int n = layoutDiscs(d);
    int i;
    for (i = 0; i < n; i++) {
        const float hc = discChord(d[i], y, h);
        if (hc > 0.0f && d[i][0] < from && d[i][0] + hc > left) {
            left = d[i][0] + hc;
        }
    }
    return left > x + w ? x + w : left;
}

float portUiTouchShiftX(float x, float y, float w, float h) {
    float d[TOUCH_DISCS][3], dx = 0.0f;
    const int n = layoutDiscs(d);
    const int toLeft = x + w * 0.5f >= 0.0f; /* (towards the middle) */
    int pass, i;
    for (pass = 0; pass < 3; pass++) { /* (moved clear of one, it may meet the next) */
        int moved = 0;
        for (i = 0; i < n; i++) {
            const float hc = discChord(d[i], y, h), x0 = x + dx, x1 = x + dx + w;
            if (hc <= 0.0f || d[i][0] + hc <= x0 || d[i][0] - hc >= x1 ||
                (toLeft ? d[i][0] < (x0 + x1) * 0.5f : d[i][0] >= (x0 + x1) * 0.5f)) {
                continue; /* (clear of it, or it lies on the side the box moves to: left as it is) */
            }
            dx = toLeft ? d[i][0] - hc - w - x : d[i][0] + hc - x;
            moved = 1;
        }
        if (!moved) {
            break;
        }
    }
    for (i = 0; i < n && dx != 0.0f; i++) { /* (still under one: not moved at all) */
        const float hc = discChord(d[i], y, h);
        if (hc > 0.0f && d[i][0] + hc > x + dx && d[i][0] - hc < x + dx + w) {
            dx = 0.0f;
        }
    }
    return dx;
}

/* a circle's reach above and below its middle over the columns x .. x + w (-1: it doesn't reach them) */
static float discReach(const float c[3], float x, float w) {
    const float dx = c[0] < x ? x - c[0] : c[0] > x + w ? c[0] - (x + w) : 0.0f;
    return dx >= c[2] ? -1.0f : sqrtf(c[2] * c[2] - dx * dx);
}

float portUiTouchLift(float x, float y, float w, float h) {
    float d[TOUCH_DISCS][3], lift = 0.0f;
    const int n = layoutDiscs(d);
    int i;
    for (i = 0; i < n; i++) {
        const float reach = discReach(d[i], x, w);
        if (reach >= 0.0f && d[i][1] < y - h * 0.5f && d[i][1] + reach > (y - h) + lift) {
            lift = d[i][1] + reach - (y - h);
        }
    }
    return lift;
}

float portUiTouchDrop(float x, float y, float w, float h) {
    float d[TOUCH_DISCS][3], drop = 0.0f;
    const int n = layoutDiscs(d);
    int i;
    for (i = 0; i < n; i++) {
        const float reach = discReach(d[i], x, w);
        if (reach >= 0.0f && d[i][1] >= y - h * 0.5f && d[i][1] - reach < y - drop) {
            drop = y - (d[i][1] - reach);
        }
    }
    return drop;
}

int portUiTouchUnder(float x, float y, float w, float h) {
    float d[TOUCH_DISCS][3];
    const int n = touchDiscs(d);
    int i;
    for (i = 0; i < n; i++) {
        const float hc = discChord(d[i], y, h);
        if (hc > 0.0f && d[i][0] + hc > x && d[i][0] - hc < x + w) {
            return 1;
        }
    }
    return 0;
}

void portUiTouchPlace(float* x, float* y, float w, float h) {
    float dx;
    if (!portUiTouchUnder(*x, *y, w, h)) {
        return;
    }
    dx = portUiTouchShiftX(*x, *y, w, h);
    if (dx != 0.0f && !portUiTouchUnder(*x + dx, *y, w, h)) {
        *x += dx;
        return;
    }
    /* (no move across gets it clear: a row of controls over the top middle, or across the bottom middle on a
       phone held sideways: down from the top, up from the bottom, a little gap past the circles) */
    if (*y - h * 0.5f > 0.0f) {
        const float drop = portUiTouchDrop(*x, *y, w, h);
        *y -= drop > 0.0f ? drop + 4.0f : 0.0f;
    } else {
        const float lift = portUiTouchLift(*x, *y, w, h);
        *y += lift > 0.0f ? lift + 4.0f : 0.0f;
    }
}

float portUiTouchColumnX(float x, float top, float bottom) {
    return x + portUiTouchShiftX(x - 24.0f, top, 48.0f, top - bottom);
}

float portUiBookArrowsX(float bookX, float bookY) {
    return portUiTouchColumnX(440.0f + bookX, bookY + 40.0f, bookY - 260.0f);
}

float portUiSafeHalfWidth(void) {
    const float hw = portUiHalfWidth();
    float in[4];
    safeInsets(in);
    return hw - 2.0f * hw * (in[0] > in[2] ? in[0] : in[2]);
}

float portUiSafeTop(void) {
    float in[4];
    safeInsets(in);
    return 240.0f - 480.0f * in[1];
}

float portUiSafeBottom(void) {
    float in[4];
    safeInsets(in);
    return -240.0f + 480.0f * in[3];
}

/* the top of the space under what takes share of the picture's height at its top, gap units below */
static float underShare(float share, float gap) {
    const float top = share > 0.0f ? 240.0f - share * 480.0f : 240.0f, safe = portUiSafeTop();
    return (top < safe ? top : safe) - gap;
}

float portUiTopClear(float gap) {
    return underShare(portKitHudBottom(-PORT_KIT_WHOLE, PORT_KIT_WHOLE), gap);
}

float portUiTopClearOver(float x0, float x1, float gap) {
    return underShare(portKitHudBottom(x0, x1), gap);
}

float portUiTopClearCorner(int left, float gap) {
    const float edge = portUiSafeHalfWidth(), span = 240.0f; /* (a corner label's width, about) */
    return left ? portUiTopClearOver(-edge, -edge + span, gap) : portUiTopClearOver(edge - span, edge, gap);
}

/* a window's corner by its height, as the game's own: 20 for a full window (winmgr), 8 for its 28-high title
 * tab, between them in step; under that a little less than a third. (Rounded by 0.45 of the height, a small
 * window was a pill with no frame left to see.) */
static float windowCurve(float h) {
    return h >= 64.0f ? 20.0f : h >= 28.0f ? 8.0f + (h - 28.0f) * (12.0f / 36.0f) : h * 0.28f;
}

/* The game's window for each role (port/ui_kit.h PORT_UI_WIN_*): its corner at height h and how much of the
 * colour's alpha it keeps. */
static float kindCurve(int kind, float h) {
    switch (kind) {
        case PORT_UI_WIN_BATTLE:
        case PORT_UI_WIN_ANNOUNCE:
            return h >= 30.0f ? 10.0f : h * (10.0f / 30.0f); /* (battle_seq_command.c, battle_message.c: 10 at 32) */
        case PORT_UI_WIN_HUD:
            return h >= 44.0f ? 16.0f : h * (16.0f / 44.0f); /* (evt_yuugijou.c's counter: 16 at 44) */
        case PORT_UI_WIN_MENU:
            return h >= 40.0f ? 20.0f : windowCurve(h); /* (winmgr.c; evt_win.c's 45-high coin box is 20 too) */
        default:
            return windowCurve(h);
    }
}

static unsigned kindColour(int kind, unsigned rgba) {
    /* the battle's labels are white at 0xCF (battle_seq_command.c); a field counter the same, its ink to be read */
    return kind == PORT_UI_WIN_BATTLE || kind == PORT_UI_WIN_HUD ? portUiFade(rgba, (float)0xCF / 255.0f) : rgba;
}

int portUiWindowKindNow(void) {
    return portKitInBattle() ? PORT_UI_WIN_BATTLE : PORT_UI_WIN_HUD;
}

void portUiWindowKind(int kind, float x, float y, float w, float h, unsigned rgba, float alpha) {
    if (kind == PORT_UI_WIN_AUTO) {
        kind = portUiWindowKindNow();
    }
    portKitWindow(x, y, w, h, portUiFade(kindColour(kind, rgba), alpha), 1.0f, 0.0f, kindCurve(kind, h));
}

void portUiWindow(float x, float y, float w, float h, unsigned rgba, float scale, float turn) {
    portKitWindow(x, y, w, h, rgba, scale, turn, windowCurve(h));
}

void portUiWindowOpen(float x, float y, float w, float h, unsigned rgba, int age, int closing) {
    portUiWindow(x, y, w, h, rgba, portUiOpenScale(age, closing), portUiOpenTurn(age, closing));
}

unsigned portUiFade(unsigned rgba, float a) {
    const float v = (float)(rgba & 0xFFu) * (a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a);
    return (rgba & 0xFFFFFF00u) | (unsigned)(v + 0.5f);
}

void portUiKey(float x, float y, float w, float h, int chosen, unsigned char alpha) {
    /* (the window's own frame and shading, as a key of the game's: its small windows) */
    portUiWindow(x, y, w, h, ((chosen ? PORT_UI_CHOSEN : PORT_UI_KEY) & 0xFFFFFF00u) | alpha, 1.0f, 0.0f);
}

void portUiBar(float x, float y, float w, float fill, unsigned rgba, int parts, float alpha) {
    int k;
    fill = fill < 0.0f ? 0.0f : fill > 1.0f ? 1.0f : fill;
    portUiFlat(x, y, w, 9.0f, portUiFade(0x403030FFu, alpha), 3.0f);
    if (fill > 0.0f) {
        const float fw = (w - 2.0f) * fill;
        portUiFlat(x + 1.0f, y - 1.0f, fw < 4.0f ? 4.0f : fw, 7.0f, portUiFade(rgba, alpha), 2.0f);
    }
    for (k = 1; k < parts; k++) {
        portUiFlat(x + w * (float)k / (float)parts - 1.0f, y + 2.0f, 2.0f, 13.0f, portUiFade(PORT_UI_WHITE, alpha), 1.0f);
    }
}

void portUiTitleTab(float cx, float y, float w, const char* text, unsigned char alpha) {
    const unsigned tab = (PORT_UI_TAB & 0xFFFFFF00u) | alpha;
    portUiFlat(cx - w * 0.5f, y, w, 28.0f, tab, 8.0f);
    if (text != NULL) {
        portUiText(cx, y - 2.0f, 0.8f, 0xFFFFFF00u | alpha, PORT_UI_CENTRE | PORT_UI_SQUEEZE, w - 16.0f, text);
    }
}

void portUiDim(unsigned char alpha) {
    const float hw = portUiHalfWidth() + 8.0f;
    portUiFlat(-hw, 248.0f, hw * 2.0f, 496.0f, alpha, 0.0f);
}

/* The tag: the round "E" pill ("I like the E the best"), the dark orange of a condition with the
   translated word's first letter in white. One line of the name's text high (the game's 24-unit cell), as wide;
   its letter a little smaller than the name's, never under the smallest text. */
static float tagSide(float scale) {
    return 24.0f * scale;
}

static float tagLetterScale(float scale) {
    const float s = scale * 0.72f;
    return s < PORT_UI_TEXT_MIN ? PORT_UI_TEXT_MIN : s;
}

float portUiTagWidth(float scale) {
    return tagSide(scale);
}

float portUiTag(float x, float y, float scale, unsigned char alpha) {
    const float h = tagSide(scale), ls = tagLetterScale(scale);
    const float top = y - 12.0f * scale + h / 2.0f; /* (its middle on the name's) */
    const char* word = portUiGameText(PORT_UI_TAG_WORD);
    char first[8] = {0};
    int wide, noStart;
    const size_t n = portKitLetter(word, &wide, &noStart); /* (all its bytes) */
    memcpy(first, word, n < sizeof(first) ? n : sizeof(first) - 1);
    portUiFlat(x, top, h, h, (PORT_UI_GOLD & 0xFFFFFF00u) | alpha, h / 2.0f);
    /* (the letter's middle on the pill's: the game's line is 24 at its scale, its letters on it) */
    portUiText(x + h / 2.0f, top - (h - 24.0f * ls) / 2.0f - 1.0f, ls, 0xFFFFFF00u | alpha,
               PORT_UI_CENTRE | PORT_UI_SQUEEZE, h - 4.0f, first);
    return h;
}

float portUiTagCompact(float x, float y, float scale, unsigned char alpha) {
    return portUiTag(x, y, scale, alpha);
}

float portUiMeasure(const char* text, float scale) {
    return portKitRunning() ? portUiTextWidth(text, scale) : 0.0f;
}

static int sMeasuring;
static float sWidest; /* the widest line of the last portUiText, as drawn (portUiTextWidest) */

/* one line of p that fits width (0: to the end or the line break); its length, *next where the next starts */
static size_t fitLine(const char* p, float scale, float width, const char** next) {
    char line[256];
    size_t len = 0, fit = 0, k;
    while (p[len] != '\0' && p[len] != '\n') {
        len++;
    }
    if (len >= sizeof(line)) {
        size_t k2 = 0; /* (cut at a letter's start, never after a lone first byte) */
        for (;;) {
            int wide, noStart;
            const size_t n = portKitLetter(p + k2, &wide, &noStart);
            if (k2 + n > sizeof(line) - 1) {
                break;
            }
            k2 += n;
        }
        len = k2;
    }
    fit = len;
    memcpy(line, p, len);
    line[len] = '\0';
    if (width > 0.0f && portUiTextWidth(line, scale) > width) {
        /* breaks: at a space, never inside a <tag>; between any two wide letters too (the JP release's
           Shift-JIS, as the game's own Japanese text wraps, and Paper Cut's own Chinese and Korean ones,
           font_ext.h); never inside a two-byte letter (Russian's too) */
        int inTag = 0, prevWide = 0;
        fit = 0;
        for (k = 0; k <= len; k++) {
            const unsigned char c = k < len ? (unsigned char)p[k] : 0;
            int wideLetter = 0, noStart = 0;
            size_t bytes = k < len ? portKitLetter(p + k, &wideLetter, &noStart) : 1;
            int wide;
            if (k < len && k + bytes > len) { /* (a letter the line's end cuts: its first byte alone) */
                bytes = 1;
                wideLetter = noStart = 0;
            }
            wide = wideLetter;
            /* (never at a space that holds a button to its words, review's fr "[3] :" alone on a line: one
               before French punctuation, one after a spaced colon or a button's "{R}:", one between two {TOKEN}s
               as "{L} {R}") */
            const int glued = c == ' ' && k > 0 && k < len &&
                              ((k + 1 < len && strchr(":;!?", p[k + 1]) != NULL) ||
                               (k >= 2 && p[k - 1] == ':' && (p[k - 2] == ' ' || p[k - 2] == '}')) ||
                               (k + 1 < len && p[k - 1] == '}' && p[k + 1] == '{'));
            /* (kinsoku: never before ー, a small kana or a closing mark, so no line starts with one; the break
               goes before the letters ahead of them, "メ|ニュー") */
            if (k > 0 && !inTag && !glued && !noStart && (k == len || c == ' ' || wide || prevWide)) {
                line[k] = '\0';
                if (portUiTextWidth(line, scale) <= width) {
                    fit = k;
                }
                line[k] = k < len ? p[k] : '\0';
            }
            if (c == '<') {
                inTag = 1;
            } else if (c == '>') {
                inTag = 0;
            }
            prevWide = wide;
            k += bytes - 1; /* (its other bytes) */
        }
        if (fit == 0) {
            fit = len; /* (no space to break at: narrowed as drawn) */
        }
    }
    *next = p + fit;
    while (portKitSpace(*next) > 0) {
        *next += portKitSpace(*next); /* (a full-width space too) */
    }
    if (**next == '\n') {
        (*next)++;
    }
    return fit;
}

int portUiText(float x, float y, float scale, unsigned rgba, int flags, float width, const char* text) {
    const char* p = text;
    int lines = 0;
    sWidest = 0.0f;
    if (text == NULL) {
        return 0;
    }
    while (*p != '\0' && lines < 8) {
        char line[256];
        const char* next;
        size_t fit = (flags & PORT_UI_SQUEEZE) ? strlen(p) : fitLine(p, scale, width, &next);
        float w, sx = scale, lx;
        if (flags & PORT_UI_SQUEEZE) {
            next = p + fit;
        }
        if (fit >= sizeof(line)) {
            fit = sizeof(line) - 1;
        }
        memcpy(line, p, fit);
        line[fit] = '\0';
        w = portUiTextWidth(line, scale);
        if (width > 0.0f && w > width) {
            w = width; /* (narrowed as drawn) */
        }
        if (w > sWidest) {
            sWidest = w;
        }
        if (!sMeasuring) {
            w = portUiTextWidth(line, scale);
            if (width > 0.0f) {
                portKitLineFit(line, w, width); /* (tests: a line narrowed to its room is logged) */
            }
            if (width > 0.0f && w > width) {
                sx = scale * width / w; /* narrowed, never cut */
                w = width;
            }
            lx = (flags & PORT_UI_CENTRE) ? x - w * 0.5f : (flags & PORT_UI_RIGHT) ? x - w : x;
            portKitTextLine(lx, y - (float)lines * 24.0f * scale, sx, scale, rgba, (flags & PORT_UI_EDGE) != 0, line);
        }
        lines++;
        p = next;
        if (fit == 0 && *p != '\0') {
            p++; /* (never stuck) */
        }
    }
    return lines;
}

/* (review r66_adfix20: the de help's page 1 read only "Etwa eine Stunde vom 20.", cut at the ordinal). The button
   letters alone (A B X Y L R Z) end sentences: "press A." */
int portUiDotInSentence(const char* start, const char* dot) {
    static const char* const kAbbrev[] = {"Jr", "Sr", "Mr", "Mrs", "Ms", "Dr", "St", "Nr", "Bros", "Prof", "vs", "ca",
                                          "bzw", "Sra", "Mme", "Mlle", "Hr", "Fr"};
    const char* w = dot;
    const char* next = dot + 1;
    size_t n, i;
    int digits = 1;
    while (w > start && w[-1] != ' ' && w[-1] != '\n' && w[-1] != '(' && w[-1] != '"') {
        w--;
    }
    n = (size_t)(dot - w);
    while (*next == ' ') {
        next++;
    }
    if (*next >= 'a' && *next <= 'z') {
        return 1;
    }
    if (n == 1 && ((*w >= 'a' && *w <= 'z') || (*w >= 'A' && *w <= 'Z' && strchr("ABXYLRZ", *w) == NULL))) {
        return 1;
    }
    for (i = 0; i < sizeof(kAbbrev) / sizeof(kAbbrev[0]); i++) {
        if (strlen(kAbbrev[i]) == n && strncmp(kAbbrev[i], w, n) == 0) {
            return 1;
        }
    }
    for (i = 0; i < n; i++) {
        digits &= w[i] >= '0' && w[i] <= '9';
    }
    return n > 0 && digits && portKitLanguage() == 1; /* (German writes ordinals "20.") */
}

int portUiTextLines(float scale, float width, const char* text) {
    int n;
    sMeasuring = 1;
    n = portUiText(0.0f, 0.0f, scale, 0, 0, width, text);
    sMeasuring = 0;
    return n;
}

float portUiTextWidest(float scale, float width, const char* text, int* lines) {
    const int n = portUiTextLines(scale, width, text);
    if (lines != NULL) {
        *lines = n;
    }
    return sWidest;
}

/* The speech balloon's inside (msgWindow.tpl's images 9-12 as windowDispGX_Message lays them out over 560 x 176,
 * the top band's last row stretched down: two overlapping ovals, the left one higher): for a band of rows f of the
 * box's height either side of its middle, the share of its width from its left edge where the white starts and
 * where it ends, the outline left out (measured from the disc's textures, f 0 to 0.30 by 0.05). Past f 0.30 the
 * ovals' tops and bottoms pinch the band: content never goes there. */
#define BALLOON_STEPS 7
static const float kBalloonL[BALLOON_STEPS] = {0.014f, 0.018f, 0.025f, 0.037f, 0.055f, 0.080f, 0.111f};
static const float kBalloonR[BALLOON_STEPS] = {0.985f, 0.977f, 0.966f, 0.950f, 0.927f, 0.898f, 0.852f};
#define BALLOON_F_MAX 0.30f
#define BALLOON_PAD_X 10.0f /* clear of the outline */
#define BALLOON_PAD_Y 6.0f

static void balloonInside(float f, float* l, float* r) {
    float t = f / 0.05f;
    int i;
    if (t < 0.0f) {
        t = 0.0f;
    }
    if (t > (float)(BALLOON_STEPS - 1)) {
        t = (float)(BALLOON_STEPS - 1);
    }
    i = (int)t;
    if (i >= BALLOON_STEPS - 1) {
        i = BALLOON_STEPS - 2;
    }
    t -= (float)i;
    *l = kBalloonL[i] + (kBalloonL[i + 1] - kBalloonL[i]) * t;
    *r = kBalloonR[i] + (kBalloonR[i + 1] - kBalloonR[i]) * t;
}

void portUiBalloonFit(float cw, float ch, float minW, float minH, float* w, float* h, float* dx, float* dy) {
    const float band = ch + 2.0f * BALLOON_PAD_Y;
    float bw, bh = band / (2.0f * BALLOON_F_MAX), l, r;
    if (bh < minH) {
        bh = minH;
    }
    balloonInside(band / (2.0f * bh), &l, &r);
    bw = (cw + 2.0f * BALLOON_PAD_X) / (r - l);
    if (bw < minW) {
        bw = minW;
    }
    *w = bw;
    *h = bh;
    *dx = l * bw + ((r - l) * bw - cw) * 0.5f; /* (a box wider than its content: the content in the middle) */
    *dy = (bh - ch) * 0.5f;
}

float portUiBalloonContentMax(float maxW) {
    float l, r;
    balloonInside(BALLOON_F_MAX, &l, &r);
    return maxW * (r - l) - 2.0f * BALLOON_PAD_X;
}

/* --- posting ---------------------------------------------------------------------------------------- */

enum { KIND_NOTICE, KIND_WINDOW, KIND_TEXT, KIND_FLAT, KIND_ICON, KIND_TAB, KIND_CURSOR, KIND_RING, KIND_GRAPH, KIND_PIC, KIND_GLOW, KIND_MODEL };

typedef struct UiItem {
    unsigned group;
    unsigned char kind, at;
    unsigned short flags;
    int icon;
    float x, y, w, h, scale, width;
    unsigned rgba, rgba2; /* (rgba2: a graph's second colour) */
    char text[512];
} UiItem;

#define MAX_ITEMS 256
#define MAX_GROUPS 32

typedef struct UiList {
    int count;
    UiItem items[MAX_ITEMS];
} UiList;

typedef struct UiGroup {
    unsigned id;
    int age, closing, sound;
    /* a notice's top as drawn: it glides to a new place (a card opening under a low notice moved it up a whole
       card's height in one frame), set at its first draw; the kit frame it last moved in */
    float noticeTop, noticeX;
    int noticeTopSet;
    unsigned noticeTopFrame;
    /* opened while player 1's Start menu was up: the player's own doing there (a state saved or loaded, a
       screenshot, "Where am I?"), shown over the menu; one from before it opened (the field's ambient notes) waits */
    int menuBorn;
} UiGroup;

static unsigned sKitFrames; /* portUiKitFrame's count */

/* the notices drawn last (2D rects): the players' name tags step out from under them (portUiNoticeCovers) */
#define MAX_COVERS 8
static float sCover[MAX_COVERS][4], sCoverBuild[MAX_COVERS][4];
static unsigned sCoverId[MAX_COVERS], sCoverIdBuild[MAX_COVERS]; /* (their ids: portUiNoticeRect) */
static int sCovers, sCoverBuildCount;

static UiList sNext, sCur, sGone; /* being posted; drawn now; closing (their last look) */
static UiGroup sGroups[MAX_GROUPS];
static int sGroupCount;
#define MAX_POSTERS 48
static void (*sPosters[MAX_POSTERS])(void); /* the overlays' post functions, run each game frame */
static int sPosterCount;

static unsigned hashId(const char* id) {
    unsigned h = 2166136261u;
    while (id != NULL && *id != '\0') {
        h = (h ^ (unsigned char)*id++) * 16777619u;
    }
    return h == 0 ? 1 : h;
}

/* the ImGui overlays' pass (vi_aurora.c endFrame): its posts are kept, and drawn by every game frame until the
 * next pass, so an overlay posting from there neither lags nor vanishes on frames the pass doesn't run */
static UiList sPass, sPassBuild;
static int sInPass;

void portUiPassBegin(void) {
    sInPass = 1;
    sPassBuild.count = 0;
}

void portUiPassEnd(void) {
    if (sInPass) {
        sInPass = 0;
        sPass = sPassBuild;
    }
}

/* what the held posters post while the game is held (portUiHeldPass) */
static UiList sHeldList;
static int sInHeld;

static UiList* target(void) {
    return sInHeld ? &sHeldList : sInPass ? &sPassBuild : &sNext;
}

static UiItem* post(const char* id, int kind) {
    UiItem* it;
    UiList* l = target();
    if (l->count >= MAX_ITEMS) {
        return NULL;
    }
    it = &l->items[l->count++];
    memset(it, 0, sizeof(*it));
    it->group = hashId(id);
    it->kind = (unsigned char)kind;
    return it;
}

static void setText(UiItem* it, int flags, const char* text) {
    const char* t = text != NULL ? ((flags & PORT_UI_ENGLISH) ? portUiGameText(text) : text) : "";
    snprintf(it->text, sizeof(it->text), "%s", t);
}

void portUiPostNotice(const char* id, int at, int flags, const char* text) {
    portUiPostNoticeIcon(id, at, flags, -1, text);
}

int portUiNoticeCovers(float x0, float y0, float x1, float y1, float* top) {
    int i;
    for (i = 0; i < sCovers; i++) {
        if (x0 < sCover[i][2] && x1 > sCover[i][0] && y0 < sCover[i][3] && y1 > sCover[i][1]) {
            if (top != NULL) {
                *top = sCover[i][3];
            }
            return 1;
        }
    }
    return 0;
}

int portUiNoticeRect(const char* id, float out[4]) {
    const unsigned g = hashId(id);
    int i;
    for (i = 0; i < sCovers; i++) {
        if (sCoverId[i] == g) {
            memcpy(out, sCover[i], sizeof(sCover[i]));
            return 1;
        }
    }
    return 0;
}

void portUiPostNoticeY(const char* id, float bottom, int flags, const char* text) {
    UiList* l = target();
    portUiPostNoticeIcon(id, PORT_UI_AT_BOTTOM, flags, -1, text);
    if (l->count > 0 && l->items[l->count - 1].group == hashId(id)) {
        l->items[l->count - 1].y = bottom;
    }
}

void portUiPostNoticeIcon(const char* id, int at, int flags, int icon, const char* text) {
    UiItem* it = post(id, KIND_NOTICE);
    if (it != NULL) {
        it->at = (unsigned char)at;
        it->flags = (unsigned short)flags;
        it->icon = icon;
        it->scale = 0.8f;
        setText(it, flags, text);
    }
}

void portUiPostNoticeTint(const char* id, int at, int flags, unsigned rgba, const char* text) {
    UiItem* it = post(id, KIND_NOTICE);
    if (it != NULL) {
        it->at = (unsigned char)at;
        it->flags = (unsigned short)flags;
        it->icon = -1;
        it->scale = 0.8f;
        it->rgba = rgba; /* (the window's tint: drawNotice) */
        setText(it, flags, text);
    }
}

void portUiPostWindow(const char* id, float x, float y, float w, float h, unsigned rgba) {
    portUiPostWindowKind(id, PORT_UI_WIN_AUTO, x, y, w, h, rgba);
}

void portUiPostWindowKind(const char* id, int kind, float x, float y, float w, float h, unsigned rgba) {
    UiItem* it = post(id, KIND_WINDOW);
    if (it != NULL) {
        it->at = (unsigned char)kind;
        it->x = x;
        it->y = y;
        it->w = w;
        it->h = h;
        it->rgba = rgba;
    }
}

void portUiPostText(const char* id, float x, float y, float scale, unsigned rgba, int flags, float width,
                    const char* text) {
    UiItem* it = post(id, KIND_TEXT);
    if (it != NULL) {
        it->x = x;
        it->y = y;
        it->scale = scale;
        it->rgba = rgba;
        it->flags = (unsigned short)flags;
        it->width = width;
        setText(it, flags, text);
    }
}

void portUiPostFlat(const char* id, float x, float y, float w, float h, unsigned rgba, float corner) {
    UiItem* it = post(id, KIND_FLAT);
    if (it != NULL) {
        it->x = x;
        it->y = y;
        it->w = w;
        it->h = h;
        it->rgba = rgba;
        it->width = corner;
    }
}

void portUiPostIcon(const char* id, float x, float y, int icon, float scale, unsigned rgba) {
    UiItem* it = post(id, KIND_ICON);
    if (it != NULL) {
        it->x = x;
        it->y = y;
        it->icon = icon;
        it->scale = scale;
        it->rgba = rgba;
    }
}

static PortUiPicDraw sPicDraw; /* (portUiSetPicDraw: the backend's pictures) */

void portUiSetPicDraw(PortUiPicDraw fn) {
    sPicDraw = fn;
}

void portUiPostPic(const char* id, int pic, float cx, float cy, float w, float h, float alpha) {
    UiItem* it = post(id, KIND_PIC);
    if (it != NULL) {
        it->x = cx;
        it->y = cy;
        it->w = w;
        it->h = h;
        it->icon = pic;
        it->scale = alpha;
    }
}

void portUiPostGlow(const char* id, float cx, float cy, float size, unsigned rgba) {
    UiItem* it = post(id, KIND_GLOW);
    if (it != NULL) {
        it->x = cx;
        it->y = cy;
        it->w = size;
        it->rgba = rgba;
    }
}

void portUiPostModel(const char* id, int who, float cx, float footY, float scale, float alpha, int face) {
    UiItem* it = post(id, KIND_MODEL);
    if (it != NULL) {
        it->icon = who;
        it->x = cx;
        it->y = footY;
        it->h = scale;
        it->scale = alpha;
        it->width = (float)face;
    }
}

void portUiPostRing(const char* id, float cx, float cy, float outer, float inner, float kx, unsigned rgba,
                    unsigned char dim) {
    UiItem* it = post(id, KIND_RING);
    if (it != NULL) {
        it->x = cx;
        it->y = cy;
        it->w = outer;
        it->h = inner;
        it->scale = kx;
        it->rgba = rgba;
        it->icon = dim;
    }
}

void portUiPostGraph(const char* id, float x, float y, float w, float h, const unsigned char* a,
                     const unsigned char* b, int n, unsigned rgbaA, unsigned rgbaB) {
    /* (the bars in the item's text: a's heights from 0, b's from PORT_UI_GRAPH_MAX) */
    UiItem* it = post(id, KIND_GRAPH);
    int i;
    if (it == NULL) {
        return;
    }
    n = n < 0 ? 0 : n > PORT_UI_GRAPH_MAX ? PORT_UI_GRAPH_MAX : n;
    it->x = x;
    it->y = y;
    it->w = w;
    it->h = h;
    it->rgba = rgbaA;
    it->scale = 0.0f;
    it->icon = n;
    it->rgba2 = rgbaB;
    for (i = 0; i < n; i++) {
        it->text[i] = (char)(a != NULL ? a[i] : 0);
        it->text[PORT_UI_GRAPH_MAX + i] = (char)(b != NULL ? b[i] : 0);
    }
}

void portUiPostCursor(const char* id, float x, float y) {
    UiItem* it = post(id, KIND_CURSOR);
    if (it != NULL) {
        it->x = x;
        it->y = y;
    }
}

void portUiPostTitle(const char* id, float cx, float y, float w, const char* text) {
    UiItem* it = post(id, KIND_TAB);
    if (it != NULL) {
        it->x = cx;
        it->y = y;
        it->w = w;
        setText(it, 0, text);
    }
}

void portUiPostWindow480(const char* id, float x, float y, float w, float h, unsigned rgba) {
    portUiPostWindow(id, x * 0.95f - 304.0f, 240.0f - y, w * 0.95f, h, rgba); /* (640 picture units on 608) */
}

void portUiPostText480(const char* id, float x, float y, float scale, unsigned rgba, int flags, float width,
                       const char* text) {
    portUiPostText(id, x * 0.95f - 304.0f, 240.0f - y, scale, rgba, flags, width * 0.95f, text);
}

static UiGroup* findGroup(unsigned id) {
    int i;
    for (i = 0; i < sGroupCount; i++) {
        if (sGroups[i].id == id) {
            return &sGroups[i];
        }
    }
    return NULL;
}

static int listHasTab(const UiList* l, unsigned id) {
    int i;
    for (i = 0; i < l->count; i++) {
        if (l->items[i].group == id && l->items[i].kind == KIND_TAB) {
            return 1;
        }
    }
    return 0;
}

/* a window opening or closing as its kind does: a menu's turning in and growing (winmgr.c); a battle label, an
 * announcement and a counter never turn (the game's just stand there): they fade in and out over the same frames */
static void windowOpenKind(int kind, float x, float y, float w, float h, unsigned rgba, int age, int closing) {
    /* every kind fades in and out in its place with its contents: a menu's turning in empty (winmgr.c) read as a
       blank tilted card on the way in and a thin tilted stroke on the way out over the game (r24/r26/r27) */
    portUiWindowKind(kind, x, y, w, h, rgba, portUiOpenScale(age, closing));
}

static int windowKindOf(const UiList* l, const UiItem* it) {
    return it->at != PORT_UI_WIN_AUTO ? it->at : listHasTab(l, it->group) ? PORT_UI_WIN_MENU : portUiWindowKindNow();
}

/* a group's contents show: with no window of its own, at once; in a menu's window once it stands still (winmgr.c
 * draws nothing in a turning window); in a label's, an announcement's or a counter's from its first frame (they
 * never turn: an empty box for eight frames was a flicker) until it starts to close */
static float contentsShow(const UiList* l, unsigned group, int age, int closing) {
    int i;
    for (i = 0; i < l->count; i++) {
        if (l->items[i].group == group && l->items[i].kind == KIND_WINDOW) {
            return portUiOpenScale(age, closing); /* (fading with its window, every kind) */
        }
    }
    return 1.0f;
}

static int listHas(const UiList* l, unsigned id) {
    int i;
    for (i = 0; i < l->count; i++) {
        if (l->items[i].group == id) {
            return 1;
        }
    }
    return 0;
}

/* a window closing on its own: its last look, shrinking away */
static void closeWindow(float x, float y, float w, float h, unsigned rgba) {
    static unsigned sSerial;
    char id[24];
    UiGroup* g;
    if (sGone.count >= MAX_ITEMS || sGroupCount >= MAX_GROUPS) {
        return;
    }
    snprintf(id, sizeof(id), "closing-%u", ++sSerial);
    memset(&sGone.items[sGone.count], 0, sizeof(UiItem));
    sGone.items[sGone.count].group = hashId(id);
    sGone.items[sGone.count].kind = KIND_WINDOW;
    sGone.items[sGone.count].x = x;
    sGone.items[sGone.count].y = y;
    sGone.items[sGone.count].w = w;
    sGone.items[sGone.count].h = h;
    sGone.items[sGone.count].rgba = rgba;
    sGone.count++;
    g = &sGroups[sGroupCount++];
    g->id = hashId(id);
    g->age = 0;
    g->closing = 1;
    g->sound = 0;
}

#define MAX_AUTOS 16
static PortUiOpen* sAutos[MAX_AUTOS]; /* dialogs drawn lately: closed by the kit once they stop */

static unsigned nowFrame(void) {
    return portKitFrameCount();
}

/* a thing drawn at frame `last`, when the frame shown was `lastDrawn`: it went undrawn for more than `gap` frames
 * (toggles.h's portDrawnLapsed: undrawn game frames between two shown aren't a break) */
static int drawnLapsed(unsigned now, unsigned last, unsigned lastDrawn, unsigned gap) {
    return now - last > gap && portKitDrawnCount() - lastDrawn > gap;
}

static void autoAdd(PortUiOpen* o) {
    int i;
    for (i = 0; i < MAX_AUTOS; i++) {
        if (sAutos[i] == o) {
            return;
        }
    }
    for (i = 0; i < MAX_AUTOS; i++) {
        if (sAutos[i] == NULL) {
            sAutos[i] = o;
            return;
        }
    }
}

static void autoDrop(PortUiOpen* o) {
    int i;
    for (i = 0; i < MAX_AUTOS; i++) {
        if (sAutos[i] == o) {
            sAutos[i] = NULL;
        }
    }
}

void portUiOpenStart(PortUiOpen* o, int sound) {
    o->live = 1;
    o->start = o->last = nowFrame();
    o->lastDrawn = portKitDrawnCount();
    o->w = 0.0f;
    if (sound) {
        portUiSfx(PORT_UI_SFX_OPEN);
    }
}

int portUiOpenAge(const PortUiOpen* o) {
    return o->live ? (int)(nowFrame() - o->start) : 0;
}

/* the dialogs drawn lately (2D rects, y up, top first): the players' name tags hide behind them
   (portUiDialogCovers; "1P" and "2P" stood on the online join window's text) */
#define MAX_DIALOG_RECTS 4
static struct {
    float x0, y0, x1, y1;
    unsigned frame;
} sDialogRects[MAX_DIALOG_RECTS];

static void dialogRect(float x, float y, float w, float h) {
    const unsigned now = nowFrame();
    int i, slot = 0;
    for (i = 0; i < MAX_DIALOG_RECTS; i++) {
        if (now - sDialogRects[i].frame > now - sDialogRects[slot].frame) {
            slot = i; /* (the oldest) */
        }
        if (sDialogRects[i].x0 == x && sDialogRects[i].y1 == y) {
            slot = i; /* (the same dialog again) */
            break;
        }
    }
    sDialogRects[slot].x0 = x;
    sDialogRects[slot].x1 = x + w;
    sDialogRects[slot].y1 = y;
    sDialogRects[slot].y0 = y - h;
    sDialogRects[slot].frame = now;
}

int portUiDialogCovers(float x0, float y0, float x1, float y1) {
    const unsigned now = nowFrame();
    int i;
    for (i = 0; i < MAX_DIALOG_RECTS; i++) {
        if (sDialogRects[i].x1 > sDialogRects[i].x0 && now - sDialogRects[i].frame <= 2u &&
            x0 < sDialogRects[i].x1 && x1 > sDialogRects[i].x0 && y0 < sDialogRects[i].y1 && y1 > sDialogRects[i].y0) {
            return 1;
        }
    }
    return 0;
}

int portUiDialog(PortUiOpen* o, float x, float y, float w, float h, unsigned char dim) {
    const unsigned now = nowFrame();
    float grow;
    int age;
    dialogRect(x, y, w, h);
    if (!o->live || drawnLapsed(now, o->last, o->lastDrawn, 2)) {
        portUiOpenStart(o, o->sound); /* (drawn again after a gap: opens again) */
    }
    o->last = now;
    o->lastDrawn = portKitDrawnCount();
    o->x = x;
    o->y = y;
    o->w = w;
    o->h = h;
    autoAdd(o);
    age = portUiOpenAge(o);
    grow = portUiOpenScale(age, 0);
    if (dim > 0) {
        portUiDim((unsigned char)(dim * grow));
    }
    /* fading in where it stands, its contents from its first frame (a blank card turning in read as a glitch, and
       a box-only first frame with the text popping in after) */
    portUiWindowKind(PORT_UI_WIN_MENU, x, y, w, h, PORT_UI_WHITE, grow);
    o->closing = 0;
    return 1;
}

float portUiDialogAlpha(const PortUiOpen* o) {
    return o->live ? portUiOpenScale(portUiOpenAge(o), 0) : 0.0f;
}

float portUiDialogFade(PortUiOpen* o, int shown, float x, float y, float w, float h, unsigned char dim) {
    const unsigned now = nowFrame();
    float fade;
    if (shown) {
        portUiDialog(o, x, y, w, h, dim);
        return portUiDialogAlpha(o);
    }
    if (o->live && !o->closing) {
        /* it closes here, with its contents (no blank card from the kit) */
        o->live = 0;
        autoDrop(o);
        if (o->sound) {
            portUiSfx(PORT_UI_SFX_CLOSE);
        }
        if (o->w <= 0.0f) {
            return 0.0f;
        }
        o->closing = 1;
        o->closeStart = now;
    }
    if (!o->closing) {
        return 0.0f;
    }
    fade = portUiOpenScale((int)(now - o->closeStart), 1);
    if (fade <= 0.0f || now - o->closeStart > 2u * PORT_UI_OPEN_FRAMES) {
        o->closing = 0;
        o->w = 0.0f;
        return 0.0f;
    }
    if (dim > 0) {
        portUiDim((unsigned char)(dim * fade));
    }
    dialogRect(o->x, o->y, o->w, o->h);
    portUiWindowKind(PORT_UI_WIN_MENU, o->x, o->y, o->w, o->h, PORT_UI_WHITE, fade);
    return fade;
}

void portUiOpenEnd(PortUiOpen* o, int sound) {
    if (o->live && o->w > 0.0f) {
        closeWindow(o->x, o->y, o->w, o->h, PORT_UI_WHITE);
    }
    o->live = 0;
    o->w = 0.0f;
    autoDrop(o);
    if (sound) {
        portUiSfx(PORT_UI_SFX_CLOSE);
    }
}

static void autosFrame(void) {
    const unsigned now = nowFrame();
    int i;
    for (i = 0; i < MAX_AUTOS; i++) {
        PortUiOpen* o = sAutos[i];
        if (o != NULL && o->live && drawnLapsed(now, o->last, o->lastDrawn, 1)) {
            portUiOpenEnd(o, o->sound); /* no longer drawn: it closes */
        }
    }
}

/* --- the draw ---------------------------------------------------------------------------------------- */

typedef struct NoticeBox {
    float w, h;
    int lines;
    float scale; /* its words' size: the item's, or less when one word alone is wider than the room */
} NoticeBox;

/* a notice's text under its title tab (PORT_UI_TITLED: after the first line), else all of it */
static const char* noticeBody(const UiItem* it) {
    const char* nl = (it->flags & PORT_UI_TITLED) ? strchr(it->text, '\n') : NULL;
    return nl != NULL ? nl + 1 : it->text;
}

/* the title tab's word (PORT_UI_TITLED), into out */
static void noticeTitle(const UiItem* it, char* out, size_t size) {
    const char* nl = strchr(it->text, '\n');
    const size_t n = nl != NULL ? (size_t)(nl - it->text) : 0;
    snprintf(out, size, "%.*s", (int)(n < size ? n : size - 1), it->text);
}

/* the most a notice's words (and icon) may take across: about half the picture, as the game's own notices and
   help boxes (the window 448 at most), so a long one breaks into lines. It was 520 at any size: on a phone (read
   scale up to 1.6) or at 4:3 an achievement's toast and the longer notices ran across the whole picture */
static float noticeRoomMost(void) {
    const float half = portUiSafeHalfWidth(), most = half * 1.1f - 48.0f;
    return most > 400.0f ? 400.0f : most < 220.0f ? 220.0f : most;
}

/* the widest single word of text at scale (a line can't break inside it) */
static float widestWord(const char* text, float scale) {
    char word[160];
    float most = 0.0f;
    const char* s = text;
    while (*s != '\0') {
        size_t n = 0;
        while (*s == ' ' || *s == '\n') {
            s++;
        }
        while (s[n] != '\0' && s[n] != ' ' && s[n] != '\n') {
            n++;
        }
        if (n > 0) {
            float w;
            snprintf(word, sizeof(word), "%.*s", (int)(n < sizeof(word) ? n : sizeof(word) - 1), s);
            w = portUiTextWidth(word, scale);
            most = w > most ? w : most;
        }
        s += n;
    }
    return most;
}

/* a titled notice's room at its top for the tab's lower half (the tab is 28 high, 14 of it in the window): its
   first line touched the tab ("Mushroom Kingdom" at 4:3, the judge's r57_toast) */
#define NOTICE_TAB_ROOM 14.0f

static NoticeBox noticeBox(const UiItem* it, float room) {
    NoticeBox b;
    const float iconW = it->icon >= 0 ? 34.0f : 0.0f;
    const char* body = noticeBody(it);
    float tw;
    b.scale = it->scale;
    {
        /* a word wider than the room (German's long compounds, "Pilzkoenigreich-Naturfuehrer" at a phone's size)
           shrinks the words to fit: broken lines, never a word cut or out past the window */
        const float word = widestWord(body, b.scale);
        if (word > room - iconW && word > 0.0f) {
            b.scale *= (room - iconW) / word;
        }
    }
    b.lines = portUiTextLines(b.scale, room - iconW, body);
    tw = b.lines > 1 ? room - iconW : portUiTextWidth(body, b.scale);
    if (tw > room - iconW) {
        tw = room - iconW;
    }
    /* broken lines balanced: the narrowest width that still takes as many lines (no last word alone) */
    while (b.lines > 1 && tw > 160.0f && portUiTextLines(b.scale, tw - 8.0f, body) == b.lines) {
        tw -= 8.0f;
    }
    b.w = tw + iconW + 48.0f;
    if (it->flags & PORT_UI_TITLED) { /* (room for the tab's word: its tab is narrower than the window) */
        char title[64];
        noticeTitle(it, title, sizeof(title));
        if (b.w < portUiTextWidth(title, 0.75f) + 80.0f) {
            b.w = portUiTextWidth(title, 0.75f) + 80.0f;
        }
    }
    if (b.w < 120.0f) {
        b.w = 120.0f;
    }
    b.h = (float)b.lines * 24.0f * b.scale + 22.0f;
    if (it->icon >= 0 && b.h < 46.0f) {
        b.h = 46.0f;
    }
    if (it->flags & PORT_UI_TITLED) {
        b.h += NOTICE_TAB_ROOM; /* (the tab's lower half stands in the window: the words start under it) */
    }
    return b;
}

static void drawNotice(const UiItem* it, float cx, float top, NoticeBox b, int age, int closing) {
    const float x = cx - b.w * 0.5f;
    /* in a battle the battle's own announcement (battle_message.c: corner 10, standing still); in the field the
     * help box's window (winmgr.c) */
    /* (a titled one: the game's list window everywhere, its tab on it) */
    const int titled = (it->flags & PORT_UI_TITLED) != 0;
    const int battle = portKitInBattle() && !titled;
    windowOpenKind(battle ? PORT_UI_WIN_ANNOUNCE : PORT_UI_WIN_MENU, x, top, b.w, b.h,
                   it->rgba != 0 ? it->rgba : PORT_UI_WHITE, age, closing); /* (a tint: portUiPostNoticeTint) */
    /* its text fades in and out with its window, both kinds (a menu's turning in empty showed a blank tilted
       card for a frame, and went as a thin tilted stroke) */
    {
        float tx = 0.0f;
        const float iconW = it->icon >= 0 ? 34.0f : 0.0f;
        const float textH = (float)b.lines * 24.0f * b.scale;
        const float a = portUiOpenScale(age, closing);
        const float tab = titled ? NOTICE_TAB_ROOM : 0.0f, inTop = top - tab, inH = b.h - tab;
        if (it->icon >= 0) {
            portKitIcon(x + 20.0f + 14.0f, inTop - inH * 0.5f, it->icon, titled ? 0.75f : 0.6f, (unsigned char)(255.0f * a));
            tx = iconW * 0.5f;
        }
        portUiText(cx + tx, inTop - (inH - textH) * 0.5f + 2.0f, b.scale, portUiFade(PORT_UI_INK, a), PORT_UI_CENTRE,
                   b.w - 40.0f - iconW, noticeBody(it));
        if (titled) {
            char title[64];
            noticeTitle(it, title, sizeof(title));
            portUiTitleTab(cx, top + 14.0f, portUiTextWidth(title, 0.75f) + 48.0f, title, (unsigned char)(255.0f * a));
        }
    }
}

/* the order the list is drawn in: as posted, but the top's notices stacked oldest first, so one arriving goes
 * under those already up and never shoves them down (a run's result jumped 55 down as an achievement's toast
 * came in over it, and back as it went) */
static void drawOrder(const UiList* l, int* order) {
    int slot[MAX_ITEMS], age[MAX_ITEMS], n = 0, i, j;
    for (i = 0; i < l->count; i++) {
        order[i] = i;
        if (l->items[i].kind == KIND_NOTICE && l->items[i].at == PORT_UI_AT_TOP) {
            const UiGroup* g = findGroup(l->items[i].group);
            slot[n] = i;
            age[n++] = g != NULL ? g->age : PORT_UI_OPEN_FRAMES;
        }
    }
    for (i = 1; i < n; i++) { /* (stable: the same age keeps the posting order) */
        const int item = order[slot[i]], a = age[i];
        for (j = i - 1; j >= 0 && age[j] < a; j--) {
            order[slot[j + 1]] = order[slot[j]];
            age[j + 1] = age[j];
        }
        order[slot[j + 1]] = item;
        age[j + 1] = a;
    }
}

/* Where the stacks of notices start, kept inside what of the picture shows and clear of what the game draws
 * after them: the low one's foot over a cutscene's black bars (camdrv.c's letterbox, 44 high at the foot, 49 at
 * the top: a caption's foot was cut by the bar), and over the area's name banner while it shows (evt_telop.c's
 * "Petal Meadows", low in the middle and drawn after the kit: it hid a caption's words) */
static void noticeRoom(float* topY, float* bottomY) {
    float barTop, barBottom, box[4], low;
    if (portKitBars(&barTop, &barBottom)) {
        const float top = 240.0f - barTop - 12.0f, foot = -240.0f + barBottom + 8.0f;
        *topY = top < *topY ? top : *topY;
        *bottomY = foot > *bottomY ? foot : *bottomY;
    }
    if (portKitGameBox(PORT_KIT_BOX_TELOP, box) && box[3] + 8.0f > *bottomY) {
        *bottomY = box[3] + 8.0f;
    }
    if (portKitGameBox(PORT_KIT_BOX_AC_HELP, box) && box[3] + 8.0f > *bottomY) {
        *bottomY = box[3] + 8.0f; /* (and over a battle's action-command hint, drawn after the kit) */
    }
    /* (and over the modes' low boxes: Boss Rush 2.0's leave ask was drawn across its phase line) */
    low = portKitLowBoxesTop();
    if (low > -1000.0f && low + 8.0f > *bottomY) {
        *bottomY = low + 8.0f;
    }
}

/* The left edge a low notice from y0 to y1 keeps right of: the game's own plates at the lower left, drawn after
 * the kit (the audience count in a battle: "Leave the boss rush" ran under it; the D-pad's menu hints in the
 * field: a notice's corner lay on "Badges"); -1000 when none is beside it */
static float noticeLeftClear(float y0, float y1) {
    float edge = -1000.0f, rect[4];
    if (portKitGameBox(PORT_KIT_BOX_AUDIENCE, rect) && y0 < rect[3] && y1 > rect[1] && rect[2] + 8.0f > edge) {
        edge = rect[2] + 8.0f;
    }
    if (portKitGameBox(PORT_KIT_BOX_MENU_HINTS, rect) && y0 < rect[3] && rect[2] + 8.0f > edge) {
        edge = rect[2] + 8.0f;
    }
    return edge;
}

float portUiLetterboxFoot(void) {
    float top, bottom;
    return portKitBars(&top, &bottom) ? -240.0f + bottom : -1000.0f;
}

#define TOP_STACK_FLOOR 90.0f /* the notices stacked at the top end over this (2D units, y up): Mario's middle clear */
/* the Start menu's tabs' row foot (win_root.c: the page starts at 160, the tabs 185 +- 20), less a gap */
#define PORT_UI_START_MENU_TABS_FOOT 156.0f

static void drawList(const UiList* l, int gone) {
    float topY = portUiTopClear(12.0f), bottomY = PORT_UI_BOTTOM;
    int order[MAX_ITEMS], i, topShown = 0;
    const int startMenu = portKitStartMenuUp();
    noticeRoom(&topY, &bottomY);
    if (startMenu && topY > PORT_UI_START_MENU_TABS_FOOT) {
        topY = PORT_UI_START_MENU_TABS_FOOT; /* (under the menu's tabs, never across them) */
    }
    drawOrder(l, order);
    for (i = 0; i < l->count; i++) {
        const UiItem* it = &l->items[order[i]];
        const UiGroup* g = findGroup(it->group);
        const int age = g != NULL ? g->age : PORT_UI_OPEN_FRAMES;
        const int closing = gone || (g != NULL && g->closing);
        switch (it->kind) {
            case KIND_NOTICE: {
                UiItem big = *it; /* (bigger on a small screen: portUiReadScale) */
                NoticeBox b;
                if (portKitSettingsUp()) {
                    /* (none under the settings page: one opening or closing there showed through the seat bars'
                       see-through chips below the page, a white bar across "3P Open") */
                    break;
                }
                if (it->at == PORT_UI_AT_TOP && startMenu && (g == NULL || !g->menuBorn)) {
                    /* (an ambient note from before player 1's Start menu opened waits while it is up: the field's
                       "Paper Mario 64 isn't linked" lay across its tabs over the Party tab. One opened in the menu,
                       the player's own doing, shows under the tabs: topY above) */
                    break;
                }
                big.scale *= portUiReadScale();
                it = &big;
                b = noticeBox(it, noticeRoomMost());
                float top = 0.0f, cx = 0.0f, dy = 0.0f;
                int pass;
                /* (twice: a notice under a touch control is laid out again in the room clear of them, centred
                   there: the touch-safe area; one still over a row of them across its middle moves off it, up
                   from the bottom, down from the top) */
                for (pass = 0; pass < 2; pass++) {
                    float l, r;
                    if (it->at == PORT_UI_AT_TOP) {
                        top = topY - ((it->flags & PORT_UI_TITLED) ? 16.0f : 0.0f); /* (its tab over it) */
                    } else if (it->at == PORT_UI_AT_BOTTOM && it->y != 0.0f) {
                        top = it->y + b.h; /* (its own place) */
                    } else if (it->at == PORT_UI_AT_BOTTOM) {
                        top = bottomY + b.h;
                    } else {
                        top = b.h * 0.5f;
                    }
                    if (it->flags & PORT_UI_FIXED) {
                        break; /* (by the screen and the safe area alone: PORT_UI_FIXED) */
                    }
                    if (pass == 1) {
                        if (it->at == PORT_UI_AT_BOTTOM) {
                            dy = portUiTouchLift(cx - b.w * 0.5f, top, b.w, b.h);
                        } else if (it->at == PORT_UI_AT_TOP) {
                            dy = -portUiTouchDrop(cx - b.w * 0.5f, top, b.w, b.h);
                        }
                        top += dy;
                        break;
                    }
                    /* (the controls at its ends; a row across its middle can't be got clear of sideways) */
                    l = portUiTouchLeftFrom(-b.w * 0.5f, top, b.w, b.h, -b.w * 0.2f);
                    r = portUiTouchRightFrom(-b.w * 0.5f, top, b.w, b.h, b.w * 0.2f);
                    if (it->at == PORT_UI_AT_BOTTOM) {
                        /* (the game's plates low on the left, drawn over the kit: start right of them) */
                        const float room = noticeLeftClear(top - b.h, top);
                        if (room > l) {
                            const float edge = portUiHalfWidth() - 16.0f;
                            l = room;
                            if (r >= b.w * 0.5f && edge > r) {
                                /* (no control at its right end: the room runs to the picture's edge, or to the
                                   first control on the way there: a phone held sideways has its C button low on
                                   the right, and the battle's leave ask sat under it, 'again' and 'or wait'
                                   covered, J1 g1a lab_pit1000_phone_land leave_ask_ui) */
                                r = portUiTouchRightFrom(-b.w * 0.5f, top, edge + b.w * 0.5f, b.h, b.w * 0.2f);
                            }
                        }
                    }
                    if (l <= -b.w * 0.5f && r >= b.w * 0.5f) {
                        continue; /* (clear at its ends: only the row across its middle to look at) */
                    }
                    {
                        const float span = r - l, most = noticeRoomMost(),
                                    room = span - 48.0f < most ? span - 48.0f : most;
                        b = noticeBox(it, room < 200.0f ? 200.0f : room);
                        cx = (l + r) * 0.5f;
                        if (b.w > span) {
                            cx = l > -b.w * 0.5f ? l + b.w * 0.5f : r - b.w * 0.5f; /* (the side with room) */
                        }
                    }
                }
                if (it->at == PORT_UI_AT_TOP) {
                    /* a battle's command ring (drawn after the kit) under a notice at the top: the notice steps
                       aside to the wider room beside it (the ring's icons lay over a roguelike's "Revived!") */
                    float ring[4];
                    if (portKitGameBox(PORT_KIT_BOX_RING, ring) && top - b.h < ring[3] + 6.0f && top > ring[1] &&
                        cx - b.w * 0.5f < ring[2] + 8.0f && cx + b.w * 0.5f > ring[0] - 8.0f) {
                        const float edge = portUiSafeHalfWidth() - 12.0f;
                        const float rightRoom = edge - (ring[2] + 8.0f), leftRoom = (ring[0] - 8.0f) + edge;
                        const int right = rightRoom >= leftRoom;
                        const float room = right ? rightRoom : leftRoom;
                        if (room < b.w) {
                            /* (narrower, its words on more lines; 4:3 has about 200 beside the ring) */
                            const float words = room - 48.0f;
                            b = noticeBox(it, words < 160.0f ? 160.0f : words);
                        }
                        cx = right ? edge - b.w * 0.5f - (room > b.w ? (room - b.w) * 0.5f : 0.0f)
                                   : -edge + b.w * 0.5f + (room > b.w ? (room - b.w) * 0.5f : 0.0f);
                    }
                    /* the top's stack keeps to the top band: a notice past it waits (not drawn this frame; its
                       feature still posts it) till the ones over it close, the first always shown (two stacked
                       lay mid-screen over Mario and the secret they told of) */
                    if (topShown > 0 && top - b.h < TOP_STACK_FLOOR) {
                        break;
                    }
                    topShown++;
                    topY -= b.h + 8.0f + ((it->flags & PORT_UI_TITLED) ? 16.0f : 0.0f) - dy;
                } else if (it->at == PORT_UI_AT_BOTTOM) {
                    /* the battle's own pictures drawn after the kit, low on the stage: the partner-swap button at
                       Mario's feet and the command ring's lowest icons. A notice under one steps aside to the wider
                       room beside them (the de Pit of 1000 leave ask's first letter lay under the swap button,
                       review r66_adfix20) */
                    float keep[4], r4[4];
                    int have = portKitGameBox(PORT_KIT_BOX_SWAP, keep);
                    if (portKitGameBox(PORT_KIT_BOX_RING, r4)) {
                        if (!have) {
                            keep[0] = r4[0], keep[1] = r4[1], keep[2] = r4[2], keep[3] = r4[3];
                        } else {
                            keep[0] = r4[0] < keep[0] ? r4[0] : keep[0];
                            keep[1] = r4[1] < keep[1] ? r4[1] : keep[1];
                            keep[2] = r4[2] > keep[2] ? r4[2] : keep[2];
                            keep[3] = r4[3] > keep[3] ? r4[3] : keep[3];
                        }
                        have = 1;
                    }
                    if (have && top + 4.0f > keep[1] && top - b.h < keep[3] && cx - b.w * 0.5f < keep[2] + 8.0f &&
                        cx + b.w * 0.5f > keep[0] - 8.0f) {
                        const float edge = portUiSafeHalfWidth() - 12.0f;
                        const float rightRoom = edge - (keep[2] + 8.0f), leftRoom = (keep[0] - 8.0f) + edge;
                        const int right = rightRoom >= leftRoom;
                        const float room = right ? rightRoom : leftRoom;
                        if (room >= 160.0f) {
                            if (room < b.w) {
                                const float words = room - 48.0f;
                                b = noticeBox(it, words < 160.0f ? 160.0f : words);
                            }
                            cx = right ? edge - b.w * 0.5f - (room > b.w ? (room - b.w) * 0.5f : 0.0f)
                                       : -edge + b.w * 0.5f + (room > b.w ? (room - b.w) * 0.5f : 0.0f);
                        }
                        /* (no room beside them: the notice stays, drawn as the kit draws, under the pictures) */
                    }
                    if (it->y == 0.0f) {
                        bottomY += b.h + 8.0f + dy;
                    }
                }
                {
                    /* (to a new place by a glide, not a jump: a third of the way each frame) */
                    UiGroup* gm = findGroup(it->group);
                    if (gm != NULL) {
                        if (!gm->noticeTopSet) {
                            gm->noticeTopSet = 1;
                            gm->noticeTop = top;
                            gm->noticeX = cx;
                        } else if (gm->noticeTopFrame != sKitFrames) {
                            gm->noticeTop += (top - gm->noticeTop) * 0.34f;
                            if (fabsf(top - gm->noticeTop) < 0.5f) {
                                gm->noticeTop = top;
                            }
                            gm->noticeX += (cx - gm->noticeX) * 0.34f; /* (across too: beside a battle's ring) */
                            if (fabsf(cx - gm->noticeX) < 0.5f) {
                                gm->noticeX = cx;
                            }
                        }
                        gm->noticeTopFrame = sKitFrames;
                        top = gm->noticeTop;
                        cx = gm->noticeX;
                    }
                }
                if (sCoverBuildCount < MAX_COVERS) {
                    float* c = sCoverBuild[sCoverBuildCount];
                    sCoverIdBuild[sCoverBuildCount++] = it->group;
                    c[0] = cx - b.w * 0.5f;
                    c[1] = top - b.h;
                    c[2] = cx + b.w * 0.5f;
                    c[3] = top;
                }
                drawNotice(it, cx, top, b, age, closing);
                break;
            }
            case KIND_WINDOW: {
                /* its kind; left to the kit, a window with a title tab is a menu's, any other a piece of the HUD:
                 * the battle's label in a battle, the field's counter out of one */
                windowOpenKind(windowKindOf(l, it), it->x, it->y, it->w, it->h, it->rgba, age, closing);
                break;
            }
            case KIND_TEXT: {
                const float a = contentsShow(l, it->group, age, closing);
                if (a > 0.0f) {
                    portUiText(it->x, it->y, it->scale, portUiFade(it->rgba, a), it->flags, it->width, it->text);
                }
                break;
            }
            case KIND_FLAT: {
                const float a = contentsShow(l, it->group, age, closing);
                if (a > 0.0f) {
                    portUiFlat(it->x, it->y, it->w, it->h, portUiFade(it->rgba, a), it->width);
                }
                break;
            }
            case KIND_TAB: {
                const float a = contentsShow(l, it->group, age, closing);
                if (a > 0.0f) {
                    portUiTitleTab(it->x, it->y, it->w, it->text, (unsigned char)(255.0f * a));
                }
                break;
            }
            case KIND_RING: {
                /* (opening and closing with its group as a window does: faded, and grown from 0.85 of its size) */
                const float a = portUiOpenScale(age, closing), k = 0.85f + 0.15f * a;
                if (a > 0.0f) {
                    if (it->icon > 0) {
                        portUiDim((unsigned char)((float)it->icon * a));
                    }
                    portUiRing(it->x, it->y, it->w * k, it->h * k, it->scale, portUiFade(it->rgba, a));
                }
                break;
            }
            case KIND_GRAPH: {
                const float a = contentsShow(l, it->group, age, closing);
                if (a > 0.0f) {
                    portUiGraph(it->x, it->y, it->w, it->h, (const unsigned char*)it->text,
                                (const unsigned char*)it->text + PORT_UI_GRAPH_MAX, it->icon, it->rgba, it->rgba2, a);
                }
                break;
            }
            case KIND_CURSOR:
                if (contentsShow(l, it->group, age, closing) >= 0.5f) {
                    portUiCursor(it->x, it->y);
                }
                break;
            case KIND_PIC: {
                /* (fading as its group opens and closes, as a ring does) */
                const float a = portUiOpenScale(age, closing) * it->scale;
                if (a > 0.0f && sPicDraw != NULL) {
                    sPicDraw(it->icon, it->x, it->y, it->w, it->h, a);
                }
                break;
            }
            case KIND_GLOW: {
                const float a = portUiOpenScale(age, closing);
                if (a > 0.0f && (it->rgba & 0xFFu) != 0) {
                    portKitGlow(it->x, it->y, it->w, it->rgba, a);
                }
                break;
            }
            case KIND_MODEL: {
                const float a = portUiOpenScale(age, closing) * it->scale;
                if (a > 0.01f) {
                    portKitModel(it->icon, it->x, it->y, it->h, a, it->width < 0.0f ? -1 : 1);
                }
                break;
            }
            case KIND_ICON: {
                const float a = contentsShow(l, it->group, age, closing);
                if (a > 0.0f) {
                    portKitIcon(it->x, it->y, it->icon, it->scale, (unsigned char)((float)(unsigned char)it->rgba * a));
                }
                break;
            }
        }
    }
}

static unsigned sOverHudFrame; /* the kit frame a full window last asked to be over the HUD (portUiKitOverHud) */
static int sOverHudSet;

void portUiKitOverHud(void) {
    sOverHudFrame = sKitFrames;
    sOverHudSet = 1;
}

/* (a window that wants the notices over it: the windows are drawn before the kit here, so they always are) */
void portUiTopNoticesOver(void) {
}

void portUiKitDraw(void) {
    sCoverBuildCount = 0;
    drawList(&sGone, 1);
    drawList(&sCur, 0);
    memcpy(sCover, sCoverBuild, sizeof(sCover));
    memcpy(sCoverId, sCoverIdBuild, sizeof(sCoverId));
    sCovers = sCoverBuildCount;
}

void portUiAddPoster(void (*fn)(void)) {
    if (fn != NULL && sPosterCount < MAX_POSTERS) {
        sPosters[sPosterCount++] = fn;
    } else if (fn != NULL) {
        portKitFull("the UI's posters", MAX_POSTERS);
    }
}

/* --- over a held frame ------------------------------------------------------------------------------ */

#define MAX_HELD_POSTERS 8
static void (*sHeldPosters[MAX_HELD_POSTERS])(void);
static int sHeldPosterCount;

void portUiAddHeldPoster(void (*fn)(void)) {
    if (fn != NULL && sHeldPosterCount < MAX_HELD_POSTERS) {
        sHeldPosters[sHeldPosterCount++] = fn;
    } else if (fn != NULL) {
        portKitFull("the UI's held-frame posters", MAX_HELD_POSTERS);
    }
}

int portUiKitHeldPost(void) {
    int i;
    if (sHeldPosterCount == 0) {
        return 0;
    }
    sHeldList.count = 0;
    sInHeld = 1;
    for (i = 0; i < sHeldPosterCount; i++) {
        sHeldPosters[i]();
    }
    sInHeld = 0;
    return sHeldList.count;
}

void portUiKitHeldDraw(void) {
    const int covers = sCoverBuildCount;
    drawList(&sHeldList, 0); /* (its groups aren't the game frame's: standing open, as the held picture is) */
    sCoverBuildCount = covers;
}

/* Notices whose words were made in another language. A notice's text is put into words when it is made, and most
 * makers keep it for the notice's life (a result card, a toast, a run's card): after a change of the menu language
 * it stayed in the old one until it went (the capture judge, A#6's look rows). When the language changes, each
 * notice up then is noted with the language its words are in; posted again with the very same words while another
 * language is on, it closes. A maker that puts its words together each frame posts the new language's and stays. */
#define MAX_STALE 32
static struct {
    unsigned hash;
    int lang;
} sStale[MAX_STALE];
static int sStaleAt;

static unsigned noticeHash(const UiItem* it) {
    unsigned h = it->group * 16777619u;
    const char* t;
    for (t = it->text; *t != '\0'; t++) {
        h = (h ^ (unsigned char)*t) * 16777619u;
    }
    return h == 0 ? 1 : h;
}

static void staleLanguage(const UiList* prev) {
    static int sLang = -1;
    const int lang = portKitLanguage();
    int i, n, k;
    if (sLang >= 0 && lang != sLang) {
        for (i = 0; i < prev->count; i++) {
            if (prev->items[i].kind == KIND_NOTICE) {
                sStale[sStaleAt].hash = noticeHash(&prev->items[i]);
                sStale[sStaleAt].lang = sLang;
                sStaleAt = (sStaleAt + 1) % MAX_STALE;
            }
        }
        printf("[ui-kit] menu language %d -> %d: notices in the old words close\n", sLang, lang);
        fflush(stdout);
    }
    sLang = lang;
    for (i = 0, n = 0; i < sNext.count; i++) {
        int stale = 0;
        if (sNext.items[i].kind == KIND_NOTICE) {
            const unsigned h = noticeHash(&sNext.items[i]);
            for (k = 0; k < MAX_STALE && !stale; k++) {
                stale = sStale[k].hash == h && sStale[k].lang != lang;
            }
        }
        if (!stale) {
            if (n != i) {
                sNext.items[n] = sNext.items[i];
            }
            n++;
        }
    }
    sNext.count = n;
}

void portUiKitFrame(void) {
    int i, n;
    sKitFrames++;
    autosFrame();
    for (i = 0; i < sPosterCount; i++) {
        sPosters[i]();
    }
    for (i = 0; i < sPass.count && sNext.count < MAX_ITEMS; i++) {
        sNext.items[sNext.count++] = sPass.items[i]; /* the last ImGui pass's posts, again */
    }
    {
        static UiList prev; /* (static: too big for the stack) */
        prev = sCur;
        /* closing: groups drawn last time and not posted now keep their last look for the close */
        for (i = 0; i < prev.count; i++) {
            const unsigned id = prev.items[i].group;
            UiGroup* g = findGroup(id);
            if (!listHas(&sNext, id) && g != NULL && !g->closing && sGone.count < MAX_ITEMS) {
                sGone.items[sGone.count++] = prev.items[i];
            }
        }
        for (i = 0; i < prev.count; i++) {
            UiGroup* g = findGroup(prev.items[i].group);
            if (g != NULL && !g->closing && !listHas(&sNext, g->id)) {
                g->closing = 1;
                g->age = 0;
                if (g->sound) {
                    portUiSfx(PORT_UI_SFX_CLOSE);
                }
            }
        }
        sCur = sNext;
        sNext.count = 0;
        staleLanguage(&prev);
        /* new groups open */
        for (i = 0; i < sCur.count; i++) {
            const unsigned id = sCur.items[i].group;
            UiGroup* g = findGroup(id);
            if (g == NULL && sGroupCount < MAX_GROUPS) {
                g = &sGroups[sGroupCount++];
                g->id = id;
                g->age = 0;
                g->closing = 0;
                g->noticeTopSet = 0;
                g->menuBorn = portKitStartMenuUp();
                g->sound = (sCur.items[i].flags & PORT_UI_SOUND) != 0;
                if (g->sound) {
                    portUiSfx(PORT_UI_SFX_OPEN);
                }
            } else if (g != NULL && g->closing) {
                int k, m;
                g->closing = 0; /* back before it finished closing: open again */
                /* (its last look from before is done with: kept, it came up again as the group closed for good) */
                for (k = 0, m = 0; k < sGone.count; k++) {
                    if (sGone.items[k].group != id) {
                        sGone.items[m++] = sGone.items[k];
                    }
                }
                sGone.count = m;
                g->age = 0;
                g->menuBorn = portKitStartMenuUp();
            } else if (g != NULL && g->age == 0 && !g->sound && (sCur.items[i].flags & PORT_UI_SOUND)) {
                g->sound = 1; /* (a later piece of a group opening now asks for the sounds) */
                portUiSfx(PORT_UI_SFX_OPEN);
            }
        }
    }
    /* age; drop the closed */
    for (i = 0, n = 0; i < sGroupCount; i++) {
        UiGroup g = sGroups[i];
        if (g.age < 1000) {
            g.age++;
        }
        if (g.closing && g.age > PORT_UI_OPEN_FRAMES) {
            int k, m;
            for (k = 0, m = 0; k < sGone.count; k++) {
                if (sGone.items[k].group != g.id) {
                    sGone.items[m++] = sGone.items[k];
                }
            }
            sGone.count = m;
            continue;
        }
        sGroups[n++] = g;
    }
    sGroupCount = n;
    if (sCur.count == 0 && sGone.count == 0) {
        sCovers = 0; /* (nothing is drawn now: the last notice's place was kept as covered for good) */
    }
    /* (over the game's HUD while a full window asks for it, portUiKitOverHud) */
    portKitQueue(sCur.count > 0 || sGone.count > 0, sOverHudSet && sKitFrames - sOverHudFrame <= 1u);
}
