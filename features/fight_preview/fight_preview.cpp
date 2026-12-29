// A card over the nearest foe with the names of all its fight has, once its own kind was tattled.
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "hud/hud.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/kit_window.h"
#include "paper_cut/text_tags.h"
#include "port/discover.h"
#include "port/speech.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace {

const pce::paper_cut::Setting s_IsOn("fight_preview");

const f32 DISTANCE = 20.0f;  // Mario is about 4 high

/** Kinds that call for help, make copies of themselves or bring parts of their own. */
bool CallsMore(const char* kind) {
    for (const char* part : {"TOGENOKO_ACE", "_KAMEC", "JYUGEM", "BARRIERN", "SAMBO", "MAHORN"}) {
        if (strstr(kind, part) != nullptr) {
            return true;
        }
    }
    return false;
}

/** The Tattle Log's name ("UNITKIND_ENEMY_KURIBOO") of a unit, whose group calls it by its Japanese one; "" when it has none. */
std::string GetKind(const char* unit) {
    const wld::btl::data::UNITFIXDATA* const data = unit != nullptr ? wld::btl::data::g_UnitFixDataTable.Find(unit) : nullptr;
    const std::string param = data != nullptr && data->m_BasicParam != nullptr ? data->m_BasicParam : "";
    const std::string after = "_BASIC_PARAM";
    if (param.size() <= after.size() || param.compare(param.size() - after.size(), after.size(), after) != 0) {
        return "";
    }
    return "UNITKIND_" + param.substr(0, param.size() - after.size());
}

/** "Hyper Goomba, Hyper Paragoomba x2"; "" while the first one's kind is not known to the player. */
std::u16string GetGroupText(const wld::btl::BattleSetGroup* group) {
    struct Kind {
        std::string id;
        s32 count;
    };
    std::vector<Kind> kinds;
    bool isMore = false;
    for (s32 i = 0; i < group->m_UnitNum; i++) {
        const std::string id = GetKind(group->m_Units[i].m_Kind);
        // What has no place in the Tattle Log is no foe but a part of the stage.
        if (id.empty() || ui::hud::GetMonosiriData(id.c_str()) == nullptr) {
            continue;
        }
        const auto same = std::find_if(kinds.begin(), kinds.end(), [&id](const Kind& kind) { return kind.id == id; });
        if (same == kinds.end()) {
            kinds.push_back({id, 1});
        } else {
            same->count++;
        }
        isMore = isMore || CallsMore(id.c_str());
    }
    if (kinds.empty() || !pouch::g_Switch->getGswf(("GSWF_BTL_MONOSIRI_" + kinds[0].id).c_str())) {
        return u"";
    }
    std::u16string text;
    for (const Kind& kind : kinds) {
        const std::u16string name = pce::hud::GetGameText(ui::hud::GetMonosiriData(kind.id.c_str())->name);
        text += text.empty() ? u"" : u", ";
        text += kind.count > 1 ? name + u" x" + pce::hud::ToText(kind.count) : name;
    }
    return isMore ? text + pce::paper_cut::ToGameText(portTr(", may bring more")) : text;
}

const int FADE = 8;  // frames

struct {
    std::string text;
    math::Vec3 at, feet, head;  // over the foe, and where Mario stands
    int age = 0;                // of the fade, up and down
    f32 left = 0.0f, bottom = 0.0f, right = 0.0f, top = 0.0f;  // as last drawn, in the kit's units
} s_Card;

/** A place of the world in the kit's units: from the middle of the picture, y up. */
bool ToKit(const math::Vec3& world, f32* x, f32* y) {
    pce::hud::Point place;
    if (!pce::hud::Project(world, &place)) {
        return false;
    }
    *x = (place.x - pce::hud::WIDTH * 0.5f) * 480.0f / pce::hud::HEIGHT;
    *y = 240.0f - place.y * 480.0f / pce::hud::HEIGHT;
    return true;
}

