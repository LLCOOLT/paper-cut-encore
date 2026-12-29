// What Paper Cut's Settings tab asks of the parts of Paper Cut that this game doesn't have yet, and of its second screen,
// which this game has no use for. Each says that there is nothing.
#include <string.h>

#include "framework/kit.h"
#include "port/clip.h"
#include "port/companion.h"
#include "port/companion_menu.h"
#include "port/menu3.h"
#include "port/mode_leave.h"
#include "port/quick_states.h"
#include "port/remake_toggle.h"
#include "port/restart.h"
#include "port/title_menu.h"
#include "title_menu/title_menu.h"

namespace {

// Whether the byte only continues a letter of UTF-8.
bool IsLetterRest(char c) { return (static_cast<unsigned char>(c) & 0xc0) == 0x80; }

}  // namespace

extern "C" {

// --- The second screen (companion_screen.cpp): there is one menu, which moves to it; no second one ever runs, which this would tell.

int gPortCompanionMenu = 0;

/** The text without its marks and on one line; with `lines`, a new page (<p>) starts a new line. The texts are UTF-8. */
void portCompanionUtf8(const char* game, char* out, int size, int lines) {
    if (out == nullptr || size <= 0) {
        return;
    }
    int length = 0;
    bool isAfterSpace = true;
    for (; game != nullptr && *game != '\0' && length < size - 1; game++) {
        char c = *game;
        if (c == '<') {
            const char* end = strchr(game, '>');
            if (end == nullptr) {
                break;
            }
            const bool isPage = lines != 0 && end - game == 2 && game[1] == 'p';
            game = end;
            if (!isPage || length == 0) {
                continue;
            }
            while (length > 0 && out[length - 1] == ' ') {
                length--;
            }
            out[length++] = '\n';
            isAfterSpace = true;
            continue;
        }
        if (c == '\n' || c == '\t') {
            c = ' ';
        }
        if (static_cast<unsigned char>(c) < 0x20) {
            continue;
        }
        if (c == ' ' && isAfterSpace) {
            continue;
        }
        isAfterSpace = c == ' ';
        out[length++] = c;
    }
    if (game != nullptr && length == size - 1 && IsLetterRest(*game)) {
        // The room ended inside a letter: it goes.
        while (length > 0 && IsLetterRest(out[length - 1])) {
            length--;
        }
        length = length > 0 ? length - 1 : 0;
    }
    while (length > 0 && (out[length - 1] == ' ' || out[length - 1] == '\n')) {
        length--;
    }
    out[length] = '\0';
}

// --- What rows the Settings home and pages have (extern/paper_cut: src/common/pause_rows.inc).

/** Missing: a look to swap the remake's for. This game is the remake. */
int portRemakeLookAvailable(void) { return 0; }
int portRemakeLookRequest(void) { return 0; }
/** The pause menu has no Modes tab of its own, so the Settings home has the key to the Modes pages. */
int portMenu3ModesTabShown(void) { return 0; }
/** Over the title there is no file: what works on one is grey, but the modes begin on a file of their own (features/title_menu). */
int portTitleScope(void) {
    return pce::features::IsInGame() ? PORT_TITLE_NONE : pce::title_menu::IsModesPageUp() ? PORT_TITLE_TEMP_FILE : PORT_TITLE_NO_FILE;
}
int portTitleModesOverTitle(void) { return pce::title_menu::IsModesPageUp() ? 1 : 0; }
/** Missing: console-accurate mode. No row is locked by it. */

}  // extern "C"
