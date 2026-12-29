// The players on the field, each for themselves: Start opens the card of players 2 to 4 along the bottom of the picture, ZL held is the
// wheel of the emotes, Minus held aims a ping with the right stick. Nobody else is stopped by it (Paper Cut's docs/PLAYERS.md).
// Player 1's Start, Minus and ZL (the hint and the item wheel) stay the game's: theirs is the left stick held in, alone for the wheel and with
// Start for the card.

#include "player_card.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "brothers/brothers.h"
#include "buttons.h"
#include "coop.h"
#include "encore/pilot_battle.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "lent.h"
#include "online/online.h"
#include "paper_cut/online_rows.h"
#include "pce/mouse.h"
#include "pce/pads.h"
#include "port/bindings.h"
#include "port/ping.h"
#include "port/play_as_text.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/ui_kit_draw.h"
#include "pouch/pouch.h"
#include "split.h"
#include "wld/cam/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

extern "C" void portCoopNotice(const char* english);
extern "C" int portStateSyncOn(void);
extern "C" void portStateSyncLeave(void);

namespace pce {
namespace coop {
namespace {

enum Page { PAGE_NONE, PAGE_HOME, PAGE_CHARACTER, PAGE_SEATS, PAGE_EMOTES, PAGE_CONTROLS, PAGE_BADGES, PAGE_BUTTONS, PAGE_SCREEN, PAGE_LEAVE };

// These three are counted as the controllers are read, 30 times a second; the others as the picture is drawn.
const int WHEEL_FRAMES = 3;     // ZL is held before the wheel shows
const int BUSY_FRAMES = 75;     // without the field before a card goes: a scene, not a change of partners
const int PICK_REST = 12;       // the cursor rests on a partner before he comes
const int WELCOME_FRAMES = 180;
const int NOTE_FRAMES = 120;
const f32 PING_REACH = 14.0f, PING_SPEED = 0.35f, PING_FOE = 2.5f;
const f32 PING_FRAMES = 300.0f;
const int PING_PAUSE = 30;

const u32 UP = hid::PAD_UP | hid::PAD_LS_UP, DOWN = hid::PAD_DOWN | hid::PAD_LS_DOWN;
const u32 LEFT = hid::PAD_LEFT | hid::PAD_LS_LEFT, RIGHT = hid::PAD_RIGHT | hid::PAD_LS_RIGHT;

struct Desk {
    u32 raw = 0;      // held now
    u32 swallow = 0;  // the game gets these again once they were let go
    Page page = PAGE_NONE;
    int cursor = 0, home = 0;
    int busy = 0, rest = 0;
    std::u16string answer;
    int wheel = 0;  // frames
    int emote = -1;
    bool isAiming = false;
    f32 aimX = 0.0f, aimZ = 0.0f;
    math::Vec3 ping;
    std::string foe;  // the ping goes with this enemy
    f32 pingFrames = 0.0f;
    int welcome = 0;
    int note = 0;             // frames: they pressed Start while player 1 has the menu
    int asker = 0;            // the player who asks for player 1's place
    int asked = -1;           // the row of PAGE_BUTTONS that waits for a button
    int askedFrames = 0;
    bool isAskReady = false;  // the press that chose the row was let go
};

Desk& GetDesk(int player) {
    static Desk* desks = new Desk[PLAYER_COUNT];
    return desks[player];
}

std::u16string Tr(const char* english) { return features::ToWide(portTr(english)); }

struct Entry {
    Page page;
    const char* name;
};
std::vector<Entry> GetHome(int player) {
    std::vector<Entry> entries = {{PAGE_CHARACTER, "Character"}, {PAGE_SEATS, "Who's who"}, {PAGE_EMOTES, "Emotes"}, {PAGE_CONTROLS, "Controls"}};
    if (player != 0 && HasOwnBadges() && GetPlayedPartner(player) != 0) {
        entries.push_back({PAGE_BADGES, "Badges"});
    }
    if (player == 0 && portStateSyncOn() != 0) {
        entries.push_back({PAGE_SCREEN, "Your screen"});
        entries.push_back({PAGE_LEAVE, "Leave the room"});
    }
    return entries;
}

// What only this player's own picture has, online: each has a setting of its own computer.
const struct {
    const char* label;
    const char* key;
    int least, most, step;
} SCREEN_OPTIONS[] = {{"HUD size", "hud_scale", 50, 150, 5}, {"Message size", "text_scale", 100, 150, 2}, {"Less screen shake", "less_shake", 0, 1, 1}, {"Less flashing", "less_flashing", 0, 1, 1}};
const int SCREEN_OPTION_COUNT = static_cast<int>(sizeof(SCREEN_OPTIONS) / sizeof(SCREEN_OPTIONS[0]));

bool IsLuigi(int player) { return player == 1 && brothers::IsOn(); }

/** The partners who are with Mario, in the order of the party; for a player with a lent one the others who can be lent as well. */
std::vector<s32> GetStrip(int player) {
    std::vector<s32> ids;
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        const pouch::PouchParty& party = pouch::g_PouchData->party[id];
        if (party.joined ? !party.away : IsLent(GetPlayedPartner(player))) {
            ids.push_back(id);
        }
    }
    return ids;
}

void Close(int player) {
    Desk& desk = GetDesk(player);
    desk.page = PAGE_NONE;
    desk.swallow |= desk.raw;  // a B that closes it talks to nobody
    game_ui::Play(game_ui::SOUND_CLOSE);
}

void SetPage(int player, Page page) {
    Desk& desk = GetDesk(player);
    desk.page = page;
    desk.answer.clear();
    desk.rest = PICK_REST + 1;
    desk.cursor = page == PAGE_HOME ? desk.home : page == PAGE_SEATS ? player : 0;
    if (page == PAGE_CHARACTER) {
        const std::vector<s32> strip = GetStrip(player);
        const auto own = std::find(strip.begin(), strip.end(), GetPlayedPartner(player));
        desk.cursor = own != strip.end() ? static_cast<int>(own - strip.begin()) : 0;
    }
}

// The page of a player's own buttons: the game's buttons that have a job on the field and in battle, then three rows more.
const struct {
    int button;  // its place in input::Button
    const char* text;
} OWN_BUTTONS[] = {{0, "{A}"}, {1, "{B}"}, {2, "{X}"}, {3, "{Y}"}, {6, "{L}"}, {7, "{R}"}, {8, "{Z}"}, {10, "{START}"}, {11, "{MINUS}"}};
const int OWN_BUTTON_COUNT = static_cast<int>(sizeof(OWN_BUTTONS) / sizeof(OWN_BUTTONS[0]));
enum { ROW_SWAP = OWN_BUTTON_COUNT, ROW_HALF, ROW_RESET, OWN_ROW_COUNT };
// (as on a Switch Pro Controller; the sticks' names stand for a press of them)
const char* const PLACE_NAMES[PAD_PLACES] = {"A", "B", "X", "Y", "Left stick", "Right stick", "L", "R", "ZL", "ZR", "+", "-", "Left", "Up", "Right", "Down"};
const int ASK_FRAMES = 180;

/** The row that was chosen waits for the button that shall do it. */
void AskButton(int player) {
    Desk& desk = GetDesk(player);
    const u32 held = GetRawPad(player).buttons & ((1u << PAD_PLACES) - 1);
    desk.isAskReady = desk.isAskReady || held == 0;
    if (desk.isAskReady && held != 0) {
        SetPlayerButton(player, OWN_BUTTONS[desk.asked].button, __builtin_ctz(held));
        fprintf(stderr, "[coop] player %d: button %d is on %s\n", player + 1, OWN_BUTTONS[desk.asked].button, PLACE_NAMES[__builtin_ctz(held)]);
        desk.asked = -1;
        desk.swallow = ~0u;
        game_ui::Play(game_ui::SOUND_CHOOSE);
    } else if (++desk.askedFrames > ASK_FRAMES) {
        desk.asked = -1;
    }
}

void WorkButtons(int player, bool isA) {
    Desk& desk = GetDesk(player);
    if (!isA) {
        return;
    }
    game_ui::Play(game_ui::SOUND_CHOOSE);
    if (desk.cursor < OWN_BUTTON_COUNT) {
        desk.asked = desk.cursor;
        desk.askedFrames = 0;
        desk.isAskReady = false;
    } else if (desk.cursor == ROW_SWAP) {
        SetPlayerSwapped(player, !IsPlayerSwapped(player));
    } else {
        SetPlayerHalf(player, desk.cursor == ROW_RESET ? HALF_BOTH : static_cast<Half>((GetPlayerHalf(player) + 1) % 3));
    }
}

void Move(Desk* desk, int step, int count) {
    if (step != 0 && count > 0) {
        desk->cursor = (desk->cursor + step + count) % count;
        desk->answer.clear();
        game_ui::Play(game_ui::SOUND_MOVE);
    }
}

void Refuse(Desk* desk, const char* why) {
    desk->answer = Tr(why);
    game_ui::Play(game_ui::SOUND_CANT);
}

void Trade(int player, int seat) {
    if (!TradeControllers(player, seat)) {
        Refuse(&GetDesk(player), "Open");
        return;
    }
    game_ui::Play(game_ui::SOUND_CHOOSE);
    // What each holds belongs to the other place now.
    std::swap(GetDesk(player).raw, GetDesk(seat).raw);
    for (const int one : {player, seat}) {
        GetDesk(one).page = PAGE_NONE;
        GetDesk(one).swallow = ~0u;
    }
    GetDesk(0).asker = 0;
}

/** `player` and the player at `seat` trade their controllers. */
void Swap(int player, int seat) {
    Desk& desk = GetDesk(player);
    if (seat == player) {
        Refuse(&desk, "Your seat.");
        return;
    }
    if (seat == 0) {
        // Mario's place is player 1's to give.
        GetDesk(0).asker = player;
        desk.answer = Tr("Asked: the swap happens once they say yes.");
        game_ui::Play(game_ui::SOUND_CHOOSE);
        return;
    }
    Trade(player, seat);
}

/** A frame of an open card. */
void Work(int player, const hid::BasePad& pad) {
    Desk& desk = GetDesk(player);
    const u32 pressed = pad.m_Trigger, repeat = pad.m_Repeat[0];
    const int side = (repeat & RIGHT) != 0 ? 1 : (repeat & LEFT) != 0 ? -1 : 0;
    const int along = (repeat & DOWN) != 0 ? 1 : (repeat & UP) != 0 ? -1 : 0;
    const bool isA = (pressed & hid::PAD_A) != 0;
    if (desk.page == PAGE_BUTTONS && desk.asked >= 0) {
        AskButton(player);
        return;
    }
    if ((pressed & hid::PAD_PLUS) != 0 || ((pressed & hid::PAD_B) != 0 && desk.page == PAGE_HOME)) {
        Close(player);
        return;
    }
    if ((pressed & hid::PAD_B) != 0) {
        game_ui::Play(game_ui::SOUND_BACK);
        SetPage(player, desk.page == PAGE_BUTTONS ? PAGE_CONTROLS : PAGE_HOME);
        return;
    }
    switch (desk.page) {
    case PAGE_HOME: {
        const std::vector<Entry> entries = GetHome(player);
        Move(&desk, along, static_cast<int>(entries.size()));
        desk.cursor = std::min(desk.cursor, static_cast<int>(entries.size()) - 1);
        desk.home = desk.cursor;
        if (isA && entries[desk.cursor].page == PAGE_CHARACTER && IsLuigi(player)) {
            Refuse(&desk, "In Brothers mode you play Luigi.");
        } else if (isA && entries[desk.cursor].page == PAGE_LEAVE) {
            if (desk.answer.empty()) {
                desk.answer = Tr("Leave the room") + u"? {A}";  // (the second A does it)
                game_ui::Play(game_ui::SOUND_CHOOSE);
            } else {
                Close(player);
                portStateSyncLeave();
            }
        } else if (isA) {
            game_ui::Play(game_ui::SOUND_CHOOSE);
            SetPage(player, entries[desk.cursor].page);
        }
        break;
    }
    case PAGE_CHARACTER: {
        // The next one whom nobody else has; he comes when the cursor rests on him.
        const std::vector<s32> strip = GetStrip(player);
        const int count = static_cast<int>(strip.size());
        for (int i = 1; side != 0 && i < count; i++) {
            const int next = (desk.cursor + side * i + count * 2) % count;
            if (IsPartnerFree(player, strip[next]) || strip[next] == GetPlayedPartner(player)) {
                desk.cursor = next;
                desk.rest = 0;
                game_ui::Play(game_ui::SOUND_MOVE);
                break;
            }
        }
        desk.rest += desk.rest <= PICK_REST;
        if ((desk.rest == PICK_REST || isA) && desk.cursor < count && strip[desk.cursor] != GetPlayedPartner(player) &&
            !PickPartner(player, strip[desk.cursor])) {
            desk.rest = 0;  // (the last change still goes on)
        }
        if (isA) {
            game_ui::Play(game_ui::SOUND_CHOOSE);
            SetPage(player, PAGE_HOME);
        }
        break;
    }
    case PAGE_SEATS:
        Move(&desk, along, PLAYER_COUNT);
        if (isA) {
            Swap(player, desk.cursor);
        }
        break;
    case PAGE_EMOTES:
        Move(&desk, along, EMOTE_COUNT);
        if (isA && ShowEmote(player, desk.cursor)) {
            Close(player);
        } else if (isA) {
            game_ui::Play(game_ui::SOUND_CANT);
        }
        break;
    case PAGE_CONTROLS:
        if (isA && player != 0 && !HasKeyboard(player)) {
            game_ui::Play(game_ui::SOUND_CHOOSE);
            SetPage(player, PAGE_BUTTONS);
        }
        break;
    case PAGE_SCREEN: {
        Move(&desk, along, SCREEN_OPTION_COUNT);
        const auto& option = SCREEN_OPTIONS[desk.cursor];
        int* const value = portSettingsFind(option.key);
        const bool isSwitch = option.most == 1;
        if (value != nullptr && (side != 0 || (isA && isSwitch))) {
            *value = isSwitch ? *value == 0 : std::clamp(*value + side * option.step, option.least, option.most);
            portSettingsSave();
            game_ui::Play(game_ui::SOUND_CHOOSE);
        }
        break;
    }
    case PAGE_BUTTONS:
        Move(&desk, along, OWN_ROW_COUNT);
        WorkButtons(player, isA);
        break;
    case PAGE_BADGES: {
        const std::vector<OwnBadge> badges = GetOwnBadges(player);
        Move(&desk, along, static_cast<int>(badges.size()) + 1);
        if (desk.cursor == 0 && (isA || side != 0)) {
            StepBadgeSet(player, side != 0 ? side : 1);
            game_ui::Play(game_ui::SOUND_CHOOSE);
        } else if (isA && desk.cursor > 0 && desk.cursor <= static_cast<int>(badges.size())) {
            StepOwnBadge(player, badges[desk.cursor - 1].id);
            game_ui::Play(game_ui::SOUND_CHOOSE);
        }
        break;
    }
    default:
        break;
    }
}

math::Vec3 GetAim(int player) {
    f32 place[3];
    const Desk& desk = GetDesk(player);
    return GetPlace(player, place) ? math::Vec3(place[0] + desk.aimX, place[1], place[2] + desk.aimZ) : desk.ping;
}

wld::fld::npc::Npc* FindFoe(const std::string& name) {
    for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
        wld::fld::npc::Npc* const npc = static_cast<wld::fld::npc::Npc*>(&chr);
        if (!name.empty() && name == npc->m_Name && npc->isVisible()) {
            return npc;
        }
    }
    return nullptr;
}

void SetPing(int player) {
    Desk& desk = GetDesk(player);
    desk.ping = GetAim(player);
    desk.pingFrames = PING_FRAMES;
    desk.foe.clear();
    f32 best = PING_FOE;
    for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
        wld::fld::npc::Npc* const npc = static_cast<wld::fld::npc::Npc*>(&chr);
        if (!npc->isVisible() || !npc->m_IsEnemy) {
            continue;
        }
        const f32 distance = hypotf(npc->m_Position.get_x() - desk.ping.get_x(), npc->m_Position.get_z() - desk.ping.get_z());
        if (distance < best) {
            best = distance;
            desk.foe = npc->m_Name;
        }
    }
    game_ui::Play(game_ui::SOUND_CHOOSE);
    fprintf(stderr, "[coop] player %d pings %s at %.0f, %.0f\n", player + 1, desk.foe.empty() ? "a place" : "an enemy", desk.ping.get_x(), desk.ping.get_z());
}

