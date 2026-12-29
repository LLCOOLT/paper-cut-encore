// Hardcore files: a game over ends them for good. The numbers of the files that ended are in hardcore.txt in the save
// folder, so that neither a copy of the file nor an older save brings one back.
#include "hardcore.h"

#include <stdio.h>
#include <string.h>

#include <filesystem>
#include <fstream>
#include <set>

#include "adventure_core/core.h"
#include "encore/adventure.h"
#include "encore/tools.h"
#include "encore/restart.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "paper_cut/fights_rules.h"
#include "pce/files.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "scene/manager.h"
#include "shared/shared.h"

extern "C" int portReplayActive(void);

namespace pce {
namespace hardcore {
namespace {

using namespace adventure;

const char ID[] = "HARDCORE_ID";  // the file's number, 0 for an ordinary one
const char TOLD[] = "HARDCORE_TOLD";

std::filesystem::path GetPath() { return std::filesystem::u8path(files::GetSaveDirectory()) / "hardcore.txt"; }

std::set<s32>& GetEnded() {
    static std::set<s32> s_Ended = [] {
        std::set<s32> ended;
        std::ifstream file(GetPath());
        for (s32 id; file >> id;) {
            ended.insert(id);
        }
        return ended;
    }();
    return s_Ended;
}

s32 s_SlotIds[4];  // the numbers of the files in the file select

bool IsGameOver() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr && pouch::g_PouchData != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "F_GameOver") == 0;
}

/**
 * A fallen file that came into play past the file select (a state or a save warp of it): back to the title, as in Paper Cut.
 * A replay or a mode has a file of its own.
 */
void RefuseFallen() {
    static s32 s_Checked = 0;
    if (!IsInGame()) {
        s_Checked = 0;
        return;
    }
    const s32 id = GetRecord(ID);
    if (id == s_Checked || !IsFieldFree() || !IsOwnFile() || pce_KeepsFile() || features::IsModeOn() || portReplayActive() != 0) {
        return;
    }
    s_Checked = id;
    if (id != 0 && GetEnded().count(id) != 0) {
        fprintf(stderr, "[adventure] hardcore file %d fell before: back to the title\n", id);
        ShowNotice("HARDCORE_OVER");
        shared::GoToTitle();
    }
}

void Update() {
    static bool s_WasGameOver = false, s_WasLent = false;
    RefuseFallen();
    // Kept from the last frame of play: some modes are over already as the Game Over comes up.
    if (IsInGame()) {
        s_WasLent = pce_KeepsFile() || features::IsModeOn();
    }
    const bool isGameOver = IsGameOver();
    // (a fall in a level of the player's own or in a mode is not the file's)
    if (isGameOver && !s_WasGameOver && !s_WasLent && !pce_KeepsFile() && !features::IsModeOn() && pce_IsReplayOff() && GetRecord(ID) != 0 && GetEnded().insert(GetRecord(ID)).second) {
        std::ofstream file(GetPath(), std::ios::app);
        file << GetRecord(ID) << "\n" << std::flush;
        fprintf(stderr, "[adventure] hardcore file %d ended%s\n", GetRecord(ID), file.good() ? "" : ": can't write hardcore.txt");
    }
    s_WasGameOver = isGameOver;
    if (!isGameOver && IsOwnFile() && IsFieldFree() && GetRecord(ID) != 0 && GetRecord(TOLD) == 0) {
        SetRecord(TOLD, 1);
        ShowNotice("HARDCORE_BEGUN");
    }
}
FrameFunction s_Update(Update);

}  // namespace

void Begin() {
    if (fights::GetRule("hardcore_next") != 0) {
        SetRecord(ID, 1 + Random(0x7ffffffe));
        if (int* const next = portSettingsFind("hardcore_next")) {
            *next = 0;  // the settings are written by themselves (paper_cut/settings_store.cpp)
        }
    }
}

void NoteFile(s32 slot) { s_SlotIds[slot] = GetRecord(ID); }

}  // namespace hardcore
}  // namespace pce

const char* pce_GetFileOverText(s32 slot) {
    using namespace pce;
    if (slot < 0 || slot >= 4 || hardcore::GetEnded().count(hardcore::s_SlotIds[slot]) == 0) {
        return nullptr;
    }
    // The texts are read as a game begins; the file select comes before that.
    if (features::FindText("HARDCORE_OVER") == nullptr) {
        features::LoadTexts();
    }
    return "HARDCORE_OVER";
}

u32 pce_ChangeGameOverChoices(u32 choices) {
    // Only the way to the title stays.
    return pce::adventure::GetRecord(pce::hardcore::ID) != 0 ? choices & 4 : choices;
}
