// A line of text over the picture, drawn by features/hud. The game's own small window for it, "Info_GetKeyItem", stands in
// its tables, but its file isn't in the game.
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "hud/hud.h"
#include "msg/manager.h"
#include "paper_cut/field_game.h"
#include "pce/testing.h"
#include "port/ui_kit.h"
#include "shared/shared.h"
#include "tools.h"

namespace pce {
namespace tools {
namespace {

const f32 MARGIN = 24.0f;
const f32 ROW_HEIGHT = 58.0f;
const f32 SIZE = 32.0f;

struct Notice {
    std::u16string text;
    std::string shown;  // the same as UTF-8, for Paper Cut's windows
    int number, frames;
};
std::vector<Notice> s_Notices;

/** As long as reading it takes (Paper Cut's portSaveStateStatus): three seconds, or about 15 letters a second. */
int GetNoticeFrames(const std::u16string& text) { return std::max(180, 120 + static_cast<int>(text.size()) * 4); }

const int WAIT_MOST = 1200;  // 20 seconds: a scene that talks on and on doesn't keep them for good

/** Whether the game shows a message, whose window stands where the notices do. */
bool IsMessageUp() {
    if (msg::g_Manager != nullptr) {
        for (const msg::Message& message : msg::g_Manager->m_Messages) {
            if (message.m_Label[0] != '\0') {
                return true;
            }
        }
    }
    return false;
}

/** The title and the list of files have notices too, as in Paper Cut. */
bool IsPlaceForNotices() { return IsInGame() || field::IsAtTitle(); }

/** What has just happened, in Paper Cut's own notices at the top: they stack with those of its features and keep off the HUD. */
void PostNotices() {
    if (!IsPlaceForNotices()) {
        s_Notices.clear();
        return;
    }
    static int s_Waited = 0;
    s_Waited = !s_Notices.empty() && IsMessageUp() ? s_Waited + 1 : 0;
    if (s_Waited > 0 && s_Waited < WAIT_MOST) {
        return;
    }
    for (size_t i = 0; i < s_Notices.size();) {
        Notice& notice = s_Notices[i];
        portUiPostNotice(("notice-" + std::to_string(notice.number)).c_str(), PORT_UI_AT_TOP, 0, portUiGameTextMade(notice.shown.c_str()));
        if (--notice.frames <= 0) {
            s_Notices.erase(s_Notices.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            i++;
        }
    }
}
const bool s_IsPosting = (portUiAddPoster(PostNotices), true);

struct Shown {
    std::u16string text;
    Corner corner;
    int row;
};
std::vector<Shown> s_Shown;  // the lines of this frame

hud::Painter s_Painter([](hud::Canvas& canvas) {
    for (const Shown& line : s_Shown) {
        const bool isLeft = line.corner == CORNER_TOP_LEFT || line.corner == CORNER_BOTTOM_LEFT;
        const bool isTop = line.corner == CORNER_TOP_LEFT || line.corner == CORNER_TOP_RIGHT;
        const f32 fromEdge = MARGIN + ROW_HEIGHT * line.row;
        hud::TextStyle style;
        style.size = SIZE;
        style.align = isLeft ? hud::ALIGN_LEFT : hud::ALIGN_RIGHT;
        canvas.plate(isLeft ? MARGIN : hud::WIDTH - MARGIN, isTop ? fromEdge : hud::HEIGHT - fromEdge - ROW_HEIGHT, line.text, style);
    }
    s_Shown.clear();
});

}  // namespace

void ScreenLine::show(const std::u16string& text, Corner corner, int row) {
    m_Text = text;
    m_Corner = corner;
    m_Row = row;
    m_IsWanted = true;
}

void ScreenLine::update() {
    if (!m_IsWanted || !IsInGame()) {
        m_Said.clear();
        return;
    }
    s_Shown.push_back({m_Text, m_Corner, m_Row});
    if (m_Said != m_Text) {
        m_Said = m_Text;
        testing::Say("line", m_Text);
    }
}

void Notify(const std::u16string& text) {
    if (text.empty() || !IsPlaceForNotices()) {
        return;
    }
    testing::Say("news", text);
    for (Notice& notice : s_Notices) {
        if (notice.text == text) {  // said again: it only stays longer
            notice.frames = GetNoticeFrames(text);
            return;
        }
    }
    if (s_Notices.size() >= 3) {
        s_Notices.erase(s_Notices.begin());
    }
    static int s_Number = 0;
    s_Notices.push_back({text, shared::ToUtf8(text), s_Number++, GetNoticeFrames(text)});
}

void HideNotice() { s_Notices.clear(); }

}  // namespace tools
}  // namespace pce
