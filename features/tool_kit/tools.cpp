// The frame's work, the state of the game, files, typed text and the way to another map.
#include "tools.h"

#include <stdio.h>
#include <string.h>

#include <filesystem>
#include <fstream>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "nn/swkbd/swkbd_Api.h"
#include "nn/util/util_CharacterEncoding.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "pce/files.h"
#include "pouch/pouch.h"
#include "scene/manager.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "world.h"

namespace pce {
namespace tools {
namespace {

Task* s_Tasks = nullptr;

std::filesystem::path GetPath(const std::string& name) {
    return std::filesystem::u8path(files::GetSaveDirectory()) / std::filesystem::u8path(name);
}

}  // namespace

Task::Task(void (*update)()) : m_Update(update), m_Next(s_Tasks) { s_Tasks = this; }

bool TakeAction(const char* key) {
    if (pce_GetOption(key) == 0) {
        return false;
    }
    features::SetSetting(key, 0);
    return true;
}

bool IsInGame() {
    const scene::Manager* manager = scene::g_Manager;
    // The scene's name is the first member of its entry.
    return manager != nullptr && manager->m_CurrentEntry != nullptr && wld::fld::g_Manager != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "D_GamePlay") == 0;
}

wld::fld::player::Player* GetMario() {
    if (!IsInGame() || wld::fld::player::g_Manager == nullptr) {
        return nullptr;
    }
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        return &static_cast<wld::fld::player::Player&>(chr);
    }
    return nullptr;
}

bool IsInBattle() { return IsInGame() && wld::fld::g_Manager->isBattle(); }

bool IsLoadingMap() {
    const wld::fld::StateManager* states = IsInGame() ? wld::fld::g_Manager->m_StateManager : nullptr;
    if (states == nullptr || states->m_Current == nullptr) {
        return false;
    }
    switch (states->m_Current->m_Id) {
    case wld::fld::STATE_IDLE:
    case wld::fld::STATE_ENTER_FIELD:
    case wld::fld::STATE_EXIT_FIELD:
        return true;
    case wld::fld::STATE_FIELD_MAIN:
        return wld::fld::g_Manager->m_GmapManager->getGmap() != nullptr && wld::fld::g_Manager->isMapLoading();
    default:
        return false;
    }
}

bool IsFieldFree() { return IsInGame() && features::IsFieldFree(); }

std::u16string GetText(const char* label) {
    const std::u16string* text = features::FindText(label);
    return text != nullptr ? *text : features::ToWide(label);
}

std::u16string Format(std::u16string text, const std::vector<std::u16string>& values) {
    std::u16string result;
    for (size_t i = 0; i < text.size(); i++) {
        const size_t index = text[i] == u'%' && i + 1 < text.size() ? static_cast<size_t>(text[i + 1] - u'1') : values.size();
        if (index < values.size()) {
            result += values[index];
            i++;
        } else {
            result += text[i];
        }
    }
    return result;
}

std::string ToUtf8(const std::u16string& text) {
    std::string result(text.size() * 3 + 1, '\0');
    nn::util::ConvertStringUtf16NativeToUtf8(&result[0], static_cast<int>(result.size()), msg::AsU16(text.c_str()));
    return result.c_str();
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
    std::vector<char> buffer(nn::swkbd::GetRequiredStringBufferSize());
    nn::swkbd::String string = {buffer.data(), buffer.size()};
    if (!nn::swkbd::ShowKeyboard(&string, arg).IsSuccess()) {
        return false;
    }
    *text = buffer.data();
    return true;
}

std::string GetUserPath(const std::string& name) { return GetPath(name).u8string(); }

bool ReadLines(const std::string& name, std::vector<std::string>* lines) {
    lines->clear();
    std::ifstream file(GetPath(name));
    if (!file) {
        return false;
    }
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        // An editor may have put the mark of UTF-8 before the first line.
        if (lines->empty() && line.compare(0, 3, "\xef\xbb\xbf") == 0) {
            line.erase(0, 3);
        }
        lines->push_back(line);
    }
    return true;
}

bool WriteLines(const std::string& name, const std::vector<std::string>& lines) {
    std::ofstream file(GetPath(name), std::ios::binary | std::ios::trunc);
    for (const std::string& line : lines) {
        file << line << "\n";
    }
    return static_cast<bool>(file.flush());
}

bool AppendLine(const std::string& name, const std::string& line) {
    std::ofstream file(GetPath(name), std::ios::binary | std::ios::app);
    file << line << "\n";
    return static_cast<bool>(file.flush());
}

std::vector<std::string> Split(const std::string& line, char separator) {
    std::vector<std::string> parts;
    for (size_t start = 0; start <= line.size();) {
        const size_t end = std::min(line.find(separator, start), line.size());
        std::string part = line.substr(start, end - start);
        part.erase(0, part.find_first_not_of(" \t"));
        part.erase(part.find_last_not_of(" \t") + 1);
        parts.push_back(part);
        start = end + 1;
    }
    return parts;
}

/** The map called `map`, by its own name or by the one a way out of its area uses; null when there is none. */
static const wld::fld::gmap::MapData* FindMap(const std::string& map) {
    const wld::fld::gmap::MapData* data = wld::fld::gmap::FindMapDataByName(map.c_str());
    return data != nullptr ? data : wld::fld::gmap::FindMapData(map.c_str(), "");
}

bool HasMap(const std::string& map) { return FindMap(map) != nullptr; }

bool Warp(const std::string& map, const std::string& entrance, const f32* position) {
    if (!IsFieldFree() || !HasMap(map)) {
        return false;
    }
    std::string place = entrance;
    if (position != nullptr) {
        char text[96];
        snprintf(text, sizeof(text), "*%.2f,%.2f,%.2f,%.2f", position[0], position[1], position[2], position[3]);
        place = text;
    }
    const std::string name = FindMap(map)->m_Name;
    return Restart([name, place] {
        pouch::g_PouchData->mapName = name;
        pouch::g_PouchData->beroName = place;
    });
}

}  // namespace tools
}  // namespace pce

void pce_ToolsFrame() {
    for (pce::tools::Task* task = pce::tools::s_Tasks; task != nullptr; task = task->m_Next) {
        task->m_Update();
    }
}