/** Minus held aims, let go it sets the arrow. Player 1 has Paper Cut's binding for it (Minus is the game's). */
void AimPing(int player, const hid::BasePad& pad) {
    static bool s_WasHeld = false;
    Desk& desk = GetDesk(player);
    const bool isHeld = player == 0 ? portBindingsHeld(PORT_BIND_PING) != 0 : (pad.m_Hold & hid::PAD_MINUS) != 0;
    const bool isPressed = player == 0 ? isHeld && !s_WasHeld : (pad.m_Trigger & hid::PAD_MINUS) != 0;
    s_WasHeld = player == 0 ? isHeld : s_WasHeld;
    if (isPressed && desk.pingFrames < PING_FRAMES - PING_PAUSE) {
        desk.isAiming = true;
        desk.aimX = desk.aimZ = 0.0f;
    }
    if (!desk.isAiming) {
        return;
    }
    if (player != 0 && (pad.m_Hold & hid::PAD_PLUS) != 0) {
        desk.isAiming = false;  // the two together stop playing
        return;
    }
    const math::Vec3 right = wld::cam::GetDirRight();
    desk.aimX += (right.get_x() * pad.m_Sticks[2] + right.get_z() * pad.m_Sticks[3]) * PING_SPEED;
    desk.aimZ += (right.get_z() * pad.m_Sticks[2] - right.get_x() * pad.m_Sticks[3]) * PING_SPEED;
    const f32 distance = hypotf(desk.aimX, desk.aimZ);
    if (distance > PING_REACH) {
        desk.aimX *= PING_REACH / distance;
        desk.aimZ *= PING_REACH / distance;
    }
    if (!isHeld) {
        desk.isAiming = false;
        SetPing(player);
    }
}

