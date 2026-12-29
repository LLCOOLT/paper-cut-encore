// Paper Cut's "Find in item and badge menus" (port/menu_search.h): L on the Start menu's Items or Badges page opens the game's
// own list with the letters to look for, a filter and what fits. A badge is worn or taken off right there; an item is gone to.
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#include "badge_sets/favourites.h"
#include "encore/items.h"
#include "encore/start_menu.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/scissor_obj.h"
#include "gfx/render_obj.h"
#include "hud/hud.h"
#include "pause_tabs/sheet_keys.h"
#include "port/labs.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "ui/hud/hud.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"
#include "ui/layer.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace {

using namespace pce;
using namespace ui::hud;

// (L alone: the page itself shows ZL as the way to the page before, and L did the same)
const u32 WIN_KEY_FIND = WIN_KEY_L_ONLY;
const int LETTERS = 26, SHOW_COUNT = 4, SHOW_BADGE_COUNT = 10;
enum { SHOW_FAVOURITES = SHOW_COUNT, SHOW_JUMP, SHOW_HAMMER, SHOW_PARTNER, SHOW_DEFENCE, SHOW_FP };  // (with the stars on)
const char* const SHOW_BADGES[SHOW_BADGE_COUNT] = {"All", "Worn", "Not worn", "Fits your BP", "Favourites", "Jump", "Hammer", "Partner", "Defence", "FP"};
// What protects Mario or gives HP, and what has to do with FP; with "_P" behind it, the partner's.
const char* const DEFENCE[] = {"BOUGYO_PLUS", "NICE_DE_BOUGYO", "HEART_FUERU", "NAMAKURA_YAIBA", "PINCH_DE_MAMORU", "TOGE_WO_GUARD", "ICENO_CHIKARA", "ITUMO_GENKI", "BIRIBIRI",
                               "DAMAGE_GAESHI", "PINCH_DE_LUCKY", "TAMA_NI_LUCKY", "KEKKOU_LUCKY", "HAPPY_HEART", "HEART_SUITORU"};
const char* const FLOWER[] = {"FLOWER_FUERU", "FLOWER_SETUYAKU", "HAPPY_FLOWER", "FLOWER_SUITORU", "DAMAGE_FLOWER", "FLOWER_DERU"};
const char* const SHOW_ITEMS[SHOW_COUNT] = {"All", "Heals HP", "Heals FP", "Usable here"};

bool s_IsBadges = false;
std::string s_Find;
int s_Letter = 0;  // a first letter, from 1 (A); 0: none, or letters typed
int s_Show = 0;
int s_Wanted = -1;  // the place in the page's list to go to
bool s_IsChanged = false;

const wld::fld::item::ItemData* GetData(const std::string& id) { return wld::fld::data::GetItemData(id.c_str()); }
const std::string& GetId(int place) { return s_IsBadges ? pouch::g_PouchData->haveBadges[place] : pouch::g_PouchData->haveItems[place]; }
int CountPlaces() { return s_IsBadges ? pouch::BADGE_COUNT : pouch::HAVE_ITEM_COUNT; }
bool IsWorn(int place) { return pouch::g_PouchData->equipBadges[place] != "ITEM_NULL"; }

/** A letter for comparing: small, and one with an accent as its plain one. */
char16_t Fold(char16_t letter) {
    static const char PLAIN[] = "aaaaaaaceeeeiiiidnooooo/ouuuuyty";  // 0xe0 to 0xff
    if (letter >= u'A' && letter <= u'Z') {
        return static_cast<char16_t>(letter - u'A' + u'a');
    }
    if (letter >= 0xc0 && letter <= 0xde && letter != 0xd7) {
        letter = static_cast<char16_t>(letter + 0x20);
    }
    if (letter >= 0xe0 && letter <= 0xff) {
        return static_cast<char16_t>(PLAIN[letter - 0xe0]);
    }
    return letter >= 0x30a1 && letter <= 0x30f3 ? static_cast<char16_t>(letter - 0x60) : letter;  // (a katakana as its hiragana)
}

/** The name has the letters anywhere, or a first letter at the start of a word. */
bool HasLetters(const std::u16string& name, const std::u16string& find) {
    for (size_t i = 0; i + find.size() <= name.size(); i++) {
        if (s_Letter != 0 && i > 0 && name[i - 1] != u' ' && name[i - 1] != u'-') {
            continue;
        }
        size_t k = 0;
        while (k < find.size() && Fold(name[i + k]) == Fold(find[k])) {
            k++;
        }
        if (k == find.size()) {
            return true;
        }
    }
    return false;
}

/** Whether the badge's name is one of these, for Mario or for his partner. */
template <size_t Count>
bool IsAmong(const std::string& id, const char* const (&names)[Count]) {
    return std::any_of(std::begin(names), std::end(names), [&id](const char* name) {
        const std::string own = std::string("ITEM_BADGE_") + name;
        return id == own || id == own + "_P";
    });
}

