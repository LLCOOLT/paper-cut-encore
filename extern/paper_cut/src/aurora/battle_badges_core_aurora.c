/* Badges in battle (core/include/port/battle_aids.h): Tactics' Badges, the list of the badges worn with what each
 * does, and on "Change them" every badge Mario has, put on or taken off as on the Start menu; leaving with a change
 * made uses the turn. The list is the kit's window (port/ui_kit.h) over the battle, read by the battle's own buttons
 * (the stick or the D-pad, A, B), the mouse and a finger. What it asks of the game: port/battle_badges_game.h. */
#include "port/battle_aids.h"
#include "port/battle_badges_game.h"
#include "port/calm.h"
#include "port/discover.h"
#include "port/replay.h"
#include "port/speech.h"
#include "port/ui_kit.h"

#include <stdio.h>
#include <string.h>

/* the window's layout (2D units, y up): its title tab under all the status bar's rows (Star Power's too: the tab
   stood across its gauge); head, rows, what the cursor's badge does, the buttons' line, Done. Its width keeps inside
   the screen's safe area, and the box of what the badge does grows to hold the text whole (the Start menu's long
   descriptions, other languages' longer words), the foot moving down with it */
#define ROWS 4           /* rows shown at once */
#define ROW_H 28.0f
#define WIN_W_MAX 470.0f
static float sWinW = WIN_W_MAX;  /* (each draw: the safe area's width less a margin, at most WIN_W_MAX) */
static float sWinTop = 112.0f;   /* (each draw: under the status bar's rows, portUiTopClear) */
static float sDescH = 40.0f;     /* (each draw: the description's lines) */
static float sDescScale = 0.6f;
#define WIN_W sWinW
#define WIN_TOP sWinTop
#define LIST_TOP (WIN_TOP - 50.0f) /* the first row's top */
#define DESC_TOP (LIST_TOP - ROW_H * ROWS - 6.0f)
#define DESC_H sDescH
#define DESC_PAD 6.0f /* (the text's room inside the description's box, top and bottom) */
#define HINT_TOP (DESC_TOP - DESC_H - 6.0f)
#define FOOT_H (6.0f + 22.0f + 26.0f + 12.0f) /* under the description: the gap, the hint's line, Done, the margin */
#define WIN_H (50.0f + ROW_H * ROWS + 6.0f + DESC_H + FOOT_H)
enum { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT }; /* (portBadgesGameDir) */
#define OPEN_WAIT_FRAMES 3 /* (the press that opened it isn't taken as the list's) */

static struct {
    int up;         /* the list is up */
    int change;     /* every badge listed, A puts on and takes off */
    int rows[PORT_BADGES_PLACES]; /* the places of Mario's badges, worn first */
    int count;
    int cursor;
    int top;        /* the first row shown */
    unsigned char worn[PORT_BADGES_PLACES]; /* what was worn as it opened */
    unsigned frames;
    unsigned cantAt; /* a press refused (not enough BP): the BP line flashes */
    PortUiOpen ui;
} s;

int portBattleBadgesUp(void) {
    return s.up;
}

/* the order the Start menu's list keeps (its type order), worn ones first */
static int rowBefore(int a, int b) {
    PortBattleBadge ba, bb;
    if (!portBadgesGameAt(a, &ba) || !portBadgesGameAt(b, &bb)) {
        return a < b;
    }
    if (ba.worn != bb.worn) {
        return ba.worn > bb.worn;
    }
    if (ba.order != bb.order) {
        return ba.order < bb.order;
    }
    return a < b;
}

