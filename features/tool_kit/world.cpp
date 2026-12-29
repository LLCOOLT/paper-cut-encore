#include "world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <deque>
#include <filesystem>
#include <memory>

#include "as/handle.h"
#include "encore/story.h"
#include "encore/tools.h"
#include "fade/fade.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "fs/elf_file.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "math/random.h"
#include "pce/files.h"
#include "pouch/pouch.h"
#include "quick_resume/place.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "scene/manager.h"
#include "tools.h"
#include "wld/btl/battle.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "wld/manager.h"
#include "wld/res/res.h"

namespace pce {
namespace tools {
namespace {

using SaveFile = save::data::Pouch;

std::deque<std::function<void()>> s_Work;
std::function<void()> s_Change;
bool s_IsWanted = false;
bool s_IsLeaving = false;

struct Free {
    void operator()(void* memory) const { free(memory); }
};
typedef std::unique_ptr<u8, Free> Memory;

/** The size of a file's buffer. It is the system's memory: the game's heaps have no room to spare. */
Memory MakeBuffer() { return Memory(static_cast<u8*>(calloc(SaveFile::BUFFER_SIZE + 1, 1))); }

/** The game's reader and writer of save files with buffers of our own, so that its own keep what they hold. */
Memory MakeSaveFile() { return Memory(static_cast<u8*>(calloc(1, sizeof(SaveFile)))); }

/** A map runs and nothing else: no battle, no menu, nobody coming or going. */
bool IsField() {
    const wld::fld::Manager* field = wld::fld::g_Manager;
    return GetMario() != nullptr && field->m_StateManager != nullptr && field->m_StateManager->m_Current != nullptr &&
           field->m_StateManager->m_Current->m_Id == wld::fld::STATE_FIELD_MAIN && !field->isBattle() &&
           field->m_MaplinkManager->m_Step == wld::fld::maplink::Manager::STEP_FIELD;
}

/** A battle runs. One that is still loading can't be taken down. */
bool IsBattleUp() {
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    return wld::fld::g_Manager->isBattle() && work != nullptr && work->m_Active && work->m_SeqStage >= wld::btl::BATTLE_STAGE_FIRST_ACT &&
           work->m_SeqStage < wld::btl::BATTLE_STAGE_DONE;
}

void Update() {
    if (!IsInGame()) {
        s_Work.clear();
        s_IsWanted = s_IsLeaving = false;
        return;
    }
    if (s_IsWanted) {
        wld::fld::Manager* field = wld::fld::g_Manager;
        fade::Fade* fade = fade::g_Manager->getFade(fade::CH_Field);
        const bool isDark = fade == nullptr || fade->isEnd();
        field->m_ExitRequest = field->m_ExitRequest || (isDark && (IsField() || IsBattleUp()));
        return;
    }
    if (!s_Work.empty() && features::IsFieldFree() && !features::IsPageOpen() && !features::IsModeOn()) {
        const std::function<void()> work = s_Work.front();
        s_Work.pop_front();
        work();
    }
}
Task s_Task(Update);

void Mix(u32* hash, const void* data, size_t size) {
    for (size_t i = 0; i < size; i++) {
        *hash = (*hash ^ static_cast<const u8*>(data)[i]) * 16777619u;
    }
}

}  // namespace

void WhenFree(std::function<void()> work) { s_Work.push_back(std::move(work)); }

std::string GetPlace() {
    const wld::fld::player::Player* mario = GetMario();
    if (mario == nullptr) {
        return "";
    }
    if (quick_resume::IsBehindScenery()) {
        return quick_resume::GetPlace();  // (he could not get away from there after a load)
    }
    char place[100];
    snprintf(place, sizeof(place), "*%f,%f,%f,%f", mario->m_Position.get_x(), mario->m_Position.get_y(), mario->m_Position.get_z(),
             mario->m_Dir);
    return place;
}

std::string KeepFile() {
    const Memory memory = MakeSaveFile(), buffer = MakeBuffer();
    if (memory == nullptr || buffer == nullptr) {
        return "";
    }
    // The slot that is only kept in memory: nothing is written to the disk.
    SaveFile* file = reinterpret_cast<SaveFile*>(memory.get());
    file->m_TempBuffer = buffer.get();
    file->m_WriteSlot = SaveFile::SLOT_TEMP;
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const std::string entrance = pouch.beroName, place = GetPlace();
    if (!place.empty()) {
        pouch.beroName = place;
    }
    file->writeTask();
    pouch.beroName = entrance;
    return file->m_HasTemp ? reinterpret_cast<const char*>(buffer.get()) : "";
}

bool IsFile(const std::string& text) {
    return !text.empty() && text[0] == '{' && text.size() < SaveFile::BUFFER_SIZE && text.find("\"map_name\"") != std::string::npos;
}

bool PutFile(const std::string& text) {
    const Memory memory = MakeSaveFile(), buffer = MakeBuffer();
    if (memory == nullptr || buffer == nullptr || !IsFile(text)) {
        return false;
    }
    memcpy(buffer.get(), text.data(), text.size());
    SaveFile* file = reinterpret_cast<SaveFile*>(memory.get());
    file->m_Buffer = buffer.get();
    file->m_IsLoaded = true;
    file->revert();
    return true;
}

std::string ReadSaveFile(const std::string& path) {
    namespace stdfs = std::filesystem;
    save::Storage* storage = save::g_Manager->m_Storage;
    const Memory buffer = MakeBuffer();
    if (!storage->m_Tasks->isIdle() || buffer == nullptr) {
        return "";
    }
    // The game's file system sees a folder as it was at the first look. So each file read gets a name of its own.
    static int s_Count = 0;
    const std::string mount = "toolsave" + std::to_string(s_Count++);
    const stdfs::path file = stdfs::u8path(path);
    if (!files::MountFolder(mount.c_str(), file.parent_path().u8string())) {
        return "";
    }
    storage->open((mount + ":/" + file.filename().u8string()).c_str(), nn::fs::OpenMode_Read);
    size_t size = 0;
    if (storage->m_Result.IsSuccess()) {
        storage->read(buffer.get(), SaveFile::BUFFER_SIZE, &size);
    }
    storage->close();
    return std::string(reinterpret_cast<const char*>(buffer.get()), size);
}

bool Restart(std::function<void()> change) {
    if (s_IsWanted || features::IsModeOn() || !IsInGame() ||
        !(IsField() || IsInBattle() || wld::fld::g_Manager->m_ExitRequest)) {
        return false;
    }
    s_IsWanted = true;
    s_Change = std::move(change);
    if (IsField()) {
        // Mario stands still until the next map has another Mario.
        wld::fld::player::Player* mario = GetMario();
        mario->m_StopWait->requestStop(mario, "tools", as::ContextHandle(), true, true, 100, true, true, true, true);
    }
    fade::g_Manager->runOrNext(fade::CH_Field, "black_out", 300, math::Vec3());
    return true;
}

bool IsRestarting() { return s_IsWanted; }

std::vector<std::string> GetEntrances(const std::string& map) {
    std::vector<std::string> names;
    const std::string path = "contents:/data/map/" + map + "/data_MapLink.elf";
    if (wld::fld::gmap::FindMapDataByName(map.c_str()) == nullptr || !fs::g_Manager->exists(path.c_str())) {
        return names;
    }
    fs::ElfFile* file = fs::g_Manager->openNow<fs::ElfFile>(path.c_str(), &fs::g_Memory);
    const wld::fld::maplink::MapLinkData* links = wld::fld::maplink::FindMapLinks(file, map.c_str());
    for (u32 i = 0; links != nullptr && i < links->m_Count; i++) {
        if (links->m_Links[i].m_Name != nullptr) {
            names.push_back(links->m_Links[i].m_Name);
        }
    }
    if (file != nullptr) {
        file->m_Manager->release(file);
    }
    return names;
}

std::vector<std::string> GetMaps() {
    std::vector<std::string> names;
    const auto* data = static_cast<const wld::fld::gmap::MapData*>(
        g_Wld->m_MapIdData.getAs<wld::res::ResElf>()->getSymbol("wld::fld::data::s_data"));
    for (; data != nullptr && data->m_Name != nullptr; data++) {
        names.push_back(data->m_Name);
    }
    return names;
}

void SeedRandom(u32 seed) { math::g_RandomEngine.seed(seed); }

u32 PeekRandom() {
    std::mt19937 engine = math::g_RandomEngine;
    return static_cast<u32>(engine());
}

u32 GetFingerprint() {
    u32 hash = 2166136261u;
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    const s32 numbers[] = {pouch::pce_FindStoryEvent(pouch.gswEvent), pouch.hp, pouch.fp, pouch.coin, pouch.starPoint};
    Mix(&hash, numbers, sizeof(numbers));
    Mix(&hash, pouch.mapName.data(), pouch.mapName.size());
    if (const wld::fld::player::Player* mario = GetMario()) {
        const f32 place[] = {mario->m_Position.get_x(), mario->m_Position.get_y(), mario->m_Position.get_z()};
        Mix(&hash, place, sizeof(place));
    }
    return hash;
}

}  // namespace tools
}  // namespace pce

