// Paper Cut's wheel of the partners (port/settings/features/partner_wheel.cpp): a ring of windows with their faces round the
// picture's middle. The stick points at one, letting L go takes that partner, and Y turns to the next ring: each linked game's
// partners and Luigi's have one of their own. What opens it, holds Mario and changes the partner stays the game's wheel's.
#include "encore/paper_wheel.h"

#include <math.h>

#include <algorithm>
#include <string>
#include <vector>

#include "hid/manager.h"
#include "paper_cut/game_pictures.h"
#include "paper_cut/linked_members.h"
#include "port/members.h"
#include "port/settings.h"
#include "port/text_scale.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "snd/fade.h"
#include "snd/snd.h"

namespace pce {
namespace partner_wheel {
namespace {

const char GROUP[] = "partnerwheel";
const float TURN = 6.28318531f, DEAD_ZONE = 0.4f;
const float RING = 144.0f, SLOT = 58.0f;  // in the 480 lines of ui_kit.h
const float AWAY = 1.0e6f;                // where the game's own wheel stands meanwhile: out of the picture

enum Set { SET_MARIO, SET_PM64, SET_PIXLS, SET_LUIGI, SET_COUNT };
const char* const SET_NAMES[SET_COUNT] = {"Thousand-Year Door", "Paper Mario 64", "Super Paper Mario", "Luigi's partners"};

struct Entry {
    int member;  // as Paper Cut counts them (port/members.h)
    int at;      // the place in the game's wheel
};

struct Wheel {
    std::vector<Entry> sets[SET_COUNT];
    int set = SET_MARIO;
    int choice = -1;
    int frames = 0;  // that it is still drawn: it goes with the game's
} s_Wheel;

int* s_Look = nullptr;

int GetSet(int member) {
    return member >= PORT_MEMBER_LUIGI_FIRST ? SET_LUIGI
           : member >= PORT_MEMBER_PIXL_FIRST ? SET_PIXLS
           : member >= PORT_MEMBER_PM64_FIRST ? SET_PM64
                                              : SET_MARIO;
}

void Collect(const ui::hud::PartySelect& wheel) {
    for (std::vector<Entry>& set : s_Wheel.sets) {
        set.clear();
    }
    for (int i = 0; i < wheel.m_Count; i++) {
        for (const int member : linked::GetChoices(wheel.m_Party[i])) {
            s_Wheel.sets[GetSet(member)].push_back({member, i});
        }
    }
}

/** The ring that has this one, with him pointed at. */
void PointAt(int member) {
    s_Wheel.set = GetSet(member);
    const std::vector<Entry>& set = s_Wheel.sets[s_Wheel.set];
    const auto found = std::find_if(set.begin(), set.end(), [member](const Entry& entry) { return entry.member == member; });
    s_Wheel.choice = found != set.end() ? static_cast<int>(found - set.begin()) : -1;
}

int GetNextSet() {
    int next = s_Wheel.set;
    do {
        next = (next + 1) % SET_COUNT;
    } while (s_Wheel.sets[next].empty() && next != s_Wheel.set);
    return next;
}

/** The place that the left stick, or else the right one, points at: 0 at the top and on clockwise; -1 at rest. */
int GetStickPlace(int count) {
    const float32x4_t& sticks = hid::g_Manager->m_Sticks;
    const float left[2] = {sticks[0], sticks[1]}, right[2] = {sticks[2], sticks[3]};
    const float* const stick = left[0] * left[0] + left[1] * left[1] >= DEAD_ZONE * DEAD_ZONE ? left : right;
    if (count <= 0 || stick[0] * stick[0] + stick[1] * stick[1] < DEAD_ZONE * DEAD_ZONE) {
        return -1;
    }
    const float angle = atan2f(stick[0], stick[1]);
    return static_cast<int>(floorf((angle < 0.0f ? angle + TURN : angle) / (TURN / static_cast<float>(count)) + 0.5f)) % count;
}

void Draw(int isPageOpen) {
    if (s_Wheel.frames <= 0 || isPageOpen != 0) {
        return;
    }
    s_Wheel.frames--;
    const std::vector<Entry>& set = s_Wheel.sets[s_Wheel.set];
    const int count = static_cast<int>(set.size());
    if (count == 0) {
        return;
    }
    const float slot = std::min(SLOT, RING * sinf(TURN * 0.5f / static_cast<float>(std::max(count, 2))) * 1.7f);
    const float half = slot * 0.6f + 12.0f;
    portUiPostRing(GROUP, 0.0f, 0.0f, RING + half, RING - half, 1.0f, PORT_UI_WHEEL_RING, PORT_UI_WHEEL_DIM);
    for (int i = 0; i < count; i++) {
        const float angle = TURN * static_cast<float>(i) / static_cast<float>(count);
        const float x = sinf(angle) * RING, y = cosf(angle) * RING;
        const bool isChosen = i == s_Wheel.choice;
        const float size = slot * (isChosen ? 1.18f : 1.0f);
        portUiPostWindow(GROUP, x - size * 0.5f, y + size * 0.5f, size, size, isChosen ? 0xFFE890FFu : PORT_UI_WHITE);
        const int member = set[i].member;
        const int icon = member < PORT_MEMBER_PM64_FIRST ? portUiHudPartnerIcon(member) : paper_cut::ICON_FRIENDS + member;
        portUiPostIcon(GROUP, x, y + 1.0f, icon, size / 30.0f, 0xFFu);
        if (isChosen) {
            portUiPostCursor(GROUP, x - size * 0.5f - 2.0f, y);
        }
    }
    const float scale = 0.6f * portUiReadScaleMm(2.2f), room = RING * 1.5f;
    const std::string name = s_Wheel.choice >= 0 && s_Wheel.choice < count ? linked::GetName(set[s_Wheel.choice].member) : portTr(SET_NAMES[s_Wheel.set]);
    const float width = std::min(room, std::max(portUiMeasure(name.c_str(), scale), 90.0f)) + 24.0f;
    portUiPostWindow(GROUP, -width * 0.5f, -76.0f, width, 24.0f * scale + 14.0f, PORT_UI_WHITE);
    portUiPostText(GROUP, 0.0f, -82.0f, scale, PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, room, name.c_str());
    const int next = GetNextSet();
    if (next != s_Wheel.set) {
        const std::string text = std::string("{Y} ") + portTr(SET_NAMES[next]);
        const char* const shown = portUiGameText(text.c_str());
        const float wide = std::min(portUiMeasure(shown, 0.5f), 260.0f) + 24.0f;
        const float x = portUiSafeHalfWidth() - 20.0f - wide, y = portUiSafeBottom() + 66.0f;  // (over "Go Alone")
        portUiPostWindow(GROUP, x, y, wide, 24.0f, PORT_UI_WHITE);
        portUiPostText(GROUP, x + wide * 0.5f, y - 5.0f, 0.5f, PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, wide - 24.0f, shown);
    }
}

const bool s_IsAdded = [] {
    static const char* const LOOKS[] = {"This game's ring", "Paper Cut's wheel"};
    s_Look = portSettingsDeclare("partner_wheel_look", 0, 0, 1);
    portSettingsAddChoice("Controls", "Partner wheel",
                          "What L opens. The ring turns left and right. On the wheel the stick points at a partner, and {Y} "
                          "turns to the partners of the next linked game.",
                          0, "partner_wheel_look", LOOKS, 2, "partner wheel ring radial swap switch quick select L");
    portSettingsAddOverlay(Draw, [](const void*) { return 0; });
    return true;
}();

}  // namespace
}  // namespace partner_wheel
}  // namespace pce