void portBattleBadgesOpen(void) {
    int i, j, left, most;
    s.change = portBadgesGameMayChange();
    s.count = 0;
    for (i = 0; i < PORT_BADGES_PLACES; i++) {
        PortBattleBadge badge;
        const int there = portBadgesGameAt(i, &badge);
        s.worn[i] = there && badge.worn;
        if (there && (s.change || badge.worn)) {
            s.rows[s.count++] = i;
        }
    }
    for (i = 1; i < s.count; i++) { /* (an insertion sort: two hundred at most) */
        const int v = s.rows[i];
        for (j = i; j > 0 && rowBefore(v, s.rows[j - 1]); j--) {
            s.rows[j] = s.rows[j - 1];
        }
        s.rows[j] = v;
    }
    s.cursor = 0;
    s.top = 0;
    s.frames = 0;
    s.cantAt = 0;
    s.up = 1;
    s.ui.sound = 1;
    portUiOpenStart(&s.ui, 1);
    printf("[badges] open: %d %s, %s\n", s.count, s.change ? "badges Mario has" : "badges worn",
           s.change ? "change them" : "see them");
    left = portBadgesGameBp(&most);
    printf("[badges] BP left: %d of %d\n", left, most);
    fflush(stdout);
    portDiscoverUsed("battle_badges");
}

static int changedSinceOpen(void) {
    int i;
    for (i = 0; i < PORT_BADGES_PLACES; i++) {
        PortBattleBadge badge;
        if ((portBadgesGameAt(i, &badge) && badge.worn) != s.worn[i]) {
            return 1;
        }
    }
    return 0;
}

/* a put on or a take off on the cursor's row */
static void toggle(void) {
    const int place = s.rows[s.cursor];
    PortBattleBadge badge;
    int left, most;
    if (!portBadgesGameAt(place, &badge)) {
        return;
    }
    left = portBadgesGameBp(&most);
    if (badge.worn) {
        portBadgesGameWear(place, 0);
        left = portBadgesGameBp(&most);
        portUiSfx(PORT_UI_SFX_OK);
        printf("[badges] take off: %s (BP %d/%d)\n", badge.name, left, most);
    } else if (badge.bp > left || !portBadgesGameWear(place, 1)) {
        portUiSfx(PORT_UI_SFX_CANT);
        s.cantAt = portBadgesGameFrames() | 1u;
        printf("[badges] can't wear: %s (BP %d, costs %d)\n", badge.name, left, badge.bp);
    } else {
        left = portBadgesGameBp(&most);
        portUiSfx(PORT_UI_SFX_OK);
        printf("[badges] wear: %s (BP %d/%d)\n", badge.name, left, most);
    }
    fflush(stdout);
}

static void moveTo(int row) {
    if (row < 0 || row >= s.count || row == s.cursor) {
        return;
    }
    s.cursor = row;
    if (s.cursor < s.top) {
        s.top = s.cursor;
    } else if (s.cursor >= s.top + ROWS) {
        s.top = s.cursor - ROWS + 1;
    }
    portUiSfx(PORT_UI_SFX_MOVE);
}

/* the window's left and the keys' boxes along its foot (2D units, y up): Done, and the page arrows */
static float winLeft(void) {
    return -WIN_W * 0.5f;
}
#define KEY_W 120.0f
#define KEY_H 26.0f
#define KEY_Y (HINT_TOP - 22.0f) /* the foot's key's top (Done) */
#define ARROW_W 44.0f

static int inBox(float gx, float gy, float x, float y, float w, float h) {
    return gx >= x && gx <= x + w && gy <= y && gy >= y - h;
}

static void closeList(int changed) {
    s.up = 0;
    portUiSfx(PORT_UI_SFX_CLOSE);
    printf("[badges] close: %s\n", changed ? "a change made, the turn used" : "nothing changed");
    fflush(stdout);
}

