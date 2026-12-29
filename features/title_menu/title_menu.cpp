// Paper Cut's menu on the title screen: Play, Modes, Multiplayer and Settings, on the game's own buttons under its logo.
// Multiplayer and Settings open the Start menu's Settings over the title, Modes a list of them. A mode chosen there plays with a game of its own in
// memory and ends on the title again; so does a friend's room that was joined without a file.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../battle_kit/battle_kit.h"
#include "../game_ui/game_ui.h"

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../hud/hud.h"
#include "../online/online.h"
#include "../hud/keys.h"
#include "../paper_cut/comfort_setting.h"
#include "../paper_cut/text_tags.h"
#include "title_menu.h"
#include "../shared/shared.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "../game_ui/sheets.h"
#include "../paper_cut/settings_tab.h"
#include "../pause_tabs/own_options.h"
#include "fade/fade.h"
#include "pce/mouse.h"
#include "pce/touch.h"
#include "port/labs.h"
#include "port/speech.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "scene/manager.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/data/unit_data.h"
#include "wld/res/res.h"

extern "C" int portSettingsIsOpen(void);     // port/settings_ui.h
extern "C" void portSettingsToggle(void);  // port/settings_ui.h

namespace pce {
namespace title_menu {
namespace {

using features::GetText;

enum State {
    STATE_NONE,
    STATE_OPEN,     // the 4-button bottom band is shown over the title
    STATE_PAGES,    // Modes / Multiplayer / Settings overlay is open over the title
    STATE_CHOSEN,   // Play -> C_Load, or Mode -> temporary file
    STATE_WAITING,  // the game for the mode is loaded, waiting for RequestMode
    STATE_MODE,     // mode is active
    STATE_GUEST,    // in a friend's room, with no file of one's own
    STATE_OVER,     // mode ended, returning to title
};

enum Button { BTN_PLAY = 0, BTN_MODES = 1, BTN_ONLINE = 2, BTN_SETTINGS = 3, BTN_COUNT = 4 };

struct ButtonDef {
    const char* label;
    const char* note;
    const char* picture;  // of the icons' file: their names ("ICON_ID_...") are only known with a world
};

const ButtonDef kButtons[BTN_COUNT] = {
    {"TITLE_MENU_PLAY", "TITLE_MENU_NOTE_PLAY", "icon/icon/paper"},
    {"TITLE_MENU_MODES", "TITLE_MENU_NOTE_MODES", "icon/icon/chanp"},
    {"TITLE_MENU_ONLINE", "TITLE_MENU_NOTE_ONLINE", "icon/icon/Fullbody_KURS"},
    {"TITLE_MENU_SETTINGS", "TITLE_MENU_NOTE_SETTINGS", "icon/icon/haguruma"},
};

/** The game's layouts; never destroyed, as the game's managers may be gone first. */
struct Look {
    game_ui::Layouts layouts;
    game_ui::Button buttons[BTN_COUNT] = {game_ui::Button(game_ui::KEY), game_ui::Button(game_ui::KEY), game_ui::Button(game_ui::KEY),
                                          game_ui::Button(game_ui::KEY)};
    game_ui::Hand hand;
    game_ui::Plate keys{game_ui::PLATE_KEYS};
};
Look& GetLook() {
    static Look* const s_Look = new Look;
    return *s_Look;
}
const f32 BUTTON_SCALE = 0.6f, BUTTON_STEP = 430.0f, BUTTON_Y = -330.0f, NOTE_Y = -455.0f;

bool s_IsGuest = false;      // a friend's room was joined on the title, without a file
bool s_WasInRoom = false;    // as the menu opened, or as the last file was left
bool s_IsOwed = false;       // a friend's room was joined on the file select: the title is to go on into it by itself
bool s_WasLinked = false;    // somebody was in the player's room as the mode was chosen
bool s_AsksOnline = false;   // the launcher wants the Multiplayer page
bool s_AsksModes = false;    // a mode begun here is over: its page again
const int REFUSED_FRAMES = 240, OVER_FRAMES = 60, HIDDEN_FRAMES = 180, LONGEST_FRAMES = 900;  // (30 a second)
int s_WaitedFrames = 0;      // in the room of a mode that has not begun
int s_FreeFrames = 0;        // that Mario could walk while the mode was awaited
bool s_IsRefused = false;    // it never came
bool s_AsksPress = false;    // B: the title waits for a button again

State s_State = STATE_NONE;
int s_Cursor = BTN_PLAY;
std::string s_Mode;
std::function<const char*()> s_Start;  // of a row of the Modes page, to be called in the field
bool s_IsModesPage = false;
const char* const FROM_PAGE = "a row of the Modes page";  // as s_Mode
keys::Presses s_Presses;
u32 s_Held = 0;
int s_HeldFor = 0;
bool s_HasBegun = false;
const char MAP[] = "gor_01";
const paper_cut::Setting s_IsOn("title_menu");

void PlaySe(const char* name) {
    snd::se::Play("", name, snd::Fade(0.0f), 0.0f, 1.0f);
}

/** Modes can be left out of the row (Settings, Experiments). */
bool IsShown(int button) { return button != BTN_MODES || portLabOn("title_modes") != 0; }
int GetNext(int button, int dir) {
    do {
        button = (button + BTN_COUNT + dir) % BTN_COUNT;
    } while (!IsShown(button));
    return button;
}
/** The button's middle: those that are shown stand side by side round the picture's. */
f32 GetX(int button) {
    int before = 0, count = 0;
    for (int i = 0; i < BTN_COUNT; i++) {
        before += i < button && IsShown(i) ? 1 : 0;
        count += IsShown(i) ? 1 : 0;
    }
    return (static_cast<f32>(before) - static_cast<f32>(count - 1) * 0.5f) * BUTTON_STEP;
}

void ChoosePlay() {
    PlaySe("SE_SYS_Menu_Decide");
    s_Mode.clear();
    s_State = STATE_CHOSEN;
}

void Activate(int button) {
    s_Cursor = std::clamp(button, 0, static_cast<int>(BTN_COUNT) - 1);
    switch (s_Cursor) {
    case BTN_PLAY:
        ChoosePlay();
        break;
    case BTN_MODES:
        PlaySe("SE_SYS_Menu_Decide");
        s_State = STATE_PAGES;
        s_IsModesPage = true;
        pce_OpenPaperCutSettings("Modes", nullptr);
        break;
    case BTN_ONLINE:
        PlaySe("SE_SYS_Menu_Decide");
        s_State = STATE_PAGES;
        pce_OpenPaperCutSettings("Multiplayer", nullptr);
        break;
    case BTN_SETTINGS:
        PlaySe("SE_SYS_Menu_Decide");
        s_State = STATE_PAGES;
        pce_OpenPaperCutSettings(nullptr, nullptr);
        break;
    }
}

void MakeGame() {
    pouch::PouchData* pouch = pouch::g_PouchData;
    if (pouch == nullptr || save::g_Manager == nullptr || save::g_Manager->m_Pouch == nullptr) {
        return;
    }
    pouch->initGame("GAMESTART", false);
    if (s_IsGuest) {
        // Only until the host's adventure is there: a file as one that begins in Rogueport.
        strcpy(pouch->gswEvent, "STG0_07");
        pouch->party[pouch::PARTY_CHRISTINE].joined = true;
        pouch->followingParty = pouch::PARTY_CHRISTINE;
        pouch->revisePartyParam();
        pouch->party[pouch::PARTY_CHRISTINE].hp = pouch->party[pouch::PARTY_CHRISTINE].maxHp;
        pouch->newGame = false;
        pouch->mapName = MAP;
        pouch->beroName = "";
        pouch->startMode = pouch::START_LOAD_GAME;
        save::g_Manager->m_Pouch->m_Slot = save::data::Pouch::SLOT_TEMP;
        return;
    }
    // The story over, so that no scene plays in Rogueport, and Mario as in the modes' "Mid-game": a fair fight with "As you are". The
    // folding moves as every file has them by then, for the rooms of the modes.
    strcpy(pouch->gswEvent, "STG9_END");
    kit::Wear(kit::GetLoadout(false));
    for (const char* const move : {"ITEM_KEY_PLANE", "ITEM_KEY_SLIT", "ITEM_KEY_ROLL", "ITEM_KEY_SHIP"}) {
        pouch->getItem(move);
    }
    pouch->reviseMarioParam();
    pouch->revisePartyParam();
    pouch->hp = pouch->maxHp;
    pouch->fp = pouch->maxFp;
    for (pouch::PouchParty& party : pouch->party) {
        party.hp = party.maxHp;
    }
    pouch->newGame = false;
    pouch->mapName = MAP;
    pouch->beroName = "";
    pouch->startMode = pouch::START_LOAD_GAME;
    save::g_Manager->m_Pouch->m_Slot = save::data::Pouch::SLOT_TEMP;
}

/** The whole Tattle Log is lent, too: the card duels take their decks from it. */
void LendTattles() {
    const wld::res::ResElf* const data = wld::btl::data::g_EnemyDataRes.getAs<wld::res::ResElf>();
    if (data == nullptr || data->m_File == nullptr) {
        return;
    }
    const auto* const enemies = static_cast<const ui::hud::MonosiriData*>(data->getSymbol("wld::btl::data::s_Data"));
    const auto* const count = static_cast<const s32*>(data->getSymbol("wld::btl::data::s_DataNum"));
    for (s32 i = 0; enemies != nullptr && count != nullptr && i < *count; i++) {
        if (enemies[i].logText != nullptr && enemies[i].kind != nullptr) {
            ui::hud::SetMonosiriFlag(enemies[i].kind);
        }
    }
}

/** One of the game's own pages or the full settings page lies over the title. */
bool HasPage() { return shared::IsPageOpen() || portSettingsIsOpen() != 0; }

bool IsBeforeGame() {
    const scene::Manager* manager = scene::g_Manager;
    const char* name = manager != nullptr && manager->m_CurrentEntry != nullptr ? *reinterpret_cast<const char* const*>(manager->m_CurrentEntry) : "";
    return strcmp(name, "B_Title") == 0 || strcmp(name, "C_Load") == 0;
}

void Control(input::PlayerState& pad) {
    if (s_State != STATE_OPEN) {
        return;
    }
    u32 buttons = pad.buttons;
    const int stickLimit = input::STICK_MAX / 2;
    buttons |= pad.leftX > stickLimit ? input::Button_Right : pad.leftX < -stickLimit ? input::Button_Left : 0;
    u32 pressed = s_Presses.update(buttons);
    const u32 dir = buttons & (input::Button_Left | input::Button_Right);
    s_HeldFor = dir != 0 && dir == s_Held ? s_HeldFor + 1 : 0;
    s_Held = dir;
    if (s_HeldFor >= 14 && (s_HeldFor - 14) % 5 == 0) {
        pressed |= dir;
    }
    // The press that closes a page comes here only when it is closed: nothing counts until everything was let go for a moment.
    const int LET_GO_FRAMES = 4;
    static int s_LeftFrames = 0;
    const bool hasPage = HasPage();
    if (hasPage || s_LeftFrames > 0) {
        s_LeftFrames = hasPage || buttons != 0 ? LET_GO_FRAMES : s_LeftFrames - 1;
        if (!hasPage) {
            keys::KeepAll(pad);
        }
        return;
    }
    keys::KeepAll(pad);
    if ((pressed & input::Button_Left) != 0) {
        s_Cursor = GetNext(s_Cursor, -1);
        PlaySe("SE_SYS_Menu_Cursor");
    } else if ((pressed & input::Button_Right) != 0) {
        s_Cursor = GetNext(s_Cursor, 1);
        PlaySe("SE_SYS_Menu_Cursor");
    } else if ((pressed & (input::Button_A | input::Button_Plus)) != 0) {
        Activate(s_Cursor);
    } else if ((pressed & input::Button_B) != 0) {
        PlaySe("SE_SYS_Menu_Cancel");
        s_State = STATE_NONE;
        s_AsksPress = true;
    }
}

keys::Filter s_Filter([] { return s_State == STATE_OPEN; }, Control);

/** In a friend's room now, and not yet as the title menu opened. */
bool HasJoined() { return !s_WasInRoom && online::GetRoom().isInRoom() && !online::GetRoom().isHost(); }
/** With somebody else in it. */
bool IsLinked() { return online::GetRoom().isInRoom() && online::GetRoom().getPlayerCount() > 1; }

/** What can come between a mode that was chosen here and its way back to the title (Paper Cut's title_menu_aurora.c). True: it is settled. */
bool WatchTemporaryFile() {
    const bool isWaiting = s_State == STATE_WAITING || (s_State == STATE_MODE && !s_HasBegun);
    if ((!isWaiting && s_State != STATE_MODE) || !features::IsInGame()) {
        s_WaitedFrames = 0;
        return false;
    }
    if (save::g_Manager != nullptr && save::g_Manager->m_Pouch != nullptr &&
        save::g_Manager->m_Pouch->m_Slot != save::data::Pouch::SLOT_TEMP) {
        // A file of the player's own is played now (a saved moment, a save warp): nothing takes it to the title any more.
        fprintf(stderr, "[title menu] a file is played: the game for the mode is over\n");
        s_State = STATE_NONE;
        s_Start = nullptr;
        return true;
    }
    if (isWaiting && IsLinked() && !s_WasLinked) {
        // The room was linked meanwhile: what was chosen is let go and the place is shown, for the menu to go on from.
        fprintf(stderr, "[title menu] a room is linked: the mode is not begun\n");
        s_Start = nullptr;
        s_Mode = FROM_PAGE;
        s_State = STATE_MODE;
        s_HasBegun = true;
        s_FreeFrames = 0;
        return true;
    }
    const bool isAsking = HasPage() || game_ui::IsSheetOpen() || game_ui::IsListOpen();
    s_WaitedFrames = isWaiting && !isAsking ? s_WaitedFrames + 1 : 0;
    if (s_WaitedFrames > LONGEST_FRAMES) {
        // Thirty seconds and nothing under way: never a place that nobody comes out of.
        fprintf(stderr, "[title menu] the mode never came: back to the title\n");
        s_Start = nullptr;
        s_WaitedFrames = 0;
        s_IsRefused = true;
        s_State = STATE_OVER;
        return true;
    }
    return false;
}

void Update() {
    if (s_State == STATE_NONE && features::IsInGame()) {
        s_WasInRoom = online::GetRoom().isInRoom();  // (a room that was joined in a file is that file's)
        s_IsOwed = false;
    }
    if (WatchTemporaryFile()) {
        return;
    }
    if ((s_State == STATE_PAGES || s_State == STATE_OPEN) && HasJoined()) {
        // Mostly from the full page, which lies over the title with the game's own page closed already.
        if (portSettingsIsOpen() != 0) {
            portSettingsToggle();
        }
        pce_ClosePaperCutSettings();
        s_IsGuest = true;
        s_Mode.clear();
        s_State = STATE_CHOSEN;
        return;
    }
    if (s_State == STATE_OPEN) {
        if (HasPage()) {
            return;  // (the pointer is the page's)
        }
        const game_ui::Pointer pointer = game_ui::ReadPointer(100.0f);
        for (int i = 0; i < BTN_COUNT && (pointer.isPress || pointer.isHover); i++) {
            if (!IsShown(i) || !GetLook().buttons[i].getPlace().isHit(pointer.x, pointer.y)) {
                continue;
            }
            if (pointer.isPress) {
                Activate(i);
            } else if (s_Cursor != i) {
                s_Cursor = i;
                PlaySe("SE_SYS_Menu_Cursor");
            }
            break;
        }
        return;
    }

    if (s_State == STATE_GUEST) {
        // The room is left: the game that was only there for it is over.
        s_HasBegun = s_HasBegun || features::IsInGame();
        if (s_HasBegun && IsBeforeGame()) {
            s_State = STATE_NONE;
        } else if (s_HasBegun && !online::GetRoom().isInRoom() && features::IsFieldFree()) {
            s_State = STATE_OVER;
        }
        return;
    }

    if (s_State == STATE_PAGES) {
        if (!game_ui::IsSheetOpen() && !game_ui::IsListOpen()) {
            s_IsModesPage = false;
            // Returned from Modes / Multiplayer / Settings back to the title bar.
            s_State = STATE_OPEN;
            s_Presses = keys::Presses();
            input::ClearTouchPointers();
            input::TakeMouse();
        }
        return;
    }

    if (s_State == STATE_WAITING && features::IsInGame()) {
        if (s_Start != nullptr && !features::IsFieldFree()) {
            return;  // (a row asks for the field at once)
        }
        LendTattles();
        if (s_Start != nullptr) {
            const char* const said = s_Start();
            fprintf(stderr, "[title menu] the row says: %s\n", said != nullptr ? said : "nothing");
            s_Start = nullptr;
        } else {
            features::RequestMode(s_Mode);
        }
        s_State = STATE_MODE;
        s_HasBegun = false;
        s_FreeFrames = 0;
    } else if (s_State == STATE_MODE) {
        if (IsBeforeGame()) {
            s_State = STATE_NONE;
        } else if (features::IsModeOn() || hud::IsInBattle()) {
            s_HasBegun = true;
            s_FreeFrames = 0;
        } else if (s_HasBegun && IsLinked()) {
            // Friends are here: they aren't taken to the title. The Start menu leads there, or the end of the room.
            s_Mode = FROM_PAGE;
            s_FreeFrames = 0;
        } else if (s_HasBegun) {
            // (a mode of single battles is between two of them for a moment)
            s_FreeFrames = features::IsFieldFree() ? s_FreeFrames + 1 : 0;
            s_State = s_Mode != FROM_PAGE || s_FreeFrames > OVER_FRAMES ? STATE_OVER : STATE_MODE;
        } else {
            // A mode that has not begun a few seconds after Mario can walk won't: back to the list, which says so.
            s_FreeFrames = features::IsFieldFree() && !HasPage() ? s_FreeFrames + 1 : 0;
            s_IsRefused = s_FreeFrames > REFUSED_FRAMES;
            s_State = s_IsRefused ? STATE_OVER : STATE_MODE;
        }
    } else if (s_State == STATE_OVER) {
        if (IsBeforeGame()) {
            s_State = STATE_NONE;
            s_AsksModes = !s_Mode.empty();
        } else {
            shared::GoToTitle();
        }
    }
}

hud::Updater s_Updater(Update);

/** The buttons, in every frame while the title is up. */
void Show() {
    Look& look = GetLook();
    const bool isOpen = s_State == STATE_OPEN;
    if (game_ui::GetScene() == nullptr || (!isOpen && s_State != STATE_PAGES)) {
        if (!look.layouts.isEmpty()) {
            look.hand.hide();
            look.layouts.release();
        }
        return;
    }
    if (look.layouts.isEmpty()) {
        for (game_ui::Button& button : look.buttons) {
            button.load(&look.layouts);
        }
        look.hand.load(&look.layouts);
    }
    if (!look.layouts.isBuilt()) {
        return;
    }
    for (int i = 0; i < BTN_COUNT; i++) {
        game_ui::Button& button = look.buttons[i];
        if (isOpen && IsShown(i)) {
            button.set(GetText(kButtons[i].label), u"", GetX(i), BUTTON_Y, BUTTON_SCALE, BUTTON_SCALE + 0.15f,
                       i == s_Cursor, false);
        } else {
            button.hide();
        }
        button.draw();
    }
    f32 x, y;
    if (isOpen && look.buttons[s_Cursor].getHandPlace(&x, &y)) {
        look.hand.pointAt(x, y, 60.0f);
    } else if (!isOpen) {
        look.hand.hide();
    }
    look.hand.draw();
    if (isOpen) {
        look.keys.set(paper_cut::ToGameText((std::string("{A} ") + portTrGame("Choose") + "   {B} " + portTrGame("Back")).c_str()));
        portSpeechMenu(shared::ToUtf8(GetText(kButtons[s_Cursor].label) + u". " + GetText(kButtons[s_Cursor].note)).c_str());
    }
}

features::EachFrame s_Show(Show);

/**
 * The room that a game for a mode begins in is not to be seen before the mode is there. A page of it (who plays, a question)
 * lies over the room, so that is shown then; and it is shown in any case when nothing comes.
 */
bool IsRoomHidden() {
    static int s_Frames = 0;
    const bool isWaiting = s_State == STATE_WAITING || (s_State == STATE_MODE && !s_HasBegun);
    s_Frames = isWaiting && features::IsInGame() ? s_Frames + 1 : 0;
    return isWaiting && s_Frames < HIDDEN_FRAMES && !HasPage() && !game_ui::IsSheetOpen() && !game_ui::IsListOpen();
}

/** What the button does, on a slip of paper under them: the menus' help window isn't there before a file is loaded. */
hud::Painter s_Note([](hud::Canvas& canvas) {
    if (IsRoomHidden()) {
        canvas.box(-20.0f, -20.0f, 1960.0f, 1120.0f, 0.0f, 0x000000ff);
    }
    if (s_State == STATE_OPEN && !HasPage()) {
        for (int i = 0; i < BTN_COUNT; i++) {
            const game_ui::Place place = GetLook().buttons[i].getPlace();
            if (!IsShown(i) || place.width <= 0.0f) {
                continue;
            }
            // They look over the button's upper edge: what is painted here lies behind the game's layouts.
            const f32 size = i == s_Cursor ? 84.0f : 70.0f;
            canvas.icon(960.0f + place.x, 540.0f - place.y - place.height * 0.5f - size * 0.32f, size, kButtons[i].picture);
        }
        canvas.plate(960.0f, 540.0f - NOTE_Y - 20.0f, GetText(kButtons[s_Cursor].note), {.size = 32.0f, .color = hud::INK, .align = hud::ALIGN_CENTER}, hud::PAPER);
    }
});

}  // namespace

bool IsModesPageUp() { return s_IsModesPage && s_State == STATE_PAGES; }

bool KeepStart(const char* said, std::function<const char*()> start) {
    if (!IsModesPageUp() || said == nullptr || strcmp(said, "Start it in the field, with a file loaded.") != 0) {
        return false;
    }
    s_Start = std::move(start);
    s_Mode = FROM_PAGE;
    s_IsModesPage = false;
    s_State = STATE_CHOSEN;
    return true;
}

}  // namespace title_menu
}  // namespace pce