bool pce_PaperWheel(ui::hud::PartySelect& wheel) {
    using namespace pce::partner_wheel;
    if (*s_Look == 0) {
        return false;
    }
    const bool isNew = s_Wheel.frames <= 0;
    s_Wheel.frames = 3;
    if (wheel.m_Layer.m_Model != nullptr) {
        wheel.m_Layer.m_Model->m_Translate = float32x4_t{AWAY, AWAY, 0.0f, 0.0f};
    }
    Collect(wheel);
    if (isNew) {
        PointAt(linked::GetWorn(wheel.m_Party[wheel.m_Cursor]));
    }
    const int before = s_Wheel.set * 100 + s_Wheel.choice;
    if ((hid::g_Manager->m_PadTrigger & hid::PAD_Y) != 0) {
        s_Wheel.set = GetNextSet();
        s_Wheel.choice = -1;
        wheel.m_HadInput = true;
    }
    const std::vector<Entry>& set = s_Wheel.sets[s_Wheel.set];
    if (const int place = GetStickPlace(static_cast<int>(set.size())); place >= 0) {
        s_Wheel.choice = place;
        wheel.m_HadInput = true;
    }
    if (s_Wheel.set * 100 + s_Wheel.choice != before) {
        snd::se::Play("", "SE_SYS_PartyChange_Slide", snd::Fade(0.0f), 0.0f, 1.0f);
    }
    if (s_Wheel.choice < 0 || s_Wheel.choice >= static_cast<int>(set.size())) {
        // Nobody: letting go leaves everything as it is.
        for (int i = 0; i < wheel.m_Count; i++) {
            wheel.m_Cursor = wheel.m_Party[i] == pouch::g_PouchData->followingParty ? i : wheel.m_Cursor;
        }
        return true;
    }
    const Entry& entry = set[s_Wheel.choice];
    wheel.m_Cursor = entry.at;
    const bool isTaken = (hid::g_Manager->m_PadHold & hid::PAD_L) == 0 || (hid::g_Manager->m_PadTrigger & hid::PAD_X) != 0;
    if (isTaken && wheel.m_HadInput) {
        linked::Wear(wheel.m_Party[entry.at], entry.member);
    }
    return true;
}
