#include "menu.h"

#include <stdio.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "kit.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "package.h"
#include "scripts.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "shared/title_pages.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace features {
namespace {

// The game's list has room for six rows: "back" is always the last, and a longer list also has "more".
const size_t ROWS = 6;

std::vector<Page> s_Pages;
as::ScriptHandle s_Script;
bool s_IsShown = false;

void Append(std::u16string* text, const void* data, size_t size) {
    text->append(reinterpret_cast<const char16_t*>(data), size / sizeof(char16_t));
}

/** The tag that opens a list with the lines of the text ROWS_LABEL. B takes the last. */
const char ROWS_LABEL[] = "FRAMEWORK_ROWS";
std::u16string MakeListTag(s32 count, s32 cursor) {
    if (count < 2) {
        return {};  // the game\'s list has no look for a single row: the text alone, and A goes on
    }
    const std::u16string label = ToWide(ROWS_LABEL);
    const u16 labelSize = static_cast<u16>(label.size() * sizeof(char16_t));
    const s32 numbers[] = {count - 1, cursor};
    std::u16string tag;
    for (u16 part : {static_cast<u16>(LMS_CHAR_TAG), msg::TAG_GROUP_CONTROL, msg::TAG_SELECT,
                     static_cast<u16>(sizeof(labelSize) + labelSize + sizeof(numbers)), labelSize}) {
        tag.push_back(static_cast<char16_t>(part));
    }
    tag += label;
    Append(&tag, numbers, sizeof(numbers));
    return tag;
}

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, for framework/menu.as
// ---------------------------------------------------------------------------------------------------------------------

/** How many rows of the page are shown at once. */
size_t GetRoom(size_t count) { return count < ROWS ? ROWS - 1 : ROWS - 2; }

/** Writes the open page into the texts FRAMEWORK_MENU and FRAMEWORK_ROWS. False: the menu is closed. */
bool ShowPage() {
    as::Context::current()->done();
    if (s_Pages.empty()) {
        s_IsShown = false;
        return false;
    }
    Page& page = s_Pages.back();
    const std::vector<Page::Row> rows = page.rows();
    const size_t room = GetRoom(rows.size());
    page.cursor = rows.empty() ? 0 : std::min(page.cursor, rows.size() - 1);
    page.first = page.cursor / room * room;
    std::u16string lines;
    s32 count = 0;
    for (size_t i = page.first; i < rows.size() && i < page.first + room; i++, count++) {
        lines += rows[i].text + u"\n";
    }
    if (rows.size() > room) {
        lines += GetText("FRAMEWORK_MORE") + u"\n";
        count++;
    }
    lines += GetText("FRAMEWORK_BACK");
    count++;
    SetText(ROWS_LABEL, lines);
    // With nothing to choose it is only a message, which the key closes: the game has no list with a single row.
    SetText("FRAMEWORK_MENU", rows.empty() ? page.text() : page.text() + MakeListTag(count, static_cast<s32>(page.cursor - page.first)));
    fprintf(stderr, "[menu] page %d, row %d of %d\n", static_cast<int>(s_Pages.size()), static_cast<int>(page.cursor), static_cast<int>(rows.size()));
    return true;
}

/** Who says the open page: in this room, or "". */
as::string GetSpeaker() {
    const std::string name = s_Pages.empty() ? std::string() : s_Pages.back().speaker;
    if (name == "party") {  // the partner who is out
        return as::string(pouch::g_PouchData->followingParty != 0 ? "party" : "");
    }
    return !name.empty() && wld::fld::npc::GetHandle(name.c_str(), wld::fld::npc::NpcHandle()).get() != nullptr ? as::string(name.c_str()) : as::string("");
}

/** The player chose the row `choice` of those that are shown. */
void ChooseRow(s32 choice) {
    as::Context::current()->done();
    fprintf(stderr, "[menu] row %d chosen\n", choice);
    if (s_Pages.empty()) {
        return;
    }
    Page& page = s_Pages.back();
    const std::vector<Page::Row> rows = page.rows();
    const size_t room = GetRoom(rows.size());
    const size_t shown = std::min(room, rows.size() - std::min(page.first, rows.size()));
    const size_t row = static_cast<size_t>(choice);
    if (row < shown) {
        page.cursor = page.first + row;
        rows[page.cursor].choose();
    } else if (row == shown && rows.size() > room) {
        page.cursor = page.first + room < rows.size() ? page.first + room : 0;
    } else {
        s_Pages.pop_back();
    }
}

as::RegisterNamespace s_Namespace("menu");
as::RegisterGlobalFunction s_ShowPage("menu", asFUNCTION(ShowPage), "bool ShowPage()");
as::RegisterGlobalFunction s_GetSpeaker("menu", asFUNCTION(GetSpeaker), "string GetSpeaker()");
as::RegisterGlobalFunction s_ChooseRow("menu", asFUNCTION(ChooseRow), "void ChooseRow(int choice)");

}  // namespace

void UpdateMenu(bool isFree) {
    if (!IsInGame()) {
        // The title: whatever was open is gone.
        s_Pages.clear();
        s_IsShown = false;
        return;
    }
    if (s_IsShown || !isFree || s_Pages.empty()) {
        return;
    }
    if (s_Script.get() == nullptr) {
        s_Script = LoadScript("framework/menu.as");
    }
    if (s_Script.get() == nullptr) {
        s_Pages.clear();
        return;
    }
    s_IsShown = true;
    as::g_Manager->createNamedContext("menu", s_Script, "void menu::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
}

void OpenPage(const Page& page) {
    if (!shared::TakeForTitle(page)) {
        s_Pages.push_back(page);
    }
}

void ClosePage() {
    if (shared::IsOnTitle()) {
        shared::ClosePage();
    }
    if (!s_Pages.empty()) {
        s_Pages.pop_back();
    }
}

void CloseAllPages() {
    s_Pages.clear();
    if (shared::IsOnTitle()) {
        shared::CloseAllPages();
    }
}

bool IsPageOpen() { return s_IsShown || !s_Pages.empty(); }

}  // namespace features
}  // namespace pce
