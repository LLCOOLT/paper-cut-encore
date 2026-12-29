#include "list_window.h"

#include <string.h>

#include <algorithm>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "bindings/bindings.h"
#include "encore/features.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "scene/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

namespace pce {
namespace list_window {
namespace {

// The game's list has room for six rows: "back" is always the last, and a longer list also has "more".
const size_t ROWS = 6;
const char ROWS_LABEL[] = "LIST_WINDOW_ROWS";

struct List {
    std::u16string text;
    std::vector<std::u16string> rows;
    std::function<void(size_t)> choose;
    size_t first = 0;
    bool isOpen = false;
};
List s_List;
as::ScriptHandle s_Script;
u32 s_TakenFrame = 0;
const u32 TAKEN_FRAMES = 5;  // a new script has had its first turn by then

void Append(std::u16string* text, const void* data, size_t size) {
    text->append(reinterpret_cast<const char16_t*>(data), size / sizeof(char16_t));
}

/** The tag that opens a list with the lines of the text ROWS_LABEL. B takes the last. */
std::u16string MakeListTag(s32 count) {
    if (count < 2) {
        return {};  // the game\'s list has no look for a single row: the text alone, and A goes on
    }
    const std::u16string label = features::ToWide(ROWS_LABEL);
    const u16 labelSize = static_cast<u16>(label.size() * sizeof(char16_t));
    const s32 numbers[] = {count - 1, 0};
    std::u16string tag;
    for (u16 part : {static_cast<u16>(LMS_CHAR_TAG), msg::TAG_GROUP_CONTROL, msg::TAG_SELECT,
                     static_cast<u16>(sizeof(labelSize) + labelSize + sizeof(numbers)), labelSize}) {
        tag.push_back(static_cast<char16_t>(part));
    }
    tag += label;
    Append(&tag, numbers, sizeof(numbers));
    return tag;
}

size_t GetRoom() { return s_List.rows.size() < ROWS ? ROWS - 1 : ROWS - 2; }

/** Writes the open page into the texts. False: the list is closed. */
bool ShowPage() {
    as::Context::current()->done();
    if (!s_List.isOpen) {
        return false;
    }
    std::u16string lines;
    s32 count = 1;
    for (size_t i = s_List.first; i < s_List.rows.size() && i < s_List.first + GetRoom(); i++, count++) {
        lines += s_List.rows[i] + u"\n";
    }
    if (s_List.rows.size() > GetRoom()) {
        lines += GetText("FRAMEWORK_MORE") + u"\n";
        count++;
    }
    lines += GetText("FRAMEWORK_BACK");
    features::SetText(ROWS_LABEL, lines);
    features::SetText("LIST_WINDOW_TEXT", s_List.text + MakeListTag(count));
    return true;
}

void ChooseRow(s32 choice) {
    as::Context::current()->done();
    const size_t shown = std::min(GetRoom(), s_List.rows.size() - s_List.first);
    const size_t row = static_cast<size_t>(choice);
    if (row == shown && s_List.rows.size() > GetRoom()) {
        s_List.first = s_List.first + GetRoom() < s_List.rows.size() ? s_List.first + GetRoom() : 0;
        return;
    }
    s_List.isOpen = false;
    if (row < shown) {
        s_List.choose(s_List.first + row);
    }
}

as::RegisterNamespace s_Namespace("list_window");
as::RegisterGlobalFunction s_ShowPage("list_window", asFUNCTION(ShowPage), "bool ShowPage()");
as::RegisterGlobalFunction s_ChooseRow("list_window", asFUNCTION(ChooseRow), "void ChooseRow(int choice)");

}  // namespace

void TakePlayer() { s_TakenFrame = bindings::GetFrame(); }

wld::fld::player::Player* GetFreePlayer() {
    if (s_TakenFrame != 0 && bindings::GetFrame() - s_TakenFrame < TAKEN_FRAMES) {
        return nullptr;
    }
    const scene::Manager* scenes = scene::g_Manager;
    if (scenes == nullptr || scenes->m_CurrentEntry == nullptr || wld::fld::g_Manager == nullptr ||
        strcmp(*reinterpret_cast<const char* const*>(scenes->m_CurrentEntry), "D_GamePlay") != 0) {
        return nullptr;
    }
    const wld::fld::StateManager* states = wld::fld::g_Manager->m_StateManager;
    if (states == nullptr || states->m_Current == nullptr || states->m_Current->m_Id != wld::fld::STATE_FIELD_MAIN ||
        wld::fld::g_Manager->isBattle() || wld::fld::player::g_Manager == nullptr) {
        return nullptr;
    }
    wld::fld::player::Player* player = wld::fld::player::GetMario();
    return player != nullptr && player->isFree() ? player : nullptr;
}

void Open(const std::u16string& text, const std::vector<std::u16string>& rows, std::function<void(size_t)> choose) {
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("list_window/list_window.as");
    }
    if (s_Script.get() == nullptr) {
        return;
    }
    s_List.text = text;
    s_List.rows = rows;
    s_List.choose = std::move(choose);
    s_List.first = 0;
    s_List.isOpen = true;
    TakePlayer();
    as::g_Manager->createNamedContext("list_window", s_Script, "void list_window::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
}

std::u16string GetText(const char* label) {
    if (const std::u16string* text = features::FindText(label)) {
        return *text;
    }
    const u16* text = msg::g_Manager->getText(label);
    return text != nullptr ? msg::AsChar16(text) : features::ToWide(label);
}

}  // namespace list_window
}  // namespace pce