int portBattleBadgesMain(void) {
    float rowY[ROWS];
    float gx = 0.0f, gy = 0.0f;
    int point = 0, confirm = 0, i, n, picked;
    if (!s.up) {
        return 1;
    }
    s.frames++;
    if (s.frames <= OPEN_WAIT_FRAMES) {
        return 0;
    }
    /* the mouse and a finger (none in a replay: a pointer isn't recorded) */
    if (!portReplayActive()) {
        point = portBadgesGamePoint(&gx, &gy);
        n = s.count - s.top < ROWS ? s.count - s.top : ROWS;
        for (i = 0; i < n; i++) {
            rowY[i] = LIST_TOP - ROW_H * ((float)i + 0.5f);
        }
        if (n > 0) {
            picked = portBadgesGamePickRow(n, rowY, winLeft() + 8.0f, winLeft() + WIN_W - ARROW_W - 8.0f, LIST_TOP - ROW_H * n,
                                     LIST_TOP, s.cursor - s.top, &confirm);
            if (picked >= 0 && s.top + picked != s.cursor) {
                moveTo(s.top + picked);
            }
            if (confirm && s.change) {
                toggle();
            }
        }
        if (point == 1) {
            const float ax = winLeft() + WIN_W - ARROW_W - 4.0f;
            if (inBox(gx, gy, -KEY_W * 0.5f, KEY_Y, KEY_W, KEY_H)) { /* Done */
                const int changed = s.change && changedSinceOpen();
                if (changed) {
                    portBadgesGameApply();
                }
                closeList(changed);
                return changed ? 2 : 1;
            }
            if (inBox(gx, gy, ax, LIST_TOP, ARROW_W, ROW_H * 2.0f) && s.top > 0) { /* a page up */
                s.top = s.top > ROWS ? s.top - ROWS : 0;
                s.cursor = s.top;
                portUiSfx(PORT_UI_SFX_MOVE);
            } else if (inBox(gx, gy, ax, LIST_TOP - ROW_H * (ROWS - 2), ARROW_W, ROW_H * 2.0f) &&
                       s.top + ROWS < s.count) { /* a page down */
                s.top += ROWS;
                if (s.top > s.count - ROWS) {
                    s.top = s.count - ROWS;
                }
                s.cursor = s.top;
                portUiSfx(PORT_UI_SFX_MOVE);
            }
        }
    }
    if (portBadgesGameDir(DIR_DOWN, 1)) {
        if (s.cursor < s.count - 1) {
            moveTo(s.cursor + 1);
        } else if (portBadgesGameDir(DIR_DOWN, 0)) {
            moveTo(0);
        }
    } else if (portBadgesGameDir(DIR_UP, 1)) {
        if (s.cursor > 0) {
            moveTo(s.cursor - 1);
        } else if (portBadgesGameDir(DIR_UP, 0)) {
            moveTo(s.count - 1);
        }
    } else if (portBadgesGameDir(DIR_RIGHT, 1)) { /* a page on (a finger's swipe too: portMenuSwipe) */
        moveTo(s.cursor + ROWS < s.count ? s.cursor + ROWS : s.count - 1);
    } else if (portBadgesGameDir(DIR_LEFT, 1)) {
        moveTo(s.cursor - ROWS > 0 ? s.cursor - ROWS : 0);
    }
    if (portBadgesGameA() && s.count > 0) {
        if (s.change) {
            toggle();
        } else {
            portUiSfx(PORT_UI_SFX_CANT); /* (see them: nothing to choose) */
        }
    } else if (portBadgesGameB()) {
        const int changed = s.change && changedSinceOpen();
        if (changed) {
            portBadgesGameApply();
        }
        closeList(changed);
        return changed ? 2 : 1;
    }
    return 0;
}

/* --- the window -------------------------------------------------------------------------------------------- */

static float sAlpha;

static unsigned fade(unsigned rgba) {
    return portUiFade(rgba, sAlpha);
}

/* what the cursor's badge does, the Start menu's words for it (its short line when it has none), its line breaks
   (made for the Start menu's narrow box) taken out so it fills this box's width */
static const char* descText(void) {
    static char sText[512];
    const char* q;
    size_t n = 0;
    if (s.count <= 0 || (q = portBadgesGameAbout(s.rows[s.cursor])) == NULL) {
        return NULL;
    }
    for (; *q != '\0' && n + 1 < sizeof(sText); q++) {
        const char c = *q == '\n' ? ' ' : *q;
        if (c == ' ' && (n == 0 || sText[n - 1] == ' ')) {
            continue; /* (a break after a space, or a space after a break: one space) */
        }
        sText[n++] = c;
    }
    sText[n] = '\0';
    return sText;
}

/* the description's box sized to its text: the text's lines at 0.6, at the smallest text's 0.5 when that would push
   the window's foot past the screen's safe bottom; the box never less than two lines' room */
