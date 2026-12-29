// Save warps (Settings > Practice > Save warps): the adventure goes on from a GameCube save file in the "warps" folder. The file
// is made into one of this game's (convert.h) and begun as a state is (features/save_states), so nothing of the played
// file is written; a save made after it goes to file 4, as in Paper Cut (borrowed.cpp).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "convert.h"
#include "encore/borrowed_file.h"
#include "framework/package.h"
#include "gamecube_save.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "save_states/state.h"
#include "tool_kit/tools.h"

extern "C" {
#include "port/platform.h"
}

namespace pce {
namespace import_saves {
namespace {

const s32 WARP_SLOT = 3;  // file 4

std::string s_Asked;      // the file, until Mario can walk
const char* s_Status = nullptr;

/** The file of the title screen that was saved last. */
GameCubeFile ReadNewest(const std::string& path) {
    std::ifstream stream(std::filesystem::u8path(path), std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    GameCubeFile newest;
    for (const GameCubeSave& save : FindGameCubeSaves(bytes)) {
        for (int i = 0; i < GAMECUBE_FILES; i++) {
            const GameCubeFile file = ReadGameCubeFile(save, i);
            if (file.state == GameCubeFile::GOOD && (newest.state != GameCubeFile::GOOD || file.saveTime > newest.saveTime)) {
                newest = file;
            }
        }
    }
    return newest;
}

const char* Go(const std::string& path) {
    const GameCubeFile file = ReadNewest(path);
    if (file.state != GameCubeFile::GOOD) {
        return "No save of the game in that file.";
    }
    if (!HasMap(file)) {
        return "That save's room isn't in this game.";
    }
    states::State state;
    state.document = ConvertFile(file, &state.map, &state.place);
    state.slot = WARP_SLOT;
    const bool isGoing = states::Load(state, false, [] {
        pce_BorrowFile(WARP_SLOT);
        save::g_Manager->m_Pouch->m_Slot = WARP_SLOT;
        pouch::g_PouchData->config.saveSlot = WARP_SLOT;
    });
    return isGoing ? nullptr : "That save couldn't be loaded here.";
}

bool s_IsTold = true;
s32 s_Waited;
const s32 WAIT_FRAMES = 150;  // five seconds

tools::Task s_Task([] {
    // Once Mario stands there: whose place it is.
    if (!s_IsTold && pce_IsFileCopy() && !states::IsLoading() && tools::IsFieldFree()) {
        s_IsTold = true;
        if (pce_IsFileBorrowed()) {
            tools::Notify(features::ToWide(portTr("File 4 holds another save, so autosave is off here. A Save Block saves this game over it.")));
        }
    }
    if (s_Asked.empty() || !tools::IsFieldFree()) {
        s_Waited = 0;
        return;
    }
    // Just after a menu has closed Mario doesn't stand yet, or the file is still being written.
    if (states::GetRefusal() != nullptr && ++s_Waited < WAIT_FRAMES) {
        return;
    }
    s_Waited = 0;
    const std::string path = std::move(s_Asked);
    s_Asked.clear();
    s_Status = Go(path);
    s_IsTold = s_Status != nullptr;
    if (s_IsTold) {
        tools::Notify(features::ToWide(portTr(s_Status)));
    }
});

}  // namespace
}  // namespace import_saves
}  // namespace pce

extern "C" void portWarpRequestSave(const char* path) { pce::import_saves::s_Asked = path != nullptr ? path : ""; }
extern "C" const char* portWarpStatus(void) {
    return pce::import_saves::s_Status != nullptr ? portTr(pce::import_saves::s_Status) : nullptr;
}
