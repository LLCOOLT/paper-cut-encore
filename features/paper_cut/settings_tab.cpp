// Paper Cut's Settings tab on the pause menu's Settings page (settings_tab.h). The rows, their values and their help are
// Paper Cut's own (extern/paper_cut: src/common/pause_rows.inc); here they get this game's buttons, texts, finger, help
// box and sounds, and the controller, the mouse and a finger.
//
// The buttons are layouts of the menu itself, on the Settings page's sheet: the log page's for the home's keys and the
// sub-tabs, the sound gallery's for a page's rows.

#include "letter_page.h"
#include "port/touch_overlay.h"
#include "comfort_bindings.h"
#include "controllers_menu.h"
#include "settings_tab.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "encore/tools.h"
#include "tool_kit/tools.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "gfx/lct/locator.h"
#include "gfx/scene_obj.h"
#include "gfx/shapes/text_pane.h"
#include "hud/hud.h"
#include "math/matrix.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "nn/util/util_Color.h"
#include "paper_cut/text_tags.h"
#include "pause_tabs/leave_list.h"
#include "pause_tabs/leave_tab.h"
#include "pce/mouse.h"
#include "pce/touch.h"
#include "shared/shared.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "speech/speech.h"
#include "tool_kit/world.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"
#include "ui/layer.h"
#include "ui/manager.h"
#include "ui/ui.h"
#include "wld/fld/manager.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

#include "port/ap_native.h"
#include "port/changed_settings.h"
#include "port/companion_menu.h"
#include "port/discover.h"
#include "port/labs.h"
#include "port/launcher_back.h"
#include "port/clip.h"
#include "port/map_edits.h"
#include "port/menu3.h"
#include "port/mode_leave.h"
#include "port/mode_tags.h"
#include "port/modes_hub.h"
#include "port/pause_forms.h"
#include "port/pm64.h"
#include "port/quick_states.h"
#include "port/remake_music.h"
#include "port/remake_toggle.h"
#include "port/replay.h"
#include "port/restart.h"
#include "port/settings.h"
#include "port/settings_place_here.h"
#include "port/settings_moment.h"
#include "port/settings_search.h"
#include "port/sound_guide.h"
#include "port/speech.h"
#include "port/spm.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "port/title_menu.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "port/view.h"
#include "title_menu/title_menu.h"

extern "C" {
// Not in a header of Paper Cut's: settings_ui.cpp's full page, console_accurate.cpp, view_pc.c.
void portSettingsToggle(void);
void portSettingsOpenAt(const char* tab);
int portSettingsIsOpen(void);
extern int (*gPortSettingsElsewhere)(const char* tab);
void portSettingsOpenFold(const char* label);
int portConsoleAccurateLockedValue(unsigned flags, const int* value);
const char* portConsoleAccurateWhy(const char* key, const int* value);
int portPhotoAvailable(void);
int portPauseSubtabKeyTake(void);
int portPauseSubtabShiftHeld(void);
int portPauseSubtabsUp(void);
int portPauseSettingsRowChange(const struct PortSettingsControl* c, int dir, const char** why);
}

// --- What pause_rows.inc asks of the file it is in ------------------------------------------------------------------


/** The rows of a page in view. */
#define VISIBLE 8

// The home, from the middle of the picture (1920 by 1080, y up): its quick keys' top, how high they are, their gap.
#define HOME_MAX 48
#define HOME_TOP 292.0f
#define HOME_KEY_H 60.0f
#define HOME_KEY_GAP 10.0f

typedef struct Row Row;
typedef struct HomeLayout HomeLayout;

/** Paper Cut's sounds of the menu by their numbers. */
static void psndSFXOn(const char* id) {
    const char* name = "SE_SYS_Menu_Cursor";
    switch (reinterpret_cast<uintptr_t>(id)) {
    case 0x20012: name = "SE_SYS_Menu_Decide"; break;
    case 0x20013: name = "SE_SYS_Menu_Cancel"; break;
    case 0x20014: name = "SE_SYS_Menu_NG"; break;
    }
    snd::se::Play("", name, snd::Fade(0.0f), 0.0f, 1.0f);
}

/** The pause menu only opens where Mario walks. */
static int fieldHere(void) { return wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_PlayerManager != nullptr; }

static void build(void);
static int rowSlots(const Row* r);
static int splitOpen(void);
static int splitList(void);
static void homeLayout(const Row* rows, int count, HomeLayout* l);

#include "pause_rows.inc"

/** A row is one line here. */
static int rowSlots(const Row* r) {
    (void)r;
    return 1;
}
/** One page at a time: a panel takes the place of its page. */
static int splitOpen(void) { return 0; }
static int splitList(void) { return 0; }

