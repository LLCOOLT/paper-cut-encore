#include "battle_menu.h"

#include <algorithm>

#include "wld/btl/battle.h"
#include "wld/btl/camera.h"
#include "wld/btl/camera/constants.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"

using namespace wld::btl;

namespace pce {
namespace online {
namespace {

/** The menus one behind the other. A message about something that can't be chosen belongs to the list under it. */
enum Page { PAGE_NONE, PAGE_RING, PAGE_TACTICS, PAGE_ITEM_COUNT, PAGE_LIST, PAGE_PARTNERS, PAGE_TATTLES, PAGE_TARGET };

Page GetPage(s32 state) {
    return state <= COMMAND_STATE_RING_ERROR            ? PAGE_RING
           : state <= COMMAND_STATE_WEAPON_ERROR        ? PAGE_LIST
           : state <= COMMAND_STATE_TARGET              ? PAGE_TARGET
           : state <= COMMAND_STATE_MULTI_ITEM_CANCEL   ? PAGE_NONE  // (a question about the items left: it closes by itself)
           : state <= COMMAND_STATE_MULTI_ITEM_ERROR    ? PAGE_ITEM_COUNT
           : state <= COMMAND_STATE_OPERATION_ERROR     ? PAGE_TACTICS
           : state <= COMMAND_STATE_PARTY               ? PAGE_PARTNERS
           : state <= COMMAND_STATE_MONOSIRI_ERROR      ? PAGE_TATTLES
                                                        : PAGE_NONE;
}

bool IsMessage(s32 state) {
    return state == COMMAND_STATE_RING_ERROR || state == COMMAND_STATE_WEAPON_ERROR || state == COMMAND_STATE_MULTI_ITEM_ERROR ||
           state == COMMAND_STATE_OPERATION_ERROR || state == COMMAND_STATE_MONOSIRI_ERROR;
}

/** Whether his menu is `page` or came through it from the ring. */
bool IsOnWay(Page page, const MenuView& view, s32 kind) {
    const Page his = GetPage(view.state);
    if (page == his) {
        return (page != PAGE_LIST && page != PAGE_TARGET) || kind == view.kind;
    }
    switch (page) {
    case PAGE_RING: return true;
    case PAGE_TACTICS: return his == PAGE_PARTNERS;
    case PAGE_ITEM_COUNT: return (his == PAGE_LIST || his == PAGE_TARGET) && view.kind == seq::ACTCLASS_ITEM;
    case PAGE_LIST: return his == PAGE_TARGET && kind == view.kind;
    default: return false;
    }
}

CommandCursor* GetPageCursor(CommandWork* command, unit::BTLUNIT* unit, Page page) {
    switch (page) {
    case PAGE_RING: return GetMenuCursor(command, ACTKIND_SELECT_ACT_CLASS, unit);
    case PAGE_TACTICS: return GetMenuCursor(command, seq::ACTCLASS_OPERATION, unit);
    case PAGE_ITEM_COUNT: return &command->m_MultiItemCursor;
    case PAGE_LIST:
    case PAGE_TARGET: return GetMenuCursor(command, command->m_ActKind, unit);
    case PAGE_PARTNERS: return &command->m_ChangePartyCursor;
    case PAGE_TATTLES: return &command->m_SpecialCursor;
    default: return nullptr;
    }
}

/** The way from one entry to another, by the shorter side where the menu goes round. */
u32 GetStep(s32 now, s32 wanted, s32 count, bool isRound, u32 back, u32 on) {
    if (wanted < 0 || wanted >= count || wanted == now) {
        return 0;
    }
    const s32 ahead = isRound ? (wanted - now + count) % count : wanted - now;
    return (isRound ? ahead * 2 <= count : ahead > 0) ? on : back;
}

}  // namespace

bool MenuView::operator==(const MenuView& other) const {
    return state == other.state && kind == other.kind && std::equal(cursors, cursors + COMMAND_CURSOR_MAX, other.cursors) &&
           targetUnit == other.targetUnit && targetParts == other.targetParts;
}

MenuView ReadMenu(CommandWork* command, unit::BTLUNIT*) {
    MenuView view;
    view.state = static_cast<u8>(command->m_State);
    view.kind = static_cast<s8>(command->m_ActKind);
    const CommandCursor* const cursors = &command->m_MarioActClass;
    for (int i = 0; i < COMMAND_CURSOR_MAX; i++) {
        view.cursors[i] = static_cast<u8>(std::clamp(cursors[i].m_Index, 0, 255));
    }
    const WeaponTargetWork& targets = g_WeaponTargetWork;
    if (command->m_State == COMMAND_STATE_TARGET && targets.m_Current >= 0 && targets.m_Current < targets.m_TargetCount) {
        const WeaponTarget& target = targets.m_Targets[targets.m_Order[targets.m_Current]];
        view.targetUnit = static_cast<s16>(target.m_UnitId);
        view.targetParts = static_cast<s16>(target.m_PartsId);
    }
    return view;
}

void PackMenu(const MenuView& view, Writer* writer) {
    writer->put(view.state).put(view.kind);
    for (const u8 cursor : view.cursors) {
        writer->put(cursor);
    }
    writer->put(view.targetUnit).put(view.targetParts);
}

bool UnpackMenu(Reader* reader, MenuView* view) {
    view->state = reader->get<u8>();
    view->kind = reader->get<s8>();
    for (u8& cursor : view->cursors) {
        cursor = reader->get<u8>();
    }
    view->targetUnit = reader->get<s16>();
    view->targetParts = reader->get<s16>();
    return reader->isGood && view->state <= COMMAND_STATE_DECIDED;
}

u32 GetMenuKey(CommandWork* command, unit::BTLUNIT* unit, const MenuView& view) {
    const Page page = GetPage(command->m_State), his = GetPage(view.state);
    if (IsMessage(command->m_State)) {
        return BTLPAD_A;
    }
    CommandCursor* const cursor = GetPageCursor(command, unit, page);
    if (cursor == nullptr || his == PAGE_NONE) {
        return 0;
    }
    const s32 wanted = view.cursors[cursor - &command->m_MarioActClass];
    if (page == PAGE_TARGET) {
        if (his != PAGE_TARGET || view.kind != command->m_ActKind || wanted != cursor->m_Index) {
            return BTLPAD_B;
        }
        const WeaponTargetWork& targets = g_WeaponTargetWork;
        for (s32 i = 0; i < targets.m_TargetCount; i++) {
            const WeaponTarget& target = targets.m_Targets[targets.m_Order[i]];
            if (target.m_UnitId == view.targetUnit && target.m_PartsId == view.targetParts) {
                return GetStep(targets.m_Current, i, targets.m_TargetCount, true, BTLPAD_PAD_LEFT, BTLPAD_PAD_RIGHT);
            }
        }
        return 0;
    }
    if (!IsOnWay(page, view, command->m_ActKind)) {
        // Among the items of a Double or Triple Dip the B Button asks whether to stop: that is his to answer.
        return page == PAGE_LIST && unit->m_MultiItemState != UNIT_MOVE_STATE_NORMAL ? 0 : BTLPAD_B;
    }
    if (wanted != cursor->m_Index) {
        const bool isRing = page == PAGE_RING;
        return GetStep(cursor->m_Index, wanted, cursor->m_Num, isRing, isRing ? BTLPAD_PAD_LEFT : BTLPAD_PAD_UP,
                       isRing ? BTLPAD_PAD_RIGHT : BTLPAD_PAD_DOWN);
    }
    if (page == his) {
        return 0;
    }
    // Further in, but only through what opens another menu: an entry that would be the choice itself is never pressed.
    if (page == PAGE_RING) {
        const s32 kind = command->m_Ring[cursor->m_Index].m_Kind;
        const bool isChoice = kind == seq::ACTCLASS_LECTURE_END || kind == seq::ACTCLASS_GUARD || kind == seq::ACTCLASS_SUPER_GUARD;
        return isChoice || !command->m_Ring[cursor->m_Index].m_Enable ? 0 : BTLPAD_A;
    }
    if (page == PAGE_TACTICS) {
        return command->m_Operations[cursor->m_Index].m_Kind == seq::ACT_OPERATION_CHANGE && command->m_Operations[cursor->m_Index].m_Enable ? BTLPAD_A
                                                                                                                                            : 0;
    }
    if (page == PAGE_LIST) {
        return command->m_Weapons[cursor->m_Index].m_Enable ? BTLPAD_A : 0;
    }
    return page == PAGE_ITEM_COUNT ? BTLPAD_A : 0;
}

void CloseMenu(CommandWork* command) {
    if (command->m_State == COMMAND_STATE_START) {
        return;
    }
    if (command->m_State == COMMAND_STATE_TARGET_OPEN || command->m_State == COMMAND_STATE_TARGET) {
        g_BattleWork->m_Camera->setMode(::wld::btl::camera::BTLCAM_PRI_NORMAL, ::wld::btl::camera::BTL_CAMERA_MODE_DEFAULT);
    }
    command->endCommandInput();
    command->m_Event.reset();
    command->m_EventStarted = 0;
    command->m_EventEnded = false;
    auto* const keys = g_BattleWork->m_UIManager->getUI<wld::btl::ui::UIKeyAssign>();
    if (keys->m_State == wld::btl::ui::KEY_ASSIGN_STATE_SHOWN) {
        keys->m_Layout->changeAnime("Command_Layout_KeyAssign_Off", 1, 0, 0.0f);
        keys->m_Layout->changeAnime("Command_Layout_KeyAssign_L", 0, 0, 0.0f);
        keys->m_State = wld::btl::ui::KEY_ASSIGN_STATE_END;
    }
    command->m_State = COMMAND_STATE_START;
}

}  // namespace online
}  // namespace pce
