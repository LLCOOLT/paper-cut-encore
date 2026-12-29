// Pages with rows in the game's own window for lists of things to read (game_ui.h).
//
// The window is Wdw_Select_ItemL: a title, ten rows that take turns (Lct_Pos_01 to _10, eight of them within the window's
// edges), a scroll bar and the line that says what A and B do. ui::hud::SelectWindow works it for the game's own lists; this
// moves it the same way.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "framework/kit.h"
#include "framework/scripts.h"
#include "game_ui.h"
#include "gfx/lct/locator.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "msg/text_writer.h"
#include "nn/g3d/g3d_MaterialObj.h"
#include "nn/g3d/g3d_ModelObj.h"
#include "pce/input.h"
#include "pce/mouse.h"
#include "paper_cut/text_tags.h"
#include "pce/touch.h"
#include "port/speech.h"
#include "shared/shared.h"
#include "sheets.h"
#include "ui/hud/hud.h"
#include "ui/hud/win_root.h"

namespace pce {
namespace game_ui {
namespace {

const char WINDOW[] = "Wdw_Select_ItemL";
const int PART_COUNT = 10, SEEN = 7;
const f32 WINDOW_ROW_WIDTH = 1000.0f;
const f32 ICON_ROOM = 62.0f;  // how far the game moves a row's text on beside its icon
// The two words of the window's lowest line, "B Stop" and "A Confirm": a finger and the mouse press them.
const Place BACK_HINT = {300.0f, -271.0f, 160.0f, 70.0f}, CHOOSE_HINT = {470.0f, -271.0f, 180.0f, 70.0f};

enum Step { STEP_NONE, STEP_WAIT, STEP_LOAD, STEP_IN, STEP_RUN, STEP_OUT, STEP_LET_GO };

/** What one of the ten rows shows, so that only a change is written. */
struct Part {
    int row = -1;
    ListRow shown;
    bool isSelected = false;
    bool isGrey = false;
    bool hasIcon = false;
};

struct List {
    std::vector<ListPage> pages;
    Step step = STEP_NONE;
    Layouts layouts;
    ui::Layer window;
    Hand hand;
    Part parts[PART_COUNT];
    std::u16string title;
    f32 rowHeight = 0.0f, scroll = 0.0f, z = 0.0f;
    int top = 0;
    bool isFresh = false;  // another page: everything is printed again, and the rows don't glide
    std::string said;
};

/** Never destroyed: at the end of the game its layouts would ask for managers that are gone. */
List& GetList() {
    static List* const s_List = new List();
    return *s_List;
}

// ---------------------------------------------------------------------------------------------------------------------
// The controller, which the page keeps from the game
// ---------------------------------------------------------------------------------------------------------------------

enum Key : u32 { KEY_UP = 1, KEY_DOWN = 2, KEY_LEFT = 4, KEY_RIGHT = 8, KEY_A = 16, KEY_B = 32, KEY_PAGE_UP = 64, KEY_PAGE_DOWN = 128 };
u32 s_Held = ~0u, s_Pressed = 0;
int s_HeldFrames = 0;

u32 ReadKeys(const input::PlayerState& pad) {
    const int FAR = 16000;
    const struct {
        u64 button;
        bool isPushed;
        u32 key;
    } keys[] = {{input::Button_Up, pad.leftY > FAR, KEY_UP},          {input::Button_Down, pad.leftY < -FAR, KEY_DOWN},
                {input::Button_Left, pad.leftX < -FAR, KEY_LEFT},     {input::Button_Right, pad.leftX > FAR, KEY_RIGHT},
                {input::Button_A, false, KEY_A},                      {input::Button_B, false, KEY_B},
                {input::Button_L | input::Button_ZL, false, KEY_PAGE_UP}, {input::Button_R | input::Button_ZR, false, KEY_PAGE_DOWN}};
    u32 held = 0;
    for (const auto& key : keys) {
        held |= (pad.buttons & key.button) != 0 || key.isPushed ? key.key : 0;
    }
    return held;
}

keys::Filter s_Filter([] { return GetList().step >= STEP_LOAD && !IsSheetOnTop(); }, [](input::PlayerState& pad) {
    const u32 held = ReadKeys(pad);
    s_Pressed |= held & ~s_Held;
    // A direction that is held goes on, as in the game's menus (30 frames are a second).
    const u32 directions = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
    s_HeldFrames = held == s_Held && (held & directions) != 0 ? s_HeldFrames + 1 : 0;
    if (s_HeldFrames >= 12 && s_HeldFrames % 3 == 0) {
        s_Pressed |= held & directions;
    }
    s_Held = held;
    // The right stick is the help window's own.
    const int rightX = pad.rightX, rightY = pad.rightY;
    const bool isLast = GetList().step == STEP_LET_GO;
    keys::KeepAll(pad);
    if (!isLast) {
        pad.rightX = rightX;
        pad.rightY = rightY;
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// The window
// ---------------------------------------------------------------------------------------------------------------------

std::string GetPartName(int row) {
    char name[16];
    snprintf(name, sizeof(name), "Lct_Pos_%02d", row % PART_COUNT + 1);
    return name;
}

bool IsAnimEnd(ui::Layer& layer) {
    if (layer.m_Model == nullptr || layer.m_Model->m_Obj == nullptr || layer.m_Model->m_Obj->m_AnimSet == nullptr ||
        layer.m_Model->m_Obj->m_AnimSet->m_Anims.empty()) {
        return true;
    }
    ::gfx::ModelAnim* const anim = layer.m_Model->m_Obj->m_AnimSet->m_Anims[0].get();
    return anim == nullptr || anim->isEnd();
}

void PlayPart(List& list, int row, const char* anim, int channel) {
    list.window.playPartAnim(GetPartName(row).c_str(), (std::string("Btn_Select_GoodsL_") + anim).c_str(), channel, true, false, false);
}

/**
 * The grey look of a row that can't be chosen. The game's own lists play "Disable" on such a row, which gives it a grey button
 * (Btn_Select_Goods). This window's wider rows don't have that one: theirs is made as dark here, after the animations have had their turn.
 */
void DrawGrey(List& list) {
    const f32 GREY = 0.6f;
    for (int at = 0; at < PART_COUNT; at++) {
        Part& part = list.parts[at];
        ui::BindModel* const model = part.row >= 0 ? list.window.findPartModel(GetPartName(at).c_str()) : nullptr;
        if (model == nullptr || model->m_Obj == nullptr || (!part.isGrey && !part.shown.isDim)) {
            continue;
        }
        part.isGrey = part.shown.isDim;
        nn::g3d::ModelObj& shapes = model->m_Obj->m_G3dModel;
        for (int i = 0; i < shapes.GetMaterialCount(); i++) {
            nn::g3d::MaterialObj* const material = shapes.GetMaterial(i);
            const char* const name = material->GetResource()->GetName();
            if (strcmp(name, "Mt_Btn_Default") != 0 && strcmp(name, "Mt_Btn_Select") != 0) {
                continue;
            }
            const nn::g3d::ResDic* const dic = material->GetResource()->GetShaderParamDic();
            const int index = dic != nullptr ? dic->FindIndex("diffuse") : -1;
            if (index >= 0) {
                f32* const color = static_cast<f32*>(material->EditShaderParam(index));
                color[0] = color[1] = color[2] = part.isGrey ? GREY : 1.0f;
            }
        }
    }
}

/** Puts the rows where the list has scrolled to, and writes what is new on them. */
void DrawRows(List& list, const std::vector<ListRow>& rows, size_t cursor) {
    const f32 height = list.rowHeight;
    const f32 target = height * static_cast<f32>(list.top);
    const f32 step = (target - list.scroll) * 0.5f;
    list.scroll = list.isFresh || fabsf(step) < 0.5f ? target : list.scroll + step;
    bool isUsed[PART_COUNT] = {};
    for (int row = 0; row < static_cast<int>(rows.size()); row++) {
        const f32 y = list.scroll - height * static_cast<f32>(row);
        if (y >= 2.0f * height || y <= -height * static_cast<f32>(SEEN + 1)) {
            continue;
        }
        const int at = row % PART_COUNT;
        Part& part = list.parts[at];
        const std::string name = GetPartName(row);
        const ListRow& now = rows[row];
        const bool isSelected = row == static_cast<int>(cursor);
        isUsed[at] = true;
        const bool isNew = list.isFresh || part.row != row;
        if (isNew) {
            list.window.showLocator(name.c_str());
            PlayPart(list, row, "Price_Off", 3);
            PlayPart(list, row, "Icon_Off", 4);
            PlayPart(list, row, "New_Off", 9);
            part.hasIcon = false;
        }
        bool isIconNew = false;
        if (now.icon && !part.hasIcon) {
            ui::BindModel* const model = list.window.findPartModel(name.c_str());
            if (model != nullptr && model->m_Obj != nullptr && now.icon(model->m_Obj)) {
                PlayPart(list, row, "Icon_On", 4);
                part.hasIcon = isIconNew = true;
            }
        }
        if (isNew || part.isSelected != isSelected) {
            PlayPart(list, row, isSelected ? "Select" : "Default", 0);
        }
        if (isNew || part.shown.isChecked != now.isChecked) {
            PlayPart(list, row, now.isChecked ? "Check_On" : "Check_Off", 8);
        }
        if (isNew || part.shown.name != now.name || part.shown.value != now.value || isIconNew) {
            std::vector<Words> words;
            f32 room = 840.0f;
            if (!now.value.empty()) {
                const std::u16string value = Cut(now.value, 34);
                const f32 valueRoom = CountLetters(value) > 20 ? 420.0f : 300.0f;
                words.push_back({value, part.hasIcon ? 850.0f - ICON_ROOM : 850.0f, valueRoom, msg::DRAW_FLAG_ORIGIN_MIDDLE | msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT});
                room -= valueRoom + 10.0f;
            }
            words.push_back({now.name, 0.0f, room - (part.hasIcon ? ICON_ROOM : 0.0f), msg::DRAW_FLAG_ORIGIN_MIDDLE});
            Print(list.window, name.c_str(), "Txt_", "Wdw_Select_Item_00", words);
        }
        part.row = row;
        part.isSelected = isSelected;
        part.shown.name = now.name;
        part.shown.value = now.value;
        part.shown.isChecked = now.isChecked;
        part.shown.isDim = now.isDim;
        if (ui::BindModel* const model = list.window.findPartModel(name.c_str())) {
            model->m_Translate = math::Vec3(0.0f, y + height * static_cast<f32>(at), 0.0f)._v;
        }
    }
    for (int at = 0; at < PART_COUNT; at++) {
        if (!isUsed[at] && (list.parts[at].row >= 0 || list.isFresh)) {
            list.window.hideLocator(GetPartName(at).c_str());
            list.parts[at].row = -1;
        }
    }
}

void DrawTitle(List& list, const ListPage& page) {
    const std::u16string title = page.title ? page.title() : std::u16string();
    if (list.isFresh || title != list.title) {
        list.title = title;
        Print(list.window, nullptr, "Txt_Title", "Wdw_Select_Item_Title_00", {{title, 0.0f, 760.0f, msg::DRAW_FLAG_CENTERED}});
    }
}

/** The middle of a row's place on the screen, where the hand points at it. */
bool GetRowPlace(List& list, int row, f32* x, f32* y) {
    const nn::util::Vector3f& place = list.window.getLocatorPos(GetPartName(row).c_str(), "Lct_C_");
    *x = place.GetX();
    *y = place.GetY();
    return list.parts[row % PART_COUNT].row == row && (*x != 0.0f || *y != 0.0f);
}

// ---------------------------------------------------------------------------------------------------------------------
// Working it
// ---------------------------------------------------------------------------------------------------------------------

void Follow(List& list, size_t cursor, size_t count) {
    const int most = std::max(static_cast<int>(count) - SEEN, 0);
    list.top = std::clamp(list.top, static_cast<int>(cursor) - SEEN + 1, static_cast<int>(cursor));
    list.top = std::clamp(list.top, 0, most);
}

/** The page that was open is another now. */
void Refresh(List& list) {
    list.isFresh = true;
    list.top = 0;
    list.said.clear();
}

void Leave(List& list) {
    Play(SOUND_BACK);
    CloseList();
    static_cast<void>(list);
}

void Choose(List& list, const ListRow& row, size_t cursor) {
    if (row.isDim || !row.choose) {
        Play(SOUND_CANT);
        return;
    }
    Play(SOUND_CHOOSE);
    PlayPart(list, static_cast<int>(cursor), "Push", 0);
    list.parts[cursor % PART_COUNT].isSelected = false;  // (its look for a chosen row comes back with the next frame)
    row.choose();
}

/** One frame of the controls on the page on top. It may be another one, or none, after. */
void Work(List& list, const std::vector<ListRow>& rows) {
    ListPage& page = list.pages.back();
    const u32 pressed = s_Pressed;
    s_Pressed = 0;
    const Pointer pointer = ReadPointer(list.rowHeight);
    if ((pressed & KEY_B) != 0 || pointer.isBack) {
        Leave(list);
        return;
    }
    const int count = static_cast<int>(rows.size());
    int cursor = static_cast<int>(page.cursor);
    if (pointer.isPress || pointer.isHover) {
        if (pointer.isPress && BACK_HINT.isHit(pointer.x, pointer.y)) {
            Leave(list);
            return;
        }
        if (pointer.isPress && CHOOSE_HINT.isHit(pointer.x, pointer.y) && count > 0) {
            Choose(list, rows[cursor], page.cursor);
            return;
        }
        for (int row = list.top; row < count && row < list.top + SEEN; row++) {
            f32 x, y;
            if (!GetRowPlace(list, row, &x, &y) ||
                !Place{x + WINDOW_ROW_WIDTH * 0.5f, y, WINDOW_ROW_WIDTH, list.rowHeight}.isHit(pointer.x, pointer.y)) {
                continue;
            }
            if (row != cursor) {
                page.cursor = static_cast<size_t>(row);
                Play(SOUND_MOVE);
            }
            if (pointer.isPress) {
                Choose(list, rows[row], page.cursor);
            }
            return;
        }
    }
    if (count == 0) {
        return;
    }
    if ((pressed & KEY_A) != 0) {
        Choose(list, rows[cursor], page.cursor);
        return;
    }
    const int side = pointer.side != 0 ? pointer.side : (pressed & KEY_LEFT) != 0 ? -1 : (pressed & KEY_RIGHT) != 0 ? 1 : 0;
    if (side != 0 && rows[cursor].turn && !rows[cursor].isDim) {
        Play(SOUND_MOVE);
        rows[cursor].turn(side);
        return;
    }
    int by = -pointer.rows;
    if (side != 0) {
        by = side * (SEEN - 1);
    } else if ((pressed & (KEY_PAGE_UP | KEY_PAGE_DOWN)) != 0) {
        by = (pressed & KEY_PAGE_UP) != 0 ? -(SEEN - 1) : SEEN - 1;
    } else if ((pressed & KEY_UP) != 0) {
        by = cursor > 0 ? -1 : count - 1;  // (round to the other end, as the game's lists)
    } else if ((pressed & KEY_DOWN) != 0) {
        by = cursor < count - 1 ? 1 : 1 - count;
    }
    const int to = std::clamp(cursor + by, 0, count - 1);
    if (to != cursor) {
        page.cursor = static_cast<size_t>(to);
        Play(SOUND_MOVE);
    }
}

/** Read aloud: the title once, then the row, its value and its help, when one of them changes. */
void Speak(List& list, const std::vector<ListRow>& rows, size_t cursor) {
    std::u16string text = list.said.empty() ? list.title + u". " : std::u16string();
    std::string row;
    if (cursor < rows.size()) {
        const ListRow& now = rows[cursor];
        const std::u16string all = now.name + (now.value.empty() ? u"" : u", ") + now.value + u". " + now.help;
        row = paper_cut::ToSpoken(all.c_str(), all.size());
    }
    if (row != list.said || list.said.empty()) {
        portSpeechMenu((shared::ToUtf8(text) + row).c_str());
        list.said = row.empty() ? " " : row;
    }
}

void Fill(List& list) {
    ListPage& page = list.pages.back();
    const std::vector<ListRow> rows = page.rows ? page.rows() : std::vector<ListRow>();
    page.cursor = rows.empty() ? 0 : std::min(page.cursor, rows.size() - 1);
    Follow(list, page.cursor, rows.size());
    DrawTitle(list, page);
    DrawRows(list, rows, page.cursor);
    if (list.isFresh) {
        list.window.playAnim(static_cast<int>(rows.size()) > SEEN ? "Wdw_Select_ItemL_Scroll_In" : "Wdw_Select_ItemL_Scroll_Hide", 4, false, false, false);
    }
    SetScrollBar(list.window, "Lct_Scroll", "Scroll_S", list.top, static_cast<int>(rows.size()), SEEN);
    if (list.step == STEP_RUN && !IsSheetOnTop()) {
        f32 x, y;
        if (!rows.empty() && !list.isFresh && GetRowPlace(list, static_cast<int>(page.cursor), &x, &y)) {
            list.hand.pointAt(x, y, list.z + 50.0f);
        } else if (rows.empty()) {
            list.hand.hide();
        }
        // (a row without words of its own in the Start menu: an empty window, not what the page under the list says)
        const std::u16string help = rows.empty() ? std::u16string() : rows[page.cursor].help;
        ShowHelp(help.empty() && IsStartMenuUp() ? std::u16string(u" ") : help, true);
        Speak(list, rows, page.cursor);
    }
    list.isFresh = false;
}

bool Load(List& list) {
    if (!list.layouts.add(&list.window, WINDOW) || !list.hand.load(&list.layouts)) {
        list.layouts.release();
        return false;
    }
    return true;
}

/** Gives everything back. */
void Release(List& list) {
    HideHelp();
    list.hand.hide();
    list.layouts.release();
    for (Part& part : list.parts) {
        part = Part();
    }
    if (!IsSheetOpen()) {
        input::SetOverlayMenuOpen(false);
    }
}

}  // namespace

/** On the field a script holds Mario; elsewhere nobody has to. */
bool TakeField() {
    if (!hud::IsInGame() || hud::IsInBattle() || IsStartMenuUp()) {
        return true;
    }
    if (!features::IsFieldFree() || features::IsPageOpen()) {
        return false;
    }
    static as::ScriptHandle s_Script;
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("game_ui/page.as");
    }
    if (s_Script.get() != nullptr) {
        as::g_Manager->createNamedContext("game_ui", s_Script, "void game_ui::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
    return true;
}

namespace {

void Update() {
    DrawPlates();
    List& list = GetList();
    if (list.step == STEP_NONE) {
        if (list.pages.empty()) {
            return;
        }
        list.step = STEP_WAIT;
    }
    if (list.step == STEP_WAIT) {
        if (list.pages.empty()) {
            list.step = STEP_NONE;
            return;
        }
        if (GetScene() == nullptr || (!list.pages.back().isInEvent && !IsSheetOpen() && !TakeField())) {
            return;
        }
        s_Held = ~0u;  // (what is held as it opens is no press)
        s_Pressed = 0;
        if (!Load(list)) {
            list.pages.clear();
            list.step = STEP_LET_GO;
            return;
        }
        list.step = STEP_LOAD;
        input::ClearTouchPointers();
        input::TakeMouse();
    }
    const bool isUnder = IsSheetOnTop();
    if (isUnder) {
        s_Held = ~0u;
        s_Pressed = 0;
    }
    if (list.step < STEP_LET_GO) {
        // The mouse and the fingers come here, and aren't made into buttons.
        input::SetOverlayMenuOpen(true);
    }
    switch (list.step) {
    case STEP_LOAD:
        if (!list.layouts.isBuilt()) {
            return;
        }
        list.window.setScissor("Lct_ScissorTop", "Lct_ScissorBottom");
        list.window.show();
        for (int at = 0; at < PART_COUNT; at++) {
            list.window.hideLocator(GetPartName(at).c_str());
        }
        // In an event it lies over the game's own list and the speech balloon that it belongs to.
        list.z = !list.pages.empty() && list.pages.back().isInEvent ? MENU_TOP : GetPageDepth(IsSheetOpen());
        SetPlace(list.window, 0.0f, 0.0f, list.z);
        list.window.setText("Txt_Key", "Wdw_Select_Item_Key");
        list.window.playAnim("Wdw_Select_ItemL_In", 0, false, false, false);
        Play(SOUND_OPEN);
        list.step = STEP_IN;
        list.rowHeight = 74.0f;
        Refresh(list);
        break;
    case STEP_IN:
        if (IsAnimEnd(list.window)) {
            // How far the rows are from each other, once the window stands.
            const f32 first = list.window.getLocatorPos("Lct_Pos_01", nullptr).GetY(), second = list.window.getLocatorPos("Lct_Pos_02", nullptr).GetY();
            const f32 height = first - second;
            if (height > 20.0f && height < 200.0f && fabsf(height - list.rowHeight) > 0.1f) {
                list.rowHeight = height;
            }
            list.step = STEP_RUN;
            s_Pressed = 0;
        }
        break;
    case STEP_RUN:
        if (!list.pages.empty() && !isUnder) {
            const std::vector<ListRow> rows = list.pages.back().rows ? list.pages.back().rows() : std::vector<ListRow>();
            list.pages.back().cursor = rows.empty() ? 0 : std::min(list.pages.back().cursor, rows.size() - 1);
            Work(list, rows);
        }
        if (list.pages.empty()) {
            Play(SOUND_CLOSE);
            HideHelp();
            list.hand.hide();
            list.window.playAnim("Wdw_Select_ItemL_Out", 0, false, false, false);
            list.step = STEP_OUT;
        }
        break;
    case STEP_OUT:
        if (IsAnimEnd(list.window)) {
            Release(list);
            list.step = STEP_LET_GO;
        }
        break;
    case STEP_LET_GO:
        // What closed it is still held: the game gets the buttons once it is up again. (A sheet over it sees to that itself.)
        if (s_Held == 0 || isUnder) {
            list.step = STEP_NONE;
        }
        return;
    default:
        break;
    }
    if (list.step == STEP_LET_GO) {
        return;
    }
    if (!list.pages.empty()) {
        Fill(list);
    }
    list.window.update();
    DrawGrey(list);
    list.hand.draw();
}

features::EachFrame s_Frame(Update);

SceneEnd s_SceneEnd([] {
    List& list = GetList();
    if (list.step > STEP_WAIT && list.step < STEP_LET_GO) {
        list.pages.clear();
        Release(list);
        list.step = STEP_LET_GO;
    }
});

// For page.as.
void BeginPage() { as::Context::current()->done(); }
bool IsPageUp() {
    as::Context::current()->done();
    return GetList().step != STEP_NONE || IsSheetOpen();
}
as::RegisterNamespace s_Namespace("game_ui");
as::RegisterGlobalFunction s_BeginPage("game_ui", asFUNCTION(BeginPage), "void BeginPage()");
as::RegisterGlobalFunction s_IsPageUp("game_ui", asFUNCTION(IsPageUp), "bool IsPageUp()");

}  // namespace

void OpenList(const ListPage& page) {
    GetList().pages.push_back(page);
    Refresh(GetList());
}

void CloseList() {
    List& list = GetList();
    if (list.pages.empty()) {
        return;
    }
    const std::function<void()> closed = list.pages.back().closed;
    list.pages.pop_back();
    if (!list.pages.empty()) {
        Refresh(list);
    }
    if (closed) {
        closed();
    }
}

void CloseAllLists() {
    while (!GetList().pages.empty()) {
        CloseList();
    }
}

bool IsListShown() { return GetList().step >= STEP_LOAD && GetList().step < STEP_LET_GO; }
size_t GetListDepth() { return GetList().pages.size(); }

void PressList(u32 buttons) {
    static const struct {
        u32 buttons, key;
    } KEYS[] = {
        {hid::PAD_UP | hid::PAD_LS_UP, KEY_UP},       {hid::PAD_DOWN | hid::PAD_LS_DOWN, KEY_DOWN}, {hid::PAD_LEFT | hid::PAD_LS_LEFT, KEY_LEFT},
        {hid::PAD_RIGHT | hid::PAD_LS_RIGHT, KEY_RIGHT}, {hid::PAD_A, KEY_A},                       {hid::PAD_B, KEY_B},
    };
    for (const auto& entry : KEYS) {
        s_Pressed |= (buttons & entry.buttons) != 0 ? entry.key : 0;
    }
}

bool IsListOpen() { return GetList().step != STEP_NONE || !GetList().pages.empty(); }

}  // namespace game_ui
}  // namespace pce
