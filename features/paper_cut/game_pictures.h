#pragma once
// The game's own window frame, letters, button pictures and icons for Paper Cut's code, read from the player's copy
// while the game runs. The drawing itself is Paper Cut's (settings/features/game_look.cpp).
#include "game_look_source.h"
#include "hd/hd_core.h"
#include "types.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace pce {
namespace hud {
struct Point;
}

namespace paper_cut {

// The icons that Paper Cut asks for by name have these numbers here: far above those of the GameCube game's icons, which
// this game doesn't have.
const int ICON_BUTTONS = 0x4000;   // + twice the button's place in the list, + 1 while it is held
const int ICON_HUD = 0x4100;       // + PORT_UI_HUD_*
const int ICON_PARTNERS = 0x4200;  // + the partner's number in Paper Cut, 1 to 7
const int ICON_FRIENDS = 0x4240;   // + the number of a friend from a linked game or of Luigi's (port/members.h)
const int ICON_HAND = 0x4300;      // the menus' hand, pointing right

/** The icon of a button of the GameCube's controller (PAD_BUTTON_*, and the stick's directions), -1 for another. */
int GetButtonIcon(int button, bool isHeld);

/** The picture of a button as a letter in a line: "A", "START"; false when there is none, or not yet. */
bool GetButtonLetter(const char* name, size_t length, gamelook::Glyph* letter);

/** Where the parts of a layout ("menu/Map_World") are, by their names, y up, before its animations. False when it can't be read. */
bool GetLayoutPlaces(const char* layout, std::map<std::string, hud::Point>* places);

/** The window of the menu's explanations as it is in the game's file (hud/hud.cpp draws it), null until it has been read. */
const hd::Image* GetWindowPicture();
/** How far the paper of that picture is from its edges, where its shadow lies, and how large its round corners are. */
const int WINDOW_MARGIN = 30, WINDOW_MARGIN_BELOW = 20, WINDOW_CORNER = 40;

/**
 * A picture of the game, straight alpha, made smaller until it is less than twice as large as `size`: an icon by its own name
 * ("ICON_ID_BATTLE_GUARD") or by an item's ("ITEM_KEY_SUN_STONE"), or a layout's by its file and its name ("tutorial/Tutorial_Arrow/Arrow_Down"),
 * or with a slash before it one of any model ("/character/pera/GESK/Body.001"). The icons' other files go the same way ("icon/monosiri/12");
 * they are read beside the game, so their pictures come some frames later.
 * After it, if wanted, "@x,y,width,height": only that part; "#rrggbb": its strong colours become this one. Null when there is none, or not
 * yet. The pictures are kept.
 */
std::shared_ptr<const std::vector<uint8_t>> GetIconByName(const char* name, int size, int* width, int* height);

/** Some pictures of one file, named as for GetIconByName, in their full size. False unless all are there. Any thread may ask. */
bool ReadPictures(const char* file, const std::vector<std::string>& names, std::vector<hd::Image>* images);

/** The picture of one of the icons with a number (ICON_*). False: there is none, or not yet. On the main thread. */
bool ReadIcon(int id, hd::Image* image);

/** The game's own picture of a button, how much of each pixel it covers: a character of the console's font (0xe0e0: A). */
bool GetButtonCoverage(char32_t code, std::vector<uint8_t>* coverage, int* width, int* height);

}  // namespace paper_cut
}  // namespace pce
