// The four face buttons and the direction buttons are one switch: a press is A, a long press is B, and + on the field. While
// something is to be chosen, the left stick tips by itself at a steady pace. The game's own cursor moves, so every menu that
// has one works. Action commands and guards are played for the player (features/timing_assist). Paper Cut's settings say
// whether and how fast, and its own code (settings/features/one_switch.cpp) draws the scan and reads keys, mouse and touch. Walking still takes the stick.
#include <algorithm>
#include <string>

#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "paper_cut/fights_rules.h"
#include "port/one_switch.h"
#include "port/statesync.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/message_window.h"
#include "ui/hud/select_window.h"
#include "ui/hud/selector.h"
#include "ui/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"

using namespace pce::input;

extern "C" unsigned VIGetRetraceCount(void);

namespace {

const uint32_t SWITCH = Button_A | Button_B | Button_X | Button_Y | Button_Left | Button_Up | Button_Right | Button_Down;
const s32 FRAMES_PER_SECOND = 30;
const s32 HOLD_FRAMES = 24;  // 0.8 seconds
const s32 PRESS_FRAMES = 2;
const s32 PICK_WAIT = 45;  // a press while the battle's menu turns or opens waits at most that long

enum Way { WAY_NONE, WAY_DOWN, WAY_RIGHT, WAY_BOTH };

/** What the switch is for now. */
struct Place {
    s32 id = 0;  // of the menu and its state: a change starts the pace anew
    Way way = WAY_NONE;
    bool isReady = true;           // it takes a press now
    uint32_t back = Button_B;  // the long press
};

Place GetBattlePlace() {
    using namespace wld::btl;
    const BattleWork* work = g_BattleWork;
    Place place;
    place.id = 100;
    if (work->m_SeqStage == BATTLE_STAGE_END && work->m_SeqEnd == BTLSEQ_END_LEVEL_UP_CURTAIN) {
        place.id = 200;
        place.way = WAY_RIGHT;
        return place;
    }
    if (work->m_SeqStage != BATTLE_STAGE_TURN || work->m_SeqAct != BTLSEQ_ACT_COMMAND_INPUT || work->m_Command == nullptr ||
        (work->m_BattleFlags & BATTLEFLAG_COMMAND) == 0) {
        return place;
    }
    const s32 state = work->m_Command->m_State;
    place.id += 1 + state;
    switch (state) {
    case COMMAND_STATE_RING:
        place.way = WAY_RIGHT;
        place.isReady = BtlIsCommandInputReady();
        break;
    case COMMAND_STATE_TARGET: place.way = WAY_RIGHT; break;
    case COMMAND_STATE_WEAPON:
    case COMMAND_STATE_MULTI_ITEM:
    case COMMAND_STATE_OPERATION:
    case COMMAND_STATE_PARTY:
    case COMMAND_STATE_MONOSIRI_SELECT: place.way = WAY_DOWN; break;
    case COMMAND_STATE_RING_ERROR:
    case COMMAND_STATE_WEAPON_ERROR:
    case COMMAND_STATE_MULTI_ITEM_CANCEL:
    case COMMAND_STATE_MULTI_ITEM_ERROR:
    case COMMAND_STATE_OPERATION_ERROR:
    case COMMAND_STATE_MONOSIRI_ERROR: break;
    default: place.isReady = false; break;  // on the way from one menu to the next
    }
    return place;
}

bool IsChoiceOpen() {
    if (ui::hud::g_MessageWindowManager != nullptr) {
        for (const ui::hud::MessageWindow& window : ui::hud::g_MessageWindowManager->m_Windows) {
            if (window.m_Selector != nullptr && window.m_Selector->m_State == ui::hud::Selector::STATE_CHOOSE) {
                return true;
            }
        }
    }
    if (msg::g_Manager != nullptr) {
        for (msg::Message& message : msg::g_Manager->m_Messages) {
            if (message.isSelect()) {
                return true;
            }
        }
    }
    return false;
}

/** The game's lists of items, badges, partners and the like (at a door, in a shop, at Merlon's), and the question who gets an item. */
bool IsItemListOpen() {
    const auto* const manager = ui::g_Manager;
    if (manager == nullptr) {
        return false;
    }
    const ui::hud::SelectWindow* const list = manager->m_SelectWindow;
    return (list != nullptr && list->m_Work != nullptr && list->m_Work->step == ui::hud::SELECT_STEP_SELECT) ||
           (manager->m_UseItem != nullptr && manager->m_UseItem->m_Busy == ui::hud::USE_ITEM_CHOOSE);
}

Place GetPlace() {
    Place place;
    if (pce::game_ui::IsListOpen()) {
        place.id = 4;
        place.way = WAY_DOWN;
    } else if (pce::game_ui::IsSheetOpen()) {
        place.id = 5;
        place.way = WAY_BOTH;
    } else if (IsChoiceOpen()) {
        place.id = 1;
        place.way = WAY_DOWN;
    } else if (pce::hud::IsInGame() && !pce::hud::IsInBattle() && IsItemListOpen()) {
        place.id = 6;
        place.way = WAY_DOWN;
    } else if (!pce::hud::IsInGame()) {
        // The title and the choice of a file, whose places are beside and under each other.
        place.id = 2;
        place.way = WAY_BOTH;
    } else if (pce::hud::IsInBattle()) {
        place = GetBattlePlace();
    } else if (ui::hud::g_WinWork.openStep == ui::hud::WIN_OPEN_STEP_RUN) {
        const s32 state = ui::hud::g_WinWork.state;
        place.id = 10 + state;
        place.way = state == ui::hud::WIN_STATE_TABS ? WAY_RIGHT : WAY_DOWN;
    } else if (pce::hud::IsFieldFree()) {
        place.id = 3;
        place.back = Button_Plus;
    }
    return place;
}

class Switch {
public:
    void play(PlayerState& pad) {
        const bool isDown = (pad.buttons & SWITCH) != 0 || gPortOneSwitchHeld != 0;
        // A key can be the switch and the game's + too: while it is held it is the switch alone.
        pad.buttons &= ~(SWITCH | (gPortOneSwitchHeld != 0 ? static_cast<uint32_t>(Button_Plus) : 0u));
        m_Place = GetPlace();
        if (m_Place.way != WAY_BOTH) {
            m_IsDownNext = false;
        }
        if (m_Place.id != m_LastId) {
            m_LastId = m_Place.id;
            m_Frames = 0;
        }
        playSwitch(isDown);
        if (m_PressFrames > 0) {
            pad.buttons |= m_Press;
            m_PressFrames--;
        }
        if (m_Place.way == WAY_NONE) {
            m_TiltFrames = 0;
            return;
        }
        // The stick is the scan's while there is something to choose.
        pad.leftX = pad.leftY = 0;
        playScan(isDown, pad);
    }

