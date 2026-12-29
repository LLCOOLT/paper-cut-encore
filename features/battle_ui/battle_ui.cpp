// Shows the marks of battle_ui.h: once a frame, after everybody has said what is to be there.
#include "battle_ui.h"

#include <string.h>

#include <algorithm>

#include "framework/kit.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "msg/text_writer.h"
#include "wld/btl/constants.h"

namespace pce {
namespace battle_ui {
namespace {

/** Never destroyed, as a mark may be an object of its own until the end. */
std::vector<Mark*>& GetMarks() {
    static std::vector<Mark*>* const s_Marks = new std::vector<Mark*>;
    return *s_Marks;
}

/** Whether the model has a channel of this number: one without animations has none. */
bool HasChannel(const ui::BindModel* model, int channel) {
    return model != nullptr && model->m_Obj != nullptr && model->m_Obj->m_AnimSet != nullptr &&
           channel < static_cast<int>(model->m_Obj->m_AnimSet->m_Anims.size());
}

/** Hides what is drawn with the material, and leaves what hangs on the same bone. */
void HideMaterial(ui::BindModel* model, const char* name) {
    if (model == nullptr || model->m_Obj == nullptr) {
        return;
    }
    auto& obj = *model->m_Obj;
    for (size_t i = 0; i < obj.m_Shapes.size(); i++) {
        const int material = obj.m_G3dModel.GetShape(static_cast<int>(i))->GetResource()->GetMaterialIndex();
        if (strcmp(obj.m_G3dModel.GetMaterial(material)->GetResource()->GetName(), name) == 0) {
            obj.m_Shapes[i]->m_Visible = false;
        }
    }
}

}  // namespace

void Mark::set(hud::Point place, f32 scaleX, f32 scaleY, const std::vector<Anim>& anims, const std::vector<Line>& lines, f32 z) {
    if (!m_IsListed) {
        m_IsListed = true;
        GetMarks().push_back(this);
    }
    m_Place = place;
    m_ScaleX = scaleX;
    m_ScaleY = scaleY;
    m_Z = z;
    m_Anims = anims;
    m_Lines = lines;
    m_IsSet = true;
}

void Mark::prepare() {
    if (!m_IsListed) {
        m_IsListed = true;
        GetMarks().push_back(this);
    }
    m_IsExpected = true;
}

void Mark::draw() {
    const bool isExpected = std::exchange(m_IsExpected, false) || m_IsSet;
    if (game_ui::GetScene() == nullptr) {
        m_Layouts.release();
        m_IsUp = m_IsSet = false;
        return;
    }
    if (isExpected && !m_IsMissing && m_Layouts.isEmpty()) {
        m_IsMissing = !m_Layouts.add(&m_Layer, m_Name);
    }
    if (m_Layouts.isEmpty() || !m_Layouts.isBuilt()) {
        m_IsUp = m_IsSet = false;  // (it may have gone with its scene)
        return;
    }
    if (m_IsSet && !m_IsUp) {
        m_Layer.show();
        for (const char* part : m_Hidden) {
            if (strncmp(part, "Mt_", 3) == 0) {
                HideMaterial(m_Layer.m_Model, part);
            } else {
                m_Layer.hideLocator(part);
            }
        }
        m_Printed.clear();
    } else if (!m_IsSet && m_IsUp) {
        m_Layer.hide();
    }
    const bool isNew = m_IsSet && !m_IsUp;
    m_IsUp = m_IsSet;
    if (m_IsUp) {
        for (const Anim& anim : m_Anims) {
            ui::BindModel* const model = anim.part != nullptr ? m_Layer.findPartModel(anim.part) : m_Layer.m_Model;
            if (!HasChannel(model, anim.channel)) {
                continue;
            }
            if (anim.part != nullptr) {
                m_Layer.playPartAnim(anim.part, anim.name, anim.channel, isNew, false, false);
            } else {
                m_Layer.playAnim(anim.name, anim.channel, isNew, false, false);
            }
            if (anim.frame >= 0.0f) {
                if (anim.part != nullptr) {
                    m_Layer.setPartAnimFrame(anim.part, anim.channel, anim.frame);
                    m_Layer.setPartAnimSpeed(anim.part, anim.channel, 0.0f);
                } else {
                    m_Layer.setAnimFrame(anim.channel, anim.frame);
                    m_Layer.setAnimSpeed(anim.channel, 0.0f);
                }
            }
        }
        m_Printed.resize(m_Lines.size());
        for (size_t i = 0; i < m_Lines.size(); i++) {
            const Line& line = m_Lines[i];
            if (m_Printed[i].node != line.node || m_Printed[i].text != line.text || m_Printed[i].room != line.room) {
                game_ui::Print(m_Layer, nullptr, line.node, line.style, {{line.text, line.x, line.room, line.flags}}, m_ScaleX / m_ScaleY);
                m_Printed[i] = line;
            }
        }
        game_ui::SetPlace(m_Layer, m_Place.x - hud::WIDTH * 0.5f, hud::HEIGHT * 0.5f - m_Place.y, m_Z, m_ScaleX, m_ScaleY);
        if (m_Turn != 0.0f && m_Layer.m_Model != nullptr) {
            m_Layer.m_Model->m_Rotate = math::Vec3(0.0f, 0.0f, m_Turn * 3.14159265f / 180.0f)._v;
        }
    }
    m_Layer.update();
    m_IsSet = false;
}

void DrawMarks() {
    for (Mark* mark : GetMarks()) {
        mark->draw();
    }
}

Mark& Marks::get(size_t i) {
    while (m_Marks.size() <= i) {
        m_Marks.emplace_back(new Mark(m_Name));
    }
    return *m_Marks[i];
}

// ---------------------------------------------------------------------------------------------------------------------
// The parts that several features use
// ---------------------------------------------------------------------------------------------------------------------

namespace {

const f32 STRIP_WIDTH = 560.0f, STRIP_LETTERS = 40.0f, STRIP_ROOM = 26.0f;  // the paper, its letters, and what stays free at each end

}  // namespace

f32 MeasureStrip(const std::u16string& text, f32 scale) {
    return (hud::Canvas::Measure(text, {.size = STRIP_LETTERS}).x + STRIP_ROOM * 2.0f) * scale;
}

void SetStrip(Mark& mark, hud::Point middle, f32 width, f32 scale, const std::u16string& text, bool isFriend, f32 z) {
    const f32 across = width / STRIP_WIDTH;
    mark.set(middle, across, scale, {{isFriend ? "TargetName_Type_Party" : "TargetName_Type_Enemy"}},
             {{"Txt_TargetName", "Battle_TargetName", text, msg::DRAW_FLAG_CENTERED, STRIP_WIDTH - STRIP_ROOM * 2.0f * scale / across}}, z);
}

void SetIcon(Mark& mark, hud::Point middle, f32 scale, s32 icon, const std::u16string& turns, BalloonTail tail, f32 z) {
    const u32 flags = msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT;
    mark.set(middle, scale, scale,
             {{"Balloon_Condition_IconChange", 0, static_cast<f32>(icon)}, {"Balloon_Condition_In", 1}, {"Balloon_Condition_Type", 2, static_cast<f32>(tail)}},
             {{"Txt_Num_Turn", "Battle_Condition_Turn", turns, flags},
              {"Txt_Num_Turn_Shadow", "Battle_Condition_Turn", turns, flags},
              {"Txt_Num_Status", "Battle_Condition_Turn", u"", flags}},
             z);
}

s32 GetStatusIcon(s32 status) {
    using namespace wld::btl;
    // (as the table of ui_status_icon.cpp has them, which nothing outside of it can read)
    static const struct {
        s32 status, icon;
    } ICONS[] = {
        {STATUS_SLEEP, 7}, {STATUS_POISON, 15}, {STATUS_COUNTER, 5}, {STATUS_STAN, 4}, {STATUS_FIRE, 12}, {STATUS_FREEZE, 9},
        {STATUS_QUICK, 13}, {STATUS_SLOW, 6}, {STATUS_HARD, 11}, {STATUS_SOFT, 14}, {STATUS_DODGE, 1}, {STATUS_BIG, 16},
        {STATUS_SMALL, 8}, {STATUS_CONFUSION, 10}, {STATUS_TUYOTUYO, 2}, {STATUS_YOWAYOWA, 0}, {STATUS_TRANS, 3}, {STATUS_GURUGURU, 17},
        {STATUS_BIRIBIRI, 20}, {STATUS_ALLERGY, 21}, {STATUS_REGENERATION_HP, 18}, {STATUS_REGENERATION_FP, 19}, {STATUS_BOMB_COUNTER, 31},
    };
    for (const auto& icon : ICONS) {
        if (icon.status == status) {
            return icon.icon;
        }
    }
    return -1;
}

void SetWord(Mark& mark, hud::Point middle, f32 scale, const std::u16string& text, WordColor color, f32 z) {
    static const struct {
        const char *node, *edge, *style;
    } WORDS[] = {
        {"Txt_AttackJudge_1", "Txt_AttackJudge_1_Thick", "Battle_AttackJudge_01"}, {"Txt_AttackJudge_2", "Txt_AttackJudge_2_Thick", "Battle_AttackJudge_02"},
        {"Txt_AttackJudge_3", "Txt_AttackJudge_3_Thick", "Battle_AttackJudge_03"}, {"Txt_AttackJudge_4", "Txt_AttackJudge_4_Thick", "Battle_AttackJudge_04"},
        {"Txt_AttackJudge_5", "Txt_AttackJudge_5_Thick", "Battle_AttackJudge_05"},
    };
    const auto& word = WORDS[color];
    mark.set(middle, scale, scale, {{"Txt_AttackJudge_Type", 0, static_cast<f32>(color)}, {"Txt_AttackJudge_In", 1}},
             {{word.node, word.style, text, msg::DRAW_FLAG_CENTERED, 1200.0f},
              {word.edge, word.style, text, msg::DRAW_FLAG_CENTERED, 1200.0f}}, z);
}

namespace {

features::EachFrame s_Frame([] { DrawMarks(); });

}  // namespace

}  // namespace battle_ui
}  // namespace pce
