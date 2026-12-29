// One line after the other at the lower right, each in the colour of what was found.
#include "find_notice.h"

#include <deque>

#include "hud/hud.h"
#include "pce/testing.h"
#include "places.h"
#include "tool_kit/tools.h"

namespace pce {
namespace randomizer {
namespace {

const f32 RIGHT = 1896.0f;
const f32 TOP = 960.0f;
const int FRAMES = 90;

const hud::Color COLORS[IMPORTANCE_COUNT] = {0x8feeeeff, 0x8d9fffff, 0xd8a8ffff, 0xff9a8cff};

struct Line {
    Importance importance;
    std::u16string text;
};
std::deque<Line> s_Lines;  // the first is the one that is shown
int s_Frames = 0;          // that it still stays; 0: it isn't shown yet

void Update() {
    if (!tools::IsInGame()) {
        s_Lines.clear();
        s_Frames = 0;
    }
    if (s_Lines.empty()) {
        return;
    }
    if (s_Frames == 0) {
        s_Frames = FRAMES;
        testing::Say("find", s_Lines.front().text);
    } else if (--s_Frames == 0) {
        s_Lines.pop_front();
    }
}
tools::Task s_Task(Update);

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (s_Frames > 0 && !s_Lines.empty()) {
        hud::TextStyle style;
        style.color = COLORS[s_Lines.front().importance];
        style.align = hud::ALIGN_RIGHT;
        canvas.plate(RIGHT, TOP, s_Lines.front().text, style);
    }
});

}  // namespace

Importance GetImportance(const std::string& item) {
    // Nothing the story asks for is ever moved, so nothing is needed.
    return (GetPool(item) & (POOL_BADGES | POOL_STAR_PIECES | POOL_SHINE_SPRITES)) != 0 ? IMPORTANCE_USEFUL : IMPORTANCE_FILLER;
}

void ShowLine(Importance importance, const std::u16string& text) { s_Lines.push_back({importance, text}); }

void ShowFind(Importance importance, const std::u16string& name) {
    static const char* const s_Labels[IMPORTANCE_COUNT] = {"RANDOMIZER_FILLER", "RANDOMIZER_USEFUL", "RANDOMIZER_NEEDED", "RANDOMIZER_TRAP"};
    ShowLine(importance, tools::Format(tools::GetText(s_Labels[importance]), {name}));
}

}  // namespace randomizer
}  // namespace pce
