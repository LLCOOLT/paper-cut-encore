// The pointer in a battle's menus: the ring of commands, the lists of moves and items, whom to aim at, and what a new level raises. The cursor walks to
// what is pointed at with the game's own steps; a click is the A Button once it is there.
#include <math.h>

#include <algorithm>

#include "bindings/bindings.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "menu_mouse.h"
#include "pce/mouse.h"
#include "speech/battle.h"
#include "wide_picture/wide_picture.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"

using namespace wld::btl;

namespace pce {
namespace menu_mouse {
namespace {

namespace menus = wld::btl::ui;

// In the units of the battle's menus (1920 by 1080), at the size that the game gives them.
const f32 ROW_LEFT = -377.0f, ROW_RIGHT = 417.0f, ROW_HALF = 32.0f;
const f32 COMMAND_REACH = 90.0f, TARGET_REACH = 130.0f;
const f32 BLOCK_HALF_WIDTH = 170.0f, BLOCK_HALF_HEIGHT = 190.0f;  // of what the level-up offers
const f32 STATUS_WIDTH = 990.0f, STATUS_HEIGHT = 96.0f;  // the HP and FP at the upper left
const int STEP_FRAMES = 3;  // between two steps: one frame down, and up again
const int TURN_FRAMES = 12;  // the ring turns, and takes no A Button before it stands still

/** The cursor of a menu that is up, what the pointer is on, and the keys that lead there. */
struct Menu {
    s32 now = 0, count = 0, pointed = -1;
    u32 back = 0, on = 0;
    bool isRound = false;     // it goes on from the last to the first
    bool waitsForClick = false;  // the pointer alone doesn't turn it
    bool isMoving = false;    // it takes no button before it stands still
};

/** What to raise after a battle: HP, FP or BP. */
bool GetLevelUp(const hud::Point& at, menus::Manager* manager, Menu* menu) {
    auto* const choice = manager->getUI<menus::UILevelUp>();
    if (choice == nullptr) {
        return false;
    }
    // As they come up none is lit, and the curtain's script waits for the first step to a side.
    const bool isFirst = g_BattleWork->m_SeqEnd == BTLSEQ_END_LEVEL_UP_CURTAIN && choice->m_SelectIndex == menus::LEVEL_UP_SELECT_NONE &&
                         choice->m_SelectObjects[0].m_Visible;
    if (g_BattleWork->m_SeqEnd != BTLSEQ_END_LEVEL_UP_SELECT && !isFirst) {
        return false;
    }
    *menu = {static_cast<s32>(choice->m_SelectIndex), menus::LEVEL_UP_SELECT_MAX, -1, hid::PAD_LEFT, hid::PAD_RIGHT, false, false};
    menu->isMoving = !choice->m_Layout->isAnimeLooped(0);
    f32 least = BLOCK_HALF_WIDTH;
    for (s32 i = 0; i < menus::LEVEL_UP_SELECT_MAX; i++) {
        hud::Point place;
        if (hud::ProjectBattle(choice->m_SelectObjects[i].m_Position * (1.0f / menus::g_DispScale), &place) && fabsf(place.x - at.x) < least && fabsf(place.y - at.y) < BLOCK_HALF_HEIGHT) {
            least = fabsf(place.x - at.x);
            menu->pointed = i;
        }
    }
    if (choice->m_SelectIndex == menus::LEVEL_UP_SELECT_NONE) {
        // (the game counts from the middle one: a step to a side lights the one there)
        menu->now = menu->pointed == menus::LEVEL_UP_SELECT_BP ? menus::LEVEL_UP_SELECT_HP : menus::LEVEL_UP_SELECT_BP;
    }
    return true;
}

bool GetTargets(const hud::Point& at, Menu* menu) {
    const WeaponTargetWork& work = g_WeaponTargetWork;
    *menu = {work.m_Current, work.m_TargetCount, -1, hid::PAD_LEFT, hid::PAD_RIGHT, true, false};
    const bool isSingle = work.m_Weapon == nullptr || (work.m_Weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0;
    f32 least = TARGET_REACH;
    for (s32 i = 0; i < work.m_TargetCount; i++) {
        const WeaponTarget& target = work.m_Targets[work.m_Order[i]];
        hud::Point place;
        if (!hud::ProjectBattle(math::Vec3(target.m_Position[0], target.m_Position[1], target.m_Position[2]), &place)) {
            continue;
        }
        const f32 away = hypotf(place.x - at.x, (place.y - at.y) * 0.7f);
        if (away < least) {
            least = away;
            menu->pointed = isSingle ? i : work.m_Current;  // (a move on several has no one to choose)
        }
    }
    return true;
}

bool GetMenu(const hud::Point& at, Menu* menu) {
    BattleWork* const work = g_BattleWork;
    CommandWork* const command = work != nullptr && work->m_Active ? work->m_Command : nullptr;
    menus::Manager* const manager = command != nullptr ? work->m_UIManager : nullptr;
    if (manager == nullptr || !manager->m_Created) {
        return false;
    }
    if (GetLevelUp(at, manager, menu)) {
        return true;
    }
    if ((command->m_Flags & COMMAND_FLAG_SELECT_TARGET) != 0) {
        return GetTargets(at, menu);
    }
    const f32 x = at.x - 960.0f, y = 540.0f - at.y;
    const auto* const list = manager->getUI<menus::UICommandList>();
    if (list != nullptr && list->m_State >= menus::COMMAND_LIST_KIND_WEAPON && list->m_State <= menus::COMMAND_LIST_KIND_MONOSIRI &&
        list->m_Entries != nullptr) {
        *menu = {list->m_Entries->m_Index, list->m_Entries->m_Num, -1, hid::PAD_UP, hid::PAD_DOWN, false, false};
        const s32 top = static_cast<s32>(list->m_Scroll);
        for (s32 i = 0; i < std::min(menus::COMMAND_LIST_BUTTON_MAX, 6); i++) {
            const menus::UILayer* const row = list->m_Buttons[i].m_Layout;
            const f32 size = row != nullptr ? row->m_Scale.get_x() : 1.0f;
            if (row != nullptr && top + i < menu->count && fabsf(y - row->m_Position.get_y()) <= ROW_HALF * size &&
                x >= row->m_Position.get_x() + ROW_LEFT * size && x <= row->m_Position.get_x() + ROW_RIGHT * size) {
                menu->pointed = top + i;
            }
        }
        return true;
    }
    const auto* const ring = manager->getUI<menus::UIRingCommand>();
    if (ring == nullptr || ring->m_State != menus::RING_COMMAND_STATE_OPEN || (command->m_Flags & COMMAND_FLAG_RING) == 0) {
        return false;
    }
    const wld::btl::unit::BTLUNIT* const unit = work->getUnit(work->m_AttackUnitId);
    const CommandCursor& cursor = unit != nullptr && unit->m_KindId != UNITKIND_MARIO ? command->m_PartyActClass : command->m_MarioActClass;
    *menu = {cursor.m_Index, cursor.m_Num, -1, hid::PAD_LEFT, hid::PAD_RIGHT, true, true};
    f32 least = 1.0e9f;
    for (s32 i = 0; i < std::min(cursor.m_Num, 6); i++) {
        const menus::UILayer* const button = ring->m_Buttons[i].m_Layer;
        if (button == nullptr) {
            continue;
        }
        const f32 away = hypotf(x - button->m_Position.get_x(), y - button->m_Position.get_y());
        if (away <= COMMAND_REACH * button->m_Scale.get_x() && away < least) {
            least = away;
            menu->pointed = i;
        }
    }
    return true;
}

}  // namespace

bool IsBattleMenuUp() {
    Menu menu;
    return GetMenu({-9999.0f, -9999.0f}, &menu);
}

bool PointAtBattle(const input::Mouse& mouse) {
    static s32 s_Wanted = -1;       // where the cursor walks
    static bool s_IsChosen = false;  // and whether A follows there
    static int s_Wait = 0, s_Tries = 0, s_Rest = 0;
    Menu menu;
    const f32 width = std::max(wide_picture::GetWidth(), 1.0f);
    const hud::Point at = {960.0f + mouse.x * 960.0f * width, 540.0f - mouse.y * 540.0f};
    if (!GetMenu(at, &menu)) {
        s_Wanted = -1;
        s_IsChosen = false;
        return false;
    }
    const bool isClick = mouse.clicks[input::Mouse_Left] > 0;
    if (isClick && menu.pointed < 0 && at.x < STATUS_WIDTH && at.y < STATUS_HEIGHT) {
        speech::ReadBattle();  // (on the HP and FP: Paper Cut's "Battle status")
        return true;
    }
    if ((mouse.hasMoved && !s_IsChosen && !menu.waitsForClick) || isClick) {
        s_Wanted = menu.pointed;
        s_IsChosen = isClick && menu.pointed >= 0;
        s_Tries = 0;
    }
    s_Rest--;
    if (--s_Wait > 0 || s_Wanted < 0 || menu.isMoving) {
        return true;
    }
    if (s_Wanted >= menu.count || ++s_Tries > 40) {  // (another menu came up, or the cursor may not go there)
        s_Wanted = -1;
        s_IsChosen = false;
        return true;
    }
    if (menu.now == s_Wanted) {
        if (s_IsChosen && s_Rest > 0) {
            return true;
        }
        if (s_IsChosen) {
            bindings::Press(hid::PAD_A);
        }
        s_Wanted = -1;
        s_IsChosen = false;
        return true;
    }
    const s32 ahead = menu.isRound ? (s_Wanted - menu.now + menu.count) % menu.count : s_Wanted - menu.now;
    const bool isOn = menu.isRound ? ahead * 2 <= menu.count : ahead > 0;
    bindings::Press(isOn ? menu.on : menu.back);
    s_Wait = STEP_FRAMES;
    s_Rest = TURN_FRAMES;
    return true;
}

}  // namespace menu_mouse
}  // namespace pce
