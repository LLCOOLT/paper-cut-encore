#pragma once
// The game's own menus for the pages of the features: its layouts, buttons, hand, help window, scroll bar and lists, moved
// and filled by us. Nothing here draws a shape: every part is a layout of the game, in the game's own 2D scene, so it moves
// with the game's animations and lies under its fades. The Settings tab (paper_cut/settings_tab.cpp) showed the way.
//
// A page with rows is one call:
//
//   game_ui::ListPage page;
//   page.title = [] { return features::GetText("MY_TITLE"); };
//   page.rows = [] { return std::vector<game_ui::ListRow>{{u"Name", u"value", u"What it does.", [] { Choose(); }}}; };
//   game_ui::OpenList(page);
//
// Places are those of the game's 2D scenes: from the middle of a 1920 by 1080 picture, y up. All of it is for the main thread.

#include <functional>
#include <string>
#include <vector>

#include "types.h"
#include "ui/layer.h"

namespace gfx {
namespace models {
class DefaultObj;
}  // namespace models
}  // namespace gfx

namespace pce {
namespace game_ui {

// ---------------------------------------------------------------------------------------------------------------------
// Layouts
// ---------------------------------------------------------------------------------------------------------------------

/**
 * Whether the game has this layout: in its table (whose names aren't always the files') and as a file. Layer::setup must never get
 * another name: it looks through the table without an end. (Info_GetKeyItem, Info_ItemFull, Counter and Coin have no file.)
 */
bool HasLayout(const char* name);

/** The layout that the game puts on the part `part` of the layout `name`; null: there is none, or the table isn't there yet. */
const char* GetPartLayout(const char* name, const char* part);

/** The 2D scene of the field's and the menu's windows; null while no game or title runs, as there is none then. */
gfx::SceneObj* GetScene();

/**
 * `function` is called each time just before the game destroys its scenes with every model in them (back to the title, a file
 * loaded anew, the end of a game over). The next scenes may be there before our next frame, so nobody can see it from GetScene().
 * For those who hold models of the scene without Layouts, or have to close something. For a global object.
 */
struct SceneEnd {
    explicit SceneEnd(void (*function)());
};

/**
 * Some layouts with a node of their own in the scene. When the scene goes they are released by themselves: isEmpty() is true
 * then, and whoever remembers what is shown or printed on them has to start anew.
 */
class Layouts {
public:
    Layouts() = default;
    Layouts(const Layouts&) = delete;
    Layouts& operator=(const Layouts&) = delete;
    ~Layouts();
    /** Starts to load one, which stays hidden until it is shown. False, and a line in the log: the game hasn't it. */
    bool add(ui::Layer* layer, const char* name);
    /** Builds those whose files are there; true once all are. */
    bool isBuilt();
    void release();
    bool isEmpty() const { return m_Layers.empty(); }
    ui::SceneNode* getNode() const { return m_Node; }

private:
    ui::SceneNode* m_Node = nullptr;
    std::vector<ui::Layer*> m_Layers;
};

/** Builds a layout once its files are there; false while they aren't. */
bool IsBuilt(ui::Layer& layer);
/** Moves and scales a built layout. */
void SetPlace(ui::Layer& layer, f32 x, f32 y, f32 z, f32 scaleX = 1.0f, f32 scaleY = 1.0f);

// ---------------------------------------------------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------------------------------------------------

/** Some words on a text place: where they start or end, and the room they have. */
struct Words {
    std::u16string text;
    f32 x;
    f32 room;
    u32 flags;  // msg::DRAW_FLAG_*
    f32 y = 0.0f;                 // up from the place's own line
    const char* style = nullptr;  // another one than the rest
    f32 size = 1.0f;              // of the style's letters
};

/**
 * Prints words on the text place `node` (of the layout on `part`, null: its own) in the look of the game's text `style`, narrower where
 * they don't fit. `stretch`: how much wider than high the layout is drawn, which the letters take back. `isDim`: in grey,
 * where the layout takes a colour from its text (the rows of Wdw_Select_ItemL don't). A place holds
 * only so many letters (64 on a row, 32 on a key): the last words go first. False: there is no such place.
 */
bool Print(ui::Layer& layer, const char* part, const char* node, const char* style, const std::vector<Words>& words, f32 stretch = 1.0f,
           bool isDim = false);
/** The text on lines that are no wider than `width` on this text place, broken between words; never none. */
std::vector<std::u16string> BreakLines(ui::Layer& layer, const char* part, const char* node, const char* style, const std::u16string& text, f32 width);
int CountLetters(const std::u16string& text);
std::u16string Cut(const std::u16string& text, int most);

// ---------------------------------------------------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------------------------------------------------

/** A button of the game as data: another one needs another table, no code. */
struct ButtonKind {
    const char* layout;
    f32 width, height;  // of its picture
    const char* node;       // its text, and the text's shadow or null
    const char* shadow;
    const char* style;
    f32 nameX, nameRoom;
    u32 nameFlags;
    f32 valueX, valueRoom;  // 0: it has no room for a value
    const char *normal, *selected, *dim, *dimSelected;  // animations
    struct Start {
        const char* anim;
        int channel;
    };
    std::vector<Start> starts;        // played when it comes up
    std::vector<const char*> hidden;  // parts that it isn't to show
};
extern const ButtonKind KEY;  // the round blue one of the menu's Log page
extern const ButtonKind ROW;  // the wide white one of the sound gallery, with a value at its right

struct Place {
    f32 x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
    bool isHit(f32 px, f32 py) const;
};

/** One button: set it as often as you like, only a change is written. */
class Button {
public:
    explicit Button(const ButtonKind& kind) : m_Kind(kind) {}
    bool load(Layouts* layouts) {
        m_WasShown = false;  // (a new layout, of which nothing is shown yet)
        return layouts->add(&layer, m_Kind.layout);
    }
    void set(const std::u16string& name, const std::u16string& value, f32 x, f32 y, f32 scaleX, f32 scaleY, bool isSelected, bool isDim);
    void hide() { m_IsShown = false; }
    /** How far in front of the sheet it lies, 0 as a rule. */
    void setDepth(f32 depth) { m_Depth = depth; }
    /** Once a frame. `sheet`: the layout it lies on, whose movements it takes part in, or null. */
    void draw(const ui::Layer* sheet = nullptr);
    Place getPlace() const;
    /** Where the hand points at it; false while that isn't known. */
    bool getHandPlace(f32* x, f32* y);

