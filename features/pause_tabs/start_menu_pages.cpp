// What Paper Cut adds to the Start menu's own pages: who is played and the Wardrobe on Mario's, the friends on the partners',
// the storage and the item wheel on the items', the loadouts on the badges', and its own books on the Journal's.
// The keys are the menu's own buttons (sheet_keys.h), the friends one of the game's lists, and the books have the Journal's
// eight buttons for as long as they are shown.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "encore/features.h"
#include "encore/pause_tabs.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "gfx/lct/locator.h"
#include "hid/manager.h"
#include "msg/text_writer.h"
#include "paper_cut/loadouts_list.h"
#include "paper_cut/comfort_setting.h"
#include "new_items/items.h"
#include "paper_cut/linked_face_icon.h"
#include "paper_cut/linked_health.h"
#include "paper_cut/linked_members.h"
#include "paper_cut/luigi_join.h"
#include "paper_cut/setting_rows.h"
#include "paper_cut/settings_tab.h"
#include "paper_cut/text_tags.h"
#include "pce/touch.h"
#include "linked_logs/linked_logs.h"
#include "port/char_pack.h"
#include "port/brothers.h"
#include "port/luigi.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/pou.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "sheet_keys.h"
#include "snd/snd.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"
#include "ui/ui.h"
#include "wardrobe_page.h"

void pce_OpenItemStorage();

