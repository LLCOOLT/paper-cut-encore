#pragma once
// A layer of the port's own over the finished picture, for what features show: names, numbers, captions, shapes. The
// game knows nothing of it, so it can't get in the way of the game's windows, and it shows in every scene.
//
// A feature gives a painter once, which is called on the main thread after each frame and says what to show then:
//
//   static hud::Painter s_Painter([](hud::Canvas& canvas) {
//       if (pce_GetOption("my_feature.shows") != 0) {
//           canvas.text(960, 100, hud::GetText("MY_FEATURE_HELLO"), {.size = 40});
//       }
//   });
//
// Places are those of a 1920 by 1080 screen, from its top left corner. Nothing is drawn anew while the painters say the
// same as in the frame before.

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "math/vector.h"
#include "types.h"

namespace pce {
namespace gfx {
struct Picture;
}

namespace hud {

const f32 WIDTH = 1920.0f;
const f32 HEIGHT = 1080.0f;

/** Colours are 0xRRGGBBAA. */
typedef u32 Color;
const Color WHITE = 0xffffffff;
const Color INK = 0x2a2230ff;    // text on a light plate
const Color PAPER = 0xfff8e8f0;  // the light plate
const Color DARK = 0x201828d8;   // the dark plate, with white text
const Color RED = 0xe02828ff;
const Color YELLOW = 0xffe048ff;
const Color BLUE = 0x9ce0ffff;
const Color PINK = 0xff30c0ff;

enum Align { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT };

struct TextStyle {
    f32 size = 32.0f;
    Color color = WHITE;
    Align align = ALIGN_LEFT;  // where `x` is
    Color outline = 0;         // 0: none
    f32 maxWidth = 0.0f;       // longer lines are broken at spaces; 0: never
};

struct Point {
    f32 x, y;
};

struct ImageStyle {
    bool smooth = true;  // true: bilinear, false: sharp nearest-neighbor pixel art
    bool flipX = false;
    Color tint = WHITE;  // 0xRRGGBBAA multiplier
    u64 cacheId = 0;     // optional non-zero ID for O(1) describe() comparison
};

/** What is shown in one frame. */
class Canvas {
public:
    /** The width and height of a text. */
    static Point Measure(const std::u16string& text, const TextStyle& style);

    /** `y` is the top of the first line. {A}, {B}, {X}, {Y}, {Z}, {L}, {R}, {START}, {MINUS}, {STICK}, {CSTICK} and {DPAD} are drawn
     *  as the buttons of the player's controller, or as keys. (Z is ZL.) */
    void text(f32 x, f32 y, const std::u16string& text, const TextStyle& style = TextStyle());
    /**
     * A box with round corners. `border` 0: none. One as large as a window (150 by 50 and more, its corners rounder than 10) is the
     * game's window in the tint of `fill`, a light one the window as it is.
     */
    void box(f32 x, f32 y, f32 width, f32 height, f32 radius, Color fill, Color border = 0, f32 borderWidth = 3.0f);
    /** The game's window: the frame of its explanations. `tint` 0xffffffff: its own light paper; the alpha is the whole window's. */
    void window(f32 x, f32 y, f32 width, f32 height, Color tint = WHITE);
    /** From here on boxes are drawn as they are asked for: for what isn't a window of the game (the touch controls). */
    void setPlain(bool isPlain) { m_IsPlain = isPlain; }
    void line(Point from, Point to, f32 width, Color color);
    void polygon(const std::vector<Point>& points, Color fill, Color border = 0, f32 borderWidth = 3.0f);
    /** A star with five points and a shield, around their middle. */
    void star(f32 x, f32 y, f32 radius, Color fill, Color border = INK);
    void shield(f32 x, f32 y, f32 radius, Color fill, Color border = INK);
    /** Draws a straight-alpha RGBA image into the rectangle; `rgba` must contain at least srcWidth * srcHeight * 4 bytes. */
    void image(f32 x, f32 y, f32 width, f32 height, int srcWidth, int srcHeight,
               std::shared_ptr<const std::vector<u8>> rgba, const ImageStyle& style = ImageStyle());
    /** One of the game's icons, by its name or an item's ("ITEM_KEY_SUN_STONE"), as large as `size`, around its middle. */
    void icon(f32 x, f32 y, f32 size, const char* name, Color tint = WHITE);
    /** A picture out of the game's own layouts, by a name as paper_cut::GetIconByName takes it; `x`, `y`: its corner. */
    void picture(f32 x, f32 y, f32 width, f32 height, const std::string& name, Color tint = WHITE);
    /** The foes' gauge from the battles: its frame, and as much of it filled as `share` says. Its corner and its size without the frame's shadow. */
    void gauge(f32 x, f32 y, f32 width, f32 height, f32 share);
    /**
     * A text in the game's window that fits it, kept on the screen: `x` is its middle (or its side, by `style.align`), `y` its top.
     * The place it took is returned as left, top, right, bottom. A light `fill` with a colour tints the window; a dark one doesn't
     * show, and a light text becomes a dark one of its colour, as the window's paper is light.
     */
    struct Area {
        f32 left, top, right, bottom;
    };
    Area plate(f32 x, f32 y, const std::u16string& text, TextStyle style, Color fill = DARK);
    /** A plate low in the middle of the screen; several in one frame stand on top of each other. */
    void notice(const std::u16string& text);

