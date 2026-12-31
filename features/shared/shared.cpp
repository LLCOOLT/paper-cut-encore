#include "shared.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <mutex>
#include <set>
#include <thread>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../framework/scripts.h"
#include "../framework/settings.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "hud/hud.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "nn/swkbd/swkbd_Api.h"
#include "nn/util/util_CharacterEncoding.h"
#include "pce/test_faults.h"
#include "pce/files.h"
#include "pce/testing.h"
#include "scene/manager.h"
#include "title_pages.h"
#include "tool_kit/tools.h"
#include "ui/hud/notification.h"
#include "ui/manager.h"
#include "wld/fld/constants.h"
#include "wld/fld/manager.h"

namespace pce {
namespace shared {
namespace {

namespace stdfs = std::filesystem;

/** Filled by constructors all over the program, so it is made when it is first asked for. */
std::vector<void (*)()>& GetFrameFunctions() {
    static std::vector<void (*)()> s_Functions;
    return s_Functions;
}

// The game's list has room for six rows: "back" is always the last, and a longer list also has "more".
const size_t ROWS = 6;
const f32 TITLE_PAGE_DEPTH = 300.0f;  // (the depth of features/game_ui's sheets, which lie over the title too)
const char PAGE_LABEL[] = "SHARED_PAGE";
const char ROWS_LABEL[] = "SHARED_ROWS";

std::vector<Page> s_Pages;
// Pages that somebody opened while the player was reading another one, and not by choosing one of its rows. They come after
// it: the row chosen next has to be one of the page that is shown.
std::vector<Page> s_Waiting;
bool s_IsChoosing = false;  // a row's function runs
as::ScriptHandle s_Script;
as::ContextHandle s_Context;
bool s_IsGoingToTitle = false;
bool s_IsOnTitle = false;  // the pages are for the title screen
int s_TitleFrames = 0;     // above 0 while the title itself is shown: before and after that it has no place for a window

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

/** Whether the script that shows the pages runs. */
bool IsShowing() {
    const as::Context* context = s_Context.get();
    return context != nullptr && context->m_State == as::Context::STATE_RUNNING;
}

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, for pages.as
// ---------------------------------------------------------------------------------------------------------------------

/** Writes the open page into the texts SHARED_PAGE and SHARED_ROWS. False: there is none. */
bool ShowPage() {
    as::Context::current()->done();
    if (s_Pages.empty()) {
        s_Pages.swap(s_Waiting);
    }
    if (s_Pages.empty()) {
        return false;
    }
    Page& page = s_Pages.back();
    const std::vector<Row> rows = page.rows();
    const size_t room = GetRoom(rows.size());
    // A row may have gone since the page was last shown.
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
    features::SetText(ROWS_LABEL, lines);
    features::SetText(PAGE_LABEL, page.text() + MakeListTag(count, static_cast<s32>(page.cursor - page.first)));
    return true;
}

/** The player chose the row `choice` of those that are shown. */
void ChooseRow(s32 choice) {
    as::Context::current()->done();
    if (s_Pages.empty()) {
        return;
    }
    Page& page = s_Pages.back();
    const std::vector<Row> rows = page.rows();
    const size_t room = GetRoom(rows.size());
    const size_t shown = rows.size() > page.first ? std::min(room, rows.size() - page.first) : 0;
    const size_t row = static_cast<size_t>(choice);
    if (row < shown) {
        page.cursor = page.first + row;
        // The function may close the page, which `rows` outlives.
        s_IsChoosing = true;
        rows[page.cursor].choose();
        s_IsChoosing = false;
    } else if (row == shown && rows.size() > room) {
        page.cursor = page.first + room < rows.size() ? page.first + room : 0;
    } else {
        s_Pages.pop_back();
    }
}

as::RegisterNamespace s_Namespace("shared");
as::RegisterGlobalFunction s_ShowPage("shared", asFUNCTION(ShowPage), "bool ShowPage()");
as::RegisterGlobalFunction s_ChooseRow("shared", asFUNCTION(ChooseRow), "void ChooseRow(int choice)");

/** The script that shows the pages, from now on until none is open. False: there is no such script. */
bool StartShowing(const char* function, s32 runCtrl) {
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("shared/shared.as");
    }
    if (s_Script.get() == nullptr) {
        CloseAllPages();
        return false;
    }
    s_Context = as::g_Manager->createNamedContext("shared", s_Script, function, 0, runCtrl, as::CONTEXT_MAIN_THREAD);
    return true;
}

/** On the title the logo and the curtain lie over the game's windows, so the page's window goes in front of them. */
void BringToFront() {
    if (msg::g_Manager == nullptr) {
        return;
    }
    for (msg::Message& message : msg::g_Manager->m_Messages) {
        if (strcmp(message.m_Label, PAGE_LABEL) == 0) {
            message.m_PosZSet = true;
            message.m_Pos.set_z(TITLE_PAGE_DEPTH);
        }
    }
}

/** Starts the script when a page waits, and leaves for the title when that was asked for. */
void Update() {
    if (s_Pages.empty() && !IsShowing()) {
        s_Pages.swap(s_Waiting);  // opened just when the last page was closed
    }
    if (!IsInGame()) {
        s_IsGoingToTitle = false;
        if (!s_IsOnTitle) {
            CloseAllPages();
        } else if (!s_Pages.empty() && !IsShowing() && s_TitleFrames > 0) {
            StartShowing("void shared::title()", wld::fld::RUN_CTRL_SYSTEM);
        }
        s_IsOnTitle = s_IsOnTitle && IsPageOpen();
        if (s_IsOnTitle) {
            BringToFront();
        }
        s_TitleFrames = std::max(s_TitleFrames - 1, 0);
        return;
    }
    s_IsOnTitle = false;
    if (s_IsGoingToTitle && hud::IsInBattle() && !features::IsModeOn() && !IsShowing()) {
        wld::fld::g_Manager->m_ReturnTitle = true;  // (the game ends the battle itself)
        return;
    }
    if (features::IsModeOn() || IsShowing() || !IsFieldFree()) {
        return;
    }
    if (wld::fld::g_Manager->m_ReturnTitle) {
        return;  // (the map is being left, and the game's window with it: a page that begins now would lose it)
    }
    if (!s_Pages.empty()) {
        StartShowing("void shared::main()", 0);
    } else if (s_IsGoingToTitle) {
        wld::fld::g_Manager->m_ReturnTitle = true;
    }
}

}  // namespace

EachFrame::EachFrame(void (*run)()) { GetFrameFunctions().push_back(run); }

bool IsInGame() { return features::IsInGame(); }

/** Not while a page of the menu waits, either: it begins in this frame, and Mario only stops in the next one. */
bool IsFieldFree() { return features::IsFieldFree() && !features::IsPageOpen(); }

void GoToTitle() { s_IsGoingToTitle = true; }
bool IsGoingToTitle() { return s_IsGoingToTitle; }

bool TakeAction(const char* key) {
    // The number first: this is asked for in every frame.
    if (features::GetSetting(key) == 0 || features::IsModeOn() || IsPageOpen() || !IsFieldFree()) {
        return false;
    }
    features::SetSetting(key, 0);
    return true;
}

bool IsAction(const features::Option& option) {
    return option.kind == features::Option::KIND_BUTTON ||
           (option.choices.size() == 2 && option.choices[0] == "no" && option.choices[1] == "now");
}

void OpenPage(const Page& page) { (IsShowing() && !s_IsChoosing ? s_Waiting : s_Pages).push_back(page); }

void OpenTitlePage(const Page& page) {
    s_IsOnTitle = true;
    s_Pages.push_back(page);
}

bool IsTitleUp() {
    const scene::Manager* const manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "B_Title") == 0;
}

