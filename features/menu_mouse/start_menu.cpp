// The pointer in the Start menu: which of the open page's places it is on, and the cursor put there. Where the places are is
// asked of the game's own layouts; only how large the pictures around them are is written here. A click on a place is the
// A Button (menu_mouse.cpp), and one on a tab opens it. A finger's tap comes the same way.
#include <math.h>

#include <algorithm>
#include <string>

#include "bindings/bindings.h"
#include "encore/list_mouse.h"
#include "encore/pause_tabs.h"
#include "encore/start_menu.h"
#include "gfx/camera.h"
#include "gfx/models/default_obj.h"
#include "gfx/render_obj.h"
#include "gfx/scene_obj.h"
#include "hid/manager.h"
#include "menu_mouse.h"
#include "pause_tabs/leave_tab.h"
#include "pause_tabs/sheet_keys.h"
#include "pce/mouse.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"
#include "ui/layer.h"
#include "ui/manager.h"

namespace pce {
namespace menu_mouse {
namespace {

using namespace ui::hud;

// How large the menu's pictures are, in the units of its scene (1920 by 1080), seen from the place where its hand points.
const f32 TAB_WIDTH = 270.0f, TAB_HEIGHT = 100.0f, TAB_Y = 492.0f;  // (the tabs' places are on a line of their own)
const f32 MARIO_REACH = 60.0f, BUTTON_REACH = 120.0f;
const f32 SKILL_WIDTH = 560.0f, SKILL_HEIGHT = 66.0f;
const f32 WHEEL_X = 0.0f, WHEEL_Y = 258.0f, WHEEL_WIDTH = 1340.0f, WHEEL_HEIGHT = 300.0f, WHEEL_FRONT = 260.0f;
const f32 SORT_WIDTH = 470.0f, SORT_HEIGHT = 80.0f;
const f32 MAIL_WIDTH = 900.0f, MAIL_HEIGHT = 90.0f;
const f32 ITEM_WIDTH = 520.0f, ITEM_HEIGHT = 70.0f;
const f32 ITEM_TAB_X = -652.0f, ITEM_TAB_Y = 299.0f, ITEM_TAB_STEP = 146.0f, ITEM_TAB_WIDTH = 220.0f, ITEM_TAB_HEIGHT = 112.0f;
const s32 ITEM_ROWS = 8;
const f32 BADGE_WIDTH = 920.0f, WORN_WIDTH = 950.0f, BADGE_HEIGHT = 72.0f;
const f32 JOURNAL_WIDTH = 630.0f, JOURNAL_HEIGHT = 92.0f;
const f32 ENEMY_WIDTH = 330.0f, ENEMY_HEIGHT = 70.0f;
const f32 UNIT_SIZE = 130.0f;
const f32 MAP_REACH = 100.0f, STONE_FRONT = 260.0f;
const f32 MEMO_WIDTH = 620.0f, MEMO_HEIGHT = 74.0f, MEMO_SIGN_WIDTH = 420.0f, MEMO_SIGN_HEIGHT = 163.0f;
const s32 MEMO_PAGES = 4;
const f32 ART_WIDTH = 366.0f, ART_HEIGHT = 360.0f, ART_SIDES = 480.0f;
const f32 SOUND_WIDTH = 1000.0f, SOUND_HEIGHT = 90.0f;

Spot s_At;  // the pointer, in the units of the menu's scene: from the middle of the picture, y up

/** What the pages' own frame is still to be told: steps towards the place, for the lists that show more than their cursor. */
u32 s_Steps = 0;
bool s_IsWalking = false;

void Play(const char* se) { snd::se::Play("", se, snd::Fade(0.0f), 0.0f, 1.0f); }

Spot GetSpot(ui::Layer& layer, const char* name) {
    Spot spot;
    const gfx::lct::Locator* locator = layer.m_Parts.empty() ? nullptr : layer.findLocator(name);
    if (locator != nullptr) {
        spot.x = locator->m_WorldPos.GetX();
        spot.y = locator->m_WorldPos.GetY();
        spot.isThere = true;
    }
    return spot;
}
Spot GetPartSpot(ui::Layer& layer, const char* part, const char* name) {
    Spot spot;
    if (!layer.m_Parts.empty()) {
        const math::Vec3 at(layer.getLocatorPos(part, name));
        spot = {at.get_x(), at.get_y(), at.get_x() != 0.0f || at.get_y() != 0.0f};
    }
    return spot;
}

/** Whether the pointer is on a picture whose place in the layout is `spot` and which reaches so far around it. */
bool IsOn(const Spot& spot, f32 left, f32 right, f32 halfHeight) {
    return spot.isThere && s_At.x >= spot.x - left && s_At.x <= spot.x + right && fabsf(s_At.y - spot.y) <= halfHeight;
}

/** Whether no page's window lies over the tabs. */
bool IsPageAtRest(const WinWork* wp) {
    switch (wp->sheets[0].menu) {
    case WIN_MENU_MARIO: return wp->marioState == 0;
    case WIN_MENU_PARTY: return wp->partyState <= WIN_PARTY_STATE_SKILL && wp->partyTimer <= 0.0f;
    case WIN_MENU_ITEM: return wp->itemState == WIN_ITEM_STATE_TABS || wp->itemState == WIN_ITEM_STATE_LIST || wp->itemState == WIN_ITEM_STATE_MAIL;
    case WIN_MENU_BADGE: return wp->badgeState == WIN_BADGE_STATE_LIST;
    case WIN_MENU_LOG: return wp->logState == WIN_LOG_STATE_PAGES;
    default: return wp->settingState == WIN_SETTING_STATE_PAGE;
    }
}

/** One step a frame towards `to` in a list with `columns` to a row (or, `isDown`, that many below each other). */
void Walk(s32 from, s32 to, s32 columns, bool isDown = false) {
    s_IsWalking = from != to;
    if (!s_IsWalking) {
        return;
    }
    const s32 across = to % columns - from % columns, along = to / columns - from / columns;
    const u32 back = isDown ? WIN_KEY_STICK_UP : WIN_KEY_STICK_LEFT, on = isDown ? WIN_KEY_STICK_DOWN : WIN_KEY_STICK_RIGHT;
    const u32 before = isDown ? WIN_KEY_STICK_LEFT : WIN_KEY_STICK_UP, after = isDown ? WIN_KEY_STICK_RIGHT : WIN_KEY_STICK_DOWN;
    s_Steps = across < 0 ? back : along < 0 ? before : along > 0 ? after : on;
}

// ---- The pages. Each one says whether the pointer is on something that A works on.

bool PointAtTab(WinWork* wp, bool isClick) {
    ui::Layer& common = g_WinModel.m_Common;
    const bool isLeaving = leave_tab::IsAt(s_At.x, s_At.y);  // (it has the last tab's page under it)
    for (s32 i = 0; i < wp->tabCount; i++) {
        static const char* const PARTS[] = {"Lct_Tab_MAR", "Lct_Tab_Party", "Lct_Tab_Item", "Lct_Tab_Badge", "Lct_Tab_Log", "Lct_Tab_Setting"};
        Spot tab = GetSpot(common, PARTS[std::clamp(wp->tabs[i].menu, 0, 5)]);
        tab.x += leave_tab::GetShift(wp->tabs[i].menu);
        tab.y = TAB_Y;
        const bool isSmall = wp->tabs[i].menu == WIN_MENU_SETTING;
        if (isLeaving ? i != wp->tabCount - 1 : !IsOn(tab, isSmall ? TAB_HEIGHT * 0.5f : TAB_WIDTH * 0.5f, isSmall ? TAB_HEIGHT * 0.5f : TAB_WIDTH * 0.5f, TAB_HEIGHT * 0.5f)) {
            continue;
        }
        if (isClick && isLeaving) {
            leave_tab::Choose();
        }
        if (isClick && i != wp->tab && wp->lockCount == 0) {
            // As the shoulder buttons turn to the next one, from the tab beside it.
            wp->lockCount = 6;
            const bool isBack = i < wp->tab;
            wp->tab = isBack ? i + 1 : i - 1;
            isBack ? winTabPrev(wp) : winTabNext(wp);
            winTabInit(wp);
        }
        return true;
    }
    return false;
}

bool PointAtMario(WinWork* wp) {
    s32 nearest = -1;
    f32 distance = MARIO_REACH;
    for (s32 i = 0; i < WIN_MARIO_CURSOR_COUNT; i++) {
        const WinMarioCursor& place = g_WinMarioCursors[i];
        if (i == WIN_MARIO_CURSOR_MOVES || (place.reqItem != nullptr && !pouch::g_PouchData->checkItem(place.reqItem)) ||
            (i == WIN_MARIO_CURSOR_STAR_POWER && wp->marioSkillCount == 0) || i - WIN_MARIO_CURSOR_SKILL >= wp->marioSkillCount) {
            continue;
        }
        const math::Vec3 at = winGetLocatorPos(wp, WIN_MENU_MARIO, place.part, nullptr);
        const bool isButton = i >= WIN_MARIO_CURSOR_CONTROLS;
        const f32 x = at.get_x() + (isButton ? BUTTON_REACH : 0.0f);
        const f32 away = hypotf((s_At.x - x) * (isButton ? 0.35f : 1.0f), s_At.y - at.get_y());
        if (away < distance) {
            distance = away;
            nearest = i;
        }
    }
    if (nearest >= 0 && nearest != wp->marioCursor) {
        winMarioCursorMove(wp, wp->marioCursor, nearest);
    }
    return nearest >= 0;
}

bool PointAtParty(WinWork* wp, bool isClick) {
    if (wp->partyCount == 0 || wp->partyTimer > 0.0f) {
        return false;
    }
    ui::Layer& menu = g_WinModel.m_Menus[WIN_MENU_PARTY];
    for (s32 i = 0; i < wp->partySkillCount; i++) {
        if (IsOn(GetPartSpot(menu, ("Lct_Skill" + std::to_string(i + 1)).c_str(), "Lct_C_"), 20.0f, SKILL_WIDTH, SKILL_HEIGHT * 0.5f)) {
            if (wp->partyState == WIN_PARTY_STATE_WHEEL) {
                wp->partyState = WIN_PARTY_STATE_SKILL;
                winPartySkillCursor(wp, -1, i);
                winPartyChangeButtons(wp, true);
                Play("SE_SYS_Menu_Party_Cursor_In");
            } else if (i != wp->partySkill) {
                winPartySkillCursor(wp, wp->partySkill, i);
                Play("SE_SYS_Menu_Cursor_S");
            }
            wp->partySkill = i;
            return true;
        }
    }
    // The wheel of partners: its middle is the one in front, and beside it the wheel turns.
    if (fabsf(s_At.x - WHEEL_X) > WHEEL_WIDTH * 0.5f || fabsf(s_At.y - WHEEL_Y) > WHEEL_HEIGHT * 0.5f) {
        return false;
    }
    if (wp->partyState == WIN_PARTY_STATE_SKILL) {
        if (isClick) {
            Play("SE_SYS_Menu_Party_Cursor_Out");
            wp->partyState = WIN_PARTY_STATE_WHEEL;
            winPartySkillCursor(wp, wp->partySkill, -1);
            winPartyChangeButtons(wp, false);
        }
        return false;
    }
    if (fabsf(s_At.x - WHEEL_X) <= WHEEL_FRONT * 0.5f) {
        return true;
    }
    if (isClick) {
        bindings::Press(s_At.x < WHEEL_X ? hid::PAD_LEFT : hid::PAD_RIGHT);
    }
    return false;
}

bool PointAtSort(WinWork* wp) {
    ui::Layer* sort = ui::g_Manager->findBind("Wdw_Sort");
    if (sort == nullptr || sort->m_Parts.empty()) {
        return false;
    }
    for (s32 i = 0; i < wp->sortCount; i++) {
        // (the buttons of a window with two are the 1st and 2nd of its other set: winSortButtonName in win_root.cpp)
        const std::string button = "Lct_Btn" + std::to_string(wp->sortCount) + "_" + std::to_string(i + 1);
        if (!IsOn(GetPartSpot(*sort, button.c_str(), "Lct_C_"), 30.0f, SORT_WIDTH, SORT_HEIGHT * 0.5f)) {
            continue;
        }
        if (i != wp->sortCursor) {
            wp->sortCursor = i;
            Play("SE_SYS_Menu_Cursor");
            for (s32 other = 0; other < wp->sortCount; other++) {
                sort->playPartAnim(("Lct_Btn" + std::to_string(wp->sortCount) + "_" + std::to_string(other + 1)).c_str(),
                                   other == i ? "Btn_Common_Sort_Select" : "Btn_Common_Sort_Default", 0, false, false, false);
            }
        }
        return true;
    }
    return false;
}

bool PointAtItems(WinWork* wp) {
    const s32 list = wp->itemList;
    const bool isInList = wp->itemState == WIN_ITEM_STATE_LIST;
    if (list == WIN_ITEM_LIST_MAIL) {
        if (wp->itemState == WIN_ITEM_STATE_TABS || wp->itemState == WIN_ITEM_STATE_MAIL) {
            for (s32 i = 0; i < WIN_MAIL_UNIT_COUNT; i++) {
                ui::Layer& unit = g_WinModel.m_MailUnits[i];
                const s32 mail = wp->mailTop + i - 1;
                if (unit.m_Model == nullptr || unit.m_Model->m_Obj->isHidden() || mail < 0 || mail >= wp->mailCount ||
                    !IsOn(GetSpot(unit, "Lct_C_"), 20.0f, MAIL_WIDTH, MAIL_HEIGHT * 0.5f)) {
                    continue;
                }
                if (wp->itemState == WIN_ITEM_STATE_TABS || wp->mailSelect != mail) {
                    wp->itemState = WIN_ITEM_STATE_MAIL;
                    wp->mailSelect = mail;
                    winItemCursorSe(list);
                }
                return true;
            }
        }
    } else if (isInList || wp->itemState == WIN_ITEM_STATE_TABS) {
        const s32 count = std::min(winItemListCount(wp, list), WIN_ITEM_UNIT_COUNT);
        const s32 first = wp->itemTop[list] * 2, end = std::min(first + ITEM_ROWS * 2, count);
        for (s32 i = first; i < end; i++) {
            if (!IsOn(GetSpot(g_WinModel.m_ItemUnits[list][i], "Lct_C_"), 20.0f, ITEM_WIDTH, ITEM_HEIGHT * 0.5f)) {
                continue;
            }
            if (!isInList || i != wp->itemCursor[list]) {
                winItemCursorMove(wp, isInList ? wp->itemCursor[list] : -1, i);
                wp->itemCursor[list] = i;
                wp->itemState = WIN_ITEM_STATE_LIST;
                isInList ? Play("SE_SYS_Menu_Cursor_S") : winItemCursorSe(list);
            }
            return true;
        }
    } else {
        return false;
    }
    // The three lists' buttons: the pointer over one shows its list, as the cursor does.
    for (s32 i = 0; i < 3; i++) {
        if ((i == WIN_ITEM_LIST_MAIL && wp->mailCount == 0) ||
            !IsOn({ITEM_TAB_X, ITEM_TAB_Y - ITEM_TAB_STEP * static_cast<f32>(i), true}, ITEM_TAB_WIDTH * 0.5f, ITEM_TAB_WIDTH * 0.5f, ITEM_TAB_HEIGHT * 0.5f)) {
            continue;
        }
        if (isInList) {
            winItemCursorMove(wp, wp->itemCursor[list], -1);
            wp->itemState = WIN_ITEM_STATE_TABS;
            winItemCursorOutSe();
        } else if (wp->itemState == WIN_ITEM_STATE_MAIL) {
            bindings::Press(hid::PAD_LEFT);
        } else if (i != list) {
            s_Steps = i < list ? WIN_KEY_STICK_UP : WIN_KEY_STICK_DOWN;
        }
        s_IsWalking = i != list;
        return false;  // (A does nothing there; a click goes into the list)
    }
    return false;
}

bool PointAtBadges(WinWork* wp) {
    const bool isWorn = wp->badgeState == WIN_BADGE_STATE_WINDOW;
    if (!isWorn && wp->badgeState != WIN_BADGE_STATE_LIST) {
        return false;
    }
    const s32 rows = isWorn ? 7 : 8;
    s32 count = 0;
    if (isWorn) {
        count = wp->badgeEntryCount;
    } else {
        while (count < pouch::BADGE_COUNT && pouch::g_PouchData->haveBadges[count] != "ITEM_NULL") {
            count++;
        }
    }
    for (s32 i = wp->badgeTop[isWorn]; i < std::min(wp->badgeTop[isWorn] + rows, count); i++) {
        ui::Layer& unit = (isWorn ? g_WinModel.m_BadgeWindowUnits : g_WinModel.m_BadgeUnits)[i % WIN_BADGE_UNIT_COUNT];
        if (!IsOn(GetSpot(unit, "Lct_C_"), 20.0f, isWorn ? WORN_WIDTH : BADGE_WIDTH, BADGE_HEIGHT * 0.5f)) {
            continue;
        }
        s32& cursor = wp->badgeCursor[isWorn];
        if (i != cursor) {
            pouch::g_PouchData->newBadge[isWorn ? wp->badgeEntries[cursor].slot : cursor] = false;
            winBadgeCursorMove(wp, isWorn, cursor, i);
            cursor = i;
            Play("SE_SYS_Menu_Cursor_S");
        }
        return true;
    }
    return false;
}

/** A list of the Journal whose rows are `units`, `columns` to a row, the first of them entry `first`. */
bool PointAtUnits(ui::Layer* units, s32 unitCount, s32 first, s32 count, s32 columns, s32 cursor, f32 left, f32 right, f32 height) {
    for (s32 i = 0; i < unitCount; i++) {
        const s32 entry = first + i;
        if (entry < 0 || entry >= count || units[i].m_Model == nullptr || units[i].m_Model->m_Obj->isHidden() ||
            !IsOn(GetSpot(units[i], "Lct_C_"), left, right, height * 0.5f)) {
            continue;
        }
        Walk(cursor, entry, columns);
        return true;
    }
    return false;
}

/** The map: the hand goes to the place that is nearest to the pointer, if one is near. */
bool PointAtMap(WinWork* wp) {
    if (wp->logMapState != WIN_LOG_MAP_STATE_MOVE || wp->logMapOpen) {
        return false;
    }
    f32 distance = MAP_REACH;
    Spot nearest;
    for (const auto& entry : wp->logEntries) {
        // (this layout has no parts, so GetSpot would find nothing)
        const gfx::lct::Locator* const locator = g_WinModel.m_LogMapWorld.findLocator(entry.locator);
        if (locator == nullptr) {
            continue;
        }
        const Spot place = {locator->m_WorldPos.GetX(), locator->m_WorldPos.GetY(), true};
        const f32 away = hypotf(s_At.x - place.x, s_At.y - place.y);
        if (away < distance) {
            distance = away;
            nearest = place;
        }
    }
    if (nearest.isThere) {
        winLogMapScrollSet(wp, math::Vec3(nearest.x, nearest.y, 0.0f));
    }
    return false;  // (A does nothing on the map)
}

/** The ring of stars: a click beside the one in front turns it, one on that star is A. */
bool PointAtStones(bool isClick) {
    if (fabsf(s_At.x) <= STONE_FRONT) {
        return true;
    }
    if (isClick) {
        bindings::Press(s_At.x < 0.0f ? hid::PAD_LEFT : hid::PAD_RIGHT);
    }
    return false;
}

/** The memo: a click on a page's sign turns to it, page by page; the lists beside them are gone into by pointing. */
bool PointAtMemo(WinWork* wp, bool isClick) {
    static s32 s_WantedPage = -1;
    if (s_WantedPage >= 0 && !isClick && wp->memoState == WIN_MEMO_STATE_PAGE) {
        Walk(wp->memoPage, s_WantedPage, 1);
        s_WantedPage = s_IsWalking ? s_WantedPage : -1;
        return false;
    }
    s_WantedPage = -1;
    const bool isStarPiece = wp->memoPage == 2, isShine = wp->memoPage == 3;
    if (wp->memoState == WIN_MEMO_STATE_DETAIL) {
        return false;
    }
    if (isStarPiece || isShine) {
        ui::Layer* rows = isStarPiece ? g_WinModel.m_MemoStarPieceButtons : g_WinModel.m_MemoShineButtons;
        const s32 count = static_cast<s32>((isStarPiece ? wp->memoStarPieces : wp->memoShines).size());
        const s32 cursor = isStarPiece ? wp->memoStarPieceIndex : wp->memoShineIndex;
        const s32 first = (isStarPiece ? wp->memoStarPieceRow : wp->memoShineRow) - 1;
        // (the first and the last button lie outside the window while the list rests)
        if (PointAtUnits(rows + 1, WIN_MEMO_BUTTON_COUNT - 2, first + 1, count, 1, cursor, 20.0f, MEMO_WIDTH, MEMO_HEIGHT)) {
            if (wp->memoState == WIN_MEMO_STATE_PAGE) {
                s_Steps = 0;
                s_IsWalking = true;
                bindings::Press(hid::PAD_RIGHT);
                return false;
            }
            return true;
        }
    }
    const Spot sign = GetSpot(g_WinModel.m_LogMemo, "Lct_C_Category");
    if (!isClick || !sign.isThere || s_At.x < sign.x - 40.0f || s_At.x > sign.x + MEMO_SIGN_WIDTH) {
        return false;
    }
    if (wp->memoState == WIN_MEMO_STATE_LIST) {
        bindings::Press(hid::PAD_LEFT);
        return false;
    }
    const s32 page = wp->memoPage + static_cast<s32>(roundf((sign.y - s_At.y) / MEMO_SIGN_HEIGHT));
    const bool hasRequests = pouch::g_Switch->getGswf("GSWF_IRI_1ST"), hasFortunes = pouch::g_Switch->getGswf("GSWF_EVT_URANAISI_FIRST");
    if (page != wp->memoPage && page <= MEMO_PAGES - 1 && hasFortunes && page >= (hasRequests ? 0 : 1)) {
        s_WantedPage = page;
        s_IsWalking = true;  // (asked again in the next frame)
    }
    return false;
}

/** The chapters of the two galleries, two to a row. */
bool PointAtChapters(s32 chapter) {
    return PointAtUnits(g_WinModel.m_GalleryButtons, WIN_GALLERY_BUTTON_COUNT, 0, WIN_GALLERY_BUTTON_COUNT, 2, chapter, 20.0f, JOURNAL_WIDTH, JOURNAL_HEIGHT);
}

bool PointAtArt(WinWork* wp, bool isClick) {
    if (wp->galleryState == WIN_ART_STATE_CHAPTER) {
        return PointAtChapters(wp->artChapter);
    }
    if (wp->galleryState == WIN_ART_STATE_LIST) {
        const auto& list = wp->artLists[wp->artChapter];
        return PointAtUnits(g_WinModel.m_ArtUnits, WIN_ART_UNIT_COUNT, list.row * 4 - 4, wp->galleryCount, 4, list.cursor, 5.0f,
                            ART_WIDTH, ART_HEIGHT);
    }
    // A picture fills the screen: its left part is the one before, its right part the next.
    if (wp->galleryState == WIN_ART_STATE_VIEW && !wp->artZoomed && isClick && fabsf(s_At.x) > ART_SIDES) {
        bindings::Press(s_At.x < 0.0f ? hid::PAD_L : hid::PAD_R);
    }
    return false;
}

bool PointAtSounds(WinWork* wp) {
    if (wp->galleryState == WIN_SOUND_STATE_CHAPTER) {
        return PointAtChapters(wp->soundChapter);
    }
    const auto& list = wp->soundLists[wp->soundChapter];
    return PointAtUnits(g_WinModel.m_SoundButtons, WIN_SOUND_BUTTON_COUNT, list.row - 1, wp->galleryCount, 1, list.cursor, 20.0f, SOUND_WIDTH, SOUND_HEIGHT);
}

bool PointAtJournal(WinWork* wp, bool isClick) {
    switch (wp->logState) {
    case WIN_LOG_STATE_PAGES:
        for (s32 i = 0; i < wp->logTextCount; i++) {
            if (wp->logTexts[i].enabled && IsOn(GetSpot(g_WinModel.m_LogButtons[i], "Lct_C_"), 20.0f, JOURNAL_WIDTH, JOURNAL_HEIGHT * 0.5f)) {
                Walk(wp->logCursor, i, 2);
                return true;
            }
        }
        return false;
    case WIN_LOG_STATE_ENEMY:
        for (s32 i = wp->logEnemyTop * 16; i < std::min(wp->logEnemyTop * 16 + 16, wp->logEnemyCount); i++) {
            char name[0x20];
            snprintf(name, sizeof(name), "Lct_EnemyNum%02d", i % 16 + 1);
            if (IsOn(GetSpot(g_WinModel.m_LogListEnemy, name), 20.0f, ENEMY_WIDTH, ENEMY_HEIGHT * 0.5f)) {
                Walk(wp->logEnemyCursor, i, 8, true);
                return true;
            }
        }
        return false;
    case WIN_LOG_STATE_BADGE:
        return PointAtUnits(&g_WinModel.m_LogListUnits[7], 21, wp->logBadgeView.top * 7, wp->logBadgeCount, 7, wp->logBadgeView.cursor,
                            UNIT_SIZE * 0.5f, UNIT_SIZE * 0.5f, UNIT_SIZE);
    case WIN_LOG_STATE_FOOD:
        return PointAtUnits(&g_WinModel.m_LogListUnits[7], 21, wp->logFoodView.top * 7, wp->logFoodCount, 7, wp->logFoodView.cursor,
                            UNIT_SIZE * 0.5f, UNIT_SIZE * 0.5f, UNIT_SIZE);
    case WIN_LOG_STATE_MAP: return PointAtMap(wp);
    case WIN_LOG_STATE_STONE: return PointAtStones(isClick);
    case WIN_LOG_STATE_MEMO: return PointAtMemo(wp, isClick);
    case WIN_LOG_STATE_ART: return PointAtArt(wp, isClick);
    case WIN_LOG_STATE_SOUND: return PointAtSounds(wp);
    default:
        return false;
    }
}

}  // namespace

Spot GetPointer(const input::Mouse& mouse, const ui::Layer& layer) {
    Spot at;
    gfx::SceneObj* scene = layer.m_Model != nullptr && layer.m_Model->m_Obj != nullptr ? layer.m_Model->m_Obj->m_Scene : nullptr;
    math::Vec3 middle, corner;
    if (scene == nullptr || scene->m_Camera == nullptr || !scene->m_Camera->calcScreenPos(&middle, math::Vec3(0.0f, 0.0f, 0.0f)) ||
        !scene->m_Camera->calcScreenPos(&corner, math::Vec3(500.0f, 500.0f, 0.0f))) {
        return at;
    }
    const f32 width = corner.get_x() - middle.get_x(), height = corner.get_y() - middle.get_y();
    if (width == 0.0f || height == 0.0f) {
        return at;
    }
    at.x = (mouse.x - middle.get_x()) / width * 500.0f;
    at.y = (mouse.y - middle.get_y()) / height * 500.0f;
    at.isThere = true;
    return at;
}

namespace {

/** Where a list's scroll bar was as it was last set, in halves of the picture from its middle. */
struct Bar {
    f32 x = 0.0f, y = 0.0f;
    s32 rows = 0;  // that it goes over; 0: they are all shown
};
const s32 BARS = 4;  // a page can have several, such as one for each kind of item
Bar s_Bars[BARS];
s32 s_NextBar = 0;
const f32 BAR_REACH_X = 0.035f, BAR_HALF_HEIGHT = 0.6f;

}  // namespace

bool IsMapUp() { return g_WinWork.openStep == WIN_OPEN_STEP_RUN && g_WinWork.logMapState == WIN_LOG_MAP_STATE_MOVE && !g_WinWork.logMapOpen; }

f32 GetRowsAtBar(f32 x, f32 y) {
    // The one set last counts: the bars of two pages can be at the same place.
    for (s32 i = 1; i <= BARS; i++) {
        const Bar& bar = s_Bars[(s_NextBar + BARS - i) % BARS];
        if (bar.rows > 0 && fabsf(x - bar.x) <= BAR_REACH_X && fabsf(y - bar.y) <= BAR_HALF_HEIGHT) {
            return static_cast<f32>(bar.rows) / BAR_HALF_HEIGHT;
        }
    }
    return 0.0f;
}

bool PointAtStartMenu(const input::Mouse& mouse, bool* isOnPlace) {
    WinWork* wp = &g_WinWork;
    s_Steps = 0;
    s_IsWalking = false;
    if (wp->openStep != WIN_OPEN_STEP_RUN || wp->state < WIN_STATE_MENU || wp->state >= WIN_STATE_CLOSE ||
        wp->sheets[0].state != WIN_SHEET_STATE_SHOWN || (wp->flags & WIN_HIDDEN) != 0) {
        return false;
    }
    static bool s_WasOn = false;
    static bool s_IsHeld = false;  // a walk that isn't over
    const bool isClick = mouse.clicks[input::Mouse_Left] > 0;
    s_At = GetPointer(mouse, g_WinModel.m_Common);
    if (!s_At.isThere || !mouse.isOverPicture || (!mouse.hasMoved && !isClick && !s_IsHeld)) {
        *isOnPlace = s_WasOn;
        return true;
    }
    s_WasOn = false;
    if (sheet_keys::PointAt(s_At.x, s_At.y, isClick)) {
        *isOnPlace = false;  // (the key does its own work; it isn't the A Button's)
        return true;
    }
    const s32 menu = wp->sheets[0].menu;
    const bool isSorting = wp->sortState != WIN_SORT_STATE_CLOSED;
    if (isSorting) {
        s_WasOn = PointAtSort(wp);
    } else if (IsPageAtRest(wp) && PointAtTab(wp, isClick)) {
    } else if (menu == WIN_MENU_MARIO) {
        s_WasOn = wp->marioState == 0 && PointAtMario(wp);
    } else if (menu == WIN_MENU_PARTY) {
        s_WasOn = wp->partyState <= WIN_PARTY_STATE_SKILL && PointAtParty(wp, isClick);
    } else if (menu == WIN_MENU_ITEM) {
        s_WasOn = PointAtItems(wp);
    } else if (menu == WIN_MENU_BADGE) {
        s_WasOn = PointAtBadges(wp);
    } else if (menu == WIN_MENU_LOG) {
        s_WasOn = PointAtJournal(wp, isClick);
    }
    s_IsHeld = s_IsWalking;
    *isOnPlace = s_WasOn;
    return true;
}

}  // namespace menu_mouse
}  // namespace pce

void pce_PointMenu(ui::hud::WinWork* wp) {
    using namespace pce::menu_mouse;
    if (s_Steps != 0 && wp->stickRepeat == 0) {
        wp->stickRepeat = s_Steps;
    }
    s_Steps = 0;
}

void pce_NoteScrollBar(const ui::BindModel* model, s32 count, s32 visible) {
    using namespace pce::menu_mouse;
    const gfx::SceneObj* const scene = model != nullptr && model->m_Obj != nullptr ? model->m_Obj->m_Scene : nullptr;
    math::Vec3 place;
    if (scene == nullptr || scene->m_Camera == nullptr ||
        !scene->m_Camera->calcScreenPos(&place, math::Vec3(model->m_Translate[0], model->m_Translate[1], model->m_Translate[2]))) {
        return;
    }
    const Bar bar = {place.get_x(), place.get_y(), count > visible ? count : 0};
    for (Bar& other : s_Bars) {
        if (fabsf(other.x - bar.x) < 0.01f && fabsf(other.y - bar.y) < 0.01f) {
            other = bar;
            return;
        }
    }
    s_Bars[s_NextBar] = bar;
    s_NextBar = (s_NextBar + 1) % BARS;
}