namespace {

using namespace pce;
using namespace ui::hud;
using features::GetText;

const s32 TURN_CLOSE = -2;

/** A tab that was pressed while a page of ours had the mouse and the fingers. */
s32 s_PressedTab = -1;

/** The buttons in a text of ours become the game's pictures of them. */
std::u16string ToTags(const std::u16string& text) { return paper_cut::ToGameText(shared::ToUtf8(text).c_str()); }

/** The right stick pressed in: all the menu's other buttons have work on the pages of the items and the badges. */
bool IsStickPressed() { return hid::g_Manager != nullptr && (hid::g_Manager->m_PadTrigger & hid::PAD_STICK_R) != 0; }

/** Paper Cut's row "Dress up in the Start menu": the keys for who is played and what they wear. */
bool HasDressKeys() {
    static const paper_cut::Setting s_Keys("dress_up");
    return s_Keys.IsOn();
}

void OpenWardrobe(const char* section) {
    game_ui::Play(game_ui::SOUND_CHOOSE);
    wardrobe_page::Open(section);
}

std::u16string Tr(const char* english) { return paper_cut::ToGameText(portTrGame(english)); }

/** Everybody the settings page offers to play as, the one who is played ticked, and Brothers mode; or why it has to stay as it is. */
std::vector<game_ui::ListRow> GetHeroes() {
    std::vector<game_ui::ListRow> rows;
    PortSettingsControl heroes, packs, brothers;
    if (paper_cut::FindChoiceRow("play_as", &heroes)) {
        const char* const why = paper_cut::GetSettingLock(heroes);
        for (int i = 0; i < heroes.count; i++) {
            if (portSettingChoiceOff(heroes.value, i) != nullptr) {
                continue;
            }
            game_ui::ListRow row;
            row.name = paper_cut::ToGameText(portTrGameNoPlayAs(heroes.choices[i]));
            row.isChecked = *heroes.value == i;
            row.isDim = why != nullptr;
            row.help = Tr(why != nullptr ? why : "{A} plays as this hero from now on.");
            row.choose = [heroes, i] { paper_cut::SetSettingRow(heroes, i); };
            rows.push_back(row);
        }
    }
    // Without it the list would call the hero Mario while a pack is worn over him.
    if (portCharPackCount() > 0 && paper_cut::FindChoiceRow("character_pack", &packs)) {
        rows.push_back(paper_cut::MakeSettingRow(packs));
    }
    if (paper_cut::FindChoiceRow("brothers_mode_choice", &brothers)) {
        game_ui::ListRow row = paper_cut::MakeSettingRow(brothers);
        row.name = Tr("Brothers mode");
        if (!row.isDim && *brothers.value <= 0) {
            row.help = Tr("Luigi joins as a second hero, for player 2 or following along. {A} changes it. Play as waits while it is on.");
        }
        rows.push_back(row);
    }
    return rows;
}

void OpenPlayAs() {
    game_ui::Play(game_ui::SOUND_CHOOSE);
    game_ui::ListPage page;
    page.title = [] { return Tr("Play as"); };
    page.rows = GetHeroes;
    const std::vector<game_ui::ListRow> rows = GetHeroes();
    for (size_t i = 0; i < rows.size(); i++) {
        page.cursor = rows[i].isChecked ? i : page.cursor;
    }
    game_ui::OpenList(page);
}

/** A badge that isn't worn for another reason than its points: Paper Cut's help says which, until the cursor moves on. */
void ExplainRefusal(const WinWork* wp, bool isWindow) {
    static s32 s_Slot = -1;
    static std::u16string s_Text;
    pouch::PouchData* const pouch = pouch::g_PouchData;
    const s32 cursor = wp->badgeCursor[isWindow];
    const s32 slot = !isWindow ? cursor : cursor < wp->badgeEntryCount ? wp->badgeEntries[cursor].slot : -1;
    if (pouch == nullptr || slot < 0 || slot >= pouch::BADGE_COUNT) {
        s_Slot = -1;
        return;
    }
    if ((wp->trigger & WIN_KEY_A) != 0) {
        const std::string id = pouch->haveBadges[slot];
        const std::string why = pouch->equipBadges[slot] == "ITEM_NULL" && id != "ITEM_NULL" ? new_items::GetWearRefusal(id) : "";
        s_Slot = why.empty() ? -1 : slot;
        s_Text = paper_cut::ToGameText(why.c_str());
    }
    if (s_Slot == slot) {
        game_ui::ShowHelp(s_Text, true);
    } else if (s_Slot >= 0) {
        s_Slot = -1;
        game_ui::HideHelp();
    }
}

/** The menu's own Settings tab, at a panel of one of its pages. */
void OpenSettings(const char* tab, const char* panel) {
    game_ui::Play(game_ui::SOUND_CHOOSE);
    pce_OpenPaperCutSettings(tab, panel);
}

// --- The friends ----------------------------------------------------------------------------------------------------

/** Those of a linked game, or of Luigi's story, who can stand in for a partner now. */
struct Friend {
    int place, member;
};
const struct {
    int first, end;
    const char* name;
} GAMES[] = {{PORT_MEMBER_PM64_FIRST, PORT_MEMBER_PIXL_FIRST, "PAUSE_TABS_PARTY_PM64"},
             {PORT_MEMBER_PIXL_FIRST, PORT_MEMBER_LUIGI_FIRST, "PAUSE_TABS_PARTY_SPM"},
             {PORT_MEMBER_LUIGI_FIRST, PORT_MEMBER_COUNT, "PAUSE_TABS_PARTY_LUIGI"},
             {0, 0, "PAUSE_TABS_PARTY_SS"}};  // (Kersti floats beside Mario and stands in for nobody)
const int GAME_COUNT = 4;
const int GAME_STICKER_STAR = 3;

std::vector<Friend> GetFriends(int game) {
    std::vector<Friend> friends;
    for (int place = 1; place < pouch::PARTY_COUNT; place++) {
        for (const int member : linked::GetChoices(place)) {
            if (member >= GAMES[game].first && member < GAMES[game].end) {
                friends.push_back({place, member});
            }
        }
    }
    return friends;
}
std::vector<int> GetGames() {
    std::vector<int> games;
    for (int game = 0; game < GAME_COUNT; game++) {
        // (Another game's page is there without its friends too: it says what they need, and turns them on.)
        if (GAMES[game].first != PORT_MEMBER_LUIGI_FIRST || !GetFriends(game).empty() || !linked::GetWaitingFriends().empty()) {
            games.push_back(game);
        }
    }
    return games;
}
/** Another game that has friends here, `by` further on. */
int StepGame(int game, int by) {
    const std::vector<int> games = GetGames();
    const int count = static_cast<int>(games.size());
    const auto at = std::find(games.begin(), games.end(), game);
    return count == 0 ? game : games[((at != games.end() ? at - games.begin() : 0) + by + count) % count];
}

/** The row that turns a game's friends on and off, or says what they need: Paper Cut's list of that game. */
game_ui::ListRow MakeSwitch(int game) {
    static const struct {
        const char *name, *key, *needs, *note;
    } SWITCHES[GAME_COUNT] = {
        {"Partners", "pm64_partners", "Needs your own Paper Mario 64: link it under Your games.",
         "Goombario, Kooper and the others, each in a partner's place: {Y} on this page puts one on. {A} turns them on or off."},
        {"Pixls", "pixls", "Needs your own Super Paper Mario: link it under Your games.",
         "Super Paper Mario's Pixls, each in a partner's place: {Y} on this page puts one on. {A} turns them on or off."},
        {nullptr, nullptr, nullptr, nullptr},
        {"Kersti", "ss_kersti", "Needs your own Sticker Star: link it under Your games.",
         "Kersti from your own Sticker Star floats at Mario's shoulder: ask her about the room, the people and the foes. {A} turns her on or off."},
    };
    const auto& one = SWITCHES[game];
    const int* const value = portSettingsDeclare(one.key, 1, 0, 1);
    const bool isLinked = game == GAME_STICKER_STAR ? portSsOn() != 0 : game == 1 ? portSpmLinked() != 0 : portPm64Linked() != PM64_NONE;
    const char* const why = !isLinked || value == nullptr ? one.needs : portSettingWhyLocked(value);
    const bool isOn = value != nullptr && *value != 0;
    game_ui::ListRow row;
    row.name = features::ToWide(portTrGame(one.name));
    row.value = features::ToWide(portTrGame(isOn ? "On" : "Off"));
    row.help = why != nullptr ? features::ToWide(portTrGame(why)) : paper_cut::ToGameText(portTrGame(one.note));
    row.isDim = why != nullptr;
    if (why == nullptr) {
        row.choose = [key = one.key, isOn] { portSettingsSetKey(key, isOn ? "0" : "1"); };
    }
    return row;
}

void OpenFriends(int game, int place) {
    game_ui::ListPage page;
    page.title = [game] {
        const std::vector<int> games = GetGames();
        const std::u16string name = GetText(GAMES[game].name);
        if (games.size() < 2) {
            return name;
        }
        const size_t at = std::find(games.begin(), games.end(), game) - games.begin();
        return name + u"  " + features::ToWide(std::to_string(at + 1) + "/" + std::to_string(games.size()));
    };
    page.rows = [game, place] {
        const bool hasMore = GetGames().size() > 1;
        std::vector<game_ui::ListRow> rows;
        if (GAMES[game].first != PORT_MEMBER_LUIGI_FIRST) {
            game_ui::ListRow row = MakeSwitch(game);
            if (hasMore) {
                row.isDim = false;  // (a grey row doesn't turn; without its game there is nothing to choose)
                row.help += u"\n" + ToTags(GetText("PAUSE_TABS_FRIEND_TURN"));
                row.turn = [game, place](int by) {
                    const int next = StepGame(game, by);
                    game_ui::CloseList();
                    OpenFriends(next, place);
                };
            }
            rows.push_back(row);
        }
        for (const Friend& one : GetFriends(game)) {
            const bool isOn = linked::GetWorn(one.place) == one.member;
            const std::u16string name = features::ToWide(linked::GetName(one.member)), place = features::ToWide(linked::GetName(one.place));
            game_ui::ListRow row;
            row.name = name;
            row.value = place;
            row.help = ToTags(GetText(isOn ? "PAUSE_TABS_FRIEND_ON" : "PAUSE_TABS_FRIEND_OFF", {name, place, place}));
            if (const std::string next = linked::GetNextRank(one.member); !next.empty()) {
                row.help += u"\n" + features::ToWide(next);
            }
            if (hasMore) {
                row.help += u"\n" + ToTags(GetText("PAUSE_TABS_FRIEND_TURN"));
                row.turn = [game, on = one.place](int by) {
                    const int next = StepGame(game, by);
                    game_ui::CloseList();
                    OpenFriends(next, on);
                };
            }
            row.isChecked = isOn;
            row.icon = [one](gfx::models::DefaultObj* icon) { return linked::PutFaceOnIcon(icon, one.member); };
            row.choose = [one, isOn] { linked::Wear(one.place, isOn ? one.place : one.member); };
            rows.push_back(row);
        }
        // Luigi's partners who have not joined yet, and where they wait.
        for (const linked::WaitingFriend& one : GAMES[game].first == PORT_MEMBER_LUIGI_FIRST ? linked::GetWaitingFriends() : std::vector<linked::WaitingFriend>()) {
            game_ui::ListRow row;
            row.name = features::ToWide(linked::GetName(one.member));
            row.value = features::ToWide(portTrGame(one.where));
            row.help = features::ToWide(portTrGame("Luigi's friends are waiting in Rogueport.")) + u"\n" +
                       features::ToWide(portTrGame("Talk to them to bring them along."));
            rows.push_back(row);
        }
        return rows;
    };
    // At the friend of the partner that the menu shows.
    const std::vector<Friend> friends = GetFriends(game);
    for (size_t i = 0; i < friends.size(); i++) {
        if (friends[i].place == place) {
            page.cursor = i + (GAMES[game].first != PORT_MEMBER_LUIGI_FIRST ? 1 : 0);  // (after the switch)
            break;
        }
    }
    game_ui::OpenList(page);
}

// --- The Journal's books --------------------------------------------------------------------------------------------

struct Book {
    const char* name;
    const char* key;  // the button that opens it
};
std::vector<Book> GetBooks() {
    static const std::vector<Book> s_Known = [] {
        std::vector<Book> books = {{"PAUSE_TABS_BOOK_PROGRESS", "adventure_book.open"},
                                   {"PAUSE_TABS_BOOK_POSTCARDS", "postcards.show"},
                                   {"PAUSE_TABS_BOOK_DIRECTOR", "directors_cut.journal"},
                                   {"PAUSE_TABS_BOOK_PM64", "linked_logs.pm64"},
                                   {"PAUSE_TABS_BOOK_SPM", "linked_logs.spm"},
                                   {"PAUSE_TABS_BOOK_SS", "linked_logs.ss"},
                                   {"PAUSE_TABS_BOOK_CARDS", "linked_logs.cards"}};
        books.erase(std::remove_if(books.begin(), books.end(), [](const Book& book) { return features::FindOption(book.key) == nullptr; }), books.end());
        return books;
    }();
    // The logs of the linked games are there with their games alone, the card players while their duels are on.
    std::vector<Book> books = s_Known;
    books.erase(std::remove_if(books.begin(), books.end(), [](const Book& book) {
        return (strcmp(book.key, "linked_logs.spm") == 0 && portSpmLinked() == 0) || (strcmp(book.key, "linked_logs.ss") == 0 && portSsOn() == 0) ||
               (strcmp(book.key, "linked_logs.cards") == 0 && !pce::linked_logs::HasCardPlayers());
    }), books.end());
    return books;
}

bool s_AreBooksUp = false;
int s_Book = 0;

ui::Layer& GetBookButton(int i) { return g_WinModel.m_LogButtons[i]; }
int CountBooks() { return std::min(static_cast<int>(GetBooks().size()), static_cast<int>(WIN_LOG_BUTTON_COUNT)); }

void ShowBook(int i) {
    s_Book = i;
    for (int at = 0; at < CountBooks(); at++) {
        GetBookButton(at).playAnim(at == i ? "Btn_Common_Log_Select" : "Btn_Common_Log_Default", 0, false, false, false);
    }
    const features::Option* const option = features::FindOption(GetBooks()[static_cast<size_t>(i)].key);
    game_ui::ShowHelp(option != nullptr ? GetText(option->label + "_ABOUT") : GetText("PAUSE_TABS_LOG_CHOOSE"));
}

void ShowBooks() {
    s_AreBooksUp = true;
    for (int i = 0; i < WIN_LOG_BUTTON_COUNT; i++) {
        ui::Layer& button = GetBookButton(i);
        button.playPartAnim("Lct_New", "Info_New_Off", 0, false, false, false);
        if (i >= CountBooks()) {
            button.hide();
            continue;
        }
        button.show();
        button.playAnim("Btn_Common_Log_Unlock", 1, false, false, false);
        const std::vector<game_ui::Words> words = {{GetText(GetBooks()[static_cast<size_t>(i)].name), 0.0f, 520.0f, msg::DRAW_FLAG_CENTERED}};
        game_ui::Print(button, nullptr, "Txt_Btn", "MainMenuLog_Btn01", words);
        game_ui::Print(button, nullptr, "Txt_Btn_Sdw", "MainMenuLog_Btn01", words);
    }
    ShowBook(std::clamp(s_Book, 0, CountBooks() - 1));
}

void HideBooks(WinWork* wp) {
    s_AreBooksUp = false;
    input::SetOverlayMenuOpen(false);
    winLogInit(wp);  // the game's own names again
}

/** The books' turn of the buttons; false: they aren't open any more. */
s32 RunBooks(WinWork* wp) {
    input::SetOverlayMenuOpen(true);  // (the mouse and the fingers don't work the game's buttons behind the names)
    const game_ui::Pointer& pointer = sheet_keys::GetPointer();
    bool isChosen = (wp->trigger & WIN_KEY_A) != 0;
    int to = s_Book;
    for (int i = 0; i < CountBooks() && (pointer.isPress || pointer.isHover); i++) {
        // (its place is that of the hand, at its left end)
        const gfx::lct::Locator* const place = GetBookButton(i).findLocator("Lct_C_");
        if (place != nullptr && game_ui::Place{place->m_WorldPos.GetX() + 315.0f, place->m_WorldPos.GetY(), 660.0f, 92.0f}.isHit(pointer.x, pointer.y)) {
            to = i;
            isChosen = pointer.isPress;
        }
    }
    const u32 moves = wp->stickRepeat;
    const int step = (moves & WIN_KEY_STICK_LEFT) != 0 ? -1 : (moves & WIN_KEY_STICK_RIGHT) != 0 ? 1 : (moves & WIN_KEY_STICK_UP) != 0 ? -2
                     : (moves & WIN_KEY_STICK_DOWN) != 0 ? 2 : 0;
    if (step != 0 && to + step >= 0 && to + step < CountBooks() && (std::abs(step) == 2 || to / 2 == (to + step) / 2)) {
        to += step;
    }
    if (to != s_Book) {
        ShowBook(to);
        game_ui::Play(game_ui::SOUND_MOVE);
    }
    const gfx::lct::Locator* const place = GetBookButton(s_Book).findLocator("Lct_C_");
    if (place != nullptr) {
        g_WinWork.flags &= ~WIN_CURSOR_HIDDEN;
        winCursorPosSet(wp, place->m_WorldPos);
    }
    if (pointer.isPress) {
        s_PressedTab = pce_FindStartMenuTab(wp, pointer.x, pointer.y);
    }
    if (isChosen) {
        game_ui::Play(game_ui::SOUND_CHOOSE);
        features::PressButton(GetBooks()[static_cast<size_t>(s_Book)].key);
        HideBooks(wp);
        return TURN_CLOSE;
    }
    if ((wp->trigger & WIN_KEY_B) != 0 || pointer.isBack) {
        game_ui::Play(game_ui::SOUND_BACK);
        HideBooks(wp);
        return 0;
    }
    return (wp->trigger & WIN_KEY_L) != 0 ? -1 : (wp->trigger & WIN_KEY_R) != 0 ? 1 : (wp->trigger & WIN_KEY_CLOSE) != 0 ? TURN_CLOSE : 0;
}

/** Another page or the closed menu ends the books without a word to them. */
features::EachFrame s_Frame([] {
    if (s_AreBooksUp && (g_WinWork.openStep != WIN_OPEN_STEP_RUN || g_WinWork.state != WIN_STATE_MENU + WIN_MENU_LOG)) {
        s_AreBooksUp = false;
        input::SetOverlayMenuOpen(false);
    }
});

/** Whether the page has the buttons: it stands still while the Wardrobe or a list lies over it. */
bool IsPageFree(const WinWork* wp, s32* outTurn) {
    *outTurn = 0;
    return wp != nullptr && !game_ui::IsSheetOpen() && !game_ui::IsListOpen();
}

}  // namespace