    ui::Layer layer;

private:
    const ButtonKind& m_Kind;
    std::u16string m_Name, m_Value, m_ShownName, m_ShownValue;
    f32 m_X = 0.0f, m_Y = 0.0f, m_ScaleX = 1.0f, m_ScaleY = 1.0f, m_Depth = 0.0f;
    bool m_IsShown = false, m_IsSelected = false, m_IsDim = false;
    bool m_WasShown = false, m_WasDim = false, m_IsPrinted = false;
    const char* m_Anim = nullptr;
};

// ---------------------------------------------------------------------------------------------------------------------
// Hand, help, scroll bar
// ---------------------------------------------------------------------------------------------------------------------

/** The menus' hand. In the Start menu the menu's own is to be used: winCursorPosSet. */
class Hand {
public:
    bool load(Layouts* layouts) {
        m_IsShown = false;
        return layouts->add(&m_Layer, "Cursor_Finger");
    }
    /** It glides there, as in the game; at once when it was hidden. */
    void pointAt(f32 x, f32 y, f32 z);
    void hide();
    void draw();

private:
    ui::Layer m_Layer;
    f32 m_X = 0.0f, m_Y = 0.0f;
    bool m_IsShown = false;
};

/**
 * The game's help window with a text of any length: two lines at a time, a form feed begins a page; the right stick turns them.
 * `isOverMenu`: for a page that lies over the Start menu and isn't one of its own, whose page there goes on asking for its text.
 */
void ShowHelp(const std::u16string& text, bool isOverMenu = false);
/** Whether the Start menu is up. What is to lie over it needs a z of MENU_TOP or more. */
bool IsStartMenuUp();
const f32 MENU_TOP = 300.0f;
void HideHelp();
/** A text on lines that fit that window; a form feed begins a page. */
std::u16string WrapHelp(const std::u16string& text);

/** Sets a scroll bar ("Scroll_L", "Scroll_S") that is a layout, or on the part `part` of one. */
void SetScrollBar(ui::Layer& layer, const char* part, const char* name, int first, int count, int seen);

/** The menu's sounds. */
enum Sound { SOUND_MOVE, SOUND_CHOOSE, SOUND_BACK, SOUND_CANT, SOUND_OPEN, SOUND_CLOSE };
void Play(Sound sound);

// ---------------------------------------------------------------------------------------------------------------------
// The mouse and a finger
// ---------------------------------------------------------------------------------------------------------------------

/** What they did in this frame. */
struct Pointer {
    f32 x = 0.0f, y = 0.0f;
    bool isPress = false;  // a click, or a tap once the finger is up again
    bool isHover = false;  // the mouse moved
    bool isMouse = false;
    bool isBack = false;   // the right button
    int rows = 0;          // to move on by, from the wheel or a drag: up is positive
    int side = 0;          // a swipe: -1 the finger went left, 1 right
};
/** Takes it, so only one page may ask in a frame, while input::SetOverlayMenuOpen(true). `step`: how far a drag goes for a row. */
Pointer ReadPointer(f32 step);

// ---------------------------------------------------------------------------------------------------------------------
// A page with rows
// ---------------------------------------------------------------------------------------------------------------------

struct ListRow {
    std::u16string name;
    std::u16string value = {};
    std::u16string help = {};
    std::function<void()> choose = nullptr;    // may open another page or close this one; none: the row can't be chosen
    std::function<void(int)> turn = nullptr;   // left (-1) and right (1)
    bool isDim = false;                        // it can't be chosen now: grey, and only makes the sound for "no"
    bool isChecked = false;                    // the game's tick
    // A picture before the name: it is put on the row's icon ("Mt_Icon") when the row comes up. False: there is none, or not yet.
    std::function<bool(::gfx::models::DefaultObj*)> icon = nullptr;
};

/**
 * A list in the window in which the game shows its own lists of things to read. Controller, keys, mouse, wheel and finger all work it, and
 * it is read aloud. Both functions are asked in every frame.
 */
struct ListPage {
    std::function<std::u16string()> title;
    std::function<std::vector<ListRow>()> rows;
    std::function<void()> closed = nullptr;  // B, or CloseList
    size_t cursor = 0;
    bool isInEvent = false;  // it is a part of an event (a shop's question), which holds Mario itself: it opens at once
};

/** Puts the page on top of the open ones. On the field it waits until Mario can walk, and Mario waits for it then. */
void OpenList(const ListPage& page);
/** Back to the page under it; the window goes with the last. */
void CloseList();
void CloseAllLists();
/** Until the window is gone. */
bool IsListOpen();
/** How many pages lie on each other: whoever opened one can see whether it is still there. */
size_t GetListDepth();
/** Another player's buttons (hid::PAD_*, just pressed or repeated) work the page on top as the first controller's do. */
void PressList(u32 buttons);

// ---------------------------------------------------------------------------------------------------------------------
// Plates and panels
// ---------------------------------------------------------------------------------------------------------------------

/** Layouts that hold one line. */
enum PlateKind {
    PLATE_PLACE,  // the dark band with a place's name, from the picture's right edge
    PLATE_NAME,   // the torn strip with a foe's name in battle
    PLATE_FRIEND, // the same in the friends' colour
    PLATE_KEYS,   // the hints for buttons in the picture's lower right corner
    PLATE_KIND_COUNT
};

/** One line on one of the game's own plates. Set it in each frame in which it shows; it goes by itself after. */
class Plate {
public:
    explicit Plate(PlateKind kind) : m_Kind(kind) {}
    ~Plate();
    /** `x`, `y`: how far from where the game has it; for names, from the middle of the picture. */
    void set(const std::u16string& text, f32 x = 0.0f, f32 y = 0.0f, f32 scale = 1.0f);

private:
    friend void DrawPlates();
    const PlateKind m_Kind;
    Layouts m_Layouts;
    ui::Layer m_Layer;
    std::u16string m_Text, m_Printed;
    f32 m_X = 0.0f, m_Y = 0.0f, m_Scale = 1.0f;
    bool m_IsSet = false, m_IsUp = false, m_IsListed = false;
};

/** A line on PLATE_PLACE for some seconds; several come one after the other. */
void Notice(const std::u16string& text, int frames = 180);

enum PanelKind {
    PANEL_PAPER,   // the help window's
    PANEL_SIGN,    // the blue sign of a plate that is read
    PANEL_SYSTEM,  // the dark blue one of the game's own messages
    PANEL_KIND_COUNT
};

/** An empty window as the ground for something else. It is stretched as a whole, so one that is far from its own form looks it. */
class Panel {
public:
    explicit Panel(PanelKind kind) : m_Kind(kind) {}
    bool load(Layouts* layouts);
    void set(const Place& place, f32 z);
    void hide() { m_IsShown = false; }
    void draw();

private:
    const PanelKind m_Kind;
    ui::Layer m_Layer;
    Place m_Place;
    f32 m_Z = 0.0f;
    bool m_IsShown = false, m_WasShown = false;
};

/** For the framework of the kit (list_page.cpp, plates.cpp). */
void DrawPlates();

}  // namespace game_ui
}  // namespace pce