void Clear(hid::BasePad* pad, u32 keys) {
    pad->m_Hold &= ~keys;
    pad->m_Trigger &= ~keys;
    pad->m_Release &= ~keys;
    pad->m_Repeat[0] &= ~keys;
}

/** The emote at which the stick points; it is shown when ZL is let go. */
void PointWheel(Desk* desk, hid::BasePad* pad) {
    desk->emote = GetEmoteAt(pad->m_Sticks[0], pad->m_Sticks[1]);
    desk->wheel++;
    pad->m_Sticks[0] = pad->m_Sticks[1] = 0.0f;
}

void OpenCard(int player, hid::BasePad* pad) {
    Desk& desk = GetDesk(player);
    fprintf(stderr, "[coop] player %d opens their card\n", player + 1);
    game_ui::Play(game_ui::SOUND_OPEN);
    desk.home = desk.welcome = desk.wheel = 0;
    SetPage(player, PAGE_HOME);
    Clear(pad, ~0u);
}

/** Another player asks for Mario's place: A gives it, B doesn't. */
void AnswerAsker(hid::BasePad* pad) {
    Desk& desk = GetDesk(0);
    const u32 pressed = pad->m_Trigger & (hid::PAD_A | hid::PAD_B);
    if (pressed != 0) {
        const int asker = desk.asker;
        desk.asker = 0;
        desk.swallow |= pressed;
        if ((pressed & hid::PAD_A) != 0) {
            Trade(asker, 0);
        } else {
            game_ui::Play(game_ui::SOUND_BACK);
            GetDesk(asker).answer.clear();
        }
        fprintf(stderr, "[coop] player 1 says %s to player %d\n", (pressed & hid::PAD_A) != 0 ? "yes" : "no", asker + 1);
    }
    Clear(pad, hid::PAD_A | hid::PAD_B);
}