static void descLayout(void) {
    const char* text = descText();
    const float width = WIN_W - 56.0f;
    const float fixed = 50.0f + ROW_H * ROWS + 6.0f + FOOT_H;
    const float room = WIN_TOP - fixed - (portUiSafeBottom() + 8.0f); /* (the most the box may take) */
    float scale = 0.6f, h;
    int lines = text != NULL ? portUiTextLines(scale, width, text) : 1;
    h = 24.0f * scale * (float)lines + 2.0f * DESC_PAD;
    if (h > room && text != NULL) {
        scale = PORT_UI_TEXT_MIN;
        lines = portUiTextLines(scale, width, text);
        h = 24.0f * scale * (float)lines + 2.0f * DESC_PAD;
    }
    if (h < 40.0f) {
        h = 40.0f;
    }
    sDescScale = scale;
    sDescH = h < room || room < 40.0f ? h : room;
}

void portBattleBadgesDraw(void) {
    const float x0 = winLeft();
    char line[160];
    float a;
    int i, left, most;
    {
        const float clear = portUiTopClear(8.0f) - 16.0f; /* (the tab stands 14 over the window) */
        const float wide = 2.0f * portUiSafeHalfWidth() - 16.0f;
        sWinTop = clear < 112.0f ? clear : 112.0f;
        sWinW = wide < WIN_W_MAX ? wide : WIN_W_MAX;
    }
    descLayout();
    left = portBadgesGameBp(&most);
    a = portUiDialogFade(&s.ui, s.up, x0, WIN_TOP, WIN_W, WIN_H, 0x60);
    sAlpha = a;
    if (a <= 0.0f) {
        return;
    }
    portUiTitleTab(0.0f, WIN_TOP + 14.0f, 180.0f, portUiGameText("Badges"), (unsigned char)(255.0f * a));
    /* the head: what the list holds, and BP (flashing red a moment after a badge that costs too much) */
    portUiText(x0 + 20.0f, WIN_TOP - 20.0f, 0.65f, fade(PORT_UI_HEAD), PORT_UI_LEFT | PORT_UI_SQUEEZE,
               WIN_W * 0.55f - 28.0f, portUiGameText(s.change ? "Every badge Mario has" : "The badges worn"));
    /* (never under 0 on screen: only a save or a test's badges worn past the most can leave it there) */
    snprintf(line, sizeof(line), "%s",
             portUiGameFormat("BP left: %d of %d", left > 0 ? left : 0, most));
    portUiText(x0 + WIN_W - 20.0f, WIN_TOP - 20.0f, 0.65f,
               fade(s.cantAt != 0 && portBadgesGameFrames() - s.cantAt < 40u ? PORT_UI_RED : PORT_UI_HEAD),
               PORT_UI_RIGHT | PORT_UI_SQUEEZE, WIN_W * 0.45f - 28.0f, line);
    if (s.count == 0) {
        portUiText(0.0f, LIST_TOP - 40.0f, 0.75f, fade(PORT_UI_DIM), PORT_UI_CENTRE, WIN_W - 40.0f,
                   portUiGameText(s.change ? "Mario has no badges yet." : "No badges are worn."));
    }
    for (i = 0; i < ROWS && s.top + i < s.count; i++) {
        const float y = LIST_TOP - ROW_H * (float)i;
        PortBattleBadge badge;
        int worn;
        if (!portBadgesGameAt(s.rows[s.top + i], &badge)) {
            continue;
        }
        worn = badge.worn;
        if (s.change && worn) { /* (worn: the row on the chosen cream, its BP in ink) */
            portUiFlat(x0 + 34.0f, y - 2.0f, WIN_W - ARROW_W - 48.0f, ROW_H - 4.0f, fade(0xFFF0C0FFu), 6.0f);
        }
        portBadgesGameIcon(x0 + 52.0f, y - ROW_H * 0.5f - 10.0f, badge.icon, 0.62f, (unsigned char)(255.0f * a));
        /* (the name up to the "Worn" tag's place, the tag up to the BP's: none over another) */
        portUiText(x0 + 74.0f, y - 4.0f, 0.7f, fade(!s.change || worn ? PORT_UI_INK : PORT_UI_DIM),
                   PORT_UI_LEFT | PORT_UI_SQUEEZE, WIN_W - ARROW_W - 218.0f, badge.name);
        if (s.change && worn) { /* (a "Worn" tag beside the BP, as plain to read as the cream) */
            const float tagX = x0 + WIN_W - ARROW_W - 136.0f;
            portUiFlat(tagX, y - 5.0f, 62.0f, ROW_H - 10.0f, fade(PORT_UI_BLUE), 6.0f);
            portUiText(tagX + 31.0f, y - 6.0f, 0.55f, fade(PORT_UI_WHITE), PORT_UI_CENTRE | PORT_UI_SQUEEZE, 56.0f,
                       portUiGameText("Worn"));
        }
        snprintf(line, sizeof(line), "%s", portUiGameFormat("%d BP", badge.bp));
        portUiText(x0 + WIN_W - ARROW_W - 20.0f, y - 4.0f, 0.65f, fade(!s.change || worn ? PORT_UI_INK : PORT_UI_DIM),
                   PORT_UI_RIGHT | PORT_UI_SQUEEZE, 50.0f, line);
        if (s.top + i == s.cursor) {
            portBadgesGameCursor(x0 + 34.0f, y - ROW_H * 0.5f);
        }
    }
    /* the page arrows (the game's list arrows' places, a click or a tap pages) */
    if (portCalm() || (portBadgesGameFrames() & 31u) < 20u) { /* (blinking, as winmgr.c's lists' arrows) */
        if (s.top > 0) {
            portBadgesGameArrow(x0 + WIN_W - ARROW_W * 0.5f - 4.0f, LIST_TOP - ROW_H * 0.6f, 0, 0.8f, (unsigned char)(255.0f * a));
        }
        if (s.top + ROWS < s.count) {
            portBadgesGameArrow(x0 + WIN_W - ARROW_W * 0.5f - 4.0f, LIST_TOP - ROW_H * ((float)ROWS - 0.4f), 1, 0.8f,
                                (unsigned char)(255.0f * a));
        }
    }
    /* what the cursor's badge does */
    if (s.count > 0) {
        const char* text = descText();
        portUiFlat(x0 + 16.0f, DESC_TOP, WIN_W - 32.0f, DESC_H, fade(0xF0F0F0FFu), 8.0f);
        if (text != NULL) {
            portUiText(x0 + 28.0f, DESC_TOP - DESC_PAD, sDescScale, fade(PORT_UI_INK), PORT_UI_LEFT, WIN_W - 56.0f,
                       text);
        }
    }
    /* the foot: the list's purpose or its A, and the way out on its key (a click or a tap), the game's B as its
       picture there (said once: never a "{B} Back" line over a "Back" key) */
    portUiText(0.0f, HINT_TOP, 0.6f, fade(PORT_UI_GOLD), PORT_UI_CENTRE | PORT_UI_SQUEEZE, WIN_W - 60.0f,
               portUiGameText(s.change ? "{A} Wear or take off. A change uses Mario's turn." : "What each badge does"));
    portUiKey(-KEY_W * 0.5f, KEY_Y, KEY_W, KEY_H, 0, (unsigned char)(255.0f * a));
    portUiText(0.0f, KEY_Y - 4.0f, 0.65f, fade(PORT_UI_INK), PORT_UI_CENTRE | PORT_UI_SQUEEZE, KEY_W - 12.0f,
               portUiGameText(s.change && changedSinceOpen() ? "{B} Done" : "{B} Back"));
}

/* each game frame: the list closed when its menu went, and its row read aloud */
int portBattleBadgesStep(void) {
    static char sSaid[400];
    PortBattleBadge badge;
    if (!s.up && !s.ui.live && !s.ui.closing) {
        sSaid[0] = 0;
        return 0;
    }
    if (s.up && !portBadgesGameMenuUp()) {
        s.up = 0; /* (the battle or its menu went: a retry, the fight's end) */
    }
    if (s.up && s.count > 0 && portBadgesGameAt(s.rows[s.cursor], &badge)) {
        const char* text = descText();
        char line[400];
        snprintf(line, sizeof(line), "%s, %d BP%s. %s", badge.name, badge.bp, s.change && badge.worn ? ", worn" : "",
                 text != NULL ? text : "");
        if (strcmp(line, sSaid) != 0) {
            snprintf(sSaid, sizeof(sSaid), "%s", line);
            portSpeechMenu(line);
        }
    }
    return 1;
}