// Each says whether the frame was used, and in `outTurn` what the menu shall do (as the pages' own functions).

bool pce_MarioTabOverlay(WinWork* wp, s32* outTurn) {
    if (!IsPageFree(wp, outTurn)) {
        return wp != nullptr;
    }
    if (!HasDressKeys()) {
        return false;
    }
    const std::u16string name = paper_cut::ToPlainText(portTrGame(portPlayAsName()));
    if (sheet_keys::Show(sheet_keys::LEFT_TOP, GetText("PAUSE_TABS_MARIO_PLAY_AS", {name})) || (wp->trigger & WIN_KEY_X) != 0) {
        OpenPlayAs();
        return true;
    }
    if (sheet_keys::Show(sheet_keys::LEFT_BOTTOM, GetText("PAUSE_TABS_MARIO_WARDROBE")) || (wp->trigger & WIN_KEY_Y) != 0) {
        OpenWardrobe("Mario");
        return true;
    }
    return false;
}

bool pce_PartyTabOverlay(WinWork* wp, s32* outTurn) {
    if (!IsPageFree(wp, outTurn)) {
        return wp != nullptr;
    }
    static const char* const s_Names[8] = {nullptr, "Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian", "Ms. Mowz"};
    const bool hasPartner = wp->partyCount > 0 && wp->partyCursor >= 0 && wp->partyCursor < wp->partyCount && wp->partyCursor < 8;
    const s32 partner = hasPartner ? wp->partyIds[wp->partyCursor] : 0;
    if (HasDressKeys() &&
        (sheet_keys::Show(sheet_keys::LEFT_TOP, GetText("PAUSE_TABS_PARTY_LOOKS")) || (wp->trigger & WIN_KEY_X) != 0)) {
        OpenWardrobe(partner >= 1 && partner <= 7 ? s_Names[partner] : "Partners");
        return true;
    }
    const std::vector<int> games = GetGames();
    if (!games.empty() &&
        (sheet_keys::Show(sheet_keys::LEFT_BOTTOM, GetText("PAUSE_TABS_PARTY_FRIENDS")) || (wp->trigger & WIN_KEY_Y) != 0)) {
        // The game whose friend walks in the partner's place comes first.
        int game = games.front();
        for (const int one : games) {
            for (const Friend& other : GetFriends(one)) {
                game = other.place == partner && linked::GetWorn(partner) == other.member ? one : game;
            }
        }
        OpenFriends(game, partner);
        return true;
    }
    return false;
}