void Take(int player, hid::BasePad* pad) {
    Desk& desk = GetDesk(player);
    if ((pad->m_Trigger & hid::PAD_PLUS) != 0 && player != 0 && portKitStartMenuUp() != 0) {
        desk.note = NOTE_FRAMES;
    }
    desk.asker = desk.asker != 0 && IsPlaying(desk.asker) ? desk.asker : 0;
    const bool isFree = IsFieldFree() && !pce_IsBattleOn() && !paper_cut::IsPageOpen();
    desk.busy = isFree ? 0 : desk.busy + 1;
    if (!IsPlaying(player) || (player == 0 && GetPlayerCount() < 2) || pce_IsBattleOn() || desk.busy > BUSY_FRAMES) {
        desk.page = PAGE_NONE;
        desk.wheel = 0;
        desk.isAiming = false;
        return;
    }
    if (desk.page != PAGE_NONE) {
        Work(player, *pad);
        Clear(pad, ~0u);
        std::fill(std::begin(pad->m_Sticks), std::end(pad->m_Sticks), 0.0f);
        return;
    }
    if (!isFree) {
        desk.wheel = 0;
        desk.isAiming = false;
        return;
    }
    if (desk.asker != 0) {
        AnswerAsker(pad);
        return;
    }
    const u32 wheelKey = player == 0 ? hid::PAD_STICK_L : hid::PAD_ZL;
    if ((pad->m_Trigger & hid::PAD_PLUS) != 0 && (player == 0 ? (pad->m_Hold & wheelKey) != 0 : (pad->m_Hold & hid::PAD_MINUS) == 0)) {
        OpenCard(player, pad);
        return;
    }
    if ((pad->m_Hold & wheelKey) != 0) {
        PointWheel(&desk, pad);
    } else if (desk.wheel > 0) {
        if (desk.emote >= 0) {
            ShowEmote(player, desk.emote);
        }
        desk.wheel = 0;
    }
    if (portPingsOn() != 0 && !(player == 0 && portStateSyncOn() != 0)) {  // (online: features/online/controls.cpp)
        AimPing(player, *pad);
    }
    if (player == 0) {
        return;
    }
    Clear(pad, hid::PAD_PLUS | hid::PAD_MINUS | hid::PAD_ZL);
}

// ---------------------------------------------------------------------------------------------------------------------
// The picture
// ---------------------------------------------------------------------------------------------------------------------

const f32 CARD_WIDTH = 460.0f, CARD_BOTTOM = 1004.0f, CARD_STEP = 474.0f, ROW = 54.0f, HEAD = 66.0f, EDGE = 28.0f;
const f32 WHEEL_WIDTH = 190.0f, WHEEL_HEIGHT = 120.0f;

hud::TextStyle GetStyle(f32 size, hud::Align align, f32 room, const std::u16string& text) {
    hud::TextStyle style;
    style.size = size;
    style.color = hud::INK;
    style.align = align;
    style.size *= std::min(room / std::max(hud::Canvas::Measure(text, style).x, 1.0f), 1.0f);
    return style;
}

void Print(hud::Canvas& canvas, f32 x, f32 y, f32 room, const std::u16string& text, hud::Align align = hud::ALIGN_LEFT) {
    canvas.text(x, y, text, GetStyle(32.0f, align, room, text));
}

/** The colour of a player on light paper. */
std::u16string ToWide(const char* text) { return std::u16string(text, text + strlen(text)); }

hud::Color GetTint(int player) {
    const u32 color = GetPlayerColor(player);
    hud::Color tint = 0xff;
    for (int shift = 8; shift <= 24; shift += 8) {
        tint |= (0xff - (0xff - (color >> shift & 0xff)) * 2 / 5) << shift;
    }
    return tint;
}