    /** For Paper Cut's picture of the scan: 0 none, 1 down, 2 right; how far the next step is, and how far the way back. */
    int getCue(float* step, float* hold) const {
        *hold = static_cast<float>(m_HeldFrames) / HOLD_FRAMES;
        *step = std::clamp(static_cast<float>(m_Frames) / static_cast<float>(getPeriod()), 0.0f, 1.0f);
        if (m_Place.way == WAY_NONE) {
            return m_HeldFrames > 0 ? WAY_DOWN : WAY_NONE;
        }
        return m_Place.way == WAY_DOWN || (m_Place.way == WAY_BOTH && m_IsDownNext) ? WAY_DOWN : WAY_RIGHT;
    }

    void reset() { *this = Switch(); }

private:
    s32 getPeriod() const { return std::max(pce::fights::GetRule("one_switch_scan_ms") * FRAMES_PER_SECOND / 1000, 8); }

    void press(uint32_t button) {
        m_Press = button;
        m_PressFrames = PRESS_FRAMES;
    }

    void playSwitch(bool isDown) {
        if (isDown) {
            m_HeldFrames = std::min(m_HeldFrames + 1, HOLD_FRAMES);
            if (m_HeldFrames == HOLD_FRAMES && !m_WentBack) {
                m_WentBack = true;
                press(m_Place.back);
            }
            m_Frames = 0;
        } else if (m_HeldFrames > 0) {
            if (!m_WentBack) {
                m_PickWait = PICK_WAIT;
            }
            m_HeldFrames = 0;
            m_WentBack = false;
            m_Frames = -getPeriod() / 2;  // what comes next is shown a little longer
        }
        if (m_PickWait > 0 && (m_Place.isReady || --m_PickWait == 0)) {
            m_PickWait = 0;
            press(Button_A);
        }
    }

    void playScan(bool isDown, PlayerState& pad) {
        if (m_TiltFrames > 0) {
            m_TiltFrames--;
        } else {
            if (isDown || m_PressFrames > 0 || m_PickWait > 0 || !m_Place.isReady || ++m_Frames < getPeriod()) {
                return;
            }
            m_Frames = 0;
            m_TiltFrames = PRESS_FRAMES - 1;
            m_IsTiltDown = m_Place.way == WAY_DOWN || (m_Place.way == WAY_BOTH && m_IsDownNext);
            m_IsDownNext = !m_IsDownNext;
        }
        (m_IsTiltDown ? pad.leftY : pad.leftX) = m_IsTiltDown ? -STICK_MAX : STICK_MAX;
    }

    Place m_Place;
    s32 m_LastId = -1;
    s32 m_Frames = 0;  // since the last step
    s32 m_HeldFrames = 0;
    bool m_WentBack = false;  // this press is spent
    s32 m_PickWait = 0;
    uint32_t m_Press = 0;
    s32 m_PressFrames = 0, m_TiltFrames = 0;
    bool m_IsTiltDown = false, m_IsDownNext = false;
};

Switch s_Switch;

/** Paper Cut's own page has the controls: one_switch.cpp of its settings scans that itself. */
bool IsPageUp() { return VIGetRetraceCount() - gPortOneSwitchUiAt <= 4u; }

pce::keys::Filter s_Filter([] { return portOneSwitchOn() != 0; }, [](PlayerState& pad) {
    if (IsPageUp()) {
        s_Switch.reset();
    } else {
        s_Switch.play(pad);
    }
});

pce::features::EachFrame s_Frame([] {
    if (portOneSwitchOn() == 0) {
        s_Switch.reset();
    }
});

}  // namespace

extern "C" {

int gPortOneSwitchHeld = 0;
unsigned gPortOneSwitchUiAt = 0xfffffff0u;

int portOneSwitchOn(void) { return pce::fights::GetRule("one_switch") != 0 ? 1 : 0; }

int portOneSwitchAutoCommands(void) { return portOneSwitchOn() != 0 && pce::hud::IsInBattle() && portStateSyncOn() == 0 ? 1 : 0; }

int portOneSwitchCue(float* step, float* hold) {
    *step = *hold = 0.0f;
    return portOneSwitchOn() != 0 && !IsPageUp() ? s_Switch.getCue(step, hold) : 0;
}

}  // extern "C"