bool pce_RunTitleMenu() {
    using namespace pce;
    using namespace pce::title_menu;
    if (s_State == STATE_CHOSEN || !s_IsOn.IsOn()) {
        return false;
    }
    if (s_State != STATE_OPEN && s_State != STATE_PAGES) {
        s_State = STATE_OPEN;
        s_Mode.clear();
        s_Start = nullptr;
        s_IsModesPage = false;
        s_Cursor = BTN_PLAY;
        s_Presses = keys::Presses();
        input::ClearTouchPointers();
        input::TakeMouse();
        features::LoadTexts();
        PlaySe("SE_SYS_Menu_Open");
        s_IsGuest = false;
        s_WasInRoom = online::GetRoom().isInRoom();
        s_IsOwed = false;
        if (s_AsksOnline) {
            s_AsksOnline = false;
            Activate(BTN_ONLINE);
        } else if (s_AsksModes && IsShown(BTN_MODES)) {
            Activate(BTN_MODES);
            if (s_IsRefused) {
                game_ui::Notice(features::ToWide(portTrGame("It can't start now.")));
            }
        }
        s_IsRefused = false;
        s_AsksModes = false;
        return true;
    }
    return true;
}

/** B on the buttons, or a page that lay over the title is closed: the title is to wait for a button again. Asked once. */
bool pce_TitleWaitsAgain() {
    using namespace pce::title_menu;
    const bool isAsked = s_AsksPress;
    s_AsksPress = false;
    return isAsked;
}

