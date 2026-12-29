// What Paper Cut's list of the badges in a battle (port/battle_badges_game.h; its window and what its buttons do are Paper
// Cut's own) asks of this game: Mario's badges, what a change does to the battle, the buttons.
#include <math.h>

#include <algorithm>
#include <map>
#include <string>

#include "encore/adventure.h"
#include "framework/mode.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "names.h"
#include "page_keys.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/field_numbers.h"
#include "paper_cut/kit_window.h"
#include "port/battle_aids.h"
#include "port/battle_badges_game.h"
#include "port/item_wheel.h"
#include "port/pou.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/ui_kit.h"
#include "port/ui_kit_draw.h"
#include "pce/touch.h"
#include "pouch/pouch.h"
#include "reader.h"
#include "shared/shared.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace input = pce::input;
using namespace wld::btl;

namespace battle_info {
namespace {

/** The badge in a place of Mario's; null: none there. */
const wld::fld::item::ItemData* GetBadge(int place) {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    if (pouch == nullptr || place < 0 || place >= std::min<int>(pouch::BADGE_COUNT, PORT_BADGES_PLACES)) {
        return nullptr;
    }
    const std::string& id = pouch->haveBadges[place];
    const wld::fld::item::ItemData* data = id.empty() || id == "ITEM_NULL" ? nullptr : wld::fld::data::GetItemData(id.c_str());
    return data != nullptr && data->labelName != nullptr ? data : nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// The buttons
// ---------------------------------------------------------------------------------------------------------------------

bool s_IsTurnUsed = false;

// The mouse and a finger in this frame. They are the list's while it is up; a wheel or a drag counts as up and down.
const float DRAG_STEP = 60.0f;                                                          // of the picture's places for a row
const float UNIT_X = pce::hud::WIDTH / 608.0f * 0.75f, UNIT_Y = pce::hud::HEIGHT / 480.0f;  // the kit's units (ui_kit.cpp)
pce::game_ui::Pointer s_Pointer;

PageKeys s_Keys([] { return portBattleBadgesUp() != 0; },
                [] {
                    input::SetOverlayMenuOpen(true);
                    s_Pointer = pce::game_ui::ReadPointer(DRAG_STEP);
                    s_IsTurnUsed = portBattleBadgesMain() == 2;
                    s_Pointer = {};
                    if (portBattleBadgesUp() == 0) {
                        input::SetOverlayMenuOpen(false);
                    }
                });

pce::paper_cut::KitWindow s_Window([] { return portBattleBadgesStep() != 0; }, portBattleBadgesDraw);

const pce::paper_cut::Setting s_IsOn("battle_badges");
/** That of a badge. */
const char* GetIcon() {
    const wld::fld::item::ItemData* data = wld::fld::data::GetItemData("ITEM_BADGE_POWER_PLUS");
    return data != nullptr && data->icon != nullptr ? data->icon : "ICON_ID_COMMON_BP_ITEM";
}

PageEntry s_Page({[] { return s_IsOn.IsOn(); }, 0, "BATTLE_INFO_BADGES_HEAD",
                  [] { return portBattleBadgesCanChange() ? "BATTLE_INFO_BADGES_HELP_CHANGE" : "BATTLE_INFO_BADGES_HELP"; }, GetIcon,
                  [] {
                      s_Keys.open();
                      portBattleBadgesOpen();
                  }});

}  // namespace
}  // namespace battle_info

/** A badge was put on or taken off in Tactics, which takes Mario's turn: true once. */
bool pce_TakeTacticsTurn() {
    const bool isUsed = battle_info::s_IsTurnUsed;
    battle_info::s_IsTurnUsed = false;
    return isUsed;
}

extern "C" {

int portBadgesGameAt(int place, PortBattleBadge* out) {
    const wld::fld::item::ItemData* data = battle_info::GetBadge(place);
    if (data == nullptr) {
        return 0;
    }
    static std::string s_Name;
    s_Name = pce::shared::ToUtf8(pce::hud::GetGameText(data->labelName));
    out->name = s_Name.c_str();
    out->icon = portItemIcon(pce::field::GetItemNumber(data->id));
    out->bp = data->needBp;
    out->worn = pouch::g_PouchData->equipBadges[place] != "ITEM_NULL" && !pouch::g_PouchData->equipBadges[place].empty();
    out->order = data->kindOrder;
    return 1;
}

const char* portBadgesGameAbout(int place) {
    const wld::fld::item::ItemData* data = battle_info::GetBadge(place);
    static std::string s_Text;
    char16_t text[512] = {};
    if (data != nullptr && data->contentsLabel != nullptr && msg::g_Manager != nullptr) {  // (with its line ends)
        msg::g_Manager->copyLabelText(msg::AsU16(text), sizeof(text) - sizeof(char16_t), data->contentsLabel, true, false, false);
    }
    s_Text = pce::shared::ToUtf8(text);
    return s_Text.empty() ? nullptr : s_Text.c_str();
}

int portBadgesGameBp(int* most) {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    *most = pouch != nullptr ? pouch->maxBp : 0;
    return pouch != nullptr ? pouch->unallocatedBp : 0;
}

int portBadgesGameWear(int place, int on) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    if (battle_info::GetBadge(place) == nullptr || !(on ? pouch->equipBadgeIndex(place) : pouch->unequipBadgeIndex(place))) {
        return 0;
    }
    pouch->reviseMarioParam();
    return 1;
}

void portBadgesGameApply(void) {
    // Their counts as at the battle's start. HP and FP never rise for it; taken off, they come down to the new most.
    unit::BTLUNIT* mario = g_BattleWork->getMario();
    unit::BTLUNIT* party = g_BattleWork->getParty();
    pouch::g_PouchData->reviseMarioParam();
    pouch::g_PouchData->revisePartyParam();
    if (mario != nullptr) {
        const s32 hp = mario->m_Hp, fp = mario->m_Fp;
        mario->equipItems(unit::EQUIP_CLEAR | unit::EQUIP_MARIO, nullptr, false);
        mario->unequipItem(unit::EQUIP_MARIO, "ITEM_NULL");  // (which counts the badges that work for the whole battle)
        mario->m_Hp = std::min(hp, mario->m_MaxHp);
        mario->m_Fp = std::min(fp, mario->m_MaxFp);
        mario->checkPinchStatus(false);
        fprintf(stderr, "[badges] Mario: HP %d/%d, FP %d/%d\n", mario->m_Hp, mario->m_MaxHp, mario->m_Fp, mario->m_MaxFp);
    }
    if (party != nullptr) {
        const s32 hp = party->m_Hp;
        party->equipItems(unit::EQUIP_CLEAR | unit::EQUIP_PARTY, nullptr, false);
        party->m_Hp = std::min(hp, party->m_MaxHp);
        party->checkPinchStatus(false);
    }
}

int portBadgesGameMayChange(void) {
    // Not in a run or a mode that lends badges of its own, nor online, where everybody plays with the host's.
    const unit::BTLUNIT* unit = battle_info::IsChoosing() ? g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId) : nullptr;
    return battle_info::s_IsOn.Get() >= 2 && unit != nullptr && unit->m_KindId == UNITKIND_MARIO && !pce::features::IsModeOn() &&
           !portStateSyncOn() && !portReplayActive();
}

