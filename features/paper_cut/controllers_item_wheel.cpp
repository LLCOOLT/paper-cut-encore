// Paper Cut's item wheel in this game (port/item_wheel.h): when it opens, what is in it, where the stick points, and the use
// of what was chosen. The ring is drawn by Paper Cut's own code (settings/features/item_wheel.cpp), and the rules here are
// those it has in the GameCube game: Z or the key of its own, held for a quarter of a second. (R, a way there until Mario can
// turn sideways, shows the status bar here and nothing else.)
//
// ZL (Paper Cut's Z) shows the hint in this game. So while the wheel could open, a press of it waits to see whether it is
// held: let go before the wheel opens, it is the hint's after all.
#include <math.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "bindings/bindings.h"
#include "controllers_item_wheel.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "list_window/list_window.h"
#include "paper_cut/settings_tab.h"
#include "pce/input.h"
#include "port/bindings.h"
#include "port/companion.h"
#include "port/item_wheel.h"
#include "port/labs.h"
#include "port/menu_tap.h"
#include "port/pou.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/settings_search.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "port/wheel_options.h"
#include "pouch/pouch.h"
#include "randomizer/places.h"
#include "shared/shared.h"
#include "ui/hud/items.h"
#include "ui/manager.h"
#include "wld/fld/item/data.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

extern "C" {
int portSettingsIsOpen(void);
}