std::u16string GetTag(int player) { return hud::GetText("COOP_TAG", {hud::ToText(player + 1)}); }
std::u16string GetPartnerText(s32 id) {
    const std::u16string name = hud::GetGameText(id == pouch::PARTY_YOSHI ? pouch::g_PouchData->getYoshiName() : pouch::g_PouchData->getPartyName(id));
    return name.empty() && id == pouch::PARTY_YOSHI ? u"Yoshi" : name;  // (he has none before the player gives him one)
}

/** Whom a player plays. */
std::u16string GetWho(int player) {
    if (player == 0) {
        const u8 side = pouch::g_PouchData->side;
        return side == pouch::SIDE_PEACH ? Tr("Peach") : side == pouch::SIDE_KOOPA ? Tr("Bowser") : portPlayAsText() != PORT_PLAY_AS_MARIO ? Tr(portPlayAsName()) : hud::GetText("BROTHERS_MARIO");
    }
    if (!IsPlaying(player)) {
        return Tr("Open");
    }
    if (const char* const name = GetInterludeName(player)) {
        return Tr(name);
    }
    if (IsLuigi(player)) {
        return hud::GetText("BROTHERS_LUIGI");
    }
    if (const s32 guest = GetGuest(player); guest != 0) {
        const s32 partner = guest - wld::fld::party::EXPARTY_CHRISTINE + 1;  // one of the later partners, before joining
        return partner > 0                                     ? GetPartnerText(partner)
               : guest == wld::fld::party::EXPARTY_FRANKLI ? Tr("Frankly")
               : guest == wld::fld::party::EXPARTY_EGG     ? Tr("Egg")
                                                               : Tr("Guest");
    }
    const s32 id = GetPlayedPartner(player);
    return id != 0 ? GetPartnerText(id) : std::u16string();
}

void DrawFace(hud::Canvas& canvas, f32 x, f32 y, f32 size, s32 partner, bool isDim = false) {
    char name[48];
    snprintf(name, sizeof(name), partner == 0 ? "cmn/Unit_Status/Icon_Hp.%d" : "cmn/Unit_Status/Icon_Hp.%02d", static_cast<int>(partner));
    canvas.picture(x, y, size, size, name, isDim ? 0x606060c0u : hud::WHITE);
}

/** The four stand side by side in the order of the players. */
f32 GetCardMiddle(int player) { return 960.0f + (static_cast<f32>(player) - 1.5f) * CARD_STEP; }

const f32 BAR_WIDTH = 452.0f, BAR_HEIGHT = 56.0f, BAR_TOP = 1014.0f;
const int BAR_FADE = 12;

/** A player's bar along the bottom of the picture: their number and `text`, or face and name without one. */
void DrawBar(hud::Canvas& canvas, int player, const std::u16string& text, f32 shown = 1.0f, bool isTaken = true) {
    const f32 left = GetCardMiddle(player) - BAR_WIDTH * 0.5f;
    const u32 alpha = static_cast<u32>(shown * (isTaken ? 255.0f : 110.0f));
    canvas.window(left, BAR_TOP, BAR_WIDTH, BAR_HEIGHT, ((isTaken ? GetTint(player) : hud::WHITE) & ~0xffu) | alpha);
    hud::TextStyle style = GetStyle(30.0f, hud::ALIGN_LEFT, 60.0f, GetTag(player));
    style.color = (style.color & ~0xffu) | static_cast<u32>(shown * (isTaken ? 255.0f : 170.0f));
    canvas.text(left + 20.0f, BAR_TOP + 9.0f, GetTag(player), style);
    const s32 id = GetPlayedPartner(player);
    const bool hasFace = isTaken && text.empty() && pouch::g_PouchData->side == pouch::SIDE_MARIO && ((player == 0 && portPlayAsText() <= PORT_PLAY_AS_LUIGI) || IsLuigi(player) || id != 0);
    if (hasFace) {
        const bool isLuigi = IsLuigi(player) || (player == 0 && portPlayAsText() == PORT_PLAY_AS_LUIGI);
        if (!isLuigi || !DrawLuigiHead(canvas, left + 76.0f, BAR_TOP + 2.0f, 52.0f)) {
            DrawFace(canvas, left + 76.0f, BAR_TOP + 2.0f, 52.0f, player == 0 ? 0 : id);
        }
    }
    const std::u16string words = text.empty() ? GetWho(player) : text;
    const f32 start = hasFace ? 138.0f : 82.0f;
    hud::TextStyle line = GetStyle(30.0f, hud::ALIGN_LEFT, BAR_WIDTH - start - 20.0f, words);
    line.color = (line.color & ~0xffu) | static_cast<u32>(shown * (isTaken ? 255.0f : 170.0f));
    canvas.text(left + start, BAR_TOP + 9.0f, words, line);
}

/** Whether a controller waits for its holder to join. */
bool HasPadToJoin() {
    if (!IsJoiningOn()) {
        return false;
    }
    for (int pad = 0; pad < input::PAD_COUNT; pad++) {
        bool isTaken = pad == input::GetMainPad() || (input::GetStandIn() >= 0 && pad == input::GetHostPad());
        for (int player = 1; player < PLAYER_COUNT; player++) {
            isTaken = isTaken || GetPlayerController(player) == pad;
        }
        if (!isTaken && input::GetPad(pad).connected) {
            return true;
        }
    }
    return false;
}

/** What a player's bar says for a moment instead of who they are. */
std::u16string GetBarText(int player) {
    if (const int seconds = GetKeptSeconds(player); seconds > 0) {
        char text[128];
        snprintf(text, sizeof(text), portTr("Seat kept for %d s"), seconds);
        return features::ToWide(text);
    }
    const Desk& desk = GetDesk(player);
    if (desk.asker != 0) {
        char text[128];
        snprintf(text, sizeof(text), portTr("Swap with %s?"), (std::to_string(desk.asker + 1) + "P").c_str());
        return features::ToWide(text) + u"  {A} " + Tr("Yes") + u"  {B} " + Tr("No");
    }
    return desk.note > 0 ? Tr("1P has the menu") : desk.welcome > 0 ? u"{START} " + Tr("Menu") : std::u16string();
}