void Run(const std::function<void()>& action) {
    s_IsOnTitle = IsTitleUp();
    action();
}

bool TakeForTitle(const features::Page& from) {
    if (!IsOnTitle()) {
        return false;
    }
    Page page;
    page.text = from.text;
    page.rows = [from] {
        std::vector<Row> rows;
        for (const features::Page::Row& row : from.rows()) {
            rows.push_back({row.text, row.choose});
        }
        return rows;
    };
    page.cursor = from.cursor;
    OpenPage(page);
    return true;
}

bool IsOnTitle() { return s_IsOnTitle && !IsInGame(); }

void OpenOption(const features::Option& option, const std::function<void()>& chosen) {
    Page page;
    page.text = [&option] { return GetText(option.label + "_ABOUT"); };
    page.rows = [&option, chosen] {
        std::vector<Row> rows;
        for (int value = option.minimum; value <= option.maximum; value += option.step) {
            rows.push_back({GetValueText(option, value), [&option, value, chosen] {
                features::SetSetting(option.key, value);
                if (chosen != nullptr) {
                    chosen();
                }
                ClosePage();
            }});
        }
        return rows;
    };
    page.cursor = (features::GetSetting(option.key.c_str()) - option.minimum) / option.step;
    OpenPage(page);
}

void OpenText(const std::u16string& text) {
    Page page;
    page.text = [text] { return text; };
    page.rows = [] { return std::vector<Row>(); };
    OpenPage(page);
}

