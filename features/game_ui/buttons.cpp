// Buttons, the hand, the help window, the scroll bar, the sounds and the pointer (game_ui.h).
#include <math.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_map>

#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui.h"
#include "gfx/lct/locator.h"
#include "hid/manager.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "paper_cut/text_tags.h"
#include "pce/mouse.h"
#include "pce/touch.h"
#include "gfx/shapes/text_pane.h"
#include "snd/fade.h"
#include "snd/manager.h"
#include "sheets.h"
#include "snd/snd.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"
#include "ui/manager.h"

namespace pce {
namespace game_ui {

// ---------------------------------------------------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------------------------------------------------

const ButtonKind KEY = {
    "Btn_Common_Log", 670.0f, 110.0f,
    "Txt_Btn", "Txt_Btn_Sdw", "MainMenuLog_Btn01",
    0.0f, 520.0f, msg::DRAW_FLAG_CENTERED,
    0.0f, 0.0f,
    "Btn_Common_Log_Default", "Btn_Common_Log_Select", nullptr, nullptr,
    {{"Btn_Common_Log_Unlock", 1}},
    {},
};

// The value goes to the right end of the name's own text place, which is 920 wide.
const ButtonKind ROW = {
    "Btn_Select_SoundGallery", 1080.0f, 110.0f,
    "Txt_", nullptr, "MainMenuLog_Gallery_Sound_Title_000",
    0.0f, 900.0f, msg::DRAW_FLAG_ORIGIN_MIDDLE,
    910.0f, 320.0f,
    "Btn_Select_SoundGallery_Default", "Btn_Select_SoundGallery_Select", "Btn_Select_SoundGallery_Disable", "Btn_Select_SoundGallery_DisableSelect",
    {{"Btn_Select_SoundGallery_Icon_Off", 1}, {"Btn_Select_SoundGallery_Icon_Stop", 2}},
    {"Icon_Music_Anm", "Icon_Music", "Txt_SoundOn"},
};

bool Place::isHit(f32 px, f32 py) const { return fabsf(px - x) <= width * 0.5f && fabsf(py - y) <= height * 0.5f; }

void Button::set(const std::u16string& name, const std::u16string& value, f32 x, f32 y, f32 scaleX, f32 scaleY, bool isSelected, bool isDim) {
    m_Name = name;
    m_Value = value;
    m_X = x;
    m_Y = y;
    m_ScaleX = scaleX;
    m_ScaleY = scaleY;
    m_IsSelected = isSelected;
    m_IsDim = isDim;
    m_IsShown = true;
}

Place Button::getPlace() const { return {m_X, m_Y, m_Kind.width * m_ScaleX, m_Kind.height * m_ScaleY}; }

bool Button::getHandPlace(f32* x, f32* y) {
    const gfx::lct::Locator* const place = m_WasShown ? layer.findLocator("Lct_C_") : nullptr;
    *x = place != nullptr ? place->m_WorldPos.GetX() : 0.0f;
    *y = place != nullptr ? place->m_WorldPos.GetY() : 0.0f;
    return *x != 0.0f || *y != 0.0f;  // (0, 0: not worked out yet; no button's hand is in the middle of the picture)
}

void Button::draw(const ui::Layer* sheet) {
    if (!IsBuilt(layer)) {
        return;
    }
    if (sheet != nullptr) {
        layer.m_Matrix = sheet->m_Matrix;
    }
    const bool isShown = m_IsShown && (sheet == nullptr || sheet->isShown());
    if (!isShown) {
        if (m_WasShown) {
            layer.hide();
            m_WasShown = false;
        }
        layer.update();
        return;
    }
    SetPlace(layer, m_X, m_Y, m_Depth + (m_IsSelected ? 14.0f : 10.0f), m_ScaleX, m_ScaleY);
    if (!m_WasShown) {
        m_WasShown = true;
        m_IsPrinted = false;
        m_Anim = nullptr;
        layer.show();
        layer.playPartAnim("Lct_New", "Info_New_Off", 0, false, false, false);
        for (const ButtonKind::Start& start : m_Kind.starts) {
            layer.playAnim(start.anim, start.channel, false, false, false);
        }
        for (const char* part : m_Kind.hidden) {
            layer.hideLocator(part);
        }
    }
    const char* anim = m_IsSelected ? m_Kind.selected : m_Kind.normal;
    if (m_IsDim && m_Kind.dim != nullptr) {
        anim = m_IsSelected ? m_Kind.dimSelected : m_Kind.dim;
    }
    if (m_Anim != anim) {
        m_Anim = anim;
        layer.playAnim(anim, 0, false, false, false);
    }
    if (!m_IsPrinted || m_ShownName != m_Name || m_ShownValue != m_Value || m_WasDim != m_IsDim) {
        const f32 stretch = m_ScaleX / m_ScaleY;
        std::vector<Words> words;
        f32 nameRoom = m_Kind.nameRoom;
        if (!m_Value.empty() && m_Kind.valueRoom > 0.0f) {
            // A long value gets half the room.
            const std::u16string value = Cut(m_Value, 34);
            const f32 valueRoom = CountLetters(value) > 20 ? m_Kind.nameRoom * 0.52f : m_Kind.valueRoom;
            words.push_back({value, m_Kind.valueX, valueRoom, msg::DRAW_FLAG_ORIGIN_MIDDLE | msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT});
            nameRoom -= valueRoom + 10.0f;
        }
        words.push_back({m_Name, m_Kind.nameX, nameRoom, m_Kind.nameFlags});
        if (m_Kind.shadow != nullptr) {
            Print(layer, nullptr, m_Kind.shadow, m_Kind.style, words, stretch);
        }
        m_IsPrinted = Print(layer, nullptr, m_Kind.node, m_Kind.style, words, stretch, m_IsDim);
        m_ShownName = m_Name;
        m_ShownValue = m_Value;
        m_WasDim = m_IsDim;
    }
    layer.update();
}

// ---------------------------------------------------------------------------------------------------------------------
// The hand
// ---------------------------------------------------------------------------------------------------------------------

void Hand::pointAt(f32 x, f32 y, f32 z) {
    if (!IsBuilt(m_Layer)) {
        return;
    }
    if (!m_IsShown) {
        m_IsShown = true;
        m_X = x;
        m_Y = y;
        m_Layer.show();
        m_Layer.playAnim("Cursor_Finger1_Loop", 0, false, false, false);
    }
    m_X += (x - m_X) * 0.5f;
    m_Y += (y - m_Y) * 0.5f;
    SetPlace(m_Layer, m_X, m_Y, z);
}

void Hand::hide() {
    if (m_IsShown) {
        m_IsShown = false;
        m_Layer.hide();
    }
}

void Hand::draw() {
    if (IsBuilt(m_Layer)) {
        m_Layer.update();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The help window
// ---------------------------------------------------------------------------------------------------------------------

namespace {

/** What the help window said for the game (its Start menu, or a list of items) before a page over that took it. */
struct GameHelp {
    bool isKept = false;
    const void* owner = nullptr;
    std::string texts[3];
    s32 needBp = -1;
    bool hasHands = false, hasShine = false;
} s_GameHelp;

const f32 HELP_WIDTH = 900.0f;  // of its text place, 920 wide

size_t GetStep(const std::u16string& text, size_t i) {
    if (text[i] == LMS_CHAR_TAG && i + 3 < text.size()) {
        return 4 + text[i + 3] / 2;
    }
    return text[i] == LMS_CHAR_TAG_END ? 3 : 1;
}

/** The text on lines that fit the window, broken between words; a form feed starts a page (two lines) of its own. */
std::u16string WrapHelp(ui::hud::Explain* explain, const std::u16string& text) {
    ui::UI* const ui = explain->m_Layer.findUI("Txt_Explain");
    msg::TextWriter* const writer = ui != nullptr && ui->m_TextPane.get() != nullptr ? ui->m_TextPane.get()->m_Writer.get() : nullptr;
    if (writer == nullptr) {
        return text;
    }
    std::u16string out;
    int lines = 0;
    size_t start = 0, space = std::u16string::npos;  // of the line
    const auto endLine = [&] {
        out += u'\n';
        lines++;
        start = out.size();
        space = std::u16string::npos;
    };
    for (size_t i = 0; i < text.size();) {
        const char16_t c = text[i];
        if (c == u'\f' || c == u'\n') {
            endLine();
            if (c == u'\f' && lines % 2 != 0) {
                endLine();
            }
            i++;
            continue;
        }
        const size_t step = GetStep(text, i);
        if (c == u' ') {
            space = out.size();
        }
        out.append(text, i, step);
        i += step;
        nn::font::Rectangle rect = {};
        writer->CalcStringRect(&rect, msg::AsU16(out.c_str() + start), static_cast<s32>(out.size() - start));
        if (fabsf(rect.GetWidth()) <= HELP_WIDTH) {
            continue;
        }
        if (space != std::u16string::npos) {
            out[space] = u'\n';
            start = space + 1;
            lines++;
            space = std::u16string::npos;
        } else if (out.size() - start > step) {
            // Words without spaces between them (Japanese, Chinese): before the last letter.
            out.insert(out.size() - step, 1, u'\n');
            start = out.size() - step;
            lines++;
        }
    }
    while (!out.empty() && out.back() == u'\n') {
        out.pop_back();
    }
    return out;
}

ui::hud::Explain* GetExplain() {
    ui::hud::Explain* const explain = ui::g_Manager != nullptr ? ui::g_Manager->m_Explain : nullptr;
    return explain != nullptr && explain->m_LayoutReady ? explain : nullptr;
}

}  // namespace

std::u16string WrapHelp(const std::u16string& text) {
    ui::hud::Explain* const explain = GetExplain();
    return explain != nullptr ? WrapHelp(explain, text) : text;
}

bool IsStartMenuUp() { return ui::hud::g_WinWork.openStep == ui::hud::WIN_OPEN_STEP_RUN; }

void ShowHelp(const std::u16string& text, bool isOverMenu) {
    ui::hud::Explain* const explain = GetExplain();
    if (explain == nullptr) {
        return;
    }
    if (text.empty()) {
        HideHelp();
        return;
    }
    // The window only takes labels, so each text gets one, once.
    static std::unordered_map<std::u16string, std::string> s_Labels;
    std::string& label = s_Labels[text];
    if (label.empty()) {
        label = "pc_game_ui_" + std::to_string(s_Labels.size());
        // The game loads the pictures of the buttons with a file: before that a button is a letter of the font.
        features::SetText(label, WrapHelp(explain, features::IsInGame() ? text : paper_cut::ToLetters(text)));
    }
    if (IsStartMenuUp() && !isOverMenu) {
        ui::hud::winExplainSet(&ui::hud::g_WinWork, 0, label.c_str(), "", "", -1);
    } else if (explain->m_Texts[0] != label) {
        if ((explain->m_Shown || IsStartMenuUp()) && explain->m_Texts[0].compare(0, 11, "pc_game_ui_") != 0) {
            s_GameHelp.isKept = !explain->m_Texts[0].empty();
            s_GameHelp.owner = explain->m_Owner;
            for (int i = 0; i < 3; i++) {
                s_GameHelp.texts[i] = explain->m_Texts[i];
            }
            s_GameHelp.needBp = explain->m_NeedBp;
            s_GameHelp.hasHands = explain->m_ShowHands;
            s_GameHelp.hasShine = explain->m_ShowShine;
        }
        explain->m_NeedBp = -1;
        explain->m_ShowHands = explain->m_ShowShine = false;
        explain->setTexts(nullptr, label.c_str(), "", "");
        explain->updateTexts();
    }
    if (!explain->m_Shown) {
        s_GameHelp.isKept = s_GameHelp.isKept && IsStartMenuUp();  // (the game has closed its own meanwhile)
        explain->m_InRequested = true;
        explain->m_Layer.playAnim("Wdw_Explain_In", 2, false, false, false);
        explain->m_HeldByMenu = IsStartMenuUp();
        explain->m_Shown = true;
    }
}

void HideHelp() {
    ui::hud::Explain* const explain = GetExplain();
    if (explain == nullptr || !explain->m_Shown || explain->m_Texts[0].compare(0, 11, "pc_game_ui_") != 0) {
        return;  // (what it says is the game's again already)
    }
    if (s_GameHelp.isKept) {
        explain->m_NeedBp = s_GameHelp.needBp;
        explain->m_ShowHands = s_GameHelp.hasHands;
        explain->m_ShowShine = s_GameHelp.hasShine;
        explain->setTexts(s_GameHelp.owner, s_GameHelp.texts[0].c_str(), s_GameHelp.texts[1].c_str(), s_GameHelp.texts[2].c_str());
        explain->updateTexts();
    } else if (!IsStartMenuUp()) {
        explain->out(1);
    }
    s_GameHelp.isKept = false;
}

namespace {

/**
 * Over the title there is no window for explanations yet: the game makes it with a file. So the pages there get one of the same
 * kind, which goes with them.
 */
std::unique_ptr<ui::hud::Explain> s_TitleHelp;

void DropTitleHelp() {
    if (s_TitleHelp != nullptr && ui::g_Manager != nullptr && ui::g_Manager->m_Explain == s_TitleHelp.get()) {
        ui::g_Manager->m_Explain = nullptr;
    }
    s_TitleHelp.reset();
}

void RunTitleHelp() {
    const bool isWanted = (IsSheetOpen() || IsListOpen()) && !features::IsInGame() && ui::g_Manager != nullptr && GetScene() != nullptr;
    if (!isWanted || (s_TitleHelp != nullptr && ui::g_Manager->m_Explain != s_TitleHelp.get())) {
        DropTitleHelp();
        return;
    }
    if (s_TitleHelp == nullptr) {
        if (ui::g_Manager->m_Explain != nullptr) {
            return;
        }
        s_TitleHelp = std::make_unique<ui::hud::Explain>(ui::g_Manager);
        s_TitleHelp->m_ControlEnabled = false;  // (the stick that it asks is a file's)
        ui::g_Manager->m_Explain = s_TitleHelp.get();
    }
    ui::hud::Explain& help = *s_TitleHelp;
    static bool s_WasTilted = false;
    const f32 tilt = hid::g_Manager != nullptr ? reinterpret_cast<const f32*>(&hid::g_Manager->m_Sticks)[3] : 0.0f;
    if (fabsf(tilt) < 0.5f) {
        s_WasTilted = false;
    } else if (!s_WasTilted && help.m_Shown) {
        s_WasTilted = true;
        const s32 to = help.m_Line + (tilt > 0.0f ? -2 : 2);
        if (to >= 0 && to < help.m_LineCount) {
            help.m_Line = to;
            help.updateTexts();
        }
    }
    help.update();
    if (help.m_LayoutReady && help.m_Layer.m_Model != nullptr) {
        SetPlace(help.m_Layer, 0.0f, 0.0f, GetPageDepth(true));  // over the cards of the files too
    }
}
features::EachFrame s_TitleHelpFrame(RunTitleHelp);
SceneEnd s_TitleHelpEnd(DropTitleHelp);

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// The scroll bar and the sounds
// ---------------------------------------------------------------------------------------------------------------------

void SetScrollBar(ui::Layer& layer, const char* part, const char* name, int first, int count, int seen) {
    ui::BindModel* const model = part != nullptr ? layer.findPartModel(part) : layer.m_Model;
    if (model != nullptr) {
        ui::hud::winScrollBar(model, first, count, seen, name);
    }
}

void Play(Sound sound) {
    static const char* const s_Names[] = {"SE_SYS_Menu_Cursor", "SE_SYS_Menu_Decide",      "SE_SYS_Menu_Cancel",
                                          "SE_SYS_Menu_NG",     "SE_SYS_Window_Item_Open", "SE_SYS_Window_Close"};
    if (snd::Manager::s_Instance != nullptr) {
        snd::se::Play("", s_Names[sound], snd::Fade(0.0f), 0.0f, 1.0f);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The mouse and a finger
// ---------------------------------------------------------------------------------------------------------------------

Pointer ReadPointer(f32 step) {
    const f32 TAP_ROOM = 24.0f, SWIPE = 220.0f;
    static struct {
        bool isDown = false, isDrag = false;
        f32 startX = 0.0f, startY = 0.0f, rowY = 0.0f;
    } s_Finger;
    Pointer p;
    const input::Mouse mouse = input::TakeMouse();
    if (mouse.isOverPicture) {
        p.x = mouse.x * 960.0f;
        p.y = mouse.y * 540.0f;
        p.isHover = mouse.hasMoved;
        p.isPress = mouse.clicks[input::Mouse_Left] > 0;
        p.isMouse = true;
    }
    p.isBack = mouse.clicks[input::Mouse_Right] > 0;
    p.rows = mouse.wheel;
    input::TouchPointerEvent event;
    while (input::TakeTouchPointer(&event)) {
        const f32 x = (event.x - 0.5f) * 1920.0f, y = (0.5f - event.y) * 1080.0f;
        if (event.type == input::TouchPointerEvent::Down) {
            s_Finger.isDown = true;
            s_Finger.isDrag = false;
            s_Finger.startX = x;
            s_Finger.startY = s_Finger.rowY = y;
            continue;
        }
        if (!s_Finger.isDown) {
            continue;
        }
        if (fabsf(x - s_Finger.startX) > TAP_ROOM || fabsf(y - s_Finger.startY) > TAP_ROOM) {
            s_Finger.isDrag = true;
        }
        const bool isSideways = fabsf(x - s_Finger.startX) > 2.0f * fabsf(y - s_Finger.startY);
        if (s_Finger.isDrag && !isSideways) {
            // The rows come with the finger: up shows those below.
            while (fabsf(y - s_Finger.rowY) >= step) {
                const int dir = y > s_Finger.rowY ? 1 : -1;
                p.rows -= dir;
                s_Finger.rowY += static_cast<f32>(dir) * step;
            }
        }
        if (event.type == input::TouchPointerEvent::Up) {
            s_Finger.isDown = false;
            if (!s_Finger.isDrag) {
                p.x = x;
                p.y = y;
                p.isPress = true;
                p.isMouse = false;
            } else if (isSideways && fabsf(x - s_Finger.startX) >= SWIPE) {
                p.side = x < s_Finger.startX ? -1 : 1;
            }
        }
    }
    return p;
}

}  // namespace game_ui
}  // namespace pce