int portBattleBadgesCanChange(void) { return portBadgesGameMayChange(); }

int portBadgesGameMenuUp(void) {
    return battle_info::IsChoosing() && (g_BattleWork->m_Command->m_Flags & COMMAND_FLAG_OPERATION_LIST) != 0;
}

int portBadgesGameDir(int dir, int repeat) {
    if (battle_info::s_Pointer.rows != 0 && dir == (battle_info::s_Pointer.rows > 0 ? battle_info::DIRECTION_UP : battle_info::DIRECTION_DOWN)) {
        return repeat != 0;  // (which stops at the ends)
    }
    return battle_info::s_Keys.isPressed(static_cast<battle_info::Direction>(dir & 3), repeat != 0);
}
int portBadgesGameA(void) { return battle_info::s_Keys.isPressed(input::Button_A); }
int portBadgesGameB(void) { return battle_info::s_Pointer.isBack || battle_info::s_Keys.isPressed(input::Button_B); }

int portBadgesGamePoint(float* gx, float* gy) {
    *gx = battle_info::s_Pointer.x / battle_info::UNIT_X;
    *gy = battle_info::s_Pointer.y / battle_info::UNIT_Y;
    return battle_info::s_Pointer.isPress ? 1 : battle_info::s_Pointer.isHover ? 2 : 0;
}
/** The row under the pointer, -1 for none; a press on the row that is chosen already is its A. */
int portBadgesGamePickRow(int n, const float* rowY, float x0, float x1, float y0, float y1, int cur, int* confirm) {
    float x, y;
    const int what = portBadgesGamePoint(&x, &y);
    if (what == 0 || n <= 0 || x < x0 || x > x1 || y < y0 || y > y1) {
        return -1;
    }
    const int row = static_cast<int>(std::min_element(rowY, rowY + n, [y](float a, float b) { return fabsf(a - y) < fabsf(b - y); }) - rowY);
    *confirm = what == 1 && row == cur ? 1 : 0;
    return row;
}

void portBadgesGameIcon(float x, float y, int icon, float scale, unsigned char alpha) {
    portKitIcon(x, y + 16.0f * scale, icon, scale, alpha);  // (the kit's stands around its middle)
}

void portBadgesGameArrow(float x, float y, int down, float scale, unsigned char alpha) {
    // (this game's lists have a small triangle there)
    const float half = 9.0f * scale, middle = y + 16.0f * scale;
    for (int i = 0; i < 6; i++) {
        const float width = half * 2.0f * static_cast<float>(down ? 6 - i : i + 1) / 6.0f;
        portUiFlat(x - width * 0.5f, middle + half - static_cast<float>(i) * half / 3.0f, width, half / 3.0f + 0.5f,
                   portUiFade(PORT_UI_GOLD, static_cast<float>(alpha) / 255.0f), 0.0f);
    }
}

void portBadgesGameCursor(float x, float y) { portUiCursor(x, y); }

unsigned portBadgesGameFrames(void) { return portKitFrameCount() * 2; }  // (the GameCube game has 60 a second)

}  // extern "C"