void OpenMessage(const std::u16string& text) {
    features::Page page;
    page.text = [text] { return text; };
    page.rows = [] { return std::vector<features::Page::Row>(); };
    features::OpenPage(page);
}

bool AskText(const std::u16string& title, int maxLength, std::string* text) {
    nn::swkbd::ShowKeyboardArg arg;
    nn::swkbd::InitializeKeyboardConfig(&arg.keyboardConfig);
    nn::swkbd::MakePreset(&arg.keyboardConfig, nn::swkbd::Preset_Default);
    arg.keyboardConfig.textMinLength = 0;
    arg.keyboardConfig.textMaxLength = maxLength;
    arg.keyboardConfig.isUseUtf8 = true;
    nn::swkbd::SetHeaderText(&arg.keyboardConfig, title.c_str());
    std::vector<u8> work(nn::swkbd::GetRequiredWorkBufferSize(false));
    arg.workBuf = work.data();
    arg.workBufSize = work.size();
    std::vector<char> typed(nn::swkbd::GetRequiredStringBufferSize());
    nn::swkbd::String string = {typed.data(), typed.size()};
    if (!nn::swkbd::ShowKeyboard(&string, arg).IsSuccess()) {
        return false;
    }
    *text = typed.data();
    return true;
}

void ClosePage() {
    if (!s_Pages.empty()) {
        s_Pages.pop_back();
    }
}

void CloseAllPages() {
    s_Pages.clear();
    s_Waiting.clear();
}
bool IsPageOpen() { return !s_Pages.empty() || !s_Waiting.empty() || IsShowing(); }

void ShowNotice(const std::u16string& text) { tools::Notify(text); }

std::u16string GetText(const std::string& label, const std::vector<std::u16string>& values) {
    const std::u16string* found = features::FindText(label.c_str());
    std::u16string text = found != nullptr ? *found : features::ToWide(label);
    size_t at = 0;
    for (const std::u16string& value : values) {
        at = text.find(u"%s", at);
        if (at == std::u16string::npos) {
            break;
        }
        text.replace(at, 2, value);
        at += value.size();
    }
    return text;
}

std::string ToUtf8(const std::u16string& text) {
    std::string narrow(text.size() * 3 + 1, '\0');
    nn::util::ConvertStringUtf16NativeToUtf8(&narrow[0], static_cast<int>(narrow.size()), msg::AsU16(text.c_str()));
    return narrow.c_str();
}

std::u16string GetValueText(const features::Option& option, int value) {
    switch (option.kind) {
    case features::Option::KIND_SWITCH:
        return GetText(value != 0 ? "FRAMEWORK_ON" : "FRAMEWORK_OFF");
    case features::Option::KIND_CHOICE:
        return GetText(option.label + "_" + features::ToCapitals(option.choices[value]));
    default:
        return features::ToWide(std::to_string(value));
    }
}