/** Whom the card is about now, if anybody; that is said once, not again each time the same foes come near. */
bool Find() {
    if (!s_IsOn.IsOn() || !pce::hud::IsFieldFree() || wld::fld::npc::g_Manager == nullptr || portSpeechWindowUp() != 0) {
        return false;
    }
    const wld::chr::Chr* mario = nullptr;
    for (const wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        mario = &chr;
        break;
    }
    wld::fld::npc::Npc* nearest = nullptr;
    f32 least = DISTANCE * DISTANCE;
    for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
        auto& npc = static_cast<wld::fld::npc::Npc&>(chr);
        // (one whom Mario talks to is no foe)
        const bool isTalker = npc.m_ActionWork.m_Actions[wld::fld::npc::ACTION_TYPE_TALK].m_FuncName.empty() == false;
        if (mario == nullptr || isTalker || !npc.m_IsEnemy || npc.m_Dead || npc.m_BattleSetData.m_Group == nullptr || !npc.isVisible()) {
            continue;
        }
        const f32 distance = (npc.m_Position - mario->m_Position).LengthSquared();
        if (distance < least) {
            least = distance;
            nearest = &npc;
        }
    }
    if (nearest == nullptr) {
        return false;
    }
    const std::u16string group = GetGroupText(nearest->m_BattleSetData.m_Group);
    math::Vec3 head = nearest->m_Position;
    head.set_y(head.get_y() + nearest->m_HitHeight);
    if (group.empty()) {
        return false;
    }
    s_Card.at = head;
    s_Card.feet = s_Card.head = mario->m_Position;
    s_Card.head.set_y(s_Card.head.get_y() + 4.8f);
    static std::u16string s_Said;
    s_Card.text = pce::shared::ToUtf8(group);
    if (group != s_Said) {
        s_Said = group;
        portDiscoverUsed("fight_preview");
        portSpeechMenu((std::string(portTrGame("In this fight")) + ": " + s_Card.text).c_str());
    }
    return true;
}

bool Step() {
    // (it waits while a notice stands in its place)
    const bool isFree = s_Card.right <= s_Card.left || portUiNoticeCovers(s_Card.left, s_Card.bottom, s_Card.right, s_Card.top, nullptr) == 0;
    s_Card.age = std::clamp(s_Card.age + (Find() && isFree ? 1 : -1), 0, FADE);
    return s_Card.age > 0 && pce::hud::IsFieldFree();
}

void Draw() {
    f32 x, y, feetX, feetY, headX, headY;
    if (!ToKit(s_Card.at, &x, &y)) {
        return;
    }
    const f32 alpha = static_cast<f32>(s_Card.age) / FADE, scale = 0.6f * portUiReadScale(), edge = portUiSafeHalfWidth() - 8.0f;
    const char* const head = portUiGameText("In this fight");
    const f32 width = std::min(std::max(portUiTextWidth(s_Card.text.c_str(), scale), portUiTextWidth(head, scale * 0.85f)) + 24.0f, 320.0f);
    const f32 height = 24.0f * scale * static_cast<f32>(portUiTextLines(scale, width - 24.0f, s_Card.text.c_str()) + 1) + 18.0f;
    const f32 left = std::clamp(x - width * 0.5f, -edge, edge - width);
    f32 top = y + height + 6.0f;
    // Where the edge has pushed it across Mario it goes up over his head.
    if (ToKit(s_Card.feet, &feetX, &feetY) && ToKit(s_Card.head, &headX, &headY) && feetX + 24.0f > left && feetX - 24.0f < left + width &&
        top - height < headY + 6.0f && top > feetY) {
        top = headY + 6.0f + height;
    }
    top = std::min(top, portUiSafeTop() - 8.0f);
    s_Card.left = left;
    s_Card.right = left + width;
    s_Card.top = top;
    s_Card.bottom = top - height;
    portUiWindowKind(PORT_UI_WIN_HUD, left, top, width, height, PORT_UI_WHITE, alpha);
    portUiText(left + 12.0f, top - 8.0f, scale * 0.85f, portUiFade(PORT_UI_DIM, alpha), PORT_UI_LEFT, width - 24.0f, head);
    portUiText(left + 12.0f, top - 8.0f - 24.0f * scale * 0.85f, scale, portUiFade(PORT_UI_INK, alpha), PORT_UI_LEFT, width - 24.0f, s_Card.text.c_str());
}

pce::paper_cut::KitWindow s_Window(Step, Draw);

}  // namespace
