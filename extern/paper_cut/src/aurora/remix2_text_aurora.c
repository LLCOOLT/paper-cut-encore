/* Remix v2's words (core/include/port/remix2.h): the area card's text and the "What's remixed" page's lines. The names
 * in them are the game's own (port/remix_game.h). */
#include "port/remix2.h"
#include "port/remix_game.h"
#include "port/pause_forms.h"
#include "port/ui_kit.h"

#include <stdio.h>
#include <string.h>

/* the card's text for area (game encoding: its title's line, then the note), 0 when it has nothing to say;
 * page: the page's line (the chapter before it, the traits' sentence once at the page's end instead) */
int portRemix2CardText(const char* area, char* out, size_t size, int page) {
    const int fights = portRemix2Fights(), traits = portRemix2Traits();
    const char* note = portRemix2AreaNote(area);
    const int glitz = strcmp(area, "tou") == 0;
    char title[96], body[400], what[300], names[200];
    if (note == NULL) {
        return 0;
    }
    what[0] = '\0';
    if (fights == PORT_RX_FIGHTS_REMIXED && !glitz) {
        snprintf(what, sizeof(what), "%s", portUiGameText(note));
    } else if ((fights == PORT_RX_FIGHTS_MASTER || fights == PORT_RX_FIGHTS_CUSTOM) && !glitz) {
        snprintf(what, sizeof(what), "%s", portUiGameText("Bigger groups of the area's own foes."));
    }
    if (what[0] != '\0') {
        const size_t n = strlen(what);
        portRemix2GameFoes(area, names, sizeof(names));
        if (names[0] != '\0') {
            snprintf(what + n, sizeof(what) - n, " %s", names);
        }
    }
    if (page) {
        char chapter[64];
        const int c = portRemix2AreaChapter(area);
        if (what[0] == '\0') {
            return 0;
        }
        if (c <= 0) {
            snprintf(chapter, sizeof(chapter), "%s", portUiGameText("Prologue"));
        } else {
            snprintf(chapter, sizeof(chapter), portUiGameText("Chapter %d"), c);
        }
        snprintf(out, size, "%s: %s", chapter, what);
        return 1;
    }
    if (traits) {
        snprintf(body, sizeof(body), "%s%s%s", what, what[0] != '\0' ? " " : "", portUiGameText(PORT_RX_TRAITS_NOTE));
    } else if (what[0] != '\0') {
        snprintf(body, sizeof(body), "%s", what);
    } else {
        return 0;
    }
    snprintf(title, sizeof(title), "%s", portUiGameText(fights == PORT_RX_FIGHTS_MASTER ? "Master Quest" : "Remix"));
    snprintf(out, size, "%s\n%s", title, body);
    return 1;
}

/* --- the "What's remixed" page (core/settings/features/remix2.cpp) ------------------------------------------ */

#define INFO_COLS 46

/* text (game encoding) wrapped into out's lines from at; the next line */
static int wrapInto(const char* text, char (*out)[96], int at, int max) {
    char wrapped[1024];
    const char* p = wrapped;
    portPauseWrapCols(text, wrapped, sizeof(wrapped), INFO_COLS);
    while (at < max) {
        const char* end = strchr(p, '\n');
        const size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        snprintf(out[at++], 96, "%.*s", (int)(len < 95 ? len : 95), p);
        if (end == NULL) {
            break;
        }
        p = end + 1;
    }
    return at;
}

static int partLine(char (*out)[96], int at, int max, const char* label, const char* value) {
    char line[200];
    char l[96];
    snprintf(l, sizeof(l), "%s", portUiGameText(label));
    snprintf(line, sizeof(line), "%s: %s", l, portUiGameText(value));
    return at < max ? wrapInto(line, out, at, max) : at;
}

int portRemix2InfoLines(char (*out)[96], int max) {
    static const char* const kFights[] = {"As the game", "Remixed", "Master Quest", "Your Master Quest set"};
    static const char* const kBosses[] = {"As the game", "Remixed", "Remixed (hard)"};
    char code[16], line[400], l[96];
    int items[4], at = 0, i;
    const int fights = portRemix2Fights(), traits = portRemix2Traits();
    if (max < 4) {
        return 0;
    }
    portRemix2Code(code, sizeof(code));
    snprintf(l, sizeof(l), "%s", portUiGameText("Remix code"));
    snprintf(out[at++], 96, "%s: %s", l, code);
    /* the seed check: the game's own item names, in the release's own language */
    portRemix2CheckAt(items);
    snprintf(line, sizeof(line), "%s ", portUiGameText("Seed check:"));
    for (i = 0; i < 4; i++) {
        const char* name = portRemix2GameItemName(items[i]);
        const size_t n = strlen(line);
        snprintf(line + n, sizeof(line) - n, "%s%s", name != NULL ? name : "?", i < 3 ? ", " : "");
    }
    at = wrapInto(line, out, at, max);
    if (at < max) {
        out[at++][0] = '\0';
    }
    at = partLine(out, at, max, "Remix", portRemix2PresetName(portRemix2Preset()));
    at = partLine(out, at, max, "Remix: fights", kFights[fights & 3]);
    at = partLine(out, at, max, "Remix: area traits", traits ? "On" : "Off");
    at = partLine(out, at, max, "Remix: bosses", kBosses[portRemix2Bosses() > 2 ? 2 : portRemix2Bosses()]);
    at = partLine(out, at, max, "Remix: badge draft", portRemix2Draft() ? "On" : "Off");
    if (at < max) {
        out[at++][0] = '\0';
    }
    for (i = 0; i < portRemix2AreaCount() && at < max; i++) {
        char text[512];
        if (portRemix2CardText(portRemix2AreaAt(i), text, sizeof(text), 1)) {
            at = wrapInto(text, out, at, max);
        }
    }
    if (traits && at < max) {
        at = wrapInto(portUiGameText(PORT_RX_TRAITS_NOTE), out, at, max);
    }
    if (fights == PORT_RX_FIGHTS_GAME && at < max) {
        at = wrapInto(portUiGameText("The story's fights are as the game has them."), out, at, max);
    }
    return at;
}