stdfs::path GetFeatureFile(const std::string& name) {
    const char* folder = getenv("PCE_FEATURES");
    return stdfs::u8path(folder != nullptr ? folder : "features") / name;
}

stdfs::path GetCrashReport() {
    if (const char* path = getenv("PCE_DUMP")) {
        return stdfs::u8path(path);
    }
    // With a data folder it is among the logs beside the save folder (host/src/launch.cpp), otherwise where the program
    // was started.
    const stdfs::path logs = stdfs::u8path(files::GetSaveDirectory()).parent_path() / "logs" / "crash.dmp";
    std::error_code error;
    return stdfs::is_directory(logs.parent_path(), error) ? logs : stdfs::path("crash.dmp");
}

std::string WriteValue(const features::Option& option, int value) {
    return option.kind == features::Option::KIND_NUMBER ? std::to_string(value) : option.choices[value];
}

bool ReadValue(const features::Option& option, const std::string& text, int* value) {
    if (option.kind == features::Option::KIND_NUMBER) {
        char* end;
        *value = static_cast<int>(strtol(text.c_str(), &end, 10));
        return !text.empty() && *end == '\0' && option.minimum <= *value && *value <= option.maximum;
    }
    const auto found = std::find(option.choices.begin(), option.choices.end(), text);
    *value = static_cast<int>(found - option.choices.begin());
    return found != option.choices.end();
}

stdfs::path GetSaveFolder() { return stdfs::u8path(files::GetSaveDirectory()); }

// The files that are there and couldn't be read because another program holds them (a backup, a virus scanner). To the reader
// such a one looks empty, and what it then writes back would be all there is.
std::mutex s_HeldLock;
std::set<stdfs::path> s_HeldFiles;

std::vector<std::string> ReadLines(const stdfs::path& file) {
    std::vector<std::string> lines;
    std::ifstream stream(file, std::ios::binary);
    std::error_code error;
    for (int tries = 0; !stream.is_open() && tries < 5 && stdfs::is_regular_file(file, error); tries++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));  // (mostly it is for a moment)
        stream.open(file, std::ios::binary);
    }
    {
        const bool isHeld = !stream.is_open() && stdfs::is_regular_file(file, error);
        std::lock_guard<std::mutex> guard(s_HeldLock);
        if (isHeld) {
            fprintf(stderr, "[files] %s is held by another program: not read\n", file.filename().u8string().c_str());
            s_HeldFiles.insert(file);
        } else {
            s_HeldFiles.erase(file);
        }
    }
    for (std::string line; std::getline(stream, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

bool WriteLines(const stdfs::path& file, const std::vector<std::string>& lines) {
    std::error_code error;
    stdfs::create_directories(file.parent_path(), error);
    {
        // One that was never read keeps what it has, beside the new one.
        std::lock_guard<std::mutex> guard(s_HeldLock);
        if (s_HeldFiles.count(file) != 0) {
            stdfs::path kept = file;
            kept += ".kept";
            if (stdfs::exists(file, error) && !stdfs::exists(kept, error)) {
                stdfs::rename(file, kept, error);
                if (error) {
                    return false;  // (held still)
                }
            }
            s_HeldFiles.erase(file);
        }
    }
    stdfs::path next = file;
    next += ".new";
    {
        std::ofstream stream(next, std::ios::binary | std::ios::trunc);
        for (const std::string& line : lines) {
            stream << line << '\n';
        }
        stream.flush();
        if (!stream || files::IsTestDiskFull()) {
            return false;
        }
    }
    stdfs::rename(next, file, error);
    return !error;
}

}  // namespace shared
}  // namespace pce

/** Called by the main loop after each frame (game/src/encore/watch.cpp). */
void pce_SharedFrame() {
    pce::shared::Update();
    for (void (*run)() : pce::shared::GetFrameFunctions()) {
        run();
    }
}

/** The title in each frame that it is shown (scene/scenes/b_title.cpp). */
void pce_ShowTitle() { pce::shared::s_TitleFrames = 2; }
