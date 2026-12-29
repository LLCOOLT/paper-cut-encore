#pragma once
// Pages of the game's own menus that aren't lists: its letter with a picture, its art gallery, its open book, its map. A page is a
// Sheet: its layouts slide in on the menu's own window (Wdw_Common) over the darkened picture, and it gets the controller, the
// keys, the mouse and the fingers while it is on top. It may lie over a list (game_ui.h), and a list may open over it.
//
//   game_ui::OpenSheet(std::make_unique<MySheet>());
//
// All of it is for the main thread.

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "game_ui.h"

namespace pce {
namespace game_ui {

// ---------------------------------------------------------------------------------------------------------------------
// Pictures of the player's disk on the game's layouts
// ---------------------------------------------------------------------------------------------------------------------

/** One picture file (.png), read on a thread of its own and then given to the graphics card. */
class Picture {
public:
    enum State { STATE_LOADING, STATE_READY, STATE_FAILED };

    ~Picture();
    /** Whether it can be shown yet. */
    State getState();
    /** Its size in the file; 0 until it is ready. */
    int getWidth() const;
    int getHeight() const;
    /**
     * Shows it in the place of the texture `texture` of the layout, or of the one on its part `part` (null: its own). The picture has to
     * live on for as long as the layout shows it. False: it isn't ready, or there is no such texture. Bones of the layout have the
     * size (ui::Layer::findLocator, m_Scale): nothing is stretched here.
     */
    bool put(ui::Layer& layer, const char* part, const char* texture);

private:
    friend std::shared_ptr<Picture> LoadPicture(const std::string&, int, bool);
    friend void DropPictures();
    struct Work;
    struct Card;
    Picture() = default;
    std::shared_ptr<Work> m_Work;
    std::unique_ptr<Card> m_Card;
    State m_State = STATE_LOADING;
};

/**
 * Begins to read a picture; the path is UTF-8. It is made smaller to fit `most` places each way, with `isSquare` cut to the square
 * in its middle (the gallery's small pictures). The same one again is the same object while somebody has it.
 */
std::shared_ptr<Picture> LoadPicture(const std::string& path, int most, bool isSquare = false);

// ---------------------------------------------------------------------------------------------------------------------
// Sheets
// ---------------------------------------------------------------------------------------------------------------------

/** The controller, as bits of `pressed` and `held`; directions repeat. */
enum SheetKey : u32 {
    SHEET_UP = 1, SHEET_DOWN = 2, SHEET_LEFT = 4, SHEET_RIGHT = 8, SHEET_A = 16, SHEET_B = 32, SHEET_X = 64, SHEET_Y = 128,
    SHEET_L = 256, SHEET_R = 512
};
struct SheetInput {
    u32 pressed = 0;
    f32 stickX = 0.0f, stickY = 0.0f;  // the left one or the cross, -1 to 1
    f32 step = 100.0f;                 // (how far a finger goes for one of pointer.rows)
    Pointer pointer;                   // its places are the scene's, as the layouts'
};

class Sheet {
public:
    virtual ~Sheet() = default;
    /** Adds the layouts. Those of `window` slide in and out with it: attach them to it. False: it can't be shown. */
    virtual bool load(Layouts* layouts, ui::Layer* window) = 0;
    /** All are built and hidden: show what is to be seen. The sheet's own depth is 0 to 45 on the window. */
    virtual void open() = 0;
    /** One frame of the controls, only while it is on top and stands. CloseSheet() ends it. */
    virtual void work(const SheetInput& input) = 0;
    /** Every frame; its attached layers are updated by the window. `z`: the window's place, for layers that aren't attached. */
    virtual void draw(f32 z) = 0;
    /** Whether it can come at any moment, in the middle of a scene too, and not only once Mario can walk. */
    virtual bool isForAnyMoment() const { return false; }
    /** It has gone out and its layouts are about to be released. */
    virtual void closed() {}
};

/** One at a time: an open one is closed at once. On the field it waits until Mario can walk, and Mario waits for it then. */
void OpenSheet(std::unique_ptr<Sheet> sheet);
void CloseSheet();
bool IsSheetOpen();

// ---------------------------------------------------------------------------------------------------------------------
// Ready ones
// ---------------------------------------------------------------------------------------------------------------------

struct PictureItem {
    std::string path;
    std::u16string title, note;  // the note is short: a date
};
/** Pictures as letters of the mailbox: the title above, the note beside it. A shows one as large as the screen. */
void OpenPictures(const std::vector<PictureItem>& items, size_t at);

/** Pictures as the art gallery shows its own: small ones in frames, A shows one as large as the screen, Y closer. */
struct Gallery {
    std::u16string title;
    std::vector<PictureItem> items;
    std::u16string empty;            // what is said when there is none
    std::u16string xName = {};       // X does something with the picture: what, for the line of the keys
    std::function<void(const std::string& path)> onX = nullptr;
};
/** With more than one, L and R turn from one to the next. */
void OpenGalleries(const std::vector<Gallery>& galleries, size_t at = 0);

/** One line of a book: a name, and its value at the page's right edge. */
struct BookLine {
    std::u16string text;
    std::u16string value = {};
};
struct BookPart {
    std::u16string title;          // begins a page
    std::vector<BookLine> lines;   // broken where they are too long; as many pages as they need
};
struct Book {
    std::u16string name;
    std::vector<BookPart> parts;
};
/** Something to read as Luigi's books are. With more than one, L and R turn from one to the next. */
void OpenBooks(const std::vector<Book>& books, size_t at = 0);

// ---------------------------------------------------------------------------------------------------------------------
// For the framework of the kit (list_page.cpp, sheet.cpp)
// ---------------------------------------------------------------------------------------------------------------------

/** Has Mario wait while a page or a sheet is open; false while he can't yet. */
bool TakeField();
/** A sheet is there and the list, if one is open too, is under it. */
bool IsSheetOnTop();
/** The list's window is there, or its layouts are being loaded. */
bool IsListShown();
/** The place of the pages over what is up: over the Start menu, and over the other one of the two. */
f32 GetPageDepth(bool isOverOther);
/** Gives back what the graphics card doesn't draw with any more. */
void DropPictures();

}  // namespace game_ui
}  // namespace pce