/** (portTr puts a letter of the settings' own font for the button, which this layer doesn't have.) */
std::u16string GetJoinText() {
    std::u16string text = Tr("{PADSTART} to join");
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] >= 0xe000 && text[i] < 0xf900) {
            return text.replace(i, 1, u"{START}");
        }
    }
    if (const size_t at = text.find(u"{PADSTART}"); at != std::u16string::npos) {
        text.replace(at, 10, u"{START}");
    }
    return text;
}

const f32 BAR_REACH = 70.0f;  // from the bottom of the picture

/** The four bars in a calm moment on the field, when more than one plays or somebody could join. */
void DrawBars(hud::Canvas& canvas, bool isCalm) {
    static int s_Shown = 0;
    const bool isUp = isCalm && (GetPlayerCount() > 1 || HasPadToJoin());
    s_Shown = std::clamp(s_Shown + (isUp ? 1 : -1), 0, isCalm ? BAR_FADE : 0);
    for (int player = 0; player < PLAYER_COUNT; player++) {
        const bool isTaken = IsPlaying(player) || GetKeptSeconds(player) > 0;
        const std::u16string text = isTaken ? GetBarText(player) : GetJoinText();
        if (s_Shown > 0 && (isTaken || (IsJoiningOn() && split::GetKind() != split::KIND_HALVES))) {
            DrawBar(canvas, player, text, static_cast<f32>(s_Shown) / BAR_FADE, isTaken);
        } else if (GetDesk(player).note > 0) {
            DrawBar(canvas, player, text);  // (over player 1's menu)
        }
    }
    if (isUp && s_Shown == BAR_FADE) {
        // A click on somebody's bar is their Start.
        const input::Mouse mouse = input::TakeMouse();
        const f32 x = (mouse.x + 1.0f) * 0.5f * hud::WIDTH, y = (1.0f - mouse.y) * 0.5f * hud::HEIGHT;
        const int player = std::clamp(static_cast<int>(x / (hud::WIDTH / PLAYER_COUNT)), 0, PLAYER_COUNT - 1);
        if (mouse.isOverPicture && mouse.clicks[input::Mouse_Left] > 0 && y > hud::HEIGHT - BAR_REACH && IsPlaying(player)) {
            if (GetDesk(player).page != PAGE_NONE) {
                Close(player);
            } else {
                SetPage(player, PAGE_HOME);
                game_ui::Play(game_ui::SOUND_OPEN);
            }
        }
    }
}

struct Line {
    std::u16string text, value;
};