    /** All lines of text on it, for the tests. */
    std::vector<std::u16string> getTexts() const;
    /** The commands as bytes, to see whether two canvases show the same. */
    std::string describe() const;
    void describe(std::string* out) const;
    /** Draws them into a picture of this many places; `plate` and `notice` only know the screen's. False: no letters yet. */
    bool draw(gfx::Picture* picture, f32 width, f32 height) const;
    void tellTexts() const;

private:
    enum Kind : u8 { KIND_TEXT, KIND_BOX, KIND_LINE, KIND_POLYGON, KIND_IMAGE, KIND_WINDOW };
    struct Command {
        Kind kind;
        f32 values[4];
        f32 radius = 0.0f, borderWidth = 0.0f;
        Color fill = 0, border = 0;
        std::vector<Point> points;
        std::u16string text;
        TextStyle style;
        int srcWidth = 0, srcHeight = 0;
        ImageStyle imageStyle;
        std::shared_ptr<const std::vector<u8>> imageData;
    };
    std::vector<Command> m_Commands;
    f32 m_NoticeBottom = HEIGHT - 60.0f;
    bool m_IsPlain = false;
};

// As in framework/kit.h, `file` tells whose object it is: those of a feature that isn't ready do nothing.
class Painter {
public:
    /** Has `paint` called for each frame, for as long as the program runs. */
    explicit Painter(std::function<void(Canvas&)> paint, const char* file = __builtin_FILE());
};

/** Has `update` called after each of the game's frames, before the painters. */
class Updater {
public:
    explicit Updater(std::function<void()> update, const char* file = __builtin_FILE());
};

/** The text of a feature with this label (texts/en.txt); "{0}", "{1}".. in it are replaced by `values`. */
std::u16string GetText(const char* label, const std::vector<std::u16string>& values = {});
std::u16string ToText(s32 number);
/** One of the game's own texts without its colours and other commands, "" when there is none. */
std::u16string GetGameText(const char* label);

/**
 * Where a place of the world, or of the battle's stage (in the units of BTLUNIT::m_Position), is on the screen. False:
 * behind the camera.
 */
bool Project(const math::Vec3& world, Point* screen);
bool ProjectBattle(const math::Vec3& place, Point* screen);

/** Whether a file is played: neither the title nor another scene without Mario. */
bool IsInGame();
/** Whether Mario stands on the field and can walk. */
bool IsFieldFree();
/** Whether a battle is up and its units are there. */
bool IsInBattle();

}  // namespace hud
}  // namespace pce