namespace {

using namespace pce;

// ---------------------------------------------------------------------------------------------------------------------
// The items by number
// ---------------------------------------------------------------------------------------------------------------------

struct Pair {
    int number;
    const char* name;
};
struct StoryFlag {
    const char* event;
    const char* flag;
};
#include "import_saves/gamecube_tables.inc"

// Items that the GameCube game doesn't have get numbers of their own from here on, in the order they are met.
const int FIRST_OWN = 0x800;
std::vector<std::string>& GetOwnItems() {
    static std::vector<std::string> s_Items;
    return s_Items;
}

int GetNumber(const std::string& name) {
    for (const Pair& item : ITEMS) {
        if (name == item.name) {
            return item.number;
        }
    }
    std::vector<std::string>& own = GetOwnItems();
    size_t i = 0;
    while (i < own.size() && own[i] != name) {
        i++;
    }
    if (i == own.size()) {
        own.push_back(name);
    }
    return FIRST_OWN + static_cast<int>(i);
}

/** This game's item with the number, or null when it has none like it. */
const wld::fld::item::ItemData* GetItem(int number) {
    const std::vector<std::string>& own = GetOwnItems();
    if (number >= FIRST_OWN) {
        return static_cast<size_t>(number - FIRST_OWN) < own.size() ? wld::fld::item::GetData(own[number - FIRST_OWN].c_str()) : nullptr;
    }
    for (const Pair& item : ITEMS) {
        if (item.number == number) {
            return wld::fld::item::GetData(item.name);
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// What the wheel knows of the game
// ---------------------------------------------------------------------------------------------------------------------

const int HOLD_FRAMES = 8;        // a quarter of a second at the game's 30 frames
const int SAY_AGAIN = 60 * 30;    // the same refusal again only after a minute
const int DEAD_ZONE = 40 * input::STICK_MAX / 127;
const uint32_t OPENERS = input::Button_ZL;

/** A window of the features' or Paper Cut's own page has the controls. */
bool IsPageUp() { return features::IsPageOpen() || portSettingsIsOpen() != 0; }

/** Mario himself on the field, with no window of the game or of the features over it. */
wld::fld::player::Player* GetFreeMario() {
    return portMenuBackOpen() == 0 && !IsPageUp() ? list_window::GetFreePlayer() : nullptr;
}

/** One entry for each kind of item that can be used on the field, as the pause menu has them. */
int List(PortItemWheelEntry* out, int max) {
    int count = 0;
    for (int slot = 0; pouch::g_PouchData != nullptr && slot < pouch::HAVE_ITEM_COUNT; slot++) {
        const std::string& name = pouch::g_PouchData->haveItems[slot];
        const wld::fld::item::ItemData* data = wld::fld::item::GetData(name.c_str());
        if (data == nullptr || !data->statField || data->labelName == nullptr) {
            continue;
        }
        const int number = GetNumber(name);
        int i = 0;
        while (i < count && out[i].id != number) {
            i++;
        }
        if (i < count) {
            out[i].count++;
        } else if (count < max) {
            out[count++] = {number, slot, 1};
        }
    }
    return count;
}

/** The partner on the field with Mario (pouch::PARTY_*), or 0. */
int GetPartner() {
    const wld::fld::player::Player* mario = wld::fld::player::g_Manager != nullptr ? wld::fld::player::GetMario() : nullptr;
    const pouch::PouchData* pouch = pouch::g_PouchData;
    const int partner = mario != nullptr && mario->m_Party != nullptr && pouch != nullptr ? pouch->followingParty : 0;
    return partner > 0 && partner < pouch::PARTY_COUNT ? partner : 0;
}

/** Who gets it: Mario (0), unless his HP are full and those of the partner (1) aren't. */
int GetTarget(int number) {
    const int partner = GetPartner();
    const wld::fld::item::ItemData* data = GetItem(number);
    if (partner == 0 || data == nullptr || data->hpGain == 0) {
        return 0;
    }
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    return pouch.hp >= pouch.maxHp && pouch.party[partner].hp < pouch.party[partner].maxHp ? 1 : 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// The use of an item
// ---------------------------------------------------------------------------------------------------------------------

struct Use {
    std::string id;
    int slot = 0;
    int target = 0;
    int frames = 0;  // left to wait for Mario; 0: nothing is chosen
} s_Use;
as::ScriptHandle s_Script;

as::string GetChosenItem() {
    as::Context::current()->done();
    return as::string(s_Use.id.c_str());
}

/** It was used: it leaves the bag. */
void TakeItem() {
    as::Context::current()->done();
    pouch::g_PouchData->removeItemIndex(s_Use.id.c_str(), s_Use.slot);
}

/** Once the game's window asks who gets the item, answers for the player. */
void Choose() {
    ui::hud::UseItem* window = ui::g_Manager->m_UseItem;
    as::Context* context = as::Context::current();
    if (window->m_Busy == ui::hud::USE_ITEM_OPEN || window->m_Busy == ui::hud::USE_ITEM_OPENING) {
        context->wait();
        return;
    }
    context->done();
    if (window->m_Busy != ui::hud::USE_ITEM_CHOOSE) {
        return;
    }
    if (s_Use.target != 0 && window->m_PartyCount > 0 && GetPartner() != 0) {
        window->playSlotAnim(0, "Default", 0, false);
        window->m_CursorRow = 1;  // the partner who follows Mario comes first
        window->playSlotAnim(1, "Select", 0, false);
    }
    bindings::Press(hid::PAD_A);
}

as::RegisterNamespace s_Namespace("paper_cut_items");
as::RegisterGlobalFunction s_GetItem("paper_cut_items", asFUNCTION(GetChosenItem), "string GetItem()");
as::RegisterGlobalFunction s_TakeItem("paper_cut_items", asFUNCTION(TakeItem), "void TakeItem()");
as::RegisterGlobalFunction s_Choose("paper_cut_items", asFUNCTION(Choose), "void Choose()");

bool s_WantsOptions = false;

/** After the frame, when scripts may begin. */
void Update() {
    if (s_WantsOptions) {
        s_WantsOptions = false;
        portPouOpenFor("item_wheel");
        return;
    }
    if (s_Use.frames == 0) {
        return;
    }
    if (list_window::GetFreePlayer() == nullptr) {
        s_Use.frames--;
        return;
    }
    s_Use.frames = 0;
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("paper_cut/controllers_item_wheel.as");
    }
    if (s_Script.get() != nullptr) {
        list_window::TakePlayer();
        as::g_Manager->createNamedContext("paper_cut_items", s_Script, "void controllers_item_wheel::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}
features::EachFrame s_Frame(Update);

// ---------------------------------------------------------------------------------------------------------------------
// The wheel
// ---------------------------------------------------------------------------------------------------------------------

struct Wheel {
    bool isDown = false;     // the control is held
    bool isZlKept = false;   // ZL went down where the wheel can open: the game hasn't been told yet
    int frames = 0;          // for so long
    bool isOpen = false;
    int choice = -1;         // the slot pointed at
    bool isTold = false;     // why it doesn't open, in this hold
    bool isUsed = false;     // chosen, closed or refused in this hold: letting go does nothing more
    bool isSpent = false;    // it was open and is done while the control is still held: the buttons stay the wheel's
    bool isYKept = false;    // the Y Button that opened the options: the game doesn't get it until it is let go
} s_Wheel;
bool s_IsOptionsAsked = false;  // a click on the prompt

bool IsOn() {
    static const int* const s_Setting = portSettingsDeclare("item_wheel", 1, 0, 1);
    return *s_Setting != 0 && portLabOn("item_wheel") != 0 && portReplayPlaying() == 0;
}

void Close() {
    s_Wheel.isOpen = false;
    s_Wheel.choice = -1;
}

void UseChoice() {
    PortItemWheelEntry entries[PORT_ITEM_WHEEL_MAX];
    const int count = List(entries, PORT_ITEM_WHEEL_MAX);
    if (s_Wheel.choice >= 0 && s_Wheel.choice < count) {
        const PortItemWheelEntry& entry = entries[s_Wheel.choice];
        s_Use.id = pouch::g_PouchData->haveItems[entry.index];
        s_Use.slot = entry.index;
        s_Use.target = GetTarget(entry.id);
        s_Use.frames = 60;
    }
    s_Wheel.isUsed = true;
    s_Wheel.isSpent = s_Wheel.isOpen && s_Wheel.isDown;
    Close();
}

void OpenOptions() {
    s_IsOptionsAsked = false;
    s_Wheel.isUsed = true;
    s_Wheel.isSpent = s_Wheel.isDown;
    s_Wheel.isYKept = true;
    Close();
    s_WantsOptions = true;
}

/** The control held now is something else's: a battle's or a menu's. */
bool IsTaken() { return !hud::IsInGame() || hud::IsInBattle() || portMenuOpen() != 0 || IsPageUp(); }

/** Says once why the wheel doesn't open. */
void SayWhy() {
    static const char* s_Said = nullptr;
    static u32 s_SaidAt = 0;
    PortItemWheelEntry entries[PORT_ITEM_WHEEL_MAX];
    const char* why = nullptr;
    if (IsTaken()) {
        return;
    }
    if (hud::IsFieldFree() && wld::fld::player::GetMario() == nullptr) {
        why = "Item wheel: only Mario uses items in the field.";
    } else if (GetFreeMario() == nullptr) {
        why = "Item wheel: not right now.";
    } else if (List(entries, PORT_ITEM_WHEEL_MAX) == 0) {
        why = "Item wheel: no item in the bag can be used here.";
    }
    const u32 now = bindings::GetFrame();
    if (why == nullptr || (why == s_Said && now - s_SaidAt < static_cast<u32>(SAY_AGAIN))) {
        return;
    }
    s_Said = why;
    s_SaidAt = now;
    shared::ShowNotice(features::ToWide(portTr(why)));
}

/** The slot the stick points at, 0 at the top and on clockwise; -1 at rest. */
int GetStickSlot(const input::PlayerState& pad, int count) {
    const float x = static_cast<float>(pad.leftX), y = static_cast<float>(pad.leftY);
    if (count <= 0 || x * x + y * y < static_cast<float>(DEAD_ZONE) * static_cast<float>(DEAD_ZONE)) {
        return -1;
    }
    const float turn = 6.28318531f;
    const float angle = atan2f(x, y);
    return static_cast<int>(floorf((angle < 0.0f ? angle + turn : angle) / (turn / static_cast<float>(count)) + 0.5f)) % count;
}

void KeepFromGame(input::PlayerState& pad, uint32_t buttons) {
    pad.buttons &= ~buttons;
    pad.leftX = pad.leftY = 0;
}

/** Once a frame, before the game gets the controller. */
void Read(input::PlayerState& pad) {
    PortItemWheelEntry entries[PORT_ITEM_WHEEL_MAX];
    const input::PlayerState raw = pad;
    if (s_Wheel.isYKept) {
        s_Wheel.isYKept = (raw.buttons & input::Button_Y) != 0;
        pad.buttons &= ~static_cast<uint32_t>(input::Button_Y);
    }
    const bool isZl = (raw.buttons & input::Button_ZL) != 0;
    const bool isHeld = isZl || portBindingsHeld(PORT_BIND_ITEM_WHEEL) != 0;
    if (isHeld && !s_Wheel.isDown) {
        s_Wheel.isDown = true;
        s_Wheel.frames = 0;
        s_Wheel.isTold = s_Wheel.isUsed = s_Wheel.isSpent = false;
        s_Wheel.isZlKept = isZl && GetFreeMario() != nullptr && List(entries, PORT_ITEM_WHEEL_MAX) > 0;
    }
    if (!isHeld && s_Wheel.isDown) {
        s_Wheel.isDown = s_Wheel.isSpent = false;
        if (s_Wheel.isOpen && !s_Wheel.isUsed && s_Wheel.choice >= 0) {
            UseChoice();
        } else if (s_Wheel.isZlKept) {
            pad.buttons |= input::Button_ZL;  // only pressed: the hint
        }
        s_Wheel.isZlKept = false;
        Close();
        return;
    }
    if (!s_Wheel.isDown) {
        return;
    }
    s_Wheel.frames++;
    if (!s_Wheel.isOpen && IsTaken()) {
        s_Wheel.isUsed = s_Wheel.isTold = true;  // a hold that was a menu's doesn't open the ring when the menu goes
    }
    const int count = List(entries, PORT_ITEM_WHEEL_MAX);
    if (!s_Wheel.isOpen && !s_Wheel.isUsed && s_Wheel.frames >= HOLD_FRAMES) {
        if (count > 0 && GetFreeMario() != nullptr) {
            s_Wheel.isOpen = true;
            s_Wheel.isZlKept = false;
            s_Wheel.choice = -1;
        } else if (!s_Wheel.isTold) {
            s_Wheel.isTold = true;
            SayWhy();
        }
    }
    const uint32_t kept = OPENERS | input::Button_A | input::Button_B;
    if (!s_Wheel.isOpen) {
        s_IsOptionsAsked = false;
        if (s_Wheel.isSpent && !IsPageUp()) {
            KeepFromGame(pad, kept);
        } else if (s_Wheel.isZlKept) {
            pad.buttons &= ~static_cast<uint32_t>(input::Button_ZL);
        }
        return;
    }
    if (count == 0 || GetFreeMario() == nullptr) {
        Close();  // a scene began
        s_Wheel.isUsed = true;
        return;
    }
    if (const int slot = GetStickSlot(raw, count); slot >= 0) {
        s_Wheel.choice = slot;
    }
    if ((raw.buttons & input::Button_Y) != 0 || s_IsOptionsAsked) {
        OpenOptions();
    } else if ((raw.buttons & input::Button_A) != 0) {
        if (s_Wheel.choice >= 0) {
            UseChoice();
        }
    } else if ((raw.buttons & input::Button_B) != 0) {
        s_Wheel.isUsed = s_Wheel.isSpent = true;
        Close();
    }
    KeepFromGame(pad, kept | input::Button_Y);  // Mario stands still and doesn't jump
}

keys::Filter s_Keys(
    [] {
        const bool isOn = hud::IsInGame() && IsOn();
        if (!isOn) {
            s_Wheel = Wheel();
            s_IsOptionsAsked = false;
        }
        return isOn;
    },
    Read);

}  // namespace

namespace pce {
namespace paper_cut {

const char* GetItemIconName(int icon) {
    const wld::fld::item::ItemData* data = icon > ICON_ITEMS && icon < ICON_ITEMS_END ? GetItem(icon - ICON_ITEMS) : nullptr;
    return data != nullptr ? data->icon : nullptr;
}

bool UseItemOf(int slot, int target) {
    if (pouch::g_PouchData == nullptr || slot < 0 || slot >= pouch::HAVE_ITEM_COUNT) {
        return false;
    }
    const std::string& name = pouch::g_PouchData->haveItems[slot];
    const wld::fld::item::ItemData* const data = wld::fld::item::GetData(name.c_str());
    if (data == nullptr || !data->statField || (target != 0 && GetPartner() == 0)) {
        return false;
    }
    s_Use.id = name;
    s_Use.slot = slot;
    s_Use.target = target;
    s_Use.frames = 60;
    return true;
}

}  // namespace paper_cut
}  // namespace pce

extern "C" {

int portItemWheelState(PortItemWheelEntry* out, int max, int* count, int* choice, int* target) {
    PortItemWheelEntry entries[PORT_ITEM_WHEEL_MAX];
    if (!s_Wheel.isOpen) {
        return 0;
    }
    const int there = List(entries, PORT_ITEM_WHEEL_MAX);
    *count = there < max ? there : max;
    for (int i = 0; i < *count; i++) {
        out[i] = entries[i];
    }
    *choice = s_Wheel.choice < there ? s_Wheel.choice : -1;
    *target = *choice >= 0 ? GetTarget(entries[*choice].id) : 0;
    return 1;
}

void portItemWheelPoint(int slot, int use) {
    PortItemWheelEntry entries[PORT_ITEM_WHEEL_MAX];
    if (s_Wheel.isOpen && slot >= 0 && slot < List(entries, PORT_ITEM_WHEEL_MAX)) {
        s_Wheel.choice = slot;
        if (use != 0) {
            UseChoice();
        }
    }
}

void portItemWheelOptions(void) { s_IsOptionsAsked = true; }

void portItemWheelPartnerName(char* out, int size) {
    if (size <= 0) {
        return;
    }
    out[0] = '\0';
    const int partner = GetPartner();
    for (const ui::hud::UseItemParty& party : ui::hud::g_UseItemParties) {
        if (partner != 0 && party.party == partner) {
            portCompanionUtf8(shared::ToUtf8(randomizer::CleanText(list_window::GetText(party.name))).c_str(), out, size, 0);
        }
    }
}

// (the texts here are UTF-8; empty for an item this game doesn't have)
const char* portItemNameText(int id) {
    static std::map<int, std::string> s_Names;  // each stays where it is, as the one that asked keeps it for a while
    std::string& name = s_Names[id];
    const wld::fld::item::ItemData* data = GetItem(id);
    const std::string now = data != nullptr ? shared::ToUtf8(randomizer::GetItemName(data->id)) : std::string();
    if (name != now) {
        name = now;
    }
    return name.c_str();
}

int portItemIcon(int id) {
    const wld::fld::item::ItemData* data = id > 0 && id < paper_cut::ICON_ITEMS_END - paper_cut::ICON_ITEMS ? GetItem(id) : nullptr;
    return data != nullptr && data->icon != nullptr ? paper_cut::ICON_ITEMS + id : -1;
}

const char* portPouPrompt(void) { return portUiGameText("{Y} Options"); }

// The partner wheel, whose own prompt it would be, isn't drawn in this game (features/partner_wheel has a list).
int portPartnerWheelOptionsAt(float*, float*) { return 0; }

}  // extern "C"