void DrawCard(hud::Canvas& canvas, int player) {
    const Desk& desk = GetDesk(player);
    const f32 left = GetCardMiddle(player) - CARD_WIDTH * 0.5f;
    std::u16string title = GetTag(player) + u"  " + GetWho(player);
    std::vector<Line> lines;
    bool hasCursor = true;
    const std::vector<s32> strip = GetStrip(player);
    switch (desk.page) {
    case PAGE_HOME:
        for (const Entry& entry : GetHome(player)) {
            lines.push_back({Tr(entry.name), {}});
        }
        break;
    case PAGE_CHARACTER:
        title = Tr("Character");
        lines.resize(3);
        hasCursor = false;
        break;
    case PAGE_SEATS:
        title = Tr("Who's who");
        for (int seat = 0; seat < PLAYER_COUNT; seat++) {
            lines.push_back({GetTag(seat) + u"  " + GetWho(seat), {}});
        }
        break;
    case PAGE_EMOTES:
        title = Tr("Emotes");
        for (int emote = 0; emote < EMOTE_COUNT; emote++) {
            lines.push_back({GetEmoteName(emote), {}});
        }
        break;
    case PAGE_CONTROLS:
        title = Tr("Controls");
        hasCursor = false;
        lines = {{u"{STICK} " + Tr("Walk around"), {}}, {u"{A} " + Tr("Jump"), {}}, {u"{B} " + Tr(IsLuigi(player) || player == 0 ? "Hammer" : "Talk"), {}}};
        if (!IsLuigi(player)) {
            lines.push_back({u"{X} " + Tr("Ability"), {}});
            lines.push_back({u"{L} {R} " + Tr("Partner"), {}});
        }
        lines.push_back({(player == 0 ? u"L3 " : u"{Z} ") + Tr("Emote"), {}});
        if (portPingsOn() != 0 && player != 0) {
            lines.push_back({u"{MINUS} " + Tr("Ping"), {}});
        }
        if (player != 0 && !HasKeyboard(player)) {
            lines.push_back({Tr("Bindings"), u"{A}"});
        }
        if (player != 0) {
            lines.push_back({u"{START} {MINUS} " + Tr("Leave"), u"1.5 s"});  // (both held: LEAVE_FRAMES of players.cpp)
        }
        break;
    case PAGE_SCREEN:
        title = Tr("Your screen");
        for (const auto& option : SCREEN_OPTIONS) {
            const int* const value = portSettingsFind(option.key);
            lines.push_back({Tr(option.label), value == nullptr ? std::u16string(u"-") : option.most == 1 ? Tr(*value != 0 ? "On" : "Off") : hud::ToText(*value) + u"%"});
        }
        break;
    case PAGE_BUTTONS: {
        title = Tr("Bindings");
        for (int i = 0; i < OWN_BUTTON_COUNT; i++) {
            const int place = GetPlayerButton(player, OWN_BUTTONS[i].button);
            lines.push_back({ToWide(OWN_BUTTONS[i].text), desk.asked == i ? std::u16string(u"?") : place >= 0 ? ToWide(PLACE_NAMES[place]) : Tr("None")});
        }
        const Half half = GetPlayerHalf(player);
        lines.push_back({Tr("Swap sticks"), Tr(IsPlayerSwapped(player) ? "On" : "Off")});
        lines.push_back({Tr("One-handed"), Tr(half == HALF_LEFT ? "Left" : half == HALF_RIGHT ? "Right" : "Off")});
        lines.push_back({Tr("Reset"), {}});
        break;
    }
    default:
        title = Tr("Your badges");
        lines.push_back({Tr("Badge set"), GetBadgeSetName(player)});
        for (const OwnBadge& badge : GetOwnBadges(player)) {
            lines.push_back({badge.name, u"x" + hud::ToText(badge.worn)});
        }
        lines.push_back({u"BP " + hud::ToText(GetFreeOwnBp(player)), {}});
        break;
    }
    if (desk.page == PAGE_SEATS && desk.cursor != player && (IsPlaying(desk.cursor) || player != 0)) {
        lines[desk.cursor].value = u"{A}";
    }
    // As many rows as there is room for, with the cursor among them.
    const int most = 9, count = static_cast<int>(lines.size());
    const int first = hasCursor ? std::clamp(desk.cursor - most / 2, 0, std::max(count - most, 0)) : 0;
    const int shown = std::min(count, most);
    const f32 height = HEAD + ROW * static_cast<f32>(shown + !desk.answer.empty()) + EDGE;
    const f32 top = CARD_BOTTOM - height;
    canvas.window(left, top, CARD_WIDTH, height, GetTint(player));
    Print(canvas, left + CARD_WIDTH * 0.5f, top + 18.0f, CARD_WIDTH - 2.0f * EDGE, title, hud::ALIGN_CENTER);
    f32 y = top + HEAD;
    if (desk.page == PAGE_CHARACTER) {
        const f32 step = 84.0f, middle = left + CARD_WIDTH * 0.5f;
        for (int i = 0; i < static_cast<int>(strip.size()); i++) {
            const f32 x = middle + static_cast<f32>(i - desk.cursor) * step;
            const f32 size = i == desk.cursor ? 110.0f : 76.0f;
            if (fabsf(x - middle) + size * 0.5f < CARD_WIDTH * 0.5f - 8.0f) {
                DrawFace(canvas, x - size * 0.5f, y + 58.0f - size * 0.5f, size, strip[i], !IsPartnerFree(player, strip[i]) && strip[i] != GetPlayedPartner(player));
            }
        }
        if (desk.cursor < static_cast<int>(strip.size())) {
            Print(canvas, middle, y + ROW * 2.0f + 8.0f, CARD_WIDTH - 2.0f * EDGE, GetPartnerText(strip[desk.cursor]), hud::ALIGN_CENTER);
        }
        return;
    }
    for (int i = first; i < first + shown; i++, y += ROW) {
        if (hasCursor && i == desk.cursor && !(desk.page == PAGE_BADGES && i == count - 1)) {
            canvas.window(left + EDGE * 0.5f, y - 4.0f, CARD_WIDTH - EDGE, ROW, hud::WHITE);
        }
        const f32 room = lines[i].value.size() > 5 ? 190.0f : 70.0f;
        Print(canvas, left + EDGE + 10.0f, y + 4.0f, CARD_WIDTH - 2.0f * EDGE - 20.0f - room, lines[i].text);
        Print(canvas, left + CARD_WIDTH - EDGE - 10.0f, y + 4.0f, room, lines[i].value, hud::ALIGN_RIGHT);
    }
    if (!desk.answer.empty()) {
        Print(canvas, left + CARD_WIDTH * 0.5f, y + 4.0f, CARD_WIDTH - 2.0f * EDGE, desk.answer, hud::ALIGN_CENTER);
    }
}

void DrawWheel(hud::Canvas& canvas, int player) {
    f32 head[3];
    hud::Point place;
    if (!GetHead(player, head) || !hud::Project(math::Vec3(head[0], head[1] - 1.5f, head[2]), &place)) {
        return;
    }
    place.x = std::clamp(place.x, WHEEL_WIDTH + 110.0f, hud::WIDTH - WHEEL_WIDTH - 110.0f);
    place.y = std::clamp(place.y, WHEEL_HEIGHT + 60.0f, hud::HEIGHT - WHEEL_HEIGHT - 60.0f);
    for (int emote = 0; emote < EMOTE_COUNT; emote++) {
        const f32 angle = 2.0f * static_cast<f32>(M_PI) * static_cast<f32>(emote) / EMOTE_COUNT;
        const f32 x = place.x + sinf(angle) * WHEEL_WIDTH, y = place.y - cosf(angle) * WHEEL_HEIGHT;
        const bool isChosen = emote == GetDesk(player).emote;
        const f32 width = isChosen ? 200.0f : 176.0f, height = isChosen ? 62.0f : 54.0f;
        canvas.window(x - width * 0.5f, y - height * 0.5f, width, height, isChosen ? GetTint(player) : hud::WHITE);
        Print(canvas, x, y - 19.0f, width - 30.0f, GetEmoteName(emote), hud::ALIGN_CENTER);
    }
}

