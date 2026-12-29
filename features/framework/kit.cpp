#include "kit.h"
#include "encore/camera.h"

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#include <stdio.h>
#include <string.h>

#include <filesystem>
#include <fstream>

#include "package.h"
#include "ready.h"
#include "pce/files.h"
#include "port/replay.h"
#include "scene/manager.h"
#include "scripts.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

namespace pce {
namespace features {
namespace {

namespace stdfs = std::filesystem;

struct EventFunction {
    const char* name;
    s32 (*run)(s32);
};
struct ButtonFunction {
    const char* key;
    void (*run)();
};

// Functions, because the global objects of other files fill these before main.
struct FrameFunction {
    void (*run)();
    const char* file;
};

std::vector<FrameFunction>& GetFrameFunctions() {
    static std::vector<FrameFunction> s_Functions;
    return s_Functions;
}
std::vector<EventFunction>& GetEventFunctions() {
    static std::vector<EventFunction> s_Functions;
    return s_Functions;
}
std::vector<ButtonFunction>& GetButtonFunctions() {
    static std::vector<ButtonFunction> s_Functions;
    return s_Functions;
}

stdfs::path GetFile(const std::string& name) { return stdfs::u8path(files::GetSaveDirectory()) / stdfs::u8path(name); }

}  // namespace

EachFrame::EachFrame(void (*run)(), const char* file) {
    if (IsReadyFile(file)) {
        GetFrameFunctions().push_back({run, file});
    }
}
OnEvent::OnEvent(const char* name, s32 (*run)(s32 value), const char* file) {
    if (IsReadyFile(file)) {
        GetEventFunctions().push_back({name, run});
    }
}
OnButton::OnButton(const char* key, void (*run)(), const char* file) {
    if (IsReadyFile(file)) {
        GetButtonFunctions().push_back({key, run});
    }
}

void RunFrame() {
    for (const FrameFunction& function : GetFrameFunctions()) {
        const long long began = pce_ProcessBegins();
        function.run();
        pce_ProcessEnds(function.file, began);
    }
}

s32 RunEventFunctions(const char* name, s32 value) {
    for (const EventFunction& function : GetEventFunctions()) {
        if (strcmp(function.name, name) == 0) {
            value = function.run(value);
        }
    }
    return value;
}

void PressButton(const std::string& key) {
    fprintf(stderr, "[feature] %s\n", key.c_str());
    for (const ButtonFunction& function : GetButtonFunctions()) {
        if (key == function.key) {
            function.run();
        }
    }
    const size_t dot = key.find('.');
    RunOptionScript(key.substr(0, dot), key.substr(dot + 1));
}

bool IsInGame() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr && wld::fld::g_Manager != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "D_GamePlay") == 0;
}

wld::fld::player::Player* GetPlayer() {
    if (IsInGame() && wld::fld::player::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
            return static_cast<wld::fld::player::Player*>(&chr);
        }
    }
    return nullptr;
}

bool IsFieldFree() {
    const wld::fld::Manager* field = wld::fld::g_Manager;
    wld::fld::player::Player* player = GetPlayer();
    return player != nullptr && field->m_StateManager != nullptr && field->m_StateManager->m_Current != nullptr &&
           field->m_StateManager->m_Current->m_Id == wld::fld::STATE_FIELD_MAIN && !field->isBattle() &&
           field->m_MaplinkManager->m_Step == wld::fld::maplink::Manager::STEP_FIELD && player->isFree();
}

std::u16string GetText(const std::string& label, const std::vector<std::u16string>& values) {
    const std::u16string* found = FindText(label.c_str());
    std::u16string text = found != nullptr ? *found : ToWide(label);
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

std::vector<std::string> ReadLines(const std::string& name) {
    std::vector<std::string> lines;
    std::ifstream file(GetFile(name), std::ios::binary);
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

bool WriteLines(const std::string& name, const std::vector<std::string>& lines) {
    if (portReplayPlaying() != 0) {
        return true;  // (what a replay's run would keep is none of this player's)
    }
    const stdfs::path path = GetFile(name);
    std::error_code error;
    stdfs::create_directories(path.parent_path(), error);
    stdfs::path next = path;
    next += ".new";
#ifdef _WIN32
    FILE* file = _wfopen(next.c_str(), L"wb");
#else
    FILE* file = fopen(next.c_str(), "wb");
#endif
    if (file == nullptr) {
        return false;
    }
    bool isGood = true;
    for (const std::string& line : lines) {
        isGood = fprintf(file, "%s\n", line.c_str()) >= 0 && isGood;
    }
    isGood = fflush(file) == 0 && isGood;
#ifdef _WIN32
    isGood = _commit(_fileno(file)) == 0 && isGood;
#else
    isGood = fsync(fileno(file)) == 0 && isGood;
#endif
    isGood = fclose(file) == 0 && isGood;
    if (isGood) {
        stdfs::rename(next, path, error);
    }
    return isGood && !error;
}

}  // namespace features
}  // namespace pce
