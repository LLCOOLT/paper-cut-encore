// Who plays: which controller belongs to which player, and whose controller the game reads (docs/PLAYERS.md).

#include <arm_neon.h>
#include <stdio.h>
#include <string.h>

#include "battle_info/page_keys.h"
#include "buttons.h"
#include "coop.h"
#include "encore/adventure.h"
#include "encore/coop.h"
#include "encore/pilot_battle.h"
#include "hid/manager.h"
#include "hold_assist/hold_assist.h"
#include "join.h"
#include "paper_cut/online_rows.h"
#include "paper_cut/online_seats.h"
#include "pce/pads.h"
#include "pce/testing.h"
#include "pouch/pouch.h"
#include "player_card.h"
#include "port/ac_cue.h"
#include "port/settings.h"
#include "ui/hud/items.h"
#include "ui/hud/message_window.h"
#include "ui/hud/select_window.h"
#include "ui/manager.h"
#include "versus/computer.h"
#include "versus/sides.h"
#include "wld/btl/battle.h"
#include "wld/btl/seq/steps.h"

extern "C" int gPortTogetherJoinOpen;

namespace pce {
namespace coop {
namespace {

using namespace pce::input;

const paper_cut::Row s_SecondPlayer("second_player", 1);  // Multiplayer > Co-op

const int SECOND = 30;  // the game reads the controllers so often in one
/** Frames that plus and minus are held together to stop playing: a second and a half, as in Paper Cut. */
const int LEAVE_FRAMES = SECOND * 3 / 2;
/** So long the place of a player whose controller went away is kept. */
const int KEEP_FRAMES = 60 * SECOND;
const f32 HALF_WAY = 0.5f;

/**
 * The controller that the host reads for player 1, with the keyboard. Another player has it once the two traded places; the game then
 * reads player 1 from the other's (input::SetStandIn).
 */
const int HOST_PAD = PAD_COUNT;

PlayerState GetState(int pad) { return pad == HOST_PAD ? input::GetHostState() : input::GetPad(pad); }

const struct {
    u32 button, key;
} BUTTONS[] = {
    {Button_A, hid::PAD_A}, {Button_B, hid::PAD_B}, {Button_X, hid::PAD_X}, {Button_Y, hid::PAD_Y},
    {Button_StickL, hid::PAD_STICK_L}, {Button_StickR, hid::PAD_STICK_R}, {Button_L, hid::PAD_L}, {Button_R, hid::PAD_R},
    {Button_ZL, hid::PAD_ZL}, {Button_ZR, hid::PAD_ZR}, {Button_Plus, hid::PAD_PLUS}, {Button_Minus, hid::PAD_MINUS},
    {Button_Left, hid::PAD_LEFT}, {Button_Up, hid::PAD_UP}, {Button_Right, hid::PAD_RIGHT}, {Button_Down, hid::PAD_DOWN},
};

/** A player's controller, read as the game reads its own: it works out presses and repeats in update(). */
class PlayerPad : public hid::BasePad {
public:
    void read(u32* hold, f32 (*sticks)[4]) override {
        // (what trades places with player 1 comes with player 1's own keys and buttons)
        const PlayerState raw = m_Pad >= 0 ? GetState(m_Pad) : PlayerState();
        PlayerState state = m_Pad == HOST_PAD ? raw : MapPlayer(m_Player, raw);
        if (m_Pad >= 0) {
            hold_assist::SpinPlayersStick(m_Player, &state);
        }
        *hold = 0;
        for (const auto& entry : BUTTONS) {
            *hold |= (state.buttons & entry.button) != 0 ? entry.key : 0;
        }
        const s32 values[4] = {state.leftX, state.leftY, state.rightX, state.rightY};
        for (int i = 0; i < 4; i++) {
            (*sticks)[i] = static_cast<f32>(values[i]) / STICK_MAX;
        }
        pce_MirrorStick(hold, *sticks);  // as player 1's
        *hold |= (*sticks)[0] < -HALF_WAY ? hid::PAD_LS_LEFT : (*sticks)[0] > HALF_WAY ? hid::PAD_LS_RIGHT : 0;
        *hold |= (*sticks)[1] < -HALF_WAY ? hid::PAD_LS_DOWN : (*sticks)[1] > HALF_WAY ? hid::PAD_LS_UP : 0;
        *hold |= (*sticks)[2] < -HALF_WAY ? hid::PAD_RS_LEFT : (*sticks)[2] > HALF_WAY ? hid::PAD_RS_RIGHT : 0;
        *hold |= (*sticks)[3] < -HALF_WAY ? hid::PAD_RS_DOWN : (*sticks)[3] > HALF_WAY ? hid::PAD_RS_UP : 0;
    }