/**
 * A page lies over the title: the press that was meant for the page must not begin the game under it, nor may the demo take the
 * page away. The title stays as it is until the page is closed, for its curtain would open again at every press.
 */
bool pce_IsTitleHeld() {
    using namespace pce::title_menu;
    const bool isHeld = s_State == STATE_NONE && HasPage();
    s_AsksPress = s_AsksPress || isHeld;
    return isHeld;
}

/** The file select, in each frame: a friend's room was joined there, so that the title is to be gone back to. */
bool pce_TitleTakesGuest() {
    using namespace pce::title_menu;
    if (s_State != STATE_NONE || HasPage() || pce::game_ui::IsSheetOpen() || pce::game_ui::IsListOpen() || !HasJoined()) {
        return false;
    }
    s_IsOwed = true;
    fprintf(stderr, "[title menu] joined on the file select: by the title into the room\n");
    return true;
}

/** The title, as it comes: it goes on into that room at once. */
bool pce_TitleGoesToRoom() {
    using namespace pce::title_menu;
    const bool isOwed = s_IsOwed && HasJoined();
    s_IsOwed = false;
    if (isOwed) {
        s_IsGuest = true;
        s_Mode.clear();
        s_Start = nullptr;
        s_State = STATE_CHOSEN;
    }
    return isOwed;
}

