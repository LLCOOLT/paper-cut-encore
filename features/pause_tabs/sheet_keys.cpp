// The keys under the Start menu's sheets (sheet_keys.h).
#include "sheet_keys.h"

#include <iterator>

#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "msg/text_writer.h"
#include "paper_cut/text_tags.h"
#include "pce/touch.h"
#include "shared/shared.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"

namespace pce {
namespace sheet_keys {
namespace {

using namespace ui::hud;
using game_ui::Button;

/** The red one of Mario's page. */
const game_ui::ButtonKind MARIO_KEY = {
    "Btn_Common_MAR", 300.0f, 76.0f,
    "Txt_Btn", "Txt_Btn_Sdw", "MainMenuMario_Btn_00",
    0.0f, 236.0f, msg::DRAW_FLAG_CENTERED,
    0.0f, 0.0f,
    "Btn_Common_MAR_Default", "Btn_Common_MAR_Select", nullptr, nullptr,
    {},
    {},
};

const struct {
    f32 x, y;
} PLACES[SLOT_COUNT] = {{-682.0f, -436.0f}, {-682.0f, -495.0f}, {758.0f, -436.0f}, {758.0f, -495.0f}};
const f32 WIDTH = 348.0f, HEIGHT = 55.0f;
const f32 PICTURE_SIZE = 1.9f;
const char PICTURE_STYLE[] = "Wdw_Select_Item_Key";
const f32 WINDOW_LOWER = 10.0f;  // the map reaches lower than the sheets
const f32 WINDOW_Z = 300.0f;  // over the pages' windows and what darkens the page behind them

/** The keys there are: which page has how many of them. */
struct Key {
    s32 menu;
    Slot slot;
    Button button;
    std::u16string text, shownText;
    bool isPrinted = false;
    u32 pressed = 0;  // the frame of a click on it
    u32 frame = 0;    // when the page last asked for it
    bool isOverWindow = false;
    Key(s32 menu_, Slot slot_) : menu(menu_), slot(slot_), button(menu_ == WIN_MENU_MARIO ? MARIO_KEY : game_ui::KEY) {}
};

struct Keys {
    game_ui::Layouts layouts;
    Key keys[15] = {
        {WIN_MENU_MARIO, LEFT_TOP},  {WIN_MENU_MARIO, LEFT_BOTTOM}, {WIN_MENU_PARTY, LEFT_TOP}, {WIN_MENU_PARTY, LEFT_BOTTOM},
        {WIN_MENU_ITEM, LEFT_TOP},   {WIN_MENU_ITEM, LEFT_BOTTOM},  {WIN_MENU_ITEM, RIGHT_TOP}, {WIN_MENU_ITEM, RIGHT_BOTTOM},
        {WIN_MENU_BADGE, LEFT_TOP},  {WIN_MENU_BADGE, LEFT_BOTTOM}, {WIN_MENU_BADGE, RIGHT_TOP}, {WIN_MENU_BADGE, RIGHT_BOTTOM},
        {WIN_MENU_LOG, LEFT_TOP},    {WIN_MENU_LOG, LEFT_BOTTOM},    {WIN_MENU_LOG, RIGHT_TOP},
    };
    u32 frame = 1;
    u32 pointerFrame = 0;  // of `pointer`
    game_ui::Pointer pointer;
    f32 x = 0.0f, y = 0.0f;  // where the mouse was last
    bool isMouse = false;
};

/**
 * The key's name with the picture of its button left of it. The letters of the menus' big font have no such pictures, so that one
 * is of the font for the explanations, and the two are written here; the button itself gets no name.
 */
void PrintName(Key& key) {
    if (key.isPrinted && key.text == key.shownText) {
        return;
    }
    const game_ui::ButtonKind& kind = key.menu == WIN_MENU_MARIO ? MARIO_KEY : game_ui::KEY;
    const f32 stretch = (WIDTH / kind.width) / (HEIGHT / kind.height), room = kind.nameRoom;
    std::u16string name = key.text;
    std::vector<game_ui::Words> words;
    if (!name.empty() && name[0] >= 0xe000 && name[0] < 0xf000) {
        words.push_back({name.substr(0, 1), room * -0.5f, room * 0.2f, msg::DRAW_FLAG_ORIGIN_MIDDLE, 0.0f, PICTURE_STYLE, PICTURE_SIZE});
        name.erase(0, name.size() > 1 && name[1] == u' ' ? 2 : 1);
        words.push_back({name, room * 0.1f, room * 0.8f, msg::DRAW_FLAG_CENTERED});
    } else {
        words.push_back({name, 0.0f, room, msg::DRAW_FLAG_CENTERED});
    }
    std::vector<game_ui::Words> shadow(1, words.back());
    key.isPrinted = game_ui::Print(key.button.layer, nullptr, kind.node, kind.style, words, stretch);
    game_ui::Print(key.button.layer, nullptr, kind.shadow, kind.style, shadow, stretch);
    key.shownText = key.text;
}

/** Never destroyed: at the end of the game its layouts would ask for managers that are gone. */
Keys& GetKeys() {
    static Keys* const s_Keys = new Keys();
    return *s_Keys;
}

/** The page's own fingers and mouse, once in a frame for all of its keys. */
const game_ui::Pointer& Point(Keys& keys) {
    if (keys.pointerFrame != keys.frame) {
        keys.pointerFrame = keys.frame;
        keys.pointer = game_ui::ReadPointer(1000.0f);
        if (keys.pointer.isMouse) {
            keys.isMouse = true;
            keys.x = keys.pointer.x;
            keys.y = keys.pointer.y;
        }
    }
    return keys.pointer;
}

bool IsMenuUp() { return game_ui::IsStartMenuUp() && game_ui::GetScene() != nullptr; }

features::EachFrame s_Frame([] {
    Keys& keys = GetKeys();
    keys.frame++;
    if (!IsMenuUp()) {
        keys.layouts.release();  // (they may be gone already, with their scene)
        for (Key& key : keys.keys) {
            key.button.hide();
            key.frame = 0;
            key.isPrinted = false;
        }
        return;
    }
    if (keys.layouts.isEmpty()) {
        for (Key& key : keys.keys) {
            key.button.load(&keys.layouts);
        }
    }
    const s32 open = g_WinWork.sheets[0].menu;
    for (Key& key : keys.keys) {
        // A page that slides away keeps its keys until it is gone.
        const bool isShown = key.frame != 0 && (key.menu != open || keys.frame - key.frame <= 2);
        if (!isShown) {
            key.frame = 0;
            key.isPrinted = false;
            key.button.hide();
        } else {
            const auto& place = PLACES[key.slot];
            const bool isUnderMouse = keys.isMouse && key.menu == open && game_ui::Place{place.x, place.y, WIDTH, HEIGHT}.isHit(keys.x, keys.y);
            const f32 width = key.menu == WIN_MENU_MARIO ? MARIO_KEY.width : game_ui::KEY.width;
            const f32 height = key.menu == WIN_MENU_MARIO ? MARIO_KEY.height : game_ui::KEY.height;
            key.button.setDepth(key.isOverWindow ? WINDOW_Z : 0.0f);
            key.button.set(u"", u"", place.x, place.y - (key.isOverWindow ? WINDOW_LOWER : 0.0f), WIDTH / width, HEIGHT / height, isUnderMouse, false);
        }
        key.button.draw(&g_WinModel.m_Menus[key.menu]);
        if (isShown && key.button.layer.m_Model != nullptr) {
            PrintName(key);
        }
    }
});

}  // namespace

bool Show(Slot slot, const std::u16string& text, bool isOverWindow) {
    Keys& keys = GetKeys();
    const s32 menu = g_WinWork.sheets[0].menu;
    for (Key& key : keys.keys) {
        if (key.menu != menu || key.slot != slot) {
            continue;
        }
        // (the texts' own mark for the right stick becomes words: the font has a picture of it)
        std::u16string marked = text;
        const std::u16string stick = u"{CSTICK}";
        if (const size_t at = marked.find(stick); at != std::u16string::npos) {
            marked.replace(at, stick.size(), 1, char16_t(0xe102));
        }
        key.text = paper_cut::ToLetters(paper_cut::ToGameText(shared::ToUtf8(marked).c_str()));
        key.frame = keys.frame;
        key.isOverWindow = isOverWindow;
        if (key.pressed != 0 && keys.frame - key.pressed <= 2) {
            key.pressed = 0;
            return true;
        }
        // The pointer in the Start menu tells of a click or a tap itself (PointAt). Whoever asks for them here takes them away from
        // the tabs and rows of the game's page, so that is only for a page that has them all.
        if (!input::IsOverlayMenuOpen()) {
            return false;
        }
        const game_ui::Pointer& pointer = Point(keys);
        return pointer.isPress && game_ui::Place{PLACES[slot].x, PLACES[slot].y, WIDTH, HEIGHT}.isHit(pointer.x, pointer.y);
    }
    return false;
}

bool PointAt(f32 x, f32 y, bool isClick) {
    Keys& keys = GetKeys();
    keys.isMouse = true;
    keys.x = x;
    keys.y = y;
    for (Key& key : keys.keys) {
        if (key.menu == g_WinWork.sheets[0].menu && key.frame != 0 && keys.frame - key.frame <= 2 &&
            game_ui::Place{PLACES[key.slot].x, PLACES[key.slot].y, WIDTH, HEIGHT}.isHit(x, y)) {
            key.pressed = isClick ? keys.frame : key.pressed;
            return true;
        }
    }
    return false;
}

const game_ui::Pointer& GetPointer() { return Point(GetKeys()); }

}  // namespace sheet_keys
}  // namespace pce
