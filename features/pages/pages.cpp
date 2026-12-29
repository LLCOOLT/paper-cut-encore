#include "pages.h"

#include <string.h>

#include <algorithm>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "encore/features.h"
#include "encore/pages.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "framework/settings.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "scene/manager.h"
#include "wld/fld/manager.h"

namespace pce {
namespace pages {
namespace {

// The game's list has room for six rows: "back" is always the last, and a longer list also has "more".
const size_t ROWS = 6;
const char ROWS_LABEL[] = "PAGES_ROWS";

std::vector<Page> s_Pages;
std::function<void()> s_Wanted;
as::ScriptHandle s_Script;
as::ContextHandle s_Context;

std::vector<void (*)()>& GetUpdates() {
    static std::vector<void (*)()> s_Updates;
    return s_Updates;
}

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

/** How many rows of the page are shown at once. */
size_t GetRoom(size_t count) { return count < ROWS ? ROWS - 1 : ROWS - 2; }

/** Writes the open page into its two texts. False: all pages are closed. */
bool Show() {
    as::Context::current()->done();
    if (s_Pages.empty()) {
        return false;
    }
    Page& page = s_Pages.back();
    const std::vector<Row> rows = page.rows ? page.rows() : std::vector<Row>();
    const size_t room = GetRoom(rows.size());
    // Rows go away while a page is open, as when the last badge of a kind is used.
    page.cursor = rows.empty() ? 0 : std::min(page.cursor, rows.size() - 1);
    page.first = page.cursor / room * room;
    std::u16string lines;
    s32 count = 0;
    for (size_t i = page.first; i < rows.size() && i < page.first + room; i++, count++) {
        lines += rows[i].text + u"\n";
    }
    if (rows.size() > room) {
        lines += GetText("PAGES_MORE") + u"\n";
        count++;
    }
    lines += GetText(page.noLabel.empty() ? "PAGES_BACK" : page.noLabel);
    count++;
    features::SetText(ROWS_LABEL, lines);
    features::SetText("PAGES_PAGE", page.text() + MakeListTag(count, static_cast<s32>(page.cursor - page.first)));
    return true;
}

/** The player chose the row `choice` of those that are shown. */
void Choose(s32 choice) {
    as::Context::current()->done();
    if (s_Pages.empty()) {
        return;
    }
    Page& page = s_Pages.back();
    const std::vector<Row> rows = page.rows ? page.rows() : std::vector<Row>();
    const size_t room = GetRoom(rows.size());
    const size_t shown = page.first < rows.size() ? std::min(room, rows.size() - page.first) : 0;
    const size_t row = static_cast<size_t>(choice);
    if (row < shown) {
        page.cursor = page.first + row;
        if (rows[page.cursor].choose) {
            rows[page.cursor].choose();
        }
    } else if (row == shown && rows.size() > room) {
        page.cursor = page.first + room < rows.size() ? page.first + room : 0;
    } else {
        const std::function<void()> no = page.no;
        s_Pages.pop_back();
        if (no) {
            no();
        }
    }
}

as::RegisterNamespace s_Namespace("pages");
as::RegisterGlobalFunction s_Show("pages", asFUNCTION(Show), "bool Show()");
as::RegisterGlobalFunction s_Choose("pages", asFUNCTION(Choose), "void Choose(int choice)");

bool IsRunning() {
    const as::Context* context = s_Context.get();
    return context != nullptr && context->m_State == as::Context::STATE_RUNNING;
}

void StartWanted() {
    if (!s_Wanted || IsRunning() || features::IsModeOn() || !IsFieldFree()) {
        return;
    }
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("pages/pages.as");
    }
    const std::function<void()> open = s_Wanted;
    s_Wanted = nullptr;
    if (s_Script.get() != nullptr) {
        s_Pages.clear();
        open();
        s_Context = as::g_Manager->createNamedContext("pages", s_Script, "void pages::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

}  // namespace

void Open(const Page& page) { s_Pages.push_back(page); }

void OpenText(const std::u16string& text) {
    Page page;
    page.text = [text] { return text; };
    Open(page);
}

void Close() {
    if (!s_Pages.empty()) {
        s_Pages.pop_back();
    }
}

void CloseAll() { s_Pages.clear(); }

void Request(std::function<void()> open) { s_Wanted = std::move(open); }

std::u16string GetText(const std::string& label) {
    if (const std::u16string* text = features::FindText(label.c_str())) {
        return *text;
    }
    const u16* text = msg::g_Manager != nullptr ? msg::g_Manager->getText(label.c_str()) : nullptr;
    return text != nullptr ? std::u16string(msg::AsChar16(text)) : features::ToWide(label);
}

std::u16string Format(const std::string& label, const std::vector<std::u16string>& values) {
    const std::u16string text = GetText(label);
    std::u16string result;
    for (size_t i = 0; i < text.size(); i++) {
        const size_t value = i + 1 < text.size() && text[i] == u'%' ? static_cast<size_t>(text[i + 1] - u'1') : values.size();
        if (value < values.size()) {
            result += values[value];
            i++;
        } else {
            result += text[i];
        }
    }
    return result;
}

std::u16string Number(s32 number) { return features::ToWide(std::to_string(number)); }

bool IsInGame() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr && wld::fld::g_Manager != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "D_GamePlay") == 0;
}

bool IsFieldFree() { return features::IsFieldFree(); }

bool TakeAction(const char* option) {
    if (features::GetSetting(option) == 0) {
        return false;
    }
    features::SetSetting(option, 0);
    return true;
}

RegisterFrame::RegisterFrame(void (*update)()) { GetUpdates().push_back(update); }

}  // namespace pages
}  // namespace pce

void pce_PagesFrame() {
    if (!pce::pages::IsInGame()) {
        return;
    }
    for (void (*update)() : pce::pages::GetUpdates()) {
        update();
    }
    pce::pages::StartWanted();
}