bool pce_ItemTabOverlay(WinWork* wp, s32* outTurn) {
    if (!IsPageFree(wp, outTurn)) {
        return wp != nullptr;
    }
    if (pouch::g_PouchData != nullptr &&
        (sheet_keys::Show(sheet_keys::LEFT_TOP, GetText("PAUSE_TABS_ITEM_STORAGE")) || (wp->trigger & WIN_KEY_Y) != 0)) {
        game_ui::Play(game_ui::SOUND_CHOOSE);
        pce_OpenItemStorage();
        *outTurn = TURN_CLOSE;
        return true;
    }
    static const paper_cut::Setting s_Wheel("item_wheel");
    if (s_Wheel.IsOn() && (sheet_keys::Show(sheet_keys::LEFT_BOTTOM, GetText("PAUSE_TABS_ITEM_WHEEL")) || IsStickPressed())) {
        game_ui::Play(portPouOpenFor("item_wheel") != 0 ? game_ui::SOUND_CHOOSE : game_ui::SOUND_CANT);
        return true;
    }
    return false;
}

bool pce_BadgeTabOverlay(WinWork* wp, bool isWindow, s32* outTurn) {
    if (!IsPageFree(wp, outTurn)) {
        return wp != nullptr;
    }
    ExplainRefusal(wp, isWindow);
    // (the window of the worn badges lies over the page: it closes first)
    if (!isWindow &&
        (sheet_keys::Show(sheet_keys::LEFT_TOP, GetText("PAUSE_TABS_BADGE_LOADOUTS")) || IsStickPressed())) {
        game_ui::Play(game_ui::SOUND_CHOOSE);
        paper_cut::OpenLoadouts();
        return true;
    }
    return false;
}