namespace {

using namespace ui;
using namespace ui::hud;
using pce::paper_cut::ToGameText;

// --- The Settings page's own three buttons, on the home's foot ------------------------------------------------------

/** After Paper Cut's kinds of rows. */
enum NativeKind { KIND_VIBRATION = 1000, KIND_BRIGHTNESS, KIND_TITLE, KIND_QUIT };

const struct {
    int kind;
    const char* label;    // the game's text on it
    const char* explain;  // and about it
    s32 answer;
} NATIVE[] = {
    {KIND_VIBRATION, "MainMenuLog_Setting_Btn_Vibe", "msg_menu_setting_vibe", PCE_SETTINGS_OPEN_VIBRATION},
    {KIND_BRIGHTNESS, "MainMenuLog_Setting_Btn_Bright", "msg_menu_setting_bright", PCE_SETTINGS_OPEN_BRIGHTNESS},
    {KIND_TITLE, "MainMenuLog_Setting_Btn_TitleBack", "msg_menu_setting_titleback", PCE_SETTINGS_OPEN_TITLE},
};

const auto* FindNative(int kind) {
    for (const auto& native : NATIVE) {
        if (native.kind == kind) {
            return &native;
        }
    }
    return static_cast<decltype(&NATIVE[0])>(nullptr);
}

// --- Places on the sheet --------------------------------------------------------------------------------------------

const f32 KEY_WIDTH = 670.0f, KEY_HEIGHT = 110.0f;   // Btn_Common_Log
const f32 ROW_WIDTH = 1080.0f, ROW_HEIGHT = 110.0f;  // Btn_Select_SoundGallery

const f32 ROOM = 1660.0f;         // the sheet's width for a line of keys
const f32 KEY_SCALE_MOST = 0.5f;  // of a key in a line
const f32 COLUMN_X = 350.0f;      // the home's two columns, as the log's
const f32 COLUMN_SCALE = 0.58f;
const f32 COLUMN_STEP = 64.0f;
const f32 COLUMN_HEAD_Y = 212.0f;
const f32 COLUMN_TOP = 158.0f;
const f32 FOOT_Y = -300.0f;

const f32 STRIP_Y = 262.0f;
// A row is wider and lower than the sound gallery's, so that eight fit; its letters keep their form (PrintRow).
const f32 ROW_SCALE_X = 1.1f, ROW_SCALE_Y = 0.62f;
const f32 ROW_TOP = 190.0f, ROW_STEP = 66.0f;
const f32 SCROLL_X = 640.0f, SCROLL_SCALE = 0.78f;
const f32 BACK_X = -720.0f, BACK_Y = 330.0f, BACK_SCALE = 0.3f;

const int KEY_COUNT = 34;  // the home's or the strip's, and Back
const int KEY_BACK = KEY_COUNT - 1;
const int LINE_COUNT = VISIBLE + 2;  // a page's rows; the home's two headings

const int FULL_LIST_LINES = VISIBLE + 1;  // of a page of lines (portPauseInfoOpen)

struct Place {
    f32 x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
    bool IsHit(f32 px, f32 py) const { return fabsf(px - x) <= width * 0.5f && fabsf(py - y) <= height * 0.5f; }
};

/** Button `i` of `count` beside each other, all of a size, in the middle of the sheet. */
f32 GetLineScale(int count) {
    const f32 room = (ROOM - HOME_KEY_GAP * (count - 1)) / std::max(count, 1);
    return std::min(KEY_SCALE_MOST, room / KEY_WIDTH);
}
f32 GetLineX(int i, int count) {
    return (i - (count - 1) * 0.5f) * (GetLineScale(count) * KEY_WIDTH + HOME_KEY_GAP);
}
f32 GetRowY(int line) { return ROW_TOP - ROW_STEP * line; }

// --- The layouts ----------------------------------------------------------------------------------------------------

enum Look { LOOK_HIDDEN, LOOK_BUTTON, LOOK_TEXT };

/** One button: its layout and what it shows now, so that only a change is written. */
struct Button {
    Layer layer;
    Look look = LOOK_HIDDEN, shownLook = LOOK_HIDDEN;
    bool isSelected = false, isDim = false;
    std::u16string name, value;
    f32 x = 0.0f, y = 0.0f, scaleX = 1.0f, scaleY = 1.0f;
    std::string anim;                      // the one it plays
    std::u16string shownName, shownValue;  // what is printed on it
    bool shownDim = false, isPrinted = false;
};

struct Sheet {
    bool isUp = false;        // the layouts are there
    bool isActive = false;    // and take the controls
    bool isCursorOut = true;  // the finger waits for its button's place
    SceneNode* node = nullptr;
    Button keys[KEY_COUNT];
    Button lines[LINE_COUNT];
    Layer scroll;
    std::u16string title;
    s32 tab = -1;  // of the pause menu, pressed by a finger or the mouse
    u32 frame = 0;
    u32 stripFrame = 0;  // when the strip last took input
};

/** The next frame closes the menu (pce_ClosePaperCutSettings). */
bool s_IsLeaving = false;

/** Never destroyed: at the end of the game its layouts would ask for managers that are gone. */
Sheet& GetSheet() {
    static Sheet* s_Sheet = new Sheet();
    return *s_Sheet;
}

/** The page over the title, a battle or a scene, where there is no Start menu: a sheet of its own (at the end of this file). */
struct OwnPage {
    bool isUp = false;
    Layer page;
    pce::game_ui::Hand hand;
    WinWork* work = nullptr;  // what the rows ask the menu for, with no tabs in it
    f32 z = 0.0f;
};
OwnPage& GetOwn() {
    static OwnPage* const s_Own = new OwnPage();
    return *s_Own;
}

Layer& GetPage() { return GetOwn().isUp ? GetOwn().page : g_WinModel.m_Menus[WIN_MENU_SETTING]; }

const char* const NATIVE_PARTS[] = {"Lct_Vibe", "Lct_Bright", "Lct_TitleBack", "Txt_Vibe_State", "Txt_Bright_State"};
/** The sound gallery's button without its name: a line of text on the sheet. */
const char* const ROW_BODY[] = {"Default",     "Btn_Default", "Btn_Select", "Btn_Light", "Btn_Light_Disable",
                                "Btn_SoundOn", "Sdw"};

msg::TextWriter* GetWriter(Layer& layer, const char* node) {
    if (layer.m_Model == nullptr) {
        return nullptr;
    }
    UI* ui = layer.findUI(node);
    return ui != nullptr && ui->m_TextPane.get() != nullptr ? ui->m_TextPane.get()->m_Writer.get() : nullptr;
}

/** The length of the letter or of the game's tag at `i`. */
size_t GetStep(const std::u16string& text, size_t i) {
    if (text[i] == LMS_CHAR_TAG && i + 3 < text.size()) {
        return 4 + text[i + 3] / 2;
    }
    return text[i] == LMS_CHAR_TAG_END ? 3 : 1;
}

int CountLetters(const std::u16string& text) {
    int count = 0;
    for (size_t i = 0; i < text.size(); i += GetStep(text, i)) {
        count++;
    }
    return count;
}

/** The text cut to `most` letters. */
std::u16string Cut(const std::u16string& text, int most) {
    if (CountLetters(text) <= most) {
        return text;
    }
    size_t i = 0;
    for (int left = most - 3; left > 0; left--) {
        i += GetStep(text, i);
    }
    return text.substr(0, i) + u"...";
}

/** Some words on a text place: where they start or end, and the room they have. */
struct Words {
    std::u16string text;
    f32 x;
    f32 room;
    u32 flags;  // msg::DRAW_FLAG_*
};

/**
 * Prints the words on `node` in the look of the game's text `style`, narrower where they don't fit. `stretch`: how much
 * wider than high the layout is drawn, which the letters take back.
 */
bool Print(Layer& layer, const char* node, const char* style, const std::vector<Words>& words, f32 stretch, bool isDim) {
    msg::TextWriter* writer = GetWriter(layer, node);
    if (writer == nullptr) {
        return false;
    }
    // A text place holds only so many letters (64 on a row, 32 on a key and in the title): the last words go first.
    int left = writer->m_Pane != nullptr ? writer->m_Pane->m_CharMax : 0;
    const f32 oldScale = writer->m_BaseScaleX, oldRatio = writer->m_WidthRatio;
    writer->m_BaseScaleX = oldScale / stretch;
    writer->StartPrint();
    for (const Words& w : words) {
        std::u16string text = Cut(pce::paper_cut::ToLetters(w.text), left);
        if (text.size() == 7 && text[0] == u'#' && text.find_first_not_of(u"0123456789ABCDEFabcdef", 1) == std::u16string::npos) {
            text.erase(0, 1);  // (the font of the rows has no such letter for a colour's code)
        }
        if (text.empty() || left < 4) {
            continue;
        }
        left -= CountLetters(text);
        const s32 length = static_cast<s32>(text.size());
        writer->m_WidthRatio = 1.0f;
        msg::SetTextStyle(writer, style);
        nn::font::Rectangle rect = {};
        writer->CalcStringRect(&rect, msg::AsU16(text.c_str()), length);
        const f32 width = fabsf(rect.GetWidth());
        if (width > w.room && width > 0.0f) {
            writer->m_WidthRatio = w.room / width;
            msg::SetTextStyle(writer, style);
        }
        if (isDim) {
            writer->SetTextColor(nn::util::Color4u8::ConstantGray);
        }
        writer->SetDrawFlag(w.flags);
        writer->SetCursor(w.x, 0.0f);
        // (a copy prints, so that the writer keeps its own state: as the game's texts do)
        nn::font::TextWriterBase<u16> printer(*writer);
        printer.PrintImpl(msg::AsU16(text.c_str()), length, 0, nullptr, nullptr);
    }
    writer->EndPrint();
    writer->m_BaseScaleX = oldScale;
    writer->m_WidthRatio = oldRatio;
    return true;
}

void SetButton(Button& button, Look look, const std::u16string& name, const std::u16string& value, f32 x, f32 y, f32 scaleX,
               f32 scaleY, bool isSelected, bool isDim) {
    button.look = look;
    button.name = name;
    button.value = value;
    button.x = x;
    button.y = y;
    button.scaleX = scaleX;
    button.scaleY = scaleY;
    button.isSelected = isSelected;
    button.isDim = isDim;
}

void Play(Button& button, const std::string& anim) {
    if (button.anim != anim) {
        button.anim = anim;
        button.layer.playAnim(anim.c_str(), 0, false, false, false);
    }
}

/** Builds a layout once its files are there; false while they aren't. */
bool IsBuilt(Layer& layer) {
    if (layer.m_Parts.empty()) {
        if (!layer.isLoaded()) {
            return false;
        }
        layer.build();
        layer.hide();
    }
    return layer.m_Model != nullptr;
}

/** Puts a button on the sheet as it was set, and lets it run for a frame. */
void Draw(Button& button, bool isKey, bool isSheetShown) {
    if (!IsBuilt(button.layer)) {
        return;
    }
    Layer& layer = button.layer;
    const Look look = isSheetShown ? button.look : LOOK_HIDDEN;
    layer.m_Matrix = GetPage().m_Matrix;
    if (look == LOOK_HIDDEN) {
        if (button.shownLook != LOOK_HIDDEN) {
            layer.hide();
            button.shownLook = LOOK_HIDDEN;
        }
        layer.update();
        return;
    }
    layer.m_Model->m_Translate = math::Vec3(button.x, button.y, button.isSelected ? 14.0f : 10.0f)._v;
    layer.m_Model->m_Scale = math::Vec3(button.scaleX, button.scaleY, 1.0f)._v;
    if (button.shownLook != look) {
        layer.show();
        layer.playPartAnim("Lct_New", "Info_New_Off", 0, false, false, false);
        if (isKey) {
            layer.playAnim("Btn_Common_Log_Unlock", 1, false, false, false);
        } else {
            layer.playAnim("Btn_Select_SoundGallery_Icon_Off", 1, false, false, false);
            layer.playAnim("Btn_Select_SoundGallery_Icon_Stop", 2, false, false, false);
            layer.hideLocator("Icon_Music_Anm");
            layer.hideLocator("Icon_Music");
            layer.hideLocator("Txt_SoundOn");
            for (const char* part : ROW_BODY) {
                if (look == LOOK_TEXT) {
                    layer.hideLocator(part);
                } else {
                    layer.showLocator(part);
                    // Back to the button's animations. A locator that takes part once keeps the state its bone had when it was
                    // made, and the bar of a chosen row, hidden then, would never come.
                    if (gfx::lct::Locator* locator = layer.findLocator(part)) {
                        locator->m_IsEnabled = false;
                    }
                }
            }
        }
        button.shownLook = look;
        button.anim.clear();
        button.isPrinted = false;
    }
    if (isKey) {
        Play(button, button.isSelected ? "Btn_Common_Log_Select" : "Btn_Common_Log_Default");
    } else if (button.isDim && look == LOOK_BUTTON) {
        Play(button, button.isSelected ? "Btn_Select_SoundGallery_DisableSelect" : "Btn_Select_SoundGallery_Disable");
    } else {
        Play(button, button.isSelected ? "Btn_Select_SoundGallery_Select" : "Btn_Select_SoundGallery_Default");
    }
    if (!button.isPrinted || button.shownName != button.name || button.shownValue != button.value ||
        button.shownDim != button.isDim) {
        const f32 stretch = button.scaleX / button.scaleY;
        if (isKey) {
            const std::vector<Words> words = {{button.name, 0.0f, 520.0f, msg::DRAW_FLAG_CENTERED}};
            Print(layer, "Txt_Btn_Sdw", "MainMenuLog_Btn01", words, stretch, false);
            button.isPrinted = Print(layer, "Txt_Btn", "MainMenuLog_Btn01", words, stretch, button.isDim);
        } else {
            // The name from the left; the value to the right end of the same text place (920 wide).
            const std::u16string value = Cut(button.value, 34);
            const bool isLong = CountLetters(value) > 20;
            const f32 nameRoom = button.value.empty() ? 900.0f : isLong ? 420.0f : 570.0f;
            button.isPrinted =
                Print(layer, "Txt_", "MainMenuLog_Gallery_Sound_Title_000",
                      {{value, 910.0f, isLong ? 470.0f : 320.0f,
                        msg::DRAW_FLAG_ORIGIN_MIDDLE | msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT},
                       {button.name, 0.0f, nameRoom, msg::DRAW_FLAG_ORIGIN_MIDDLE}},
                      stretch, button.isDim);
        }
        button.shownName = button.name;
        button.shownValue = button.value;
        button.shownDim = button.isDim;
    }
    layer.update();
}

void Load(Sheet& sheet) {
    gfx::SceneObj* const scene = pce::game_ui::GetScene();
    if (sheet.isUp || g_SceneNodes == nullptr || scene == nullptr) {
        return;
    }
    sheet.node = g_SceneNodes->addNode("PaperCutSettings");
    // (false: not in the memory of the room, which goes with it: these settings may be up in a scene that leaves the room)
    for (Button& key : sheet.keys) {
        key.layer.setup("Btn_Common_Log", sheet.node, scene, false);
    }
    for (Button& line : sheet.lines) {
        line.layer.setup("Btn_Select_SoundGallery", sheet.node, scene, false);
    }
    sheet.scroll.setup("Scroll_L", sheet.node, scene, false);
    sheet.isUp = true;
}

/** Lets the layouts go and gives the page its own buttons back. */
void Release(Sheet& sheet) {
    if (!sheet.isUp) {
        return;
    }
    const auto reset = [](Button& button) {
        button.layer.finalize();
        button.look = button.shownLook = LOOK_HIDDEN;
        button.anim.clear();
        button.isPrinted = false;
    };
    for (Button& key : sheet.keys) {
        reset(key);
    }
    for (Button& line : sheet.lines) {
        reset(line);
    }
    sheet.scroll.finalize();
    if (sheet.node != nullptr && g_SceneNodes != nullptr) {
        g_SceneNodes->removeNode(sheet.node);
    }
    sheet.node = nullptr;
    sheet.isUp = sheet.isActive = false;
    sheet.title.clear();
    Layer& page = GetPage();
    if (page.m_Model != nullptr && !GetOwn().isUp) {
        for (const char* part : NATIVE_PARTS) {
            page.showLocator(part);
        }
        page.setText("Txt_SubTitle_Setting", "MainMenuLog_Setting_Subtitle");
    }
}

/** "Return to title" is on this very page: the layouts go before the scene that they are in. */
pce::game_ui::SceneEnd s_SceneEnd([] { Release(GetSheet()); });

// --- What the page shows --------------------------------------------------------------------------------------------

/** A page of lines over the tab (portPauseInfoOpen), or null. */
const PortPauseInfo* s_Info;
std::vector<std::string> s_InfoLines;
int s_InfoFirst;

void ReadInfoLines() {
    static char s_Lines[256][PORT_PAUSE_LINE];
    s_InfoLines.clear();
    if (s_Info != nullptr && s_Info->lines != nullptr) {
        int count = std::clamp(s_Info->lines(s_Lines, 256), 0, 256);
        if (s_Info->title != nullptr && strcmp(s_Info->title, "Back to the launcher?") == 0) {
            // Its sentences come broken for a narrower page: each is one line again, and is broken below.
            int kept = 0;
            for (int i = 1; i < count; i++) {
                const size_t length = strlen(s_Lines[kept]);
                if (length > 0 && s_Lines[i][0] != '\0' && length + strlen(s_Lines[i]) + 2 < PORT_PAUSE_LINE) {
                    snprintf(s_Lines[kept] + length, PORT_PAUSE_LINE - length, " %s", s_Lines[i]);
                } else if (++kept != i) {
                    memcpy(s_Lines[kept], s_Lines[i], PORT_PAUSE_LINE);
                }
            }
            count = std::min(count, kept + 1);
        }
        for (int i = 0; i < count; i++) {
            // (a line here holds 64 letters)
            char wrapped[2 * PORT_PAUSE_LINE];
            portPauseWrapCols(s_Lines[i], wrapped, sizeof(wrapped), 60);
            const char* line = wrapped;
            while (const char* end = strchr(line, '\n')) {
                s_InfoLines.emplace_back(line, end);
                line = end + 1;
            }
            s_InfoLines.emplace_back(line);
        }
    }
}
int GetInfoLast() { return std::max(static_cast<int>(s_InfoLines.size()) - FULL_LIST_LINES, 0); }

/** The game's own text; the menu's three buttons have one in every language. */
std::u16string GetNativeText(const char* label) { return pce::hud::GetGameText(label); }

std::u16string GetRowName(const Row* r) {
    if (const auto* native = FindNative(r->kind)) {
        return GetNativeText(native->label);
    }
    std::string name = rowLabel(r);
    const bool isSubhead = r->kind == KIND_SUBHEAD;
    const int at = static_cast<int>(r - sRows);
    if (isSubhead ? headTagged(sRows, sCount, at) : rowTagged(sRows, sCount, at)) {
        name += " (E)";  // (Paper Cut's pill with an E, once for a heading whose rows all have it; the help says what it means)
    }
    return ToGameText(name.c_str());
}

std::u16string GetRowValue(const Row* r) {
    char text[128];
    valueText(r, text, sizeof(text));
    if (text[0] == '\0' && rowOpens(r)) {
        return u"\u2192";
    }
    return ToGameText(text);
}

bool IsRowDim(const Row* r) {
    return r->held || (r->kind == KIND_FORM && (r->f.flags & PORT_PAUSE_ROW_DIM) != 0) ||
           (r->kind < 1000 && caLockedWhy(r) != nullptr);
}

/** The page's name, over its rows. */
std::u16string GetPageTitle() {
    if (s_Info != nullptr) {
        return ToGameText(portTrGame(s_Info->title != nullptr ? s_Info->title : ""));
    }
    if (sCat < 0) {
        return GetNativeText("MainMenuLog_Setting_Subtitle");
    }
    if (sPanel != nullptr) {
        return ToGameText(portTrGame(sPanel));
    }
    return sCount > 0 && sRows[0].kind == KIND_HEADING ? ToGameText(rowLabel(&sRows[0])) : ToGameText(portTrGame(sCats[sCat]));
}

/** The first of the page's rows in view: under its name, which the sheet has as its title. */
int GetFirstRow() {
    if (buttonsShown()) {
        return std::max(static_cast<int>(sRow) - VISIBLE + 1, 0);  // (a page of buttons keeps no view of its own)
    }
    return std::max(static_cast<int>(sTop), sCount > 0 && sRows[0].kind == KIND_HEADING ? 1 : 0);
}

/** Sets every button for the page shown. */
void Fill(Sheet& sheet) {
    for (Button& key : sheet.keys) {
        key.look = LOOK_HIDDEN;
    }
    for (Button& line : sheet.lines) {
        line.look = LOOK_HIDDEN;
    }
    if (sCat >= 0 || s_Info != nullptr) {
        // For the mouse and a finger: B.
        SetButton(sheet.keys[KEY_BACK], LOOK_BUTTON, ToGameText(portTrGame("Back")), u"", BACK_X, BACK_Y, BACK_SCALE,
                  BACK_SCALE, false, false);
    }
    if (s_Info != nullptr) {
        for (int i = 0; i < FULL_LIST_LINES && s_InfoFirst + i < static_cast<int>(s_InfoLines.size()); i++) {
            SetButton(sheet.lines[i], LOOK_TEXT, ToGameText(s_InfoLines[s_InfoFirst + i].c_str()), u"", 0.0f,
                      GetRowY(i), ROW_SCALE_X, ROW_SCALE_Y, false, false);
        }
        return;
    }
    if (sCat < 0) {
        HomeLayout l;
        homeLayout(sRows, sCount, &l);
        int key = 0;
        for (int i = 0; i < sCount && i < HOME_MAX && key < KEY_BACK; i++) {
            const HomeRect& r = l.r[i];
            if (!r.shown) {
                continue;
            }
            std::u16string name;
            if (sRows[i].home == HOME_QUICK && FindNative(sRows[i].kind) == nullptr) {
                char text[160];
                homeKeyText(&sRows[i], text, sizeof(text));
                name = ToGameText(text);
            } else {
                name = GetRowName(&sRows[i]);
            }
            SetButton(sheet.keys[key++], LOOK_BUTTON, name, u"", r.x, r.y, r.s, r.s, i == sRow, IsRowDim(&sRows[i]));
        }
        // (their middle a little to the right of their column's left end: the text place starts there)
        SetButton(sheet.lines[0], LOOK_TEXT, ToGameText(portTrGame("The game")), u"", -COLUMN_X + 90.0f, l.headY, 0.62f,
                  0.62f, false, false);
        SetButton(sheet.lines[1], LOOK_TEXT, ToGameText(portTrGame("This device")), u"", COLUMN_X + 90.0f, l.headY, 0.62f,
                  0.62f, false, false);
        return;
    }
    if (stripShown()) {
        const int count = std::min(sSubShownCount, KEY_BACK);
        const f32 scale = GetLineScale(count);
        for (int i = 0; i < count; i++) {
            const char* name = stripName(sSubTabs->subs[sSubShown[i]].name);
            SetButton(sheet.keys[i], LOOK_BUTTON, ToGameText(portTrGame(name)), u"", GetLineX(i, count), STRIP_Y, scale,
                      scale, i == stripCur(), i != stripCur());
        }
    }
    const int first = GetFirstRow();
    for (int i = 0; i < VISIBLE && first + i < sCount; i++) {
        const Row* r = &sRows[first + i];
        const bool isText = !selectable(r->kind);
        SetButton(sheet.lines[i], isText ? LOOK_TEXT : LOOK_BUTTON, GetRowName(r), isText ? u"" : GetRowValue(r), 0.0f,
                  GetRowY(i), ROW_SCALE_X, ROW_SCALE_Y, !sStrip && first + i == sRow, IsRowDim(r));
    }
}

/** The button with the cursor, or null. */
Button* FindSelected(Sheet& sheet) {
    if (s_Info != nullptr) {
        return nullptr;
    }
    if (sCat >= 0 && sStrip && stripShown()) {
        return &sheet.keys[std::min(stripCur(), KEY_BACK - 1)];
    }
    for (Button& key : sheet.keys) {
        if (sCat < 0 && key.look == LOOK_BUTTON && key.isSelected) {
            return &key;
        }
    }
    for (Button& line : sheet.lines) {
        if (line.look == LOOK_BUTTON && line.isSelected) {
            return &line;
        }
    }
    return nullptr;
}

/** Points the menu's finger at the chosen button, from the place that the button's own layout has for it. */
void PointFinger(Sheet& sheet, WinWork* wp) {
    Button* selected = FindSelected(sheet);
    gfx::lct::Locator* place = selected != nullptr && selected->shownLook == LOOK_BUTTON
                                   ? selected->layer.findLocator("Lct_C_")
                                   : nullptr;
    const f32 x = place != nullptr ? place->m_WorldPos.GetX() : 0.0f;
    const f32 y = place != nullptr ? place->m_WorldPos.GetY() : 0.0f;
    // (0, 0 is a place that hasn't been worked out yet: no button's finger is in the middle of the picture)
    // Nor on the sub-tabs, which stand so close together that it would lie on the name of the one before: the chosen one shines.
    sheet.isCursorOut = place == nullptr || (x == 0.0f && y == 0.0f) || (sCat >= 0 && sStrip && stripShown());
    if (GetOwn().isUp) {
        sheet.isCursorOut ? GetOwn().hand.hide() : GetOwn().hand.pointAt(x, y, GetOwn().z + 60.0f);
    } else if (!sheet.isCursorOut) {
        winCursorPosSet(wp, place->m_WorldPos);
    }
}

/** One frame of the layouts, after the menu's own. */
void DrawSheet(Sheet& sheet) {
    Layer& page = GetPage();
    if (page.m_Model == nullptr) {
        return;
    }
    const bool isShown = page.isShown();
    // The menu shows its page's parts again whenever it opens the sheet.
    for (const char* part : NATIVE_PARTS) {
        page.hideLocator(part);
    }
    Fill(sheet);
    for (Button& key : sheet.keys) {
        Draw(key, true, isShown);
    }
    for (Button& line : sheet.lines) {
        Draw(line, false, isShown);
    }
    const std::u16string title = GetPageTitle();
    if (title != sheet.title &&
        Print(page, "Txt_SubTitle_Setting", "MainMenuLog_Setting_Subtitle",
              {{title, 0.0f, 900.0f, msg::DRAW_FLAG_CENTERED}}, 1.0f, false)) {
        sheet.title = title;
    }
    if (IsBuilt(sheet.scroll)) {
        const int count = s_Info != nullptr ? static_cast<int>(s_InfoLines.size()) : buttonsShown() ? sCount : sCount - 1;
        const int seen = s_Info != nullptr ? FULL_LIST_LINES : VISIBLE;
        const int top = s_Info != nullptr ? s_InfoFirst : std::max(GetFirstRow() - (buttonsShown() ? 0 : 1), 0);
        sheet.scroll.m_Matrix = page.m_Matrix;
        if (isShown && (s_Info != nullptr || sCat >= 0) && count > seen) {
            sheet.scroll.m_Model->m_Translate =
                math::Vec3(SCROLL_X, GetRowY(0) - ROW_STEP * (VISIBLE - 1) * 0.5f, 10.0f)._v;
            sheet.scroll.m_Model->m_Scale = math::Vec3(SCROLL_SCALE, SCROLL_SCALE, 1.0f)._v;
            sheet.scroll.show();
            winScrollBar(sheet.scroll.m_Model, top, count, seen, "Scroll_L");
        } else {
            sheet.scroll.hide();
        }
        sheet.scroll.update();
    }
}

// --- The help box ---------------------------------------------------------------------------------------------------

const f32 HELP_WIDTH = 900.0f;  // of its text place, 920 wide

/** The text on lines that fit the help box, broken between words; a form feed starts a page (two lines) of its own. */
std::u16string WrapHelp(const std::u16string& text) {
    Explain* explain = g_Manager->m_Explain;
    msg::TextWriter* writer = explain != nullptr ? GetWriter(explain->m_Layer, "Txt_Explain") : nullptr;
    if (writer == nullptr) {
        return text;
    }
    std::u16string out;
    int lines = 0;
    size_t start = 0;  // of the line
    size_t space = std::u16string::npos;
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

/** Shows Paper Cut's text in the help box. It only takes labels, so each text gets one, once. */
void SetHelp(WinWork* wp, const char* text) {
    if (GetOwn().isUp) {
        pce::game_ui::ShowHelp(ToGameText(text));
        return;
    }
    static std::unordered_map<std::string, std::string> s_Labels;
    std::string& label = s_Labels[std::string(text) + "\x01" + std::to_string(portTrLanguage())];
    if (label.empty()) {
        label = "pc_menu_settings_" + std::to_string(s_Labels.size());
        pce::features::SetText(label, WrapHelp(ToGameText(text)));
    }
    winExplainSet(wp, 0, label.c_str(), "", "", -1);
}

/** The help box comes in, when a window has sent it away. */
void ShowHelpBox() {
    if (GetOwn().isUp) {
        return;  // (the kit's own does that)
    }
    Explain* explain = g_Manager->m_Explain;
    if (explain != nullptr && !explain->m_Shown && explain->m_LayoutReady) {
        explain->m_InRequested = true;
        explain->m_Layer.playAnim("Wdw_Explain_In", 2, false, false, false);
        explain->m_HeldByMenu = true;
        explain->m_Shown = true;
    }
}

/** What an answer to "again" starts with for each way to press. */
const char* GetConfirmText(int kind) {
    const int by = sConfirmTap;
    if (kind == KIND_LEAVE) {
        return by == 2 ? "Click again to leave it." : by ? "Tap again to leave it." : "Press {A} again to leave it.";
    }
    if (kind == KIND_RESTART) {
        return "Press {A} again to restart.";
    }
    return by == 2 ? "Click again to confirm." : by ? "Tap again to confirm." : "Press {A} again to confirm.";
}

void Append(std::string* text, const char* more) { *text += portTrGame(more); }

/** The row's help, as Paper Cut's own menu puts it together (its pointAt). */
std::string GetRowHelp() {
    std::string text;
    if (s_Info != nullptr) {
        const char* help = s_Info->help != nullptr ? s_Info->help() : nullptr;
        return portTrGame(help != nullptr ? help : "{B}: back.");
    }
    if (sCat >= 0 && sStrip && stripShown()) {
        return std::string(portTrGame(sSubTabs->subs[sSub[sCat]].name)) + ": " +
               portTrGame("{L} and {R} turn these pages from any row; left and right here.");
    }
    if (sMessage != nullptr) {
        return messageText();
    }
    if (sRow < 0 || sRow >= sCount) {
        return text;
    }
    const Row* r = &sRows[sRow];
    if (sConfirm != 0 && (r->kind == KIND_FORM || r->kind == KIND_LEAVE || r->kind == KIND_RESTART)) {
        return portTrGame(GetConfirmText(r->kind));
    }
    // (the list of the modes to show has their names only)
    const bool isListed = r->kind == KIND_FORM && r->label != nullptr && gPortExperimentalHere(nullptr, nullptr, r->label) != 0;
    const bool isTagged = r->c.experimental || isListed || (r->kind != KIND_CATEGORY && r->kind != KIND_GROUP &&
                                                headTagged(sRows, sCount, headOf(sRows, static_cast<int>(sRow))));
    const std::string note = isTagged ? std::string("\f") + portTrGame(PORT_UI_TAG_HELP) : std::string();
    if (r->kind == KIND_CATEGORY || r->kind == KIND_GROUP || r->kind == KIND_PAGEKEY) {
        char names[600];
        buttonNote(r, names, sizeof(names));
        // (the one row of the page as long as no mode is shown: what it is for, not its name again)
        if (strcmp(names, portTrGame("Modes shown")) == 0) {
            return portTrGame("Which modes the Modes tab lists, each with its place in the world. A mode left out keeps what you've done in it.");
        }
        return names + note;
    }
    if (const char* why = caLockedWhy(r)) {
        Append(&text, why);
        text += "\n";
    }
    if (panelValued(r) || panelFormValued(r)) {
        Append(&text, "{A}: more options.");
        text += "\n";
    }
    if (r->kind == KIND_FORM && (r->f.flags & PORT_PAUSE_ROW_NOTE_MADE) != 0 && r->c.note != nullptr) {
        text += portUiGameTextMade(r->c.note);
    } else {
        const char* note = r->c.note != nullptr ? r->c.note : r->label != nullptr ? r->label : "";
        // (there is one page here, not a book's two)
        Append(&text, strncmp(note, "Its rows are on the right page", 30) == 0 ? "{A} shows its rows, {B} comes back." : note);
    }
    if (r->kind >= 0 && r->kind <= 2 && (r->c.flags & PORT_SETTING_NEXT_START) != 0) {
        text += "\n";
        if (const char* why = portRestartWhy(r->c.value)) {
            Append(&text, why);
            text += " ";
        }
        Append(&text, portRestartSupported() ? "Applies after Restart now." : "Applies when the app reopens.");
    }
    if (r->kind >= 0 && r->kind <= 2 && (r->c.flags & PORT_SETTING_PER_FILE) != 0) {
        text += "\f";
        Append(&text, "Saved with this save file.");
    }
    // (the modes to show all have the same help: there the note comes first, or nobody would turn to it)
    return isListed ? portTrGame(PORT_UI_TAG_HELP) + ("\f" + text) : text + note;
}

void UpdateHelp(WinWork* wp) {
    ShowHelpBox();
    static std::string s_Said;  // read aloud: the row, its value and its help, when one of them changes
    if (s_Info == nullptr && sMessage == nullptr && !(sStrip && stripShown()) && sRow >= 0 && sRow < sCount) {
        if (const auto* native = FindNative(sRows[sRow].kind)) {
            winExplainSet(wp, 0, native->explain, "", "", -1);
            const std::string said = std::string(rowLabel(&sRows[sRow])) + ". " + speech::GetSpoken(native->explain);
            if (said != s_Said) {
                s_Said = said;
                portSpeechMenu(said.c_str());
            }
            return;
        }
    }
    const std::string help = GetRowHelp();
    SetHelp(wp, help.c_str());

    if (s_Info != nullptr) {
        portSpeechMenu(help.c_str());
    } else if (!(sStrip && stripShown()) && sRow >= 0 && sRow < sCount) {  // (a sub-tab says its own name: subGo)
        const Row* r = &sRows[sRow];
        char value[128];
        valueText(r, value, sizeof(value));
        const std::string said = std::string(rowLabel(r)) + (value[0] != '\0' ? ", " : "") + value + ". " + help;
        if (said != s_Said) {
            s_Said = said;
            portSpeechMenu(said.c_str());
        }
    }
}

// --- The mouse and a finger -----------------------------------------------------------------------------------------

/** What they did in this frame, from the middle of the picture (1920 by 1080, y up). */
struct Pointer {
    f32 x = 0.0f, y = 0.0f;
    bool isPress = false;    // a click, or a tap once the finger is up again
    bool isHover = false;    // the mouse moved
    bool isMouse = false;
    bool isBack = false;     // the right button
    int rows = 0;            // to move on by, from the wheel or a drag: up is positive
    int side = 0;            // a swipe: -1 the finger went left, 1 right
    bool isHeld = false;     // the finger is down, or the mouse was moved with its button held: a number's bar follows
    f32 heldX = 0.0f, heldY = 0.0f;
};

struct Finger {
    bool isDown = false, isDrag = false;
    f32 startX = 0.0f, startY = 0.0f, rowY = 0.0f;
} s_Finger;

Pointer ReadPointer() {
    const f32 TAP_ROOM = 24.0f, SWIPE = 220.0f;
    Pointer p;
    const pce::input::Mouse mouse = pce::input::TakeMouse();
    if (mouse.isOverPicture) {
        p.x = mouse.x * 960.0f;
        p.y = mouse.y * 540.0f;
        p.isHover = mouse.hasMoved;
        p.isPress = mouse.clicks[pce::input::Mouse_Left] > 0;
        p.isMouse = true;
    }
    p.isBack = mouse.clicks[pce::input::Mouse_Right] > 0;
    p.rows = mouse.wheel;
    p.isHeld = pce::paper_cut::TakeDrag(&p.heldX, &p.heldY);
    p.heldX *= 960.0f;
    p.heldY *= 540.0f;
    pce::input::TouchPointerEvent event;
    while (pce::input::TakeTouchPointer(&event)) {
        const f32 x = (event.x - 0.5f) * 1920.0f, y = (0.5f - event.y) * 1080.0f;
        p.isHeld = event.type != pce::input::TouchPointerEvent::Up;
        p.heldX = x;
        p.heldY = y;
        if (event.type == pce::input::TouchPointerEvent::Down) {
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
            while (fabsf(y - s_Finger.rowY) >= ROW_STEP) {
                const int dir = y > s_Finger.rowY ? 1 : -1;
                p.rows -= dir;
                s_Finger.rowY += dir * ROW_STEP;
            }
        }
        if (event.type == pce::input::TouchPointerEvent::Up) {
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

Place GetKeyPlace(const Button& key) { return {key.x, key.y, KEY_WIDTH * key.scaleX, KEY_HEIGHT * key.scaleY}; }

/** The pause menu's tab at this place, or -1. */
s32 FindMenuTab(WinWork* wp, f32 x, f32 y) {
    static const char* const s_Tabs[WIN_MENU_COUNT] = {"Lct_Tab_MAR",   "Lct_Tab_Party", "Lct_Tab_Item",
                                                       "Lct_Tab_Badge", "Lct_Tab_Log",   "Lct_Tab_Setting"};
    for (s32 i = 0; i < wp->tabCount && i < 6; i++) {
        const s32 menu = wp->tabs[i].menu;
        if (menu < 0 || menu >= WIN_MENU_COUNT || g_WinModel.m_Common.m_Model == nullptr) {
            continue;
        }
        const f32 tabX = g_WinModel.m_Common.getLocatorPos(s_Tabs[menu], nullptr).GetX() + pce::leave_tab::GetShift(menu);
        // (the locators stand in the middle of the screen; the tabs themselves are drawn along its upper edge)
        if (y > 445.0f && fabsf(tabX - x) < (menu == WIN_MENU_SETTING ? 50.0f : 135.0f)) {
            return i;
        }
    }
    return -1;
}

/** The page's row at this place, or -1. */
int FindRow(f32 x, f32 y) {
    if (sCat < 0) {
        HomeLayout l;
        homeLayout(sRows, sCount, &l);
        for (int i = 0; i < sCount && i < HOME_MAX; i++) {
            const HomeRect& r = l.r[i];
            if (r.shown && Place{r.x, r.y, r.w, r.h}.IsHit(x, y)) {
                return i;
            }
        }
        return -1;
    }
    const int first = GetFirstRow();
    for (int i = 0; i < VISIBLE && first + i < sCount; i++) {
        if (selectable(sRows[first + i].kind) &&
            Place{0.0f, GetRowY(i), ROW_WIDTH * ROW_SCALE_X, ROW_STEP}.IsHit(x, y)) {
            return first + i;
        }
    }
    return -1;
}

// --- The controls ---------------------------------------------------------------------------------------------------

/** How a row was pressed. */
enum Press { PRESS_NONE, PRESS_PAD, PRESS_FINGER, PRESS_MOUSE };

int GetConfirmBy(Press press) { return press == PRESS_MOUSE ? 2 : press == PRESS_FINGER ? 1 : 0; }

void Say(const char* message) {
    sMessage = message;
    sMessageN++;
}

/** A form's row asked for a page that this game can't show (portPauseOpenPage): the help box keeps saying so. */
bool s_IsPageMissing;

/** Back from a panel to its page, on its row. */
void ClosePanel() {
    sPanel = nullptr;
    sCount = 0;
    sRow = sPanelRow;
    sTop = sPanelTop;
    build();
    follow();
}

/** B: the panel's page, then the list of tabs, then out of the menu, as this game's own Settings page. */
/** A page that something outside of the settings asked for: B goes back there from it, not to the settings' home. */
struct AskedPage {
    bool isWaiting = false;  // the settings open for it now
    bool isKnown = false;
    int cat = 0;
    int group = -1;  // of the Modes page
    const void* panel = nullptr;
};
AskedPage s_AskedPage;

s32 GoBack() {
    sMessage = nullptr;
    sConfirm = 0;
    if (sCat < 0 || (s_AskedPage.isKnown && s_AskedPage.cat == sCat && s_AskedPage.panel == sPanel && s_AskedPage.group == sGroup)) {
        return -2;
    }
    psndSFXOn((const char*)0x20013);
    if (sPanel != nullptr) {
        ClosePanel();
    } else if (isModes(sCat) && sGroup >= 0) {
        showGroup(-1);
    } else {
        showPage(parentCat(sCat));
    }
    return 0;
}

/** Whether X goes from a search's result to the page it is on. */
bool HasPlaceToGo() {
    const Row* r = sRow >= 0 && sRow < sCount ? &sRows[sRow] : nullptr;
    return !buttonsShown() && sCat >= 0 && sCat == sSearchCat && r != nullptr && r->kind != KIND_SEARCH &&
           selectable(r->kind) && (r->form >= 0 || (r->c.tab != nullptr && r->c.label != nullptr) || r->tab != nullptr);
}

/** A on a form's row; the menu's answer. */
s32 PressForm(const Row* r, Press press) {
    if ((r->f.flags & PORT_PAUSE_ROW_CONFIRM) != 0 && !sConfirm) {
        psndSFXOn((const char*)0x20012);
        sConfirm = 1;
        sConfirmTap = GetConfirmBy(press);
        sMessage = nullptr;
        return 0;
    }
    sConfirm = 0;
    psndSFXOn((r->f.flags & PORT_PAUSE_ROW_DIM) != 0 ? (const char*)0x20014 : (const char*)0x20012);
    s_IsPageMissing = false;
    // A row whose note promises the full page gets that one; what others ask for is this tab.
    const auto elsewhere = gPortSettingsElsewhere;
    const bool isForFullPage = r->f.note != nullptr && (strstr(r->f.note, "full page on") != nullptr || strstr(r->f.note, "full settings page on") != nullptr);
    if (isForFullPage) {
        gPortSettingsElsewhere = nullptr;
    }
    const char* answer = formAct(r->form, r->f.id, 0);
    gPortSettingsElsewhere = elsewhere;
    if (isForFullPage && portSettingsIsOpen()) {
        return -2;  // (it comes once this menu is closed)
    }
    if (pce::title_menu::KeepStart(answer, [form = r->form, id = r->f.id] { return formAct(form, id, 0); })) {
        return -2;  // (over the title: it begins on a file of its own)
    }
    Say(answer == nullptr && s_IsPageMissing ? "Not in Encore yet." : answer);
    if (portModePageTakeClose() && sPanel != nullptr) {
        ClosePanel();  // (the mode whose page this is has just been hidden; the answer stays)
        return 0;
    }
    // A mode that has started waits for the menu to be gone.
    return sMessage != nullptr && strstr(sMessage, "once the menu is closed") != nullptr ? -2 : 0;
}

/** A on the row with the cursor; the menu's answer. */
s32 PressRow(Press press) {
    if (sRow < 0 || sRow >= sCount) {
        return 0;
    }
    const Row r = sRows[sRow];
    if (r.held) {
        psndSFXOn((const char*)0x20014);
        Say(kNoFileNote);
        return 0;
    }
    if (const auto* native = FindNative(r.kind)) {
        return native->answer;  // (its window has a sound of its own)
    }
    switch (r.kind) {
    case KIND_CATEGORY:
        psndSFXOn((const char*)0x20012);
        showPage(r.cat);
        if (press == PRESS_PAD) {
            stripFocusFirst();
        }
        return 0;
    case KIND_MODES:
        psndSFXOn((const char*)0x20012);
        if (catNamed("Modes") >= 0) {
            showPage(catNamed("Modes"));
            if (press == PRESS_PAD) {
                stripFocusFirst();
            }
        }
        return 0;
    case KIND_PAGEKEY:
        psndSFXOn((const char*)0x20012);
        showPage(r.cat);
        if (!subGoNamed(r.label) && press == PRESS_PAD) {
            stripFocusFirst();
        }
        return 0;
    case KIND_GROUP:
        psndSFXOn((const char*)0x20012);
        showGroup(sRow);
        return 0;
    case KIND_PANEL:
        panelOpen(r.label);
        return 0;
    case KIND_ALL:
        psndSFXOn((const char*)0x20012);
        pce_OpenFullSettingsPage(nullptr);
        return -2;  // (the full page is a window of the field's here: it comes once this menu is closed)
    case KIND_SECTION: {
        // Only on the full page: there, on the row's own page of the tab, unfolded.
        const char* group = sRow < MAX_ROWS && sCat != sSearchCat ? sRowGroup[sRow] : nullptr;
        const std::string at = std::string(r.tab != nullptr ? r.tab : "") + (group != nullptr ? "/" : "") +
                               (group != nullptr ? group : "");
        psndSFXOn((const char*)0x20012);
        portSettingsOpenFold(r.c.label);
        pce_OpenFullSettingsPage(at.c_str());
        return -2;  // (as above)
    }
    case KIND_SEARCH:
        psndSFXOn((const char*)0x20012);
        if (r.cat == 1) {  // what goes with this moment (port/settings_moment.h): its rows as the search's results
            sMoment = 1;
            sSearchGo = 1;
            portDiscoverUsed("settings_moment");
            return 0;
        }
        searchOpen();
        return 0;
    case KIND_LAUNCHER:
        psndSFXOn((const char*)0x20012);
        Say(portLauncherBackAskStartMenu());
        return 0;
    case KIND_QUIT:
        psndSFXOn((const char*)0x20012);
        pce::leave_list::Open();
        return 0;
    case KIND_RESTART:
        psndSFXOn((const char*)0x20012);
        if (sConfirm) {
            portRestartRequest(1);
        }
        sConfirm = !sConfirm;
        return 0;
    case KIND_LEAVE: {
        psndSFXOn((const char*)0x20012);
        if (!sConfirm) {
            sConfirm = 1;
            sConfirmTap = GetConfirmBy(press);
            sMessage = nullptr;
            return 0;
        }
        sConfirm = 0;
        const char* why = portModeLeaveRefusal();
        if (why == nullptr) {
            portModeLeaveAsk(nullptr, 0, nullptr);
            return -2;
        }
        psndSFXOn((const char*)0x20014);
        Say(why);
        return 0;
    }
    case KIND_FORM:
        return PressForm(&r, press);
    // These close the whole menu: what they do needs the field.
    case KIND_PHOTO:
        psndSFXOn((const char*)0x20012);
        portPhotoRequest();
        return -2;
    case KIND_CLIP:
    case KIND_WHEREAMI: {
        // (a notice says why it isn't possible now)
        const bool isBegun = (r.kind == KIND_CLIP ? portClipNow() : portSoundGuideAskWhere()) != 0;
        psndSFXOn((const char*)(isBegun ? 0x20012 : 0x20014));
        return isBegun ? -2 : 0;
    }
    case KIND_QSTATE:
        // The slots' list opens in the game's window once this menu is gone.
        portQuickStatesPageOpen(r.cat);
        psndSFXOn((const char*)0x20012);
        return -2;
    case KIND_BINDINGS: {
        // The list opens in the game's window once this menu is gone.
        const char* const answer = pce::paper_cut::OpenBindings();
        const bool isOpening = answer == nullptr || strstr(answer, "Close the menu") != nullptr;
        psndSFXOn((const char*)(isOpening ? 0x20012 : 0x20014));
        Say(answer);
        return isOpening ? -2 : 0;
    }
    case KIND_VERSUS:
        // Both sides are set up on the full page, which has Start, too.
        psndSFXOn((const char*)0x20012);
        portSettingsOpenFold("Versus battle");
        pce_OpenFullSettingsPage("Modes/Party");
        return -2;
    case KIND_MAPEDIT:
        psndSFXOn((const char*)0x20012);
        portMapEditorRequest();
        return -2;  // (the editor comes once Mario can walk)
    case KIND_TOUCHEDIT:
        psndSFXOn((const char*)0x20012);
        portTouchEditRequest();
        return -2;  // (the editor comes once the menu has closed)
    case KIND_REMAKELOOK:
        // Missing: this page is drawn with the GameCube game's windows, and this game has none for it yet.
        psndSFXOn((const char*)0x20014);
        Say("Not in Encore yet.");
        return 0;
    default:
        // A switch among the home's quick keys: a choice of more than two goes off from any other, and on to its first.
        if (change(&sRows[sRow], sCat < 0 && r.kind == 1 && r.c.value != nullptr && *r.c.value != 0 &&
                                         *r.c.value != r.c.count - 1
                                     ? -*r.c.value
                                     : 1)) {
            psndSFXOn((const char*)0x20005);
        }
        return 0;
    }
}

/** Left or right on the row with the cursor. */
void TurnRow(int dir) {
    if (sRow < 0 || sRow >= sCount) {
        return;
    }
    const Row* r = &sRows[sRow];
    if (r->held) {
        psndSFXOn((const char*)0x20014);
        Say(kNoFileNote);
    } else if (r->kind == KIND_FORM) {
        psndSFXOn((const char*)0x20005);
        Say(formAct(r->form, r->f.id, dir));
    } else if (panelFormValued(r) ? panelStep(r, dir) : change(r, dir)) {
        psndSFXOn((const char*)0x20005);
    }
}

/** Up (1) or down (-1), from the first row to the sub-tabs. */
void MoveRow(int dir) {
    int first = 0;
    while (first < sCount && !selectable(sRows[first].kind)) {
        first++;
    }
    if (dir > 0 && stripShown() && sRow == first) {
        sStrip = 1;
    } else {
        move(-dir);
    }
    psndSFXOn((const char*)0x20005);
}

// The chosen number's bar, left of its value, as Paper Cut's own; a longer name or value leaves it less room, or none.
const f32 VALUE_MIDDLE = (-435.0f + 750.0f) * ROW_SCALE_X;
const f32 BAR_LENGTH = 260.0f, BAR_LEAST = 90.0f, BAR_HEIGHT = 14.0f, BAR_REACH = 26.0f, BAR_GAP = 24.0f;

bool IsNumber(const Row* r) { return !r->held && (r->kind == 2 || (panelValued(r) && r->c.kind == 2)) && r->c.max > r->c.min; }

/** About as wide as the row's font writes it. */
f32 GetWidthOf(const std::u16string& text, f32 letter) {
    f32 width = 0.0f;
    for (const char16_t c : text) {
        width += c < 0x1100 ? letter : letter * 1.8f;
    }
    return width;
}

/** The bar's two ends, from the middle of the picture; false without one. */
bool GetBar(f32* left, f32* right) {
    if (sCat < 0 || sStrip || s_Info != nullptr || buttonsShown() || sRow < 0 || sRow >= sCount || !IsNumber(&sRows[sRow])) {
        return false;
    }
    *right = 522.0f - GetWidthOf(GetRowValue(&sRows[sRow]), 20.0f) - BAR_GAP;
    *left = std::max(*right - BAR_LENGTH, -480.0f + GetWidthOf(GetRowName(&sRows[sRow]), 17.0f) + BAR_GAP);
    return *right - *left >= BAR_LEAST;
}
f32 GetBarY() { return GetRowY(sRow - GetFirstRow()); }
bool IsOnBar(f32 x, f32 y) {
    f32 left, right;
    return GetBar(&left, &right) && fabsf(y - GetBarY()) <= BAR_REACH && x >= left - 8.0f && x <= right + 8.0f;
}

/** The number as far along as the place on its bar. */
void SetByBar(f32 x) {
    f32 left, right;
    if (!GetBar(&left, &right)) {
        return;
    }
    const Row* const r = &sRows[sRow];
    const int step = r->c.step > 0 ? r->c.step : 1;
    const f32 share = std::clamp((x - left) / (right - left), 0.0f, 1.0f);
    const int value = r->c.min + static_cast<int>(share * static_cast<f32>(r->c.max - r->c.min) / static_cast<f32>(step) + 0.5f) * step;
    const int steps = (value - *r->c.value) / step;
    if (steps != 0 && panelValued(r)) {
        if (panelStep(r, steps)) {
            psndSFXOn((const char*)0x20005);
        }
    } else if (steps != 0) {
        TurnRow(steps);
    }
}

/** The bar has the pointer from its press until it is let go, wherever it wanders up and down. */
bool UseBar(const Pointer& p) {
    static bool s_IsHeld = false;
    static int s_Rest = 0;
    if (p.isPress && IsOnBar(p.x, p.y)) {
        SetByBar(p.x);
        s_IsHeld = false;
        return true;
    }
    if (!p.isHeld) {
        s_IsHeld = s_IsHeld && ++s_Rest < 6;  // (a mouse that lies still tells nothing)
        return s_IsHeld;
    }
    f32 left, right;
    s_IsHeld = GetBar(&left, &right) && (s_IsHeld || IsOnBar(p.heldX, p.heldY));
    s_Rest = 0;
    if (s_IsHeld) {
        SetByBar(p.heldX);
        s_Finger.isDown = false;  // (its lift is no tap and no swipe)
    }
    return s_IsHeld;
}

pce::hud::Painter s_BarPainter([](pce::hud::Canvas& canvas) {
    f32 left, right;
    if (pce_IsPaperCutSettingsUp() && GetBar(&left, &right)) {
        const PortSettingsControl& c = sRows[sRow].c;
        const f32 share = std::clamp(static_cast<f32>(*c.value - c.min) / static_cast<f32>(c.max - c.min), 0.0f, 1.0f);
        canvas.gauge(960.0f + left, 540.0f - GetBarY() - BAR_HEIGHT * 0.5f, right - left, BAR_HEIGHT, share);
    }
});

/** The mouse and a finger on the rows and sub-tabs; true with `result` when that was all for this frame. */
bool UsePointer(Sheet& sheet, WinWork* wp, const Pointer& p, s32* result) {
    *result = 0;
    if (UseBar(p)) {
        return true;
    }
    if (p.side != 0 && stripShown()) {
        subStep(-p.side, "swipe");
        return true;
    }
    for (int i = 0; i < abs(p.rows); i++) {
        if (sCat < 0) {
            homeMove(0, p.rows > 0 ? 1 : -1);
        } else if (stripShown() && fabsf(p.y - STRIP_Y) < KEY_HEIGHT * 0.25f && p.isMouse) {
            subStep(p.rows > 0 ? -1 : 1, "wheel");
        } else if (!sStrip) {
            move(p.rows > 0 ? -1 : 1);
        }
    }
    if (!p.isPress && !p.isHover) {
        return p.rows != 0;
    }
    if (p.isPress) {
        if (!GetOwn().isUp && pce::leave_tab::IsAt(p.x, p.y)) {
            pce::leave_tab::Choose();
            return true;
        }
        const s32 tab = FindMenuTab(wp, p.x, p.y);
        if (tab >= 0) {
            sheet.tab = tab != wp->tab ? tab : -1;
            return true;
        }
        if (sheet.keys[KEY_BACK].look == LOOK_BUTTON && GetKeyPlace(sheet.keys[KEY_BACK]).IsHit(p.x, p.y)) {
            *result = GoBack();
            return true;
        }
    }
    if (stripShown()) {
        for (int i = 0; i < sSubShownCount && i < KEY_BACK; i++) {
            if (sheet.keys[i].look == LOOK_BUTTON && GetKeyPlace(sheet.keys[i]).IsHit(p.x, p.y)) {
                if (p.isPress) {
                    if (!subGo(i, p.isMouse ? "click" : "tap") && !sStrip) {
                        psndSFXOn((const char*)0x20005);
                    }
                    sStrip = 1;
                }
                return p.isPress;
            }
        }
    }
    const int at = FindRow(p.x, p.y);
    if (at < 0) {
        return p.isPress;
    }
    const Press press = p.isMouse ? PRESS_MOUSE : PRESS_FINGER;
    if (at != sRow || sStrip) {
        sRow = at;
        sStrip = 0;
        sMessage = nullptr;
        sConfirm = 0;
        psndSFXOn((const char*)0x20005);
        const Row* r = &sRows[at];
        // A tap on the home, or on a row that asks first, is a press at once; on another row it only goes there.
        const bool isAtOnce = sCat < 0 || r->kind == KIND_LEAVE ||
                              (r->kind == KIND_FORM && (r->f.flags & (PORT_PAUSE_ROW_CONFIRM | PORT_PAUSE_ROW_DIM)) != 0);
        if (!p.isPress || !isAtOnce) {
            return p.isPress;
        }
    } else if (!p.isPress) {
        return false;
    }
    // On a number: its value's left half goes down, its right half up.
    const f32 valueMiddle = VALUE_MIDDLE;
    if (sCat >= 0 && sRows[at].kind == 2 && p.x > valueMiddle - 160.0f * ROW_SCALE_X) {
        TurnRow(p.x < valueMiddle ? -1 : 1);
    } else if (sCat >= 0 && (panelValued(&sRows[at]) || panelFormValued(&sRows[at])) &&
               p.x > valueMiddle - 160.0f * ROW_SCALE_X) {
        // A panel's row that is a setting too: on its value it changes, on its name it opens.
        // (a number at its top goes round to its least, as a choice does)
        const Row* r = &sRows[at];
        const int dir = panelValued(r) && r->c.kind == 2 && r->c.step > 0 && *r->c.value >= r->c.max
                            ? -((r->c.max - r->c.min) / r->c.step + 1)
                            : 1;
        if (panelStep(r, dir)) {
            psndSFXOn((const char*)0x20005);
        }
    } else {
        *result = PressRow(press);
    }
    return true;
}

/** One frame of a page of lines (portPauseInfoOpen). */
s32 RunInfo(WinWork* wp, const Pointer& p) {
    const bool isAtEnd = s_InfoFirst == GetInfoLast();
    ReadInfoLines();
    if (s_Info->bottom && isAtEnd) {
        s_InfoFirst = GetInfoLast();  // (a log stays at its end as it grows)
    }
    const bool isBackKey = p.isPress && GetKeyPlace(GetSheet().keys[KEY_BACK]).IsHit(p.x, p.y);
    if ((wp->trigger & WIN_KEY_B) != 0 || p.isBack || isBackKey) {
        psndSFXOn((const char*)0x20013);
        s_Info = nullptr;
        return 0;
    }
    const int button = (wp->trigger & WIN_KEY_A) != 0 || p.isPress ? 'A'
                       : (wp->trigger & WIN_KEY_X) != 0             ? 'X'
                       : (wp->trigger & WIN_KEY_Y) != 0             ? 'Y'
                                                                    : 0;
    if (button != 0 && s_Info->button != nullptr) {
        psndSFXOn((const char*)0x20012);
        const PortPauseInfo* info = s_Info;
        const int answer = info->button(button);
        if (answer < 0 && s_Info == info) {
            s_Info = nullptr;
        }
        return answer < -1 ? -2 : 0;
    }
    int by = -p.rows;
    if ((wp->stickRepeat & WIN_KEY_STICK_UP) != 0) {
        by = -1;
    } else if ((wp->stickRepeat & WIN_KEY_STICK_DOWN) != 0) {
        by = 1;
    } else if ((wp->stickRepeat & WIN_KEY_STICK_LEFT) != 0) {
        by = -FULL_LIST_LINES;
    } else if ((wp->stickRepeat & WIN_KEY_STICK_RIGHT) != 0) {
        by = FULL_LIST_LINES;
    }
    const int to = std::clamp(s_InfoFirst + by, 0, GetInfoLast());
    if (to != s_InfoFirst) {
        s_InfoFirst = to;
        psndSFXOn((const char*)0x20005);
    }
    return 0;
}

/** What the search was given: its results, the cursor on the first. */
void ShowSearch() {
    sSearchGo = 0;
    sPageRow[sSearchCat + 1] = -1;
    sPageTop[sSearchCat + 1] = 0;
    showPage(sSearchCat);
    for (int i = 0; i < sCount; i++) {
        if (sRows[i].kind != KIND_SEARCH && selectable(sRows[i].kind)) {
            sRow = i;
            break;
        }
    }
    follow();
}

/** To a tab, or "tab/page", or a row there by its English name; a row that opens a panel is opened at once. */
void GoThere(const char* tab, const char* label) {
    const std::string at = tab;
    const size_t slash = at.find('/');
    const int cat = catMeant(at.substr(0, slash).c_str());
    if (cat < 0) {
        return;
    }
    if (label[0] != '\0') {
        psndSFXOn((const char*)0x20012);
        goThereAt(sCats[cat], label);
        if (sRow >= 0 && sRow < sCount && sRows[sRow].kind == KIND_PANEL && strcmp(sRows[sRow].label, label) == 0) {
            panelOpen(sRows[sRow].label);
        }
        return;
    }
    showPage(cat);
    if (slash == std::string::npos) {
        return;
    }
    const std::string page = at.substr(slash + 1);
    for (int i = 0; isModes(cat) && i < sCount; i++) {
        if (sRows[i].kind == KIND_GROUP && page == sRows[i].label) {
            sRow = i;
            showGroup(i);
            return;
        }
    }
    subGoNamed(page.c_str());
}

s32 RunPage(Sheet& sheet, WinWork* wp, const Pointer& p) {
    const unsigned sig = rowsSig();
    if (sig != sRowsSig) {
        sRowsSig = sig;
        sRowsGen++;
        build();
    }
    if (sSearchGo) {
        ShowSearch();
        return 0;
    }
    if (sGoTab != nullptr && sGoLabel != nullptr) {
        const char *tab = sGoTab, *label = sGoLabel;
        sGoTab = sGoLabel = nullptr;
        sMessage = nullptr;
        GoThere(tab, label);
        s_AskedPage = {.isKnown = s_AskedPage.isWaiting && sCat >= 0, .cat = sCat, .group = sGroup, .panel = sPanel};
        return 0;
    }
    const u32 trigger = wp->trigger, stick = wp->stickRepeat;
    if ((trigger & WIN_KEY_X) != 0 && HasPlaceToGo()) {
        const Row r = sRows[sRow];
        psndSFXOn((const char*)0x20012);
        goThere(&r);
        return 0;
    }
    // L and R: the page's sub-tabs; on a page without them, and on the home, the menu's tabs.
    int turn = (trigger & WIN_KEY_L) != 0 ? -1 : (trigger & WIN_KEY_R) != 0 ? 1 : 0;
    if (stripShown()) {
        sheet.stripFrame = sheet.frame;
        turn = turn != 0 ? turn : portPauseSubtabKeyTake();
        if (turn != 0) {
            subStep(turn, "pad");
            stripFocusFirst();
            return 0;
        }
    } else {
        portPauseSubtabKeyTake();
        if (turn != 0) {
            return turn;
        }
    }
    if ((trigger & WIN_KEY_B) != 0 || p.isBack) {
        return GoBack();
    }
    const int wasRow = sRow;
    s32 result = 0;
    if (UsePointer(sheet, wp, p, &result)) {
        return result;
    }
    const int up = (stick & WIN_KEY_STICK_UP) != 0 ? 1 : (stick & WIN_KEY_STICK_DOWN) != 0 ? -1 : 0;
    int side = (stick & WIN_KEY_STICK_LEFT) != 0 ? -1 : (stick & WIN_KEY_STICK_RIGHT) != 0 ? 1 : 0;
    if (portPauseSubtabShiftHeld()) {
        side = 0;  // (Shift with an arrow turns the page: pause_subtabs.cpp)
    }
    if (sStrip && !stripShown()) {
        sStrip = 0;
    }
    if (sStrip) {
        if (side != 0) {
            subStep(side, "pad");
        } else if (up < 0 || (trigger & WIN_KEY_A) != 0) {
            sStrip = 0;
            psndSFXOn((const char*)0x20005);
        }
        return 0;
    }
    if ((trigger & WIN_KEY_A) != 0) {
        return PressRow(PRESS_PAD);
    }
    if (up == 0 && side == 0) {
        return 0;
    }
    sConfirm = 0;
    if (sCat < 0) {
        if (homeMove(up != 0 ? 0 : side, up)) {
            psndSFXOn((const char*)0x20005);
        }
    } else if (up != 0) {
        MoveRow(up);
    } else {
        TurnRow(side);
        return 0;  // (a form's answer to it stays)
    }
    if (sRow != wasRow || sStrip) {
        sMessage = nullptr;
    }
    return 0;
}

/** The menu's sheets still show the Settings page: the open one, or on its way out. */
bool IsSheetThere() {
    if (g_WinWork.openStep != WIN_OPEN_STEP_RUN) {
        return false;
    }
    if (g_WinWork.sheets[0].menu == WIN_MENU_SETTING) {
        return true;
    }
    return g_WinWork.sheets[0].state != WIN_SHEET_STATE_SHOWN;
}

bool HasControls() {
    return GetSheet().isActive && g_WinWork.state == WIN_STATE_MENU + WIN_MENU_SETTING &&
           g_WinWork.settingState == WIN_SETTING_STATE_PAGE;
}

/** After every frame: the layouts, and the end of them. */
pce::features::EachFrame s_Frame([] {
    Sheet& sheet = GetSheet();
    if (!sheet.isUp) {
        return;
    }
    sheet.frame++;
    if (GetOwn().isUp) {
        return;  // (OwnSheet draws it)
    }
    if (g_WinWork.state != WIN_STATE_MENU + WIN_MENU_SETTING) {
        pce_ExitPaperCutSettings();  // (another tab has been opened, or the menu closes)
    }
    if (!IsSheetThere()) {
        Release(sheet);
        return;
    }
    static bool s_HadControls;
    const bool hasControls = HasControls();
    if (s_HadControls && !hasControls) {
        pce::input::SetOverlayMenuOpen(false);  // (vibration's and brightness's windows take the mouse as ever)
    }
    s_HadControls = hasControls;
    DrawSheet(sheet);
});

}  // namespace

// --- What the shared rows ask for after them ------------------------------------------------------------------------

/** Paper Cut's rows of the page, and on the home this game's own three settings. */
static void build(void) {
    const int was = sRow >= 0 && sRow < sCount ? sRows[sRow].kind : 0;
    buildRows();
    if (sCat < 0) {
        // Paper Cut's Quit tab: the way to the launcher is one of its rows, so it takes that key's place on the foot. In the Start
        // menu it is a tab (pause_tabs/leave_tab.h), and there is no key.
        Row* quit = nullptr;
        for (int i = 0; i < sCount; i++) {
            quit = sRows[i].home == HOME_FOOT && sRows[i].kind == KIND_LAUNCHER ? &sRows[i] : quit;
        }
        quit = quit != nullptr ? quit : homeAdd(KIND_QUIT, "", nullptr, HOME_FOOT);
        quit->kind = KIND_QUIT;
        quit->label = "Leave the game?";
        quit->c.note = "Back to file select or the launcher, or quit Paper Cut. It asks first, and says if there is progress since "
                       "your last save.";
        if (!GetOwn().isUp) {
            std::copy(quit + 1, sRows + sCount, quit);
            sCount--;
        } else if (was == KIND_QUIT) {
            sRow = static_cast<int>(quit - sRows);
        }
    }
    if (sCat >= 0 || GetOwn().isUp) {
        return;  // (vibration, brightness and the title screen have windows of the Start menu)
    }
    for (const auto& native : NATIVE) {
        homeAdd(native.kind, native.label, nullptr, HOME_FOOT);
        if (native.kind == was) {
            sRow = sCount - 1;
        }
    }
    homeShow(sRows, sCount, static_cast<int>(sRow));  // (the cursor's row in the columns' view)
}

/** The home: a line of keys, the two columns of tabs under their headings, and the foot's line of keys. */
static void homeLayout(const Row* rows, int count, HomeLayout* l) {
    const int n = std::min(count, HOME_MAX);
    int counts[HOME_FOOT + 1] = {}, at[HOME_FOOT + 1] = {};
    memset(l, 0, sizeof(*l));
    for (int i = 0; i < n; i++) {
        counts[rows[i].home]++;
    }
    l->lines = counts[HOME_QUICK] > 0 ? 1 : 0;
    l->headY = COLUMN_HEAD_Y;
    l->step = COLUMN_STEP;
    l->rows = std::max(counts[HOME_GAME], counts[HOME_DEVICE]);
    l->shown = std::min(l->rows, static_cast<int>((COLUMN_TOP - (FOOT_Y + COLUMN_STEP)) / COLUMN_STEP) + 1);
    l->first = std::clamp(sHomeFirst, 0, l->rows - l->shown);
    for (int i = 0; i < n; i++) {
        const int zone = rows[i].home, place = at[zone]++;
        HomeRect* r = &l->r[i];
        r->kx = 1.0f;
        if (zone == HOME_GAME || zone == HOME_DEVICE) {
            r->x = zone == HOME_GAME ? -COLUMN_X : COLUMN_X;
            r->y = COLUMN_TOP - COLUMN_STEP * (place - l->first);
            r->s = COLUMN_SCALE;
            r->h = COLUMN_STEP;
            r->shown = place >= l->first && place < l->first + l->shown;
        } else {
            r->x = GetLineX(place, counts[zone]);
            r->y = zone == HOME_QUICK ? HOME_TOP - HOME_KEY_H * 0.5f : FOOT_Y;
            r->s = GetLineScale(counts[zone]);
            r->h = KEY_HEIGHT * r->s;
            r->shown = zone == HOME_QUICK || zone == HOME_FOOT;
        }
        r->w = KEY_WIDTH * r->s;
    }
}

// --- The Settings page (settings_tab.h) -----------------------------------------------------------------------------

void pce_EnterPaperCutSettings(WinWork* wp) {
    (void)wp;
    Sheet& sheet = GetSheet();
    Load(sheet);
    if (sheet.isActive) {
        return;
    }
    // Each opening starts on the home, on its first tab.
    std::fill(std::begin(sPageRow), std::end(sPageRow), -1);
    std::fill(std::begin(sPageTop), std::end(sPageTop), 0);
    std::fill(std::begin(sGroupRow), std::end(sGroupRow), -1);
    std::fill(std::begin(sGroupTop), std::end(sGroupTop), 0);
    for (int i = 0; i < MAX_CATS; i++) {
        sSub[i] = 0;
        std::fill(std::begin(sSubRow[i]), std::end(sSubRow[i]), -1);
        std::fill(std::begin(sSubTop[i]), std::end(sSubTop[i]), 0);
    }
    sCat = sGroup = -1;
    sPanel = nullptr;
    sStrip = sConfirm = sCount = 0;
    sRow = sTop = 0;
    sMessage = nullptr;
    sHomeFresh = 1;
    sHomeFirst = 0;
    s_Info = nullptr;
    s_Finger = Finger();
    build();
    sRowsSig = rowsSig();
    sheet.isActive = true;
    sheet.tab = -1;
    pce::input::ClearTouchPointers();
    pce::input::TakeMouse();
}

s32 pce_RunPaperCutSettings(WinWork* wp) {
    Sheet& sheet = GetSheet();
    if (!sheet.isActive || !sheet.isUp) {
        pce_EnterPaperCutSettings(wp);
    }
    if (s_IsLeaving) {
        s_IsLeaving = false;
        return -2;
    }
    if (pce::game_ui::IsListOpen() || pce::game_ui::IsSheetOpen()) {  // (a list that a row has opened lies over it)
        g_WinWork.flags |= WIN_CURSOR_HIDDEN;
        Fill(sheet);
        return 0;
    }
    if (pce::leave_tab::IsOn()) {  // (the tab with the X has the buttons, the mouse and the fingers)
        pce::input::SetOverlayMenuOpen(true);
        Fill(sheet);
        return 0;
    }
    // The mouse and the fingers come here, and aren't made into buttons (menu_mouse).
    pce::input::SetOverlayMenuOpen(true);
    const Pointer pointer = ReadPointer();
    s32 result = 0;
    if (g_WinWork.sheets[0].state == WIN_SHEET_STATE_SHOWN) {
        if ((wp->trigger & WIN_KEY_CLOSE) != 0) {
            result = -2;
        } else {
            result = s_Info != nullptr ? RunInfo(wp, pointer) : RunPage(sheet, wp, pointer);
        }
    }
    Fill(sheet);
    PointFinger(sheet, wp);
    if (sheet.isCursorOut) {
        g_WinWork.flags |= WIN_CURSOR_HIDDEN;
    } else {
        g_WinWork.flags &= ~WIN_CURSOR_HIDDEN;
    }
    if (result == 0) {
        UpdateHelp(wp);
    }
    return result;
}

void pce_ExitPaperCutSettings() {
    Sheet& sheet = GetSheet();
    if (!sheet.isActive) {
        return;
    }
    sheet.isActive = false;
    s_Info = nullptr;
    s_AskedPage = {};
    pce::input::SetOverlayMenuOpen(false);
}

namespace {

/** The page without the Start menu: over the title, in battle, or while a scene keeps Mario from opening it. */
class OwnSheet : public pce::game_ui::Sheet {
public:
    bool load(pce::game_ui::Layouts* layouts, Layer* window) override {
        OwnPage& own = GetOwn();
        if (!layouts->add(&own.page, "MainMenu_Setting") || !own.hand.load(layouts)) {
            return false;
        }
        if (own.work == nullptr) {
            own.work = new WinWork();
        }
        window->attach("Lct_IO", &own.page);
        return true;
    }
    void open() override {
        OwnPage& own = GetOwn();
        Release(GetSheet());  // (the Start menu's, if it hasn't let go of them yet)
        own.isUp = true;
        own.page.show();
        const char* const tab = sGoTab;
        const char* const label = sGoLabel;
        pce_EnterPaperCutSettings(own.work);
        sGoTab = tab;
        sGoLabel = label;
        GetSheet().title.clear();
        pce::input::SetOverlayMenuOpen(true);
    }
    void work(const pce::game_ui::SheetInput& input) override {
        using namespace pce::game_ui;
        const struct {
            u32 from, trigger, stick;
        } KEYS[] = {{SHEET_A, WIN_KEY_A, 0},         {SHEET_B, WIN_KEY_B, 0},         {SHEET_X, WIN_KEY_X, 0},
                    {SHEET_Y, WIN_KEY_Y, 0},         {SHEET_L, WIN_KEY_L, 0},         {SHEET_R, WIN_KEY_R, 0},
                    {SHEET_UP, 0, WIN_KEY_STICK_UP}, {SHEET_DOWN, 0, WIN_KEY_STICK_DOWN}, {SHEET_LEFT, 0, WIN_KEY_STICK_LEFT},
                    {SHEET_RIGHT, 0, WIN_KEY_STICK_RIGHT}};
        WinWork* const wp = GetOwn().work;
        wp->trigger = wp->stickRepeat = 0;
        for (const auto& key : KEYS) {
            if ((input.pressed & key.from) != 0) {
                wp->trigger |= key.trigger;
                wp->stickRepeat |= key.stick;
            }
        }
        Pointer pointer;
        pointer.x = input.pointer.x;
        pointer.y = input.pointer.y;
        pointer.isPress = input.pointer.isPress;
        pointer.isHover = input.pointer.isHover;
        pointer.isMouse = input.pointer.isMouse;
        pointer.isBack = input.pointer.isBack;
        pointer.rows = input.pointer.rows;
        pointer.side = input.pointer.side;
        const s32 result = s_Info != nullptr ? RunInfo(wp, pointer) : RunPage(GetSheet(), wp, pointer);
        if (result == -2) {
            CloseSheet();
        } else {
            UpdateHelp(wp);
        }
    }
    void draw(f32 z) override {
        GetOwn().z = z;
        DrawSheet(GetSheet());
        PointFinger(GetSheet(), GetOwn().work);
        GetOwn().hand.draw();
    }
    bool isForAnyMoment() const override { return true; }
    void closed() override {
        OwnPage& own = GetOwn();
        pce_ExitPaperCutSettings();
        own.hand.hide();
        Release(GetSheet());
        own.isUp = false;
    }
};

// The page's QR code on a sheet of the game's paper, right of its lines, which are broken for that (code_cards.cpp).
pce::hud::Painter s_CodePainter([](pce::hud::Canvas& canvas) {
    const int size = s_Info != nullptr && s_Info->qrSize != nullptr && pce_IsPaperCutSettingsUp() ? s_Info->qrSize() : 0;
    if (size <= 0) {
        return;
    }
    const int QUIET = 4, across = size + 2 * QUIET;  // (a camera needs the white round it)
    static std::vector<u8> s_Modules;
    static std::shared_ptr<const std::vector<u8>> s_Pixels;
    static u64 s_Id = 0;
    std::vector<u8> modules(static_cast<size_t>(across) * across, 0);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            modules[static_cast<size_t>(y + QUIET) * across + x + QUIET] = s_Info->qrModule(x, y) != 0 ? 1 : 0;
        }
    }
    if (s_Pixels == nullptr || modules != s_Modules) {
        auto pixels = std::make_shared<std::vector<u8>>(modules.size() * 4, u8(255));
        for (size_t i = 0; i < modules.size(); i++) {
            if (modules[i] != 0) {
                (*pixels)[i * 4] = (*pixels)[i * 4 + 1] = (*pixels)[i * 4 + 2] = 0;
            }
        }
        s_Pixels = std::move(pixels);
        s_Modules = std::move(modules);
        s_Id = 0x51520000u + (s_Id + 1) % 0x10000u;
    }
    // Every module as many whole places as the next, or some are wider than others.
    const f32 side = floorf(500.0f / static_cast<f32>(across)) * static_cast<f32>(across), x = 1310.0f - side * 0.5f, y = 540.0f - side * 0.5f;
    canvas.window(x - 24.0f, y - 24.0f, side + 48.0f, side + 48.0f);
    canvas.image(x, y, side, side, across, across, s_Pixels, {.smooth = false, .cacheId = s_Id});
});

}  // namespace

void pce_OpenPaperCutSettings(const char* tab, const char* label) {
    static std::string s_Tab, s_Label;
    s_Tab = tab != nullptr ? tab : "";
    s_Label = label != nullptr ? label : "";
    sGoTab = tab != nullptr ? s_Tab.c_str() : nullptr;
    sGoLabel = tab != nullptr ? s_Label.c_str() : nullptr;
    if (GetOwn().isUp || (g_WinWork.openStep == WIN_OPEN_STEP_RUN && g_WinWork.state == WIN_STATE_MENU + WIN_MENU_SETTING)) {
        return;  // (it goes there in the next frame)
    }
    if (g_WinWork.openStep == WIN_OPEN_STEP_RUN) {
        for (s32 i = 0; i < g_WinWork.tabCount; i++) {
            if (g_WinWork.tabs[i].menu == WIN_MENU_SETTING) {
                GetSheet().tab = i;
            }
        }
    } else if (pce::features::IsInGame() && (pce::tools::IsLoadingMap() || pce::features::GetPlayer() == nullptr)) {
        // Between two rooms there is no Mario, whom the menu shows: it opens once he stands in the next one.
        static std::weak_ptr<bool> s_Waiting;  // (pressed twice it opens once; the title screen forgets what waits)
        const std::shared_ptr<bool> isPage = s_Waiting.expired() ? std::make_shared<bool>(tab != nullptr) : nullptr;
        if (isPage != nullptr) {
            s_Waiting = isPage;
            pce::tools::WhenFree([isPage] { pce_OpenPaperCutSettings(*isPage ? s_Tab.c_str() : nullptr, *isPage ? s_Label.c_str() : nullptr); });
        }
    } else if (pce::features::IsInGame() && !pce::hud::IsInBattle() && winCanOpen()) {
        s_AskedPage = {.isWaiting = tab != nullptr};
        g_Manager->openMenu(WIN_MENU_SETTING);
    } else {
        s_AskedPage = {.isWaiting = tab != nullptr};
        pce::game_ui::OpenSheet(std::make_unique<OwnSheet>());
    }
}

void pce_TogglePaperCutSettings() {
    if (pce_IsPaperCutSettingsUp()) {
        pce_ClosePaperCutSettings();
    } else if (g_WinWork.openStep == WIN_OPEN_STEP_CLOSED || g_WinWork.openStep == WIN_OPEN_STEP_RUN) {
        pce_OpenPaperCutSettings(nullptr, nullptr);
    }
}

void pce_ClosePaperCutSettings() {
    if (GetOwn().isUp) {
        pce::game_ui::CloseSheet();
    } else {
        s_IsLeaving = pce_IsPaperCutSettingsUp();
    }
}

bool pce_IsPaperCutSettingsUp() {
    return GetOwn().isUp || (g_WinWork.openStep == WIN_OPEN_STEP_RUN && g_WinWork.state == WIN_STATE_MENU + WIN_MENU_SETTING);
}

void pce_OpenFullSettingsPage(const char* tab) {
    const auto elsewhere = gPortSettingsElsewhere;
    gPortSettingsElsewhere = nullptr;
    if (tab != nullptr) {
        portSettingsOpenAt(tab);
    } else {
        portSettingsToggle();
    }
    gPortSettingsElsewhere = elsewhere;
}

// Whatever of Paper Cut's asks for the settings (the touch controls' button, a file dropped on the window, a mode's row) gets
// this tab of the game's own menu. The full page comes only by the rows that say so. It may be asked for on the window's thread,
// so the menu opens in the game's next frame.
static std::mutex s_AskedMutex;
static bool s_IsAsked = false, s_IsAskedFor = false;
static std::string s_AskedTab;

static const bool s_IsHere = [] {
    gPortSettingsElsewhere = [](const char* tab) {
        std::lock_guard<std::mutex> lock(s_AskedMutex);
        s_IsAsked = true;
        s_IsAskedFor = tab != nullptr;
        s_AskedTab = tab != nullptr ? tab : "";
        return 1;
    };
    return true;
}();

static pce::features::EachFrame s_Asked([] {
    std::string tab;
    bool isFor = false;
    {
        std::lock_guard<std::mutex> lock(s_AskedMutex);
        if (!s_IsAsked) {
            return;
        }
        s_IsAsked = false;
        isFor = s_IsAskedFor;
        tab = s_AskedTab;
    }
    if (isFor) {
        pce_OpenPaperCutSettings(tab.c_str(), "");
    } else {
        pce_TogglePaperCutSettings();
    }
});

s32 pce_FindStartMenuTab(WinWork* wp, f32 x, f32 y) {
    if (pce::leave_tab::IsAt(x, y)) {
        pce::leave_tab::Choose();
        return wp->tabCount - 1;
    }
    return FindMenuTab(wp, x, y);
}

void pce_PressStartMenuTab(s32 tab) { GetSheet().tab = tab != g_WinWork.tab ? tab : -1; }

s32 pce_TakePaperCutSettingsTab() {
    Sheet& sheet = GetSheet();
    const s32 tab = sheet.tab;
    sheet.tab = -1;
    return tab;
}

// --- What Paper Cut's forms ask of the tab (port/pause_forms.h) -----------------------------------------------------

extern "C" {

/** The keys that turn the sub-tabs are theirs only while they are shown (pause_subtabs.cpp). */
int portPauseSubtabsUp(void) {
    const Sheet& sheet = GetSheet();
    return sheet.isActive && sheet.stripFrame != 0 && sheet.frame - sheet.stripFrame < 3;
}

/** There is no second screen's copy of the menu: every row does its work here. */
const char* portPauseSecondScreenAct(int id, int dir) {
    (void)id;
    (void)dir;
    return nullptr;
}

/** A page of lines over the tab, and a QR code beside them if it has one (s_CodePainter). */
void portPauseInfoOpen(const PortPauseInfo* info) {
    s_Info = info;
    ReadInfoLines();
    s_InfoFirst = info != nullptr && info->bottom ? GetInfoLast() : 0;
}

/**
 * Missing: a page that draws itself. It would do so with the GameCube game's windows, and there are none here to give
 * it, so the row that opened it says so.
 */
void portPauseOpenPage(const PortPausePage* page, int arg) {
    if (page == nullptr) {  // (the page shown goes)
        s_Info = nullptr;
        return;
    }
    if (page->open != nullptr && page->disp == nullptr) {  // one of this game's own, which opens a page of lines
        page->open(arg);
        return;
    }
    s_IsPageMissing = true;
    psndSFXOn((const char*)0x20014);
    Say("Not in Encore yet.");
}
void portPauseResumePage(const PortPausePage* page) { (void)page; }
const PortPausePage* portPausePage(void) { return nullptr; }

/**
 * A text typed on the console's keyboard, or the host's own; the game waits. A letter that `charset` has only in its
 * other case becomes that one, any other outside of it goes.
 */
void portPauseTextOpen(const char* title, const char* text, int max, const char* charset, void (*done)(const char* text)) {
    if (pce::paper_cut::OpenLetterPage(title, text, max, charset, done)) {
        return;
    }
    std::string typed = text != nullptr ? text : "";
    if (!pce::shared::AskText(ToGameText(portTrGame(title != nullptr ? title : "")), max, &typed)) {
        return;
    }
    std::string kept;
    const bool hasKana = charset != nullptr && charset[0] == '\x01';  // PORT_PAUSE_CHARS_FIND
    for (const char c : typed) {
        const bool isOther = static_cast<unsigned char>(c) >= 0x80;
        const char otherCase = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
        if (charset == nullptr || (isOther ? hasKana : strchr(charset, c) != nullptr)) {
            kept += c;
        } else if (!isOther && strchr(charset, otherCase) != nullptr) {
            kept += otherCase;  // (a code's capitals, typed small)
        }
    }
    if (static_cast<int>(kept.size()) > max) {
        size_t end = max;
        while (end > 0 && (static_cast<unsigned char>(kept[end]) & 0xc0) == 0x80) {
            end--;
        }
        kept.resize(end);
    }
    if (done != nullptr) {
        done(kept.c_str());
    }
}

/** The text on lines of at most `cols` columns (a Japanese or Chinese letter takes two), broken between words. */
void portPauseWrapCols(const char* text, char* out, size_t size, int cols) {
    size_t length = 0, space = SIZE_MAX;
    int column = 0, spaceColumn = 0;
    if (size == 0) {
        return;
    }
    while (*text != '\0') {
        const unsigned char lead = static_cast<unsigned char>(*text);
        size_t bytes = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
        bytes = strnlen(text, bytes);
        int width = lead >= 0xe3 ? 2 : 1;
        if (lead == '{') {  // a button ({A}, {STICK}): one picture, never broken
            size_t name = 1;
            while ((text[name] >= 'A' && text[name] <= 'Z') || (text[name] >= '0' && text[name] <= '9') || text[name] == '_') {
                name++;
            }
            if (name > 1 && text[name] == '}') {
                bytes = name + 1;
                width = 2;
            }
        }
        if (length + bytes + 1 >= size) {
            break;
        }
        if (*text == '\n') {
            out[length++] = *text++;
            column = 0;
            space = SIZE_MAX;
            continue;
        }
        if (column + width > cols && column > 0) {
            if (*text == ' ') {
                out[length++] = '\n';
                text++;
                column = 0;
                space = SIZE_MAX;
                continue;
            }
            if (space != SIZE_MAX) {
                out[space] = '\n';
                column -= spaceColumn + 1;
            } else {
                out[length++] = '\n';
                column = 0;
            }
            space = SIZE_MAX;
        }
        if (*text == ' ') {
            space = length;
            spaceColumn = column;
        }
        memcpy(out + length, text, bytes);
        length += bytes;
        text += bytes;
        column += width;
    }
    out[length] = '\0';
}

}  // extern "C"