bool pce_RestartAt(scene::Manager* scenes) {
    using namespace pce::tools;
    if (!s_IsWanted) {
        return false;
    }
    s_IsWanted = false;
    const std::function<void()> change = std::move(s_Change);
    s_Change = nullptr;
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const std::string before = pouch.mapName;
    change();
    if (wld::fld::gmap::FindMapDataByName(pouch.mapName.c_str()) == nullptr) {
        // A file from elsewhere may name a map this game doesn't have.
        fprintf(stderr, "[tools] no map %s\n", pouch.mapName.c_str());
        pouch.mapName = before;
        pouch.beroName = "";
    }
    pouch.entryMode = 0;
    pouch.inBattle = false;
    pouch.startMode = pouch::START_LOAD_GAME;
    scenes->m_Params->set("mapId", "%s", pouch.mapName.c_str());
    scenes->m_Params->set("linkId", "%s", pouch.beroName.c_str());
    scenes->m_NextEntry = scenes->m_CurrentEntry;
    scenes->m_HasNextEntry = true;
    scenes->m_ChangeRequest = true;
    wld::fld::g_Manager->m_ExitRequest = false;
    fprintf(stderr, "[tools] a new start on %s, %s\n", pouch.mapName.c_str(), pouch.beroName.c_str());
    return true;
}
