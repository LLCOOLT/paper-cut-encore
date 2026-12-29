// The choices and the explanations of the menus for "Read text aloud" (Paper Cut's: settings/features/speech.cpp), read as the
// cursor moves. The message windows' pages come to it from features/paper_cut/comfort_pages.cpp.
#include "speech.h"

#include <algorithm>
#include <iterator>
#include <string>

#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "hud/hud.h"
#include "menu_mouse/menu_mouse.h"
#include "message_pages/message_pages.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "msg/pm2.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/settings_tab.h"
#include "paper_cut/text_tags.h"
#include "pause_tabs/wardrobe_page.h"
#include "port/scene_describe.h"
#include "port/speech.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/message_window.h"
#include "ui/hud/select_window.h"
#include "ui/hud/selector.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"
#include "ui/manager.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

using pce::shared::ToUtf8;

namespace {

enum { READ_OFF, READ_MESSAGES, READ_ALL };  // the choices of Paper Cut's "tts"
const pce::paper_cut::Setting s_Read("tts");

/** The row that the cursor of an open selection is on. */
std::u16string GetRow(ui::hud::Selector* selector) {
    if (selector == nullptr || selector->m_State != ui::hud::Selector::STATE_CHOOSE || !selector->m_Opened) {
        return u"";
    }
    // The cells are the offered choices, in the order of the rows.
    const s32 row = selector->m_CursorRow;
    if (row < 0 || row >= std::min(selector->m_RowCount, ui::hud::Selector::ROW_COUNT + 0)) {
        return u"";
    }
    const ui::hud::Selector::Row& shown = selector->m_Rows[row];
    std::u16string text;
    for (s32 i = 0; i < std::min(shown.m_Length, 0x80) && shown.m_Text[i] != 0; i++) {
        if (shown.m_Text[i] == 0x0e) {
            i += i + 3 < 0x80 ? 3 + shown.m_Text[i + 3] / 2 : 3;  // a command: its group, its number, the bytes of its values
        } else if (shown.m_Text[i] == 0x0f) {
            i += 2;
        } else {
            text += shown.m_Text[i];
        }
    }
    return text;
}

std::u16string FindChoice() {
    if (const ui::hud::UseItem* const window = ui::g_Manager != nullptr ? ui::g_Manager->m_UseItem : nullptr;
        window != nullptr && window->m_Busy == ui::hud::USE_ITEM_CHOOSE && pouch::g_PouchData != nullptr) {
        // Who gets the item, and the HP and FP they have.
        const pouch::PouchData& pouch = *pouch::g_PouchData;
        const s32 row = window->m_CursorRow;
        const ui::hud::UseItemParty* const party = row > 0 && row <= 7 ? window->m_PartySlots[row - 1] : nullptr;
        if (row == 0) {
            return pce::hud::GetGameText("name_mario") + pce::features::ToWide(". HP " + std::to_string(pouch.hp) + " / " + std::to_string(pouch.maxHp) + ", FP " +
                                                                               std::to_string(pouch.fp) + " / " + std::to_string(pouch.maxFp));
        }
        if (party != nullptr) {
            return pce::hud::GetGameText(party->name) + pce::features::ToWide(". HP " + std::to_string(pouch.party[party->party].hp) + " / " +
                                                                              std::to_string(pouch.party[party->party].maxHp));
        }
    }
    if (msg::g_Manager != nullptr) {
        for (msg::Message& message : msg::g_Manager->m_Messages) {
            const std::u16string row = GetRow(message.m_Selector);
            if (!row.empty()) {
                return row;
            }
        }
    }
    if (ui::hud::g_MessageWindowManager != nullptr) {
        for (const ui::hud::MessageWindow& window : ui::hud::g_MessageWindowManager->m_Windows) {
            const std::u16string row = (window.m_Flags & ui::hud::MessageWindow::FLAG_OPEN) != 0 ? GetRow(window.m_Selector) : u"";
            if (!row.empty()) {
                return row;
            }
        }
    }
    return u"";
}

/** The coins that the chosen row of a shop's list costs or brings, as its window shows them; -1: none. */
s32 GetCoins(const wld::fld::item::ItemData& item) {
    const ui::hud::SelectWork* const work = pce::menu_mouse::GetOpenSelect();
    if (work == nullptr || work->cursor < 0 || work->cursor >= work->itemCount) {
        return -1;
    }
    switch (work->getKindIndex()) {
    case ui::hud::WINMGR_SELECT_SHOP_SELL:
    case ui::hud::WINMGR_SELECT_MODE_BADGESELL: return item.tradePrice;
    case ui::hud::WINMGR_SELECT_MODE_BADGEBUY: return item.price;
    case ui::hud::WINMGR_SELECT_MODE_BOTTAKURUCHANGE:
    case ui::hud::WINMGR_SELECT_MODE_BOTTAKURU100:
    case ui::hud::WINMGR_SELECT_MODE_BOTTAKURU_WIN:
    case ui::hud::WINMGR_SELECT_MODE_BOTTAKURU_DOU: return work->items[work->cursor].value;
    default: return -1;
    }
}

/** Puts a text of Paper Cut's language files together. */
template <typename... Args>
std::u16string Fill(const char* english, Args... args) {
    char text[600];
    snprintf(text, sizeof(text), portTrGame(english), args...);
    return pce::features::ToWide(text);
}

/** The item under the cursor of the Start menu's Gear or Badges page. The explanation there comes without it. */
const wld::fld::item::ItemData* GetItemOfMenu() {
    const ui::hud::WinWork& menu = ui::hud::g_WinWork;
    if (menu.openStep != ui::hud::WIN_OPEN_STEP_RUN || (menu.sheets[0].menu != ui::hud::WIN_MENU_ITEM && menu.sheets[0].menu != ui::hud::WIN_MENU_BADGE)) {
        return nullptr;
    }
    return menu.menuTextMenu > 0 ? wld::fld::data::GetItemData(menu.menuTextMenu) : nullptr;
}

/** The name of a row's item, with the BP it needs and its price. */
std::u16string GetItemWords(const wld::fld::item::ItemData& item, s32 bp) {
    const std::u16string name = pce::hud::GetGameText(item.labelName);
    if (name.empty()) {
        return name;
    }
    std::u16string text = name;
    const s32 coins = GetCoins(item);
    if (coins >= 0) {
        text = Fill("%s: %d coins", ToUtf8(name).c_str(), static_cast<int>(coins));
    }
    if (bp > 0) {
        return Fill("%s, %d BP. %s", ToUtf8(text).c_str(), static_cast<int>(bp), "");
    }
    return text + u". ";
}

std::u16string s_Question;  // what stands over the rows of a list, until it is read

/** A list to choose from comes in or goes: the item it is about is explained then as well, without its price. */
bool IsSelectMoving() {
    const ui::hud::SelectWindow* const window = ui::g_Manager != nullptr ? ui::g_Manager->m_SelectWindow : nullptr;
    const ui::hud::SelectWork* const work = window != nullptr ? window->m_Work : nullptr;
    return work != nullptr && work->itemCount > 0 && (work->flags & ui::hud::WORK_CLOSED) == 0 && work->step != ui::hud::SELECT_STEP_SELECT &&
           work->step < ui::hud::SELECT_STEP_END;
}

/** The Start menu opens or turns its page: what its windows say now is of the page before, or comes too early for the title. */
bool IsTurning() {
    const ui::hud::WinWork& menu = ui::hud::g_WinWork;
    return menu.openStep == ui::hud::WIN_OPEN_STEP_LOAD ||
           (menu.openStep == ui::hud::WIN_OPEN_STEP_RUN && menu.sheets[0].state != ui::hud::WIN_SHEET_STATE_SHOWN);
}

/** The title of the Start menu's tab that was opened just now. */
std::u16string TakeTab() {
    static s32 s_Tab = -1;
    const ui::hud::WinWork& menu = ui::hud::g_WinWork;
    if (menu.openStep != ui::hud::WIN_OPEN_STEP_RUN || menu.sheets[0].state != ui::hud::WIN_SHEET_STATE_SHOWN) {
        s_Tab = menu.openStep != ui::hud::WIN_OPEN_STEP_RUN ? -1 : s_Tab;
        return u"";
    }
    const s32 tab = menu.sheets[0].menu;
    if (tab == s_Tab) {
        return u"";
    }
    s_Tab = tab;
    return pce::features::ToWide(speech::GetSpoken(("MainMenuCommon_Tab_0" + std::to_string(tab + 1)).c_str()));  // (as on the sign)
}

/** What the explanation window of the menus and lists shows, with the name of the item it is about. */
std::u16string FindExplanation() {
    const ui::hud::Explain* explain = ui::g_Manager != nullptr ? ui::g_Manager->m_Explain : nullptr;
    if (explain == nullptr || !explain->m_Shown) {
        return u"";
    }
    std::u16string text;
    if (explain->m_Owner != nullptr) {
        text = GetItemWords(*static_cast<const wld::fld::item::ItemData*>(explain->m_Owner), explain->m_NeedBp);
    } else if (const wld::fld::item::ItemData* const item = GetItemOfMenu()) {
        text = GetItemWords(*item, item->needBp);
    } else if (!explain->m_Texts[1].empty()) {
        // The Journal's lists and map: the name stands in the page, and is the second text here.
        text = pce::features::ToWide(speech::GetSpoken(explain->m_Texts[1].c_str()));
        text = explain->m_NeedBp > 0 ? Fill("%s, %d BP. %s", ToUtf8(text).c_str(), static_cast<int>(explain->m_NeedBp), "") : text + u". ";
    }
    for (s32 i = 0; i < 3; i += 2) {
        const std::string& label = explain->m_Texts[i];
        text += label.empty() ? u"" : pce::features::ToWide(speech::GetSpoken(label.c_str())) + u" ";
    }
    return text;
}

void ReadMenus() {
    const s32 TAB_WAIT = 12;
    static std::u16string s_Last, s_Tab;
    static s32 s_TabFrames = 0;
    const std::u16string tab = TakeTab();
    if (!tab.empty()) {
        s_Tab = tab;  // said with the first row of its page, or alone when none shows
        s_TabFrames = 0;
        s_Last.clear();
    }
    if (pce::game_ui::IsSheetOpen() || pce::game_ui::IsListOpen() || pce_IsPaperCutSettingsUp() ||
        pce::wardrobe_page::IsOpen() || (ui::hud::g_WinWork.openStep == ui::hud::WIN_OPEN_STEP_RUN && ui::hud::g_WinWork.sheets[0].menu == ui::hud::WIN_MENU_SETTING)) {
        s_Last.clear();  // (those pages say their rows themselves)
        s_Tab.clear();
        return;
    }
    if (IsTurning()) {
        return;
    }
    const std::u16string choice = FindChoice();
    if (!choice.empty() && !s_Question.empty()) {
        s_Last = choice;
        portSpeechMenuAgain();
        portSpeechMenu(ToUtf8(s_Question + u" " + choice).c_str());
        s_Question.clear();
        return;
    }
    if (!s_Question.empty() && message_pages::IsOptionsPageWaiting()) {
        portSpeechMenuAgain();
        portSpeechMenu(ToUtf8(s_Question).c_str());
        s_Question.clear();
        return;
    }
    if (choice.empty() && IsSelectMoving()) {
        return;
    }
    std::u16string text = choice.empty() ? FindExplanation() : choice;
    if (text == s_Last && (s_Tab.empty() || ++s_TabFrames < TAB_WAIT)) {
        return;
    }
    // The question over the choices is read to its end before its first choice.
    if (s_Last.empty() && !choice.empty() && portSpeechBusy()) {
        return;
    }
    if (s_Last.empty()) {
        portSpeechMenuAgain();  // a list opened again on the row it was left on
    }
    s_Last = text;
    if (!s_Tab.empty()) {
        text = s_Tab + u". " + text;
        s_Tab.clear();
    }
    if (!text.empty()) {
        std::replace(text.begin(), text.end(), u'\n', u' ');
        portSpeechMenu(ToUtf8(text).c_str());
    }
}

pce::features::EachFrame s_Frame([] {
    if (s_Read.Get() == READ_ALL) {
        ReadMenus();
    }
});

}  // namespace

bool speech::IsReading() { return s_Read.Get() != READ_OFF; }
void speech::Say(const std::u16string& text) { portSpeechSay(ToUtf8(text).c_str()); }
void speech::SetQuestion(const std::u16string& text) {
    if (s_Read.Get() == READ_MESSAGES) {
        Say(text);  // (the rows under it aren't read then)
        return;
    }
    s_Question = text;
    std::replace(s_Question.begin(), s_Question.end(), u'\n', u' ');
}
void speech::Describe(const std::u16string& text) { portSpeechDescribe(ToUtf8(text).c_str()); }
bool speech::IsSpeaking() { return portSpeechBusy() != 0; }

std::string speech::GetSpoken(const char* label) {
    if (msg::g_Manager == nullptr || label == nullptr || *label == 0 || msg::g_Manager->getText(label) == nullptr) {
        return std::string();
    }
    // (the game's plain copy of a text leaves out its numbers, and its line breaks too, so that two words become one)
    char16_t words[0x400] = {};
    msg::pm2::InsertValues values;
    msg::pm2::ExpandText(values, words, static_cast<s32>(sizeof(words)), label);
    return pce::paper_cut::ToSpoken(words, std::size(words));
}
