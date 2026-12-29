// Lists in the game's message window (list.as).
#include <stdio.h>

#include <algorithm>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "msg/lms.h"
#include "msg/tag.h"
#include "tools.h"

namespace pce {
namespace tools {
namespace {

// The game's list has room for six rows: "back" is always the last, and a longer list also has "more".
const size_t ROWS = 6;
const char TEXT_LABEL[] = "TOOL_KIT_LIST";
const char ROWS_LABEL[] = "TOOL_KIT_ROWS";

std::vector<List> s_Lists;
as::ScriptHandle s_Script;
bool s_IsWanted = false;
bool s_IsOpen = false;

/** The tag that opens a list with the lines of the text ROWS_LABEL. B takes the last. */
std::u16string MakeListTag(s32 count, s32 cursor) {
    if (count < 2) {
        return {};  // the game\'s list has no look for a single row: the text alone, and A goes on
    }
    const std::u16string label = features::ToWide(ROWS_LABEL);
    const u16 labelSize = static_cast<u16>(label.size() * sizeof(char16_t));
    const s32 numbers[] = {count - 1, cursor};
    std::u16string tag;
    for (u16 part : {static_cast<u16>(LMS_CHAR_TAG), msg::TAG_GROUP_CONTROL, msg::TAG_SELECT,
                     static_cast<u16>(sizeof(labelSize) + labelSize + sizeof(numbers)), labelSize}) {
        tag.push_back(static_cast<char16_t>(part));
    }
    tag += label;
    tag.append(reinterpret_cast<const char16_t*>(numbers), sizeof(numbers) / sizeof(char16_t));
    return tag;
}

size_t GetRoom(size_t count) { return count < ROWS ? ROWS - 1 : ROWS - 2; }

/** Writes the open list into the texts. False: there is none any more. */
bool ShowList() {
    as::Context::current()->done();
    if (s_Lists.empty()) {
        s_IsOpen = false;
        return false;
    }
    List& list = s_Lists.back();
    const std::vector<List::Row> rows = list.rows();
    const size_t room = GetRoom(rows.size());
    list.cursor = rows.empty() ? 0 : std::min(list.cursor, rows.size() - 1);
    list.first = list.cursor / room * room;
    std::u16string lines;
    s32 count = 0;
    for (size_t i = list.first; i < rows.size() && i < list.first + room; i++, count++) {
        lines += rows[i].text + u"\n";
    }
    if (rows.size() > room) {
        lines += GetText("TOOL_KIT_MORE") + u"\n";
        count++;
    }
    lines += GetText("TOOL_KIT_BACK");
    count++;
    features::SetText(ROWS_LABEL, lines);
    features::SetText(TEXT_LABEL, list.text() + MakeListTag(count, static_cast<s32>(list.cursor - list.first)));
    return true;
}

void ChooseRow(s32 choice) {
    as::Context::current()->done();
    if (s_Lists.empty()) {
        return;
    }
    List& list = s_Lists.back();
    const std::vector<List::Row> rows = list.rows();
    const size_t room = GetRoom(rows.size());
    const size_t shown = std::min(room, rows.size() - std::min(list.first, rows.size()));
    const size_t row = static_cast<size_t>(choice);
    if (row < shown) {
        list.cursor = list.first + row;
        fprintf(stderr, "[tools] %s\n", ToUtf8(rows[list.cursor].text).c_str());
        rows[list.cursor].choose();
    } else if (row == shown && rows.size() > room) {
        list.cursor = list.first + room < rows.size() ? list.first + room : 0;
    } else {
        s_Lists.pop_back();
    }
}

as::RegisterNamespace s_Namespace("tools");
as::RegisterGlobalFunction s_ShowList("tools", asFUNCTION(ShowList), "bool ShowList()");
as::RegisterGlobalFunction s_ChooseRow("tools", asFUNCTION(ChooseRow), "void ChooseRow(int choice)");

/** Starts the script once Mario can walk. A list that a return to the title cut short is forgotten. */
void Update() {
    if (!IsInGame()) {
        s_Lists.clear();
        s_IsWanted = s_IsOpen = false;
        return;
    }
    if (!s_IsWanted || s_IsOpen || !IsFieldFree() || features::IsModeOn()) {
        return;
    }
    s_IsWanted = false;
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("tool_kit/list.as");
    }
    if (s_Script.get() == nullptr) {
        s_Lists.clear();
        return;
    }
    s_IsOpen = true;
    as::g_Manager->createNamedContext("tools", s_Script, "void tools::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
}
Task s_Task(Update);

}  // namespace

void OpenList(const List& list) {
    s_Lists.push_back(list);
    s_IsWanted = !s_IsOpen;
}

void LeaveList() {
    if (!s_Lists.empty()) {
        s_Lists.pop_back();
    }
}

void CloseLists() { s_Lists.clear(); }

}  // namespace tools
}  // namespace pce