bool IsOfKind(const wld::fld::item::ItemData& item) {
    const std::string id = item.id;
    switch (s_Show) {
    case SHOW_FAVOURITES:
        return badge_sets::IsFavourite(id);
    case SHOW_JUMP:
        return item.kind == wld::fld::item::ITEM_KIND_BADGE_JUMP || id == "ITEM_BADGE_JUMP_ONLY";
    case SHOW_HAMMER:
        return item.kind == wld::fld::item::ITEM_KIND_BADGE_JUMP + 1 || id == "ITEM_BADGE_HAMMER_ONLY";
    case SHOW_PARTNER:  // (the P of the one that changes the sounds is its colour)
        return id.size() > 2 && id.compare(id.size() - 2, 2, "_P") == 0 && id != "ITEM_BADGE_PIKKYORO_P";
    case SHOW_DEFENCE:
        return IsAmong(id, DEFENCE);
    default:
        return IsAmong(id, FLOWER);
    }
}
int CountShow() { return s_IsBadges && badge_sets::HasFavourites() ? SHOW_BADGE_COUNT : SHOW_COUNT; }

bool IsShown(int place, const wld::fld::item::ItemData& item) {
    if (s_IsBadges && s_Show >= SHOW_COUNT) {
        return IsOfKind(item);
    }
    if (s_IsBadges) {
        return s_Show == 0 || (s_Show == 1 && IsWorn(place)) || (s_Show == 2 && !IsWorn(place)) ||
               (s_Show == 3 && (IsWorn(place) || item.needBp <= pouch::g_PouchData->unallocatedBp));
    }
    return s_Show == 0 || (s_Show == 1 && item.hpGain > 0) || (s_Show == 2 && item.fpGain > 0) || (s_Show == 3 && item.statField);
}

// What the last press on a badge came to, in place of its help.
struct {
    int place = -1;
    const char* text = nullptr;
} s_Said;

void Wear(int place) {
    pouch::PouchData* const pouch = pouch::g_PouchData;
    const wld::fld::item::ItemData* const item = GetData(GetId(place));
    if (IsWorn(place)) {
        pouch->unequipBadgeIndex(place);
        pouch->reviseMarioParam();
        pouch->revisePartyParam();
    } else if (item == nullptr || item->needBp > pouch->unallocatedBp || !pce_CanWearBadge(item->id)) {
        game_ui::Play(game_ui::SOUND_CANT);
        s_Said = {place, "Not enough BP to wear it."};
        return;
    } else {
        pouch->equipBadgeIndex(place);
        pouch->reviseMarioParam();
        pouch->revisePartyParam();
    }
    s_IsChanged = true;
    s_Wanted = place;
    fprintf(stderr, "[search] %s %s\n", GetId(place).c_str(), IsWorn(place) ? "worn" : "taken off");
}

std::vector<game_ui::ListRow> GetRows() {
    std::vector<game_ui::ListRow> rows;
    if (pouch::g_PouchData == nullptr) {
        return rows;
    }
    const auto tr = [](const char* text) { return features::ToWide(portTrGame(text)); };
    game_ui::ListRow find;
    find.name = tr("Find");
    find.value = features::ToWide(s_Find.empty() ? "-" : s_Find);
    find.help = tr("Type part of a name, or pick its first letter with left and right.");
    find.choose = [] {
        std::string text = s_Letter == 0 ? s_Find : std::string();
        if (shared::AskText(features::ToWide(portTrGame("Find")), 16, &text)) {
            s_Find = text;
            s_Letter = 0;
        }
    };
    find.turn = [](int side) {
        s_Letter = (s_Letter + side + LETTERS + 1) % (LETTERS + 1);
        s_Find = s_Letter == 0 ? std::string() : std::string(1, static_cast<char>('A' + s_Letter - 1));
    };
    rows.push_back(find);
    game_ui::ListRow show;
    show.name = tr("Show");
    show.value = tr((s_IsBadges ? SHOW_BADGES : SHOW_ITEMS)[s_Show]);
    show.turn = [](int side) { s_Show = (s_Show + side + CountShow()) % CountShow(); };
    show.choose = [] { s_Show = (s_Show + 1) % CountShow(); };
    if (s_IsBadges && badge_sets::HasFavourites()) {
        show.help = tr("On a badge, left and right give it a star or take it off.");
    }
    rows.push_back(show);
    const std::u16string letters = features::ToWide(s_Find);
    for (int place = 0; place < CountPlaces(); place++) {
        const wld::fld::item::ItemData* const item = GetId(place) != "ITEM_NULL" && !GetId(place).empty() ? GetData(GetId(place)) : nullptr;
        if (item == nullptr || !IsShown(place, *item)) {
            continue;
        }
        const std::u16string name = hud::GetGameText(item->labelName);
        if (!HasLetters(name, letters)) {
            continue;
        }
        game_ui::ListRow row;
        row.name = name;
        row.help = hud::GetGameText(item->contentsLabel);
        if (s_IsBadges) {
            row.value = hud::ToText(item->needBp) + u" BP";
            if (badge_sets::HasFavourites()) {
                const std::string id = item->id;
                row.value = (badge_sets::IsFavourite(id) ? u"\u2605 " : u"") + row.value;
                row.turn = [place, id](int) {
                    badge_sets::SwitchFavourite(id);
                    s_Said = {place, badge_sets::IsFavourite(id) ? "Starred as a favourite." : "Star taken off."};
                };
            }
            if (s_Said.place == place) {
                row.help = tr(s_Said.text);
            }
            row.isChecked = IsWorn(place);
            row.choose = [place] { Wear(place); };
        } else {
            row.choose = [place] {
                s_Wanted = place;
                game_ui::CloseList();
            };
        }
        rows.push_back(row);
    }
    if (rows.size() == 2) {
        game_ui::ListRow none;
        none.name = tr("Nothing matches.");
        none.isDim = true;
        rows.push_back(none);
    }
    return rows;
}

