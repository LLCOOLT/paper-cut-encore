// One line on the game's own plates, and its windows as an empty ground (game_ui.h).
#include <algorithm>
#include <deque>
#include <string>

#include "game_ui.h"

#include "framework/kit.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "msg/text_writer.h"
#include "paper_cut/text_tags.h"

namespace pce {
namespace game_ui {
namespace {

const struct {
    const char *layout, *node, *style;
    const char *in, *out;    // null: it has none
    const char *type;        // played on channel 1
    f32 x, room;
    u32 flags;
} PLATES[PLATE_KIND_COUNT] = {
    {"Info_Place_Sub", "Txt_Place", "Info_Place_gor00", "Info_Place_Sub_In", "Info_Place_Sub_Out", nullptr, 0.0f, 640.0f,
     msg::DRAW_FLAG_ORIGIN_MIDDLE | msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT},
    {"Battle_TargetName", "Txt_TargetName", "Battle_TargetName", nullptr, nullptr, "TargetName_Type_Enemy", 0.0f, 500.0f, msg::DRAW_FLAG_CENTERED},
    {"Battle_TargetName", "Txt_TargetName", "Battle_TargetName", nullptr, nullptr, "TargetName_Type_Party", 0.0f, 500.0f, msg::DRAW_FLAG_CENTERED},
    {"Info_System_Key", "Txt_Key_M", "SaveSlot_Keyassign_2", "Info_System_Key_In", "Info_System_Key_Out", "Info_System_Key_TypeM", 0.0f, 640.0f,
     msg::DRAW_FLAG_ORIGIN_MIDDLE | msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT},
};

// The windows' pictures, without the room for their shadows.
const struct {
    const char* layout;
    const char* in;
    int channel;
    f32 width, height, y;  // of its paper, and its middle in its own places
    std::vector<ButtonKind::Start> starts;  // without the parts that belong to a text
    std::vector<const char*> hidden;
} PANELS[PANEL_KIND_COUNT] = {
    {"Wdw_Explain", "Wdw_Explain_In", 2, 980.0f, 190.0f, -420.0f,
     {{"Wdw_Explain_Scroll_Hide", 1}, {"Wdw_Explain_BP_Off", 3}, {"Wdw_Explain_Hands_Off", 4}, {"Wdw_Explain_Shine_Off", 5}}, {}},
    {"Wdw_BlnL_Plate", "Wdw_In", 0, 1040.0f, 322.0f, 0.0f, {}, {"Lct_KeyStar"}},
    {"Wdw_BlnL_System", "Wdw_In", 0, 1040.0f, 338.0f, 0.0f, {}, {"Lct_KeyStar", "Lct_Icon_Event"}},
};

/** Never destroyed, as a plate may be an object of its own until the end. */
std::vector<Plate*>& GetPlates() {
    static std::vector<Plate*>* const s_Plates = new std::vector<Plate*>;
    return *s_Plates;
}

struct Line {
    std::u16string text;
    int frames;
};
std::deque<Line>& GetLines() {
    static std::deque<Line>* const s_Lines = new std::deque<Line>;
    return *s_Lines;
}

bool IsAnimEnd(ui::Layer& layer) {
    // (A layout that has no animation file has no channels at all.)
    const gfx::ModelAnimSet* const set = layer.m_Model != nullptr && layer.m_Model->m_Obj != nullptr ? layer.m_Model->m_Obj->m_AnimSet.get() : nullptr;
    gfx::ModelAnim* const anim = set != nullptr && !set->m_Anims.empty() ? set->m_Anims[0].get() : nullptr;
    return anim == nullptr || anim->isEnd();
}

}  // namespace

Plate::~Plate() {
    std::vector<Plate*>& plates = GetPlates();
    plates.erase(std::remove(plates.begin(), plates.end(), this), plates.end());
    if (GetScene() != nullptr) {
        m_Layouts.release();
    }
}

void Plate::set(const std::u16string& text, f32 x, f32 y, f32 scale) {
    if (!m_IsListed) {
        m_IsListed = true;
        GetPlates().push_back(this);
    }
    // The layout of the keys leaves out the pictures that a text names; it has the letters that look the same.
    m_Text = m_Kind == PLATE_KEYS ? paper_cut::ToLetters(text) : text;
    m_X = x;
    m_Y = y;
    m_Scale = scale;
    m_IsSet = !text.empty();
}

void DrawPlates() {
    static Plate* const s_Notice = new Plate(PLATE_PLACE);
    std::deque<Line>& lines = GetLines();
    if (!lines.empty()) {
        s_Notice->set(lines.front().text);
        if (--lines.front().frames <= 0) {
            lines.pop_front();
        }
    }
    for (Plate* plate : GetPlates()) {
        const auto& kind = PLATES[plate->m_Kind];
        if (GetScene() == nullptr) {
            plate->m_Layouts.release();
            plate->m_IsUp = plate->m_IsSet = false;
            continue;
        }
        if (plate->m_IsSet && plate->m_Layouts.isEmpty() && !plate->m_Layouts.add(&plate->m_Layer, kind.layout)) {
            plate->m_IsSet = false;
        }
        if (plate->m_Layouts.isEmpty() || !plate->m_Layouts.isBuilt()) {
            plate->m_IsUp = plate->m_IsSet = false;  // (it may have gone with its scene)
            continue;
        }
        ui::Layer& layer = plate->m_Layer;
        if (plate->m_IsSet && !plate->m_IsUp) {
            plate->m_IsUp = true;
            plate->m_Printed.clear();
            layer.show();
            if (kind.type != nullptr) {
                layer.playAnim(kind.type, 1, false, false, false);
            }
            if (kind.in != nullptr) {
                layer.playAnim(kind.in, 0, false, false, false);
            }
        } else if (!plate->m_IsSet && plate->m_IsUp) {
            plate->m_IsUp = false;
            if (kind.out != nullptr) {
                layer.playAnim(kind.out, 0, false, false, false);
            } else {
                layer.hide();
            }
        } else if (!plate->m_IsUp && layer.isShown() && IsAnimEnd(layer)) {
            layer.hide();
        }
        if (plate->m_IsUp) {
            if (plate->m_Text != plate->m_Printed) {
                Print(layer, nullptr, kind.node, kind.style, {{plate->m_Text, kind.x, kind.room, kind.flags}});
                plate->m_Printed = plate->m_Text;
            }
            SetPlace(layer, plate->m_X, plate->m_Y, IsStartMenuUp() || !features::IsInGame() ? MENU_TOP : 80.0f, plate->m_Scale, plate->m_Scale);
        }
        layer.update();
        plate->m_IsSet = false;
    }
}

void Notice(const std::u16string& text, int frames) {
    if (!text.empty()) {
        GetLines().push_back({text, frames});
    }
}

bool Panel::load(Layouts* layouts) {
    m_WasShown = false;
    return layouts->add(&m_Layer, PANELS[m_Kind].layout);
}

void Panel::set(const Place& place, f32 z) {
    m_Place = place;
    m_Z = z;
    m_IsShown = true;
}

void Panel::draw() {
    if (!IsBuilt(m_Layer)) {
        return;
    }
    const auto& kind = PANELS[m_Kind];
    if (m_IsShown != m_WasShown) {
        m_WasShown = m_IsShown;
        if (m_IsShown) {
            m_Layer.show();
            m_Layer.playAnim(kind.in, kind.channel, false, false, false);
            for (const ButtonKind::Start& start : kind.starts) {
                m_Layer.playAnim(start.anim, start.channel, false, false, false);
            }
            for (const char* part : kind.hidden) {
                m_Layer.hideLocator(part);
            }
        } else {
            m_Layer.hide();
        }
    }
    const f32 scaleX = m_Place.width / kind.width, scaleY = m_Place.height / kind.height;
    SetPlace(m_Layer, m_Place.x, m_Place.y - kind.y * scaleY, m_Z, scaleX, scaleY);
    m_Layer.update();
}

}  // namespace game_ui
}  // namespace pce