    int m_Pad = -1;  // its number (pce/pads.h) or HOST_PAD, -1 for a player who has not joined
    int m_Player = 0;
    int m_LeaveFrames = 0;
    int m_AwayFrames = 0;  // since the controller went away: the place is kept for a while
    int m_Left = -1;  // the one its player has just left with: plus and minus are no shortcuts until they are let go
};

PlayerPad* GetPads() {
    static PlayerPad* const s_Pads = [] {
        PlayerPad* const pads = new PlayerPad[PLAYER_COUNT];
        for (int player = 0; player < PLAYER_COUNT; player++) {
            pads[player].m_Player = player;
        }
        return pads;
    }();
    return s_Pads;
}

int FindPlayer(int pad) {
    for (int player = 1; player < PLAYER_COUNT; player++) {
        if (GetPads()[player].m_Pad == pad) {
            return player;
        }
    }
    return -1;
}

/** The first place nobody has; else one whose controller is gone. */
int FindPlace() {
    const int empty = FindPlayer(-1);
    if (empty >= 0) {
        return empty;
    }
    for (int player = 1; player < PLAYER_COUNT; player++) {
        if (!IsPlaying(player)) {
            return player;
        }
    }
    return -1;
}

int s_PageFrames = 0;  // the page with the players was drawn so few frames ago

/** Plus on a controller that is nobody's makes its holder the next player. */
void UpdatePlaces() {
    PlayerPad* pads = GetPads();
    const bool isOn = s_SecondPlayer != 0;
    // On the page with the players A takes a place as well, and turns co-op on.
    const bool isPageUp = s_PageFrames > 0;
    s_PageFrames -= isPageUp;
    gPortTogetherJoinOpen = isPageUp ? 1 : 0;
    input::SetOthersWanted(isOn || isPageUp);
    if (const int standIn = GetStandIn(); standIn >= 0 && (!isOn || !input::GetPad(standIn).connected)) {
        // Player 1's controller is gone: they have the first one again, and whoever played on that one has no place.
        SetStandIn(-1);
        if (const int player = FindPlayer(HOST_PAD); player >= 0) {
            Leave(player);
        }
        fprintf(stderr, "[coop] player 1 has their first controller again\n");
    }
    static bool s_WasPlus[PAD_COUNT + 1] = {};
    for (int pad = 0; pad <= HOST_PAD; pad++) {
        const PlayerState state = GetState(pad);
        const bool isPlus = state.connected && (state.buttons & (Button_Plus | (isPageUp ? Button_A : 0))) != 0;
        const bool isPressed = isPlus && !s_WasPlus[pad];
        s_WasPlus[pad] = isPlus;
        // While player 1 has no controller, the host is about to give them the next one it finds: nobody joins on that.
        const bool isMain = pad == HOST_PAD ? GetStandIn() < 0
                                            : pad == GetStandIn() || (pad < REAL_PAD_COUNT && (GetHostPad() < 0 || pad == GetHostPad()));
        if (!(isOn || isPageUp) || !isPressed || isMain || FindPlayer(pad) >= 0) {
            continue;
        }
        if (int* const setting = !isOn ? portSettingsFind("second_player") : nullptr) {
            *setting = 1;
            portSettingsSave();
        }
        const int player = FindPlace();
        if (player >= 0) {
            pads[player].m_Pad = pad;
            WelcomePlayer(player);
            fprintf(stderr, "[coop] player %d joins on controller %d\n", player + 1, pad + 1);
        }
    }
    u32 taken = GetStandIn() >= 0 ? 1u << GetStandIn() : 0;
    for (int player = 1; player < PLAYER_COUNT; player++) {
        PlayerPad& pad = pads[player];
        const u32 both = hid::PAD_PLUS | hid::PAD_MINUS;
        pad.m_LeaveFrames = pad.m_Pad >= 0 && (GetRawHold(player) & both) == both ? pad.m_LeaveFrames + 1 : 0;
        if (pad.m_Pad >= 0 && (s_SecondPlayer == 0 || pad.m_LeaveFrames >= LEAVE_FRAMES)) {
            fprintf(stderr, "[coop] player %d leaves\n", player + 1);
            pad.m_Left = pad.m_Pad;
            pad.m_Pad = -1;
        }
        if (pad.m_Pad < 0 || GetState(pad.m_Pad).connected) {
            if (pad.m_Pad >= 0 && pad.m_AwayFrames > 0) {
                fprintf(stderr, "[coop] player %d's controller is back: their place again\n", player + 1);
            }
            pad.m_AwayFrames = 0;
        } else {
            if (++pad.m_AwayFrames == 1) {
                fprintf(stderr, "[coop] player %d's controller went away: their place is kept for %d seconds\n", player + 1, KEEP_FRAMES / SECOND);
            } else if (pad.m_AwayFrames > KEEP_FRAMES) {
                fprintf(stderr, "[coop] player %d's place is free: its time ran out\n", player + 1);
                pad.m_Pad = -1;
                pad.m_AwayFrames = 0;
            }
        }
        if (pad.m_Left >= 0 && (GetState(pad.m_Left).buttons & (Button_Plus | Button_Minus)) == 0) {
            pad.m_Left = -1;
        }
        taken |= (pad.m_Pad >= 0 ? 1u << pad.m_Pad : 0) | (pad.m_Left >= 0 ? 1u << pad.m_Left : 0);
        ReadPad(player, &pad);
    }
    SetTakenPads(taken & ((1u << PAD_COUNT) - 1));
}

/** Puts `pad` in the place of player 1's controller, without the buttons `muted`. */
void Replace(hid::Manager* input, const hid::BasePad& pad, u32 muted) {
    input->m_PadHold = pad.m_Hold & ~muted;
    input->m_PadRepeat = pad.m_Repeat[0] & ~muted;
    input->m_PadTrigger = pad.m_Trigger & ~muted;
    input->m_PadRelease = pad.m_Release & ~muted;
    memcpy(&input->m_Sticks, pad.m_Sticks, sizeof(pad.m_Sticks));
}

/**
 * In a battle the game reads the controller of the player whose turn it is. What that player held before the turn came
 * does not count until it is let go, or the last press of a guard would choose a command.
 */
void Route(hid::Manager* input) {
    if (versus::HasSides() && IsInTurn() && versus::IsComputers(versus::GetActingSide())) {
        Replace(input, versus::GetComputerPad(), 0);
        return;
    }
    static int s_Player = 0;
    static u32 s_Muted = 0;
    const int player = GetTurnPlayer();
    const hid::BasePad& pad = player > 0 ? GetPlayerPad(player) : input->m_Pads.m_JoyPad;
    if (player != s_Player) {
        s_Player = player;
        s_Muted = pad.m_Hold;
    }
    // A button that is let go stays muted for that frame, so that its release does not count either.
    // While one of the pages over Tactics has the buttons, none is the game's.
    const bool isPages = battle_info::HasPageKeys();
    const u32 muted = isPages ? ~0u : s_Muted;
    s_Muted = isPages ? pad.m_Hold : s_Muted & pad.m_Hold;
    if (player > 0) {
        Replace(input, pad, muted);
    } else if (muted != 0) {
        // Not from the controller again: the wheels of partners and items may have pressed something, too.
        input->m_PadHold &= ~muted;
        input->m_PadRepeat &= ~muted;
        input->m_PadTrigger &= ~muted;
        input->m_PadRelease &= ~muted;
    }
    if (isPages) {
        input->m_Sticks = vdupq_n_f32(0.0f);  // (the battle's lists read the sticks themselves)
    }
}

using namespace wld::btl;

/** Whether a text box is up. */
bool IsTextUp() {
    if (::ui::hud::g_MessageWindowManager != nullptr) {
        for (const auto& window : ::ui::hud::g_MessageWindowManager->m_Windows) {
            if (window.m_Flags != 0 && window.m_Request != ::ui::hud::MessageWindow::REQUEST_NONE) {
                return true;
            }
        }
    }
    return false;
}

/**
 * Whether A and B are everybody's now: a battle's beginning and end, its texts and the BINGO. Whose turn it was doesn't matter then. The
 * choice of a new level is player 1's.
 */
bool IsEverybodys() {
    const wld::btl::BattleWork* const battle = wld::btl::g_BattleWork;
    if (!pce_IsBattleOn() || battle == nullptr || !battle->m_Active || IsChoosingCommand()) {
        return false;
    }
    if (battle->m_SeqStage != BATTLE_STAGE_TURN) {
        return battle->m_SeqStage != BATTLE_STAGE_END || battle->m_SeqEnd < BTLSEQ_END_LEVEL_UP_CURTAIN || battle->m_SeqEnd > BTLSEQ_END_LEVEL_UP_APPLY;
    }
    return IsTextUp();
}

/** Whether a list or the name entry is up, which read more than A, B and the directions. */
bool IsListUp() {
    const auto* const manager = ::ui::g_Manager;
    return manager != nullptr &&
           ((manager->m_SelectWindow != nullptr && manager->m_SelectWindow->m_Work != nullptr &&
             manager->m_SelectWindow->m_Work->step == ::ui::hud::SELECT_STEP_SELECT) || manager->m_Keyboard != nullptr || manager->m_TouRanking != nullptr);
}

/**
 * Playing together online a talk, scene or list is one player's (online::GetChooserSeat). While that is a guest, the host's own controller
 * doesn't count in it; after twelve seconds without a press it does as well, as in Paper Cut.
 */
void WaitForGuest(hid::Manager* input, int talker, u32 keys) {
    const int QUIET_FRAMES = 12 * SECOND;
    static int s_Quiet = 0;
    if (IsFieldFree() || pce_IsBattleOn() || online::GetChooserSeat() == 0) {
        s_Quiet = 0;
        return;
    }
    s_Quiet = (talker > 0 ? GetPlayerPad(talker) : input->m_Pads.m_JoyPad).m_Hold != 0 ? 0 : s_Quiet + 1;
    if (talker > 0 && s_Quiet < QUIET_FRAMES) {
        input->m_PadHold &= ~keys;
        input->m_PadTrigger &= ~keys;
        input->m_PadRepeat &= ~keys;
    } else if (talker == 0 && s_Quiet >= QUIET_FRAMES) {
        // The guest has Mario, and the host some other character.
        if (const int host = FindPlayer(HOST_PAD); host > 0) {
            const hid::BasePad& pad = GetPlayerPad(host);
            input->m_PadHold |= pad.m_Hold & keys;
            input->m_PadTrigger |= pad.m_Trigger & keys;
            input->m_PadRepeat |= pad.m_Repeat[0] & keys;
        }
    }
}

/** The keys that other players may press as well: in everybody's moments all of them, in a talk the one who began it. */
void AddOthers(hid::Manager* input) {
    const bool isEverybodys = IsEverybodys();
    const int talker = GetTalkPlayer();
    const u32 LIST_KEYS = hid::PAD_X | hid::PAD_Y | hid::PAD_L | hid::PAD_R | hid::PAD_ZL | hid::PAD_ZR;
    const u32 DIRECTIONS = hid::PAD_UP | hid::PAD_DOWN | hid::PAD_LEFT | hid::PAD_RIGHT | hid::PAD_LS_UP | hid::PAD_LS_DOWN | hid::PAD_LS_LEFT | hid::PAD_LS_RIGHT;
    const u32 keys = hid::PAD_A | hid::PAD_B | (isEverybodys ? 0 : DIRECTIONS | (IsListUp() ? LIST_KEYS : 0));
    WaitForGuest(input, talker, keys);
    for (int player = 1; player < PLAYER_COUNT; player++) {
        if (IsPlaying(player) && (isEverybodys || (player == talker && (!IsFieldFree() || IsPartnerTelling())))) {
            const hid::BasePad& pad = GetPlayerPad(player);
            input->m_PadHold |= pad.m_Hold & keys;
            input->m_PadTrigger |= pad.m_Trigger & keys;
            input->m_PadRepeat |= pad.m_Repeat[0] & keys;
        }
    }
    if (isEverybodys) {
        const hid::BasePad& pad = input->m_Pads.m_JoyPad;  // (player 1's own, if the turn was another's)
        input->m_PadHold |= pad.m_Hold & keys;
        input->m_PadTrigger |= pad.m_Trigger & keys;
    }
}

}  // namespace

const hid::BasePad& GetPlayerPad(int player) { return GetPads()[player]; }

void SetPageUp() { s_PageFrames = 3; }

bool IsJoiningOn() { return s_SecondPlayer != 0; }

void Leave(int player) { GetPads()[player].m_Pad = -1; }

int GetPlayerController(int player) {
    const int pad = player > 0 && player < PLAYER_COUNT ? GetPads()[player].m_Pad : -1;
    return pad == HOST_PAD ? input::GetHostPad() : pad;
}

bool TradeControllers(int player, int other) {
    const auto get = [](int who) { return who > 0 ? GetPads()[who].m_Pad : GetStandIn() >= 0 ? GetStandIn() : HOST_PAD; };
    const auto give = [](int who, int pad) {
        if (who > 0) {
            GetPads()[who].m_Pad = pad;
            GetPads()[who].m_LeaveFrames = 0;
        } else {
            SetStandIn(pad == HOST_PAD ? -1 : pad);
        }
    };
    const int first = get(player), second = get(other);
    if (first < 0 || (second < 0 && player == 0)) {
        return false;
    }
    give(other, first);
    give(player, second);
    fprintf(stderr, "[coop] players %d and %d trade places\n", player + 1, other + 1);
    return true;
}

void TellController(int player, int kind) {
    // (switched off in the pause menu's settings, whose four choices are numbered from -2: then nothing shakes)
    if (pouch::g_PouchData != nullptr && pouch::g_PouchData->config.configVibe <= -2) {
        return;
    }
    if (gPortHapticsCue != nullptr) {
        gPortHapticsCue(player, kind);
    }
    if (testing::IsOn()) {
        const int pad = player > 0 ? GetPlayerController(player) : input::GetMainPad();
        fprintf(stderr, "[rumble] a cue for the press (%d) to player %d, controller %d\n", kind, player + 1, pad + 1);
    }
}

bool SetPlayerController(int player, int pad) {
    if (player <= 0 || player >= PLAYER_COUNT || pad < 0 || pad >= PAD_COUNT || !input::GetPad(pad).connected) {
        return false;
    }
    if (const int before = FindPlayer(pad); before >= 0) {
        Leave(before);
    }
    if (pad == GetStandIn()) {
        SetStandIn(-1);
    }
    GetPads()[player].m_Pad = pad;
    return true;
}

void Join(int player, int pad) {
    const int before = FindPlayer(pad);
    if (before >= 0) {
        Leave(before);
    }
    if (pad == GetStandIn()) {
        SetStandIn(-1);
    }
    GetPads()[player].m_Pad = pad;
    GetPads()[player].m_LeaveFrames = 0;
    fprintf(stderr, "[coop] player %d joins on controller %d\n", player + 1, pad + 1);
}

bool IsPlaying(int player) {
    return player == 0 || (player < PLAYER_COUNT && GetPads()[player].m_Pad >= 0 && GetState(GetPads()[player].m_Pad).connected);
}

input::PlayerState GetRawPad(int player) {
    return player > 0 && player < PLAYER_COUNT && GetPads()[player].m_Pad >= 0 ? GetState(GetPads()[player].m_Pad) : PlayerState();
}

bool HasKeyboard(int player) { return player == 0 ? GetStandIn() < 0 : FindPlayer(HOST_PAD) == player; }

int GetKeptSeconds(int player) {
    const bool isAway = player > 0 && player < PLAYER_COUNT && GetPads()[player].m_Pad >= 0 && !IsPlaying(player);
    return isAway ? (KEEP_FRAMES - GetPads()[player].m_AwayFrames + SECOND - 1) / SECOND : 0;
}

int GetPlayerCount() {
    int count = 0;
    for (int player = 0; player < PLAYER_COUNT; player++) {
        count += IsPlaying(player);
    }
    return count;
}

}  // namespace coop
}  // namespace pce

void pce_CoopInput(hid::Manager* input) {
    using namespace pce::coop;
    UpdatePlaces();
    UpdateCompanions();
    Route(input);
    TakeMarioPad(input);
    AddOthers(input);
    // The partner's ability belongs to Mario's button X in the game: the other players' counts as well.
    const AbilityButton ability = UpdateAbilityButton();
    input->m_PadHold |= ability.hold;
    input->m_PadTrigger |= ability.trigger;
    input->m_PadRelease |= ability.release;
    const GrabButtons grabbed = GetGrabButtons();
    const GrabButtons grab = IsListUp() ? GrabButtons() : grabbed;  // (what leaves a full bag is player 1's choice)
    input->m_PadHold |= grab.hold;
    input->m_PadTrigger |= grab.trigger;
    input->m_PadRelease |= grab.release;
    UpdateActions();
    UpdateCrowd();
    UpdateFighters();
}