/** The page's cursor on the place that was chosen. */
void GoToWanted(WinWork* wp) {
    if (s_IsBadges) {
        const s32 before = wp->badgeCursor[0];
        if (s_IsChanged) {
            winBadgeButtonsUpdateList(wp, false);
        }
        wp->badgeCursor[0] = s_Wanted;
        const s32 seen = 7;
        wp->badgeTop[0] = std::clamp(wp->badgeTop[0], std::max(s_Wanted - seen + 1, 0), s_Wanted);
        winBadgeCursorMove(wp, false, before, s_Wanted);
    } else {
        if (wp->itemState != WIN_ITEM_STATE_LIST) {
            wp->repeat |= WIN_KEY_STICK_RIGHT;  // into the list first, as the player would
            return;
        }
        const s32 before = wp->itemCursor[WIN_ITEM_LIST_ITEM], row = s_Wanted / 2;
        wp->itemCursor[WIN_ITEM_LIST_ITEM] = s_Wanted;
        wp->itemTop[WIN_ITEM_LIST_ITEM] = std::clamp(wp->itemTop[WIN_ITEM_LIST_ITEM], std::max(row - 7, 0), row);
        winItemCursorMove(wp, before, s_Wanted);
    }
    s_Wanted = -1;
    s_IsChanged = false;
}

/** The page's own list is away while the game's window of rows lies over it: what cuts the one off would cut the other. */
void ShowPage(bool isShown) {
    const auto show = [isShown](::gfx::RenderObj* object) {
        if (object != nullptr) {
            object->m_HideFlags = isShown ? object->m_HideFlags & ~::gfx::RenderObj::HIDE_BY_PARAMS : object->m_HideFlags | ::gfx::RenderObj::HIDE_BY_PARAMS;
        }
    };
    ui::Layer& menu = g_WinModel.m_Menus[s_IsBadges ? WIN_MENU_BADGE : WIN_MENU_ITEM];
    show(menu.m_ScissorTop);
    show(menu.m_ScissorBottom);
    ui::Layer* const units = s_IsBadges ? g_WinModel.m_BadgeUnits : g_WinModel.m_ItemUnits[0];
    for (s32 i = 0; i < (s_IsBadges ? WIN_BADGE_UNIT_COUNT : WIN_ITEM_UNIT_COUNT); i++) {
        for (const std::unique_ptr<ui::BindModel>& part : units[i].m_Parts) {
            show(part->m_Obj);
        }
    }
    g_WinWork.flags = isShown ? g_WinWork.flags & ~WIN_CURSOR_HIDDEN : g_WinWork.flags | WIN_CURSOR_HIDDEN;
}
bool s_IsPageAway = false;

}  // namespace

bool pce_FindInMenu(WinWork* wp, bool isBadges) {
    if (portLabOn("menu_search") == 0 || pouch::g_PouchData == nullptr) {
        return false;
    }
    if (game_ui::IsListOpen()) {
        wp->trigger = wp->stickRepeat = wp->repeat = 0;  // the list has the buttons
        ShowPage(false);
        s_IsPageAway = true;
        return true;
    }
    if (s_IsPageAway) {
        s_IsPageAway = false;
        ShowPage(true);
    }
    const bool isList = isBadges ? wp->badgeState == WIN_BADGE_STATE_LIST && wp->badgeList == 0 : wp->itemList == WIN_ITEM_LIST_ITEM;
    if (!isList) {
        return false;
    }
    if (s_Wanted >= 0 && s_IsBadges == isBadges) {
        GoToWanted(wp);
        return false;
    }
    if (game_ui::IsSheetOpen() ||
        (!sheet_keys::Show(sheet_keys::RIGHT_TOP, features::ToWide("{L} " + std::string(portTrGame("Find")))) && (wp->trigger & WIN_KEY_FIND) == 0)) {
        return false;
    }
    wp->trigger = 0;
    s_IsBadges = isBadges;
    s_Wanted = -1;
    s_Said = {};
    s_Show = std::min(s_Show, CountShow() - 1);
    game_ui::ListPage page;
    page.title = [] { return features::ToWide(portTrGame("Find")); };
    page.rows = GetRows;
    game_ui::OpenList(page);
    return true;
}