bool pce_StartFromTitle(scene::Manager* scenes) {
    using namespace pce::title_menu;
    const bool hasMode = s_State == STATE_CHOSEN && !s_Mode.empty();
    const bool isGuest = s_State == STATE_CHOSEN && s_IsGuest;
    s_State = isGuest ? STATE_GUEST : hasMode ? STATE_WAITING : STATE_NONE;
    s_HasBegun = false;
    s_WasLinked = IsLinked();
    if ((!hasMode && !isGuest) || scenes == nullptr || scenes->m_Params == nullptr || as::g_Manager == nullptr) {
        return false;
    }
    if (pouch::g_PouchData == nullptr || save::g_Manager == nullptr || save::g_Manager->m_Pouch == nullptr) {
        return false;
    }
    fprintf(stderr, "[title menu] a game for %s\n", isGuest ? "a friend's room" : s_Mode.c_str());
    MakeGame();
    as::g_Manager->stopScripts(false);
    // The title's curtain is a fade, which the list of files takes away. Nobody passes it here, and the curtain would hang before the
    // whole game: it goes, and the picture is dark until Rogueport's own fade.
    if (fade::g_Manager != nullptr) {
        for (s32 channel = fade::CH_System; channel < fade::CH_Max; channel++) {
            fade::g_Manager->clear(channel);
        }
        fade::g_Manager->run(fade::CH_Field, "black_out", 0, math::Vec3(0.0f, 0.0f, 0.0f));
    }
    scenes->m_Params->set("mapId", MAP);
    scenes->m_Params->set("linkId", "");
    scenes->m_NextLabel = "*マップチェンジへ";
    scenes->m_ChangeRequest = true;
    return true;
}

/** The launcher: the game opens on the title with the Multiplayer page up. */
extern "C" void portTitleOpenMultiplayer(void) { pce::title_menu::s_AsksOnline = true; }
