// Battle pop-ups: a status that an attack fails to give bounces off with "Resisted", and the icons of the statuses stay up
// during the moves. The game itself says "Guard" and "Superguard".
#include "encore/battle_popups.h"

#include <algorithm>
#include <vector>

#include "battle_ui/battle_ui.h"
#include "hud/hud.h"
#include "names.h"
#include "paper_cut/fights_rules.h"
#include "paper_cut/text_tags.h"
#include "port/tr.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"

namespace battle_info {
namespace {

using namespace pce;

// The game shows 30 pictures a second.
const int FRAMES = 30, HOP_FRAMES = 6, BOUNCE_FRAMES = 10, KNOCK_FRAMES = 12;
const f32 HOP = 68.0f, STRIP_SCALE = 0.8f, STRIP_HEIGHT = 52.0f, ICON_SCALE = 0.8f, ICON_UP = 62.0f;
const f32 TOP_MIN = 200.0f;  // under the status bar, with the icon
const size_t POPUPS_MAX = 8;

struct Popup {
    math::Vec3 place{0.0f, 0.0f, 0.0f};  // on the stage
    s32 icon = -1;
    int age = 0;
};
std::vector<Popup> s_Popups;

bool IsOn() { return fights::GetRule("battle_popups") != 0; }

hud::Updater s_Show([] {
    if (!hud::IsInBattle()) {
        s_Popups.clear();
        return;
    }
    static battle_ui::Marks s_Strips("Battle_TargetName"), s_Icons("Battle_Balloon_Condition");
    static const std::u16string s_Text = paper_cut::ToGameText(portTrGame("Resisted"));
    const f32 width = battle_ui::MeasureStrip(s_Text, STRIP_SCALE);
    std::vector<hud::Point> places;
    for (Popup& popup : s_Popups) {
        const int age = popup.age++;
        hud::Point at;
        if (!hud::ProjectBattle(popup.place, &at)) {
            continue;
        }
        // Up with a hop, and a small bounce.
        const f32 rise = age < HOP_FRAMES ? HOP * static_cast<f32>(age) / HOP_FRAMES
                                          : HOP + (age < BOUNCE_FRAMES ? static_cast<f32>(BOUNCE_FRAMES - age) * 2.8f : 0.0f);
        at.y = std::max(at.y - rise, TOP_MIN);
        at.x = std::min(std::max(at.x, width * 0.5f + 12.0f), hud::WIDTH - width * 0.5f - 12.0f);
        // One that would lie on another stands on top of it.
        for (size_t i = 0; i < places.size(); i++) {
            if (fabsf(places[i].x - at.x) < width && fabsf(places[i].y - at.y) < STRIP_HEIGHT + ICON_UP) {
                at.y = places[i].y - STRIP_HEIGHT - ICON_UP;
                i = static_cast<size_t>(-1);
            }
        }
        const size_t number = places.size();
        places.push_back(at);
        battle_ui::SetStrip(s_Strips.get(number), at, width, STRIP_SCALE, s_Text, false);
        if (popup.icon >= 0) {
            const f32 knocked = static_cast<f32>(std::max(KNOCK_FRAMES - age, 0));
            battle_ui::Mark& icon = s_Icons.get(number);
            icon.turned(-knocked * 3.0f);
            battle_ui::SetIcon(icon, {at.x + knocked * 6.0f, at.y - ICON_UP}, ICON_SCALE, popup.icon);
        }
    }
    s_Popups.erase(std::remove_if(s_Popups.begin(), s_Popups.end(), [](const Popup& popup) { return popup.age >= FRAMES; }), s_Popups.end());
});

}  // namespace
}  // namespace battle_info

void pce_StatusIsResisted(wld::btl::unit::BTLUNIT* unit, s32 status) {
    using namespace battle_info;
    if (unit != nullptr) {
        NoteResisted(unit, status);
    }
    if (!IsOn() || unit == nullptr || pce::battle_ui::GetStatusIcon(status) < 0) {
        return;
    }
    if (s_Popups.size() >= POPUPS_MAX) {
        s_Popups.erase(s_Popups.begin());
    }
    Popup popup;
    popup.place = unit->m_Position;
    popup.place.set_x(popup.place.get_x() + static_cast<f32>(unit->m_StatusIconOffsetX) * unit->m_StatusMg);
    popup.place.set_y(popup.place.get_y() + static_cast<f32>(unit->m_StatusIconOffsetY) * unit->m_StatusMg);
    popup.icon = pce::battle_ui::GetStatusIcon(status);
    s_Popups.push_back(popup);
}

bool pce_KeepsStatusIcons() { return battle_info::IsOn(); }
