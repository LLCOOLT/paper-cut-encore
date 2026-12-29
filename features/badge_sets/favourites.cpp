// Badge favourites: a star for the badges the player likes, and a list of them in the window of the worn badges. They are
// kept in badge_favourites.txt in the save folder, one of the game's names in each line, for all files.
#include "favourites.h"

#include <algorithm>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "paper_cut/comfort_setting.h"
#include "pause_tabs/sheet_keys.h"
#include "pouch/pouch.h"
#include "ui/hud/win_root.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace ui {
namespace hud {
void winBadgeListRefresh(WinWork* wp);
}  // namespace hud
}  // namespace ui

namespace {

using namespace pce;

const paper_cut::Setting s_IsOn("badge_favs");

const char FILE_NAME[] = "badge_favourites.txt";
const char NO_ITEM[] = "ITEM_NULL";
const size_t ENTRY_COUNT = 200;  // what the menu's list holds

std::vector<std::string> s_Favourites;
bool s_IsRead = false;

bool IsFavourite(const std::string& badge) {
    if (!s_IsRead) {
        s_IsRead = true;
        s_Favourites = features::ReadLines(FILE_NAME);
    }
    return std::find(s_Favourites.begin(), s_Favourites.end(), badge) != s_Favourites.end();
}

void Switch(const std::string& badge) {
    if (IsFavourite(badge)) {
        s_Favourites.erase(std::find(s_Favourites.begin(), s_Favourites.end(), badge));
    } else {
        s_Favourites.push_back(badge);
    }
    features::WriteLines(FILE_NAME, s_Favourites);
}

/** What the window lists, one after the other with the button: the worn badges, the favourites, then each kind there is. */
enum { VIEW_WORN, VIEW_FAVOURITES, VIEW_JUMP, VIEW_HAMMER, VIEW_COMMAND, VIEW_PARAM, VIEW_STATUS, VIEW_OTHER, VIEW_COUNT };
const char* const VIEW_HINTS[VIEW_COUNT] = {"BADGE_SETS_VIEW_WORN",  "BADGE_SETS_VIEW_FAVOURITES", "BADGE_SETS_VIEW_JUMP",
                                            "BADGE_SETS_VIEW_HAMMER", "BADGE_SETS_VIEW_COMMAND",    "BADGE_SETS_VIEW_PARAM",
                                            "BADGE_SETS_VIEW_STATUS", "BADGE_SETS_VIEW_OTHER"};
s32 s_View = VIEW_WORN;

bool IsInView(const std::string& badge, s32 kind) {
    return s_View == VIEW_FAVOURITES ? IsFavourite(badge) : kind == wld::fld::item::ITEM_KIND_BADGE_JUMP + s_View - VIEW_JUMP;
}

/** The menu's list becomes that of the view's badges Mario has, worn or not. */
void ListView(ui::hud::WinWork* wp) {
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    const wld::fld::item::ItemData* first = wld::fld::data::GetItemData(0);
    size_t count = 0;
    for (s32 i = 0; i < pouch::BADGE_COUNT && count < ENTRY_COUNT; i++) {
        const std::string badge = pouch.haveBadges[i];
        const wld::fld::item::ItemData* data = badge != NO_ITEM ? wld::fld::data::GetItemData(badge.c_str()) : nullptr;
        if (data == nullptr || !IsInView(badge, data->kind)) {
            continue;
        }
        ui::hud::WinBadgeEntry& entry = wp->badgeEntries[count++];
        entry.have = pouch.equipBadges[i] != NO_ITEM;
        entry.slot = i;
        entry.id = static_cast<s32>(data - first);
    }
    wp->badgeEntryCount = static_cast<s32>(count);
}

}  // namespace

namespace pce {
namespace badge_sets {
bool HasFavourites() { return s_IsOn.IsOn(); }
bool IsFavourite(const std::string& badge) { return ::IsFavourite(badge); }
void SwitchFavourite(const std::string& badge) { Switch(badge); }
}  // namespace badge_sets
}  // namespace pce

/**
 * For the Badges page, in each frame in which one of its lists takes the buttons; `isWindow`: that of the worn badges. The left
 * stick is pressed for all of it: the right one opens the loadouts there (pause_tabs).
 */
void pce_BadgeMenuKeys(ui::hud::WinWork* wp, bool isWindow) {
    if (!isWindow) {
        s_View = VIEW_WORN;
    }
    if (!s_IsOn.IsOn() || game_ui::IsListOpen() || game_ui::IsSheetOpen()) {
        return;
    }
    const auto isPressed = [isWindow](const char* label) {
        return sheet_keys::Show(sheet_keys::LEFT_BOTTOM, hud::GetText(label), isWindow) || (hid::g_Manager->m_PadTrigger & hid::PAD_STICK_L) != 0;
    };
    if (isWindow) {
        if (isPressed(VIEW_HINTS[s_View])) {
            do {
                s_View = (s_View + 1) % VIEW_COUNT;
                if (s_View == VIEW_WORN) {
                    ui::hud::winBadgeListRefresh(wp);
                } else {
                    ListView(wp);
                }
            } while (s_View > VIEW_FAVOURITES && wp->badgeEntryCount == 0);
            wp->badgeCursor[1] = 0;
            wp->badgeTop[1] = 0;
            wp->badgeScroll[1] = wp->badgeScrollTo[1] = 0.0f;
        }
        return;
    }
    const s32 cursor = wp->badgeCursor[0];
    const std::string badge = cursor >= 0 && cursor < pouch::BADGE_COUNT ? pouch::g_PouchData->haveBadges[cursor] : NO_ITEM;
    if (badge == NO_ITEM) {
        return;
    }
    if (isPressed(IsFavourite(badge) ? "BADGE_SETS_UNSTAR" : "BADGE_SETS_STAR")) {
        Switch(badge);
        game_ui::Play(game_ui::SOUND_CHOOSE);
    }
}