void DrawPing(hud::Canvas& canvas, int player) {
    Desk& desk = GetDesk(player);
    hud::Point point;
    const u32 color = GetPlayerColor(player) | 0xff;
    if (desk.isAiming && hud::Project(GetAim(player), &point)) {
        online::DrawArrow(canvas, point.x, point.y, (color & ~0xffu) | 0xa0);
    }
    if (desk.pingFrames <= 0.0f) {
        return;
    }
    math::Vec3 at = desk.ping;
    if (const wld::fld::npc::Npc* foe = FindFoe(desk.foe)) {
        at = foe->m_Position + math::Vec3(0.0f, foe->m_HitHeight, 0.0f);
    }
    if (hud::Project(at, &point)) {
        point.x = std::clamp(point.x, 40.0f, hud::WIDTH - 40.0f);
        point.y = std::clamp(point.y, 130.0f, hud::HEIGHT - 20.0f);
        const f32 hop = fabsf(sinf((PING_FRAMES - desk.pingFrames) / 60.0f * 5.0f)) * 18.0f;
        online::DrawArrow(canvas, point.x, point.y - hop, color);
        hud::TextStyle style = {.size = 24.0f, .align = hud::ALIGN_CENTER, .outline = hud::INK};
        canvas.text(point.x, point.y - hop - 112.0f, GetTag(player), style);
    }
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    static std::string s_Map;
    const bool isShown = hud::IsInGame() && !hud::IsInBattle() && !paper_cut::IsPageOpen() && GetMario() != nullptr && wld::fld::npc::g_Manager != nullptr;
    const std::string map = isShown ? online::GetMapName() : s_Map;
    for (int player = 0; player < PLAYER_COUNT; player++) {
        Desk& desk = GetDesk(player);
        desk.note -= desk.note > 0;
        desk.pingFrames = map == s_Map && isShown ? std::max(desk.pingFrames - 1.0f, 0.0f) : 0.0f;
        desk.welcome -= desk.welcome > 0;
        if (!isShown || !IsPlaying(player)) {
            continue;
        }
        if (hud::IsFieldFree()) {
            DrawPing(canvas, player);  // (not over a curtain)
        }
        if (desk.page != PAGE_NONE) {
            DrawCard(canvas, player);
        } else if (desk.wheel > WHEEL_FRAMES) {
            DrawWheel(canvas, player);
        }
    }
    DrawBars(canvas, isShown && hud::IsFieldFree());
    s_Map = map;
});

/** Says who has joined or left (Paper Cut's second_player_pc.c). */
hud::Updater s_News([] {
    static bool s_WasThere[PLAYER_COUNT] = {}, s_IsHinted = false, s_AreMovesTold = false;
    if (!hud::IsInGame() || hud::IsInBattle() || !hud::IsFieldFree()) {
        return;
    }
    if (!s_IsHinted && HasPadToJoin()) {
        s_IsHinted = true;
        portCoopNotice("Another controller: press {PADSTART} on it to join.");
    }
    const bool hasLuigi = brothers::IsOn();
    for (int player = 1; player < PLAYER_COUNT; player++) {
        const bool isThere = IsPlaying(player) || GetKeptSeconds(player) > 0;
        if (isThere == s_WasThere[player]) {
            continue;
        }
        s_WasThere[player] = isThere;
        if (!isThere) {
            portCoopNotice(player == 1 ? (hasLuigi && pouch::g_PouchData->side == pouch::SIDE_MARIO ? "Player 2 left: Luigi follows Mario." : "Player 2 left: the partner follows Mario.")
                                       : player == 2 ? "Player 3 left." : "Player 4 left.");
        } else if (player == 1 && pouch::g_PouchData->side != pouch::SIDE_MARIO) {
            portCoopNotice(pouch::g_PouchData->side == pouch::SIDE_PEACH ? "Player 2 joined: their stick walks a hologram Peach."
                                                                        : "Player 2 joined: their stick walks one of Bowser's minions.");
        } else if (player >= 2 && brothers::IsPartner() && pouch::g_PouchData->side == pouch::SIDE_MARIO) {
            // Luigi has the partner's place: nobody plays Mario's partner.
            portCoopNotice(player == 2 ? "Player 3 joined: their stick walks a companion ({L} or {R}: another)."
                                       : "Player 4 joined: their stick walks a companion ({L} or {R}: another).");
        } else if (player >= 2 && !s_AreMovesTold && pouch::g_PouchData->side == pouch::SIDE_MARIO) {
            s_AreMovesTold = true;
            portCoopNotice(hasLuigi ? "Player 3 plays the partner, in the field and in battle. Player 4: {B} on an enemy strikes first, Goombella's {X} tattles."
                                    : "Players 3 and 4: {B} on an enemy strikes first, Goombella's {X} tattles, and in battle the partner's turns come round to you.");
        } else if (!HasPadToJoin()) {
            portCoopNotice("");  // (the word about another controller, if it is still up: its holder has joined)
        }
    }
});

}  // namespace

u32 GetRawHold(int player) { return GetDesk(player).raw; }

void WelcomePlayer(int player) {
    GetDesk(player) = Desk();
    GetDesk(player).swallow = ~0u;  // the Plus with which they joined opens nothing
    GetDesk(player).welcome = WELCOME_FRAMES;
}

void TakeMarioPad(hid::Manager* input) {
    /** What the game has read, to be changed like the others' controllers. */
    class MarioPad : public hid::BasePad {
        void read(u32*, f32 (*)[4]) override {}
    };
    static MarioPad s_Pad;
    Desk& desk = GetDesk(0);
    s_Pad.m_Hold = input->m_PadHold;
    s_Pad.m_Trigger = input->m_PadTrigger;
    s_Pad.m_Release = input->m_PadRelease;
    s_Pad.m_Repeat[0] = input->m_PadRepeat;
    memcpy(s_Pad.m_Sticks, &input->m_Sticks, sizeof(input->m_Sticks));
    desk.raw = s_Pad.m_Hold;
    const u32 kept = desk.swallow;
    desk.swallow &= desk.raw;
    Clear(&s_Pad, kept);
    Take(0, &s_Pad);
    input->m_PadHold = s_Pad.m_Hold;
    input->m_PadTrigger = s_Pad.m_Trigger;
    input->m_PadRelease = s_Pad.m_Release;
    input->m_PadRepeat = s_Pad.m_Repeat[0];
    memcpy(&input->m_Sticks, s_Pad.m_Sticks, sizeof(input->m_Sticks));
}

void ReadPad(int player, hid::BasePad* pad) {
    Desk& desk = GetDesk(player);
    pad->m_Hold = desk.raw;  // so that a press is one, also after it was kept from the game
    pad->update();
    desk.raw = pad->m_Hold;
    const u32 kept = desk.swallow;
    desk.swallow &= desk.raw;
    Clear(pad, kept);
    Take(player, pad);
}

}  // namespace coop
}  // namespace pce
