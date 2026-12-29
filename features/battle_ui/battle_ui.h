#pragma once
// The battle's own layouts as marks of the features: its stars, buttons, gauges, name strips and numbers, placed by us. They lie in
// the game's 2D scene, as the battle's do. game_ui.h has the plates and pages that aren't bound to a battle.

#include <memory>
#include <string>
#include <vector>

#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "types.h"

namespace pce {
namespace battle_ui {

/** One animation of a mark. */
struct Anim {
    const char* name;
    int channel = 0;
    f32 frame = -1.0f;           // 0 or more: it stands still there
    const char* part = nullptr;  // of the layout on this locator
};

/** Words on one text place of a mark. */
struct Line {
    const char* node = nullptr;
    const char* style = nullptr;  // the game's text whose look they have
    std::u16string text = {};
    u32 flags = 0;                // msg::DRAW_FLAG_*
    f32 room = 400.0f;
    f32 x = 0.0f;
};

/** A layout at a place. Set it in each frame in which it shows (from a painter or updater); it goes by itself after. */
class Mark {
public:
    explicit Mark(const char* layout) : m_Name(layout) {}
    /** `place` as the hud counts, from the picture's top left corner at 1920 by 1080. `z`: the battle's names have 70, its gauges -60. */
    void set(hud::Point place, f32 scaleX, f32 scaleY, const std::vector<Anim>& anims, const std::vector<Line>& lines = {}, f32 z = 60.0f);
    void set(hud::Point place, f32 scale, const std::vector<Anim>& anims) { set(place, scale, scale, anims); }
    /** Its layout is loaded before it is wanted, which takes some frames: for a mark whose time is short. */
    void prepare();
    /** Parts that it isn't to show, with all that hangs on them, or a material (Mt_..), of which only what it colours goes; said once. */
    Mark& without(const std::vector<const char*>& parts) {
        m_Hidden = parts;
        return *this;
    }

    /** Turned to the left by so many degrees; said once. */
    Mark& turned(f32 degrees) {
        m_Turn = degrees;
        return *this;
    }

private:
    friend void DrawMarks();
    void draw();
    const char* const m_Name;
    game_ui::Layouts m_Layouts;
    ui::Layer m_Layer;
    hud::Point m_Place = {0.0f, 0.0f};
    f32 m_ScaleX = 1.0f, m_ScaleY = 1.0f, m_Z = 60.0f, m_Turn = 0.0f;
    std::vector<Anim> m_Anims;
    std::vector<Line> m_Lines;
    std::vector<Line> m_Printed;
    std::vector<const char*> m_Hidden;
    bool m_IsSet = false, m_IsUp = false, m_IsListed = false, m_IsMissing = false, m_IsExpected = false;
};

/** As many marks of one layout as a frame asks for. */
class Marks {
public:
    explicit Marks(const char* layout) : m_Name(layout) {}
    /** The next one; `i` counts them within a frame. */
    Mark& get(size_t i);

private:
    const char* const m_Name;
    std::vector<std::unique_ptr<Mark>> m_Marks;
};

// --- The parts that several features use ---

/** The strip of paper on which the battle writes a target's name ("Battle_TargetName"): blue for foes, pink for friends. */
f32 MeasureStrip(const std::u16string& text, f32 scale);
void SetStrip(Mark& mark, hud::Point middle, f32 width, f32 scale, const std::u16string& text, bool isFriend, f32 z = 60.0f);

/** A status' icon on its piece of paper ("Battle_Balloon_Condition"), as they stand over the units. */
enum BalloonTail { TAIL_LEFT, TAIL_RIGHT, TAIL_NONE };
void SetIcon(Mark& mark, hud::Point middle, f32 scale, s32 icon, const std::u16string& turns = {}, BalloonTail tail = TAIL_NONE, f32 z = 60.0f);
/** Its number in the layout, for a STATUS_* of the battle; -1: it has none. */
s32 GetStatusIcon(s32 status);

/** The large words of the battle's judgements ("Battle_Txt_AttackJudge"), in the colours of "Nice", "Good" and so on. */
enum WordColor { WORD_BLUE, WORD_GREEN, WORD_ORANGE, WORD_RED, WORD_YELLOW };
void SetWord(Mark& mark, hud::Point middle, f32 scale, const std::u16string& text, WordColor color, f32 z = 65.0f);

}  // namespace battle_ui
}  // namespace pce