bool pce_LogTabOverlay(WinWork* wp, s32* outTurn) {
    if (!IsPageFree(wp, outTurn)) {
        return wp != nullptr;
    }
    static const paper_cut::Setting s_HasBooks("journal_books");
    if (wp->logState == WIN_LOG_STATE_MAP || GetBooks().empty() || (!s_HasBooks.IsOn() && !s_AreBooksUp)) {
        return false;  // (the map's keys are features/paper_cut/world_journal_map.cpp's)
    }
    const bool isTurned = sheet_keys::Show(sheet_keys::LEFT_TOP, GetText(s_AreBooksUp ? "PAUSE_TABS_LOG_GAME" : "PAUSE_TABS_LOG_BOOKS"));
    if (isTurned || (wp->trigger & WIN_KEY_X) != 0) {
        game_ui::Play(game_ui::SOUND_MOVE);
        s_AreBooksUp ? HideBooks(wp) : ShowBooks();
        return true;
    }
    if (!s_AreBooksUp) {
        return false;
    }
    *outTurn = RunBooks(wp);
    return true;
}

s32 pce_HitNativePauseTab(WinWork* wp) {
    const s32 tab = s_PressedTab;
    s_PressedTab = -1;
    return wp != nullptr && tab < wp->tabCount ? tab : -1;
}
