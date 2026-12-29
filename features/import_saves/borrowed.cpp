// The place that a save warp or a named state plays in without being its file (Paper Cut: port/src/common/file_in_play_pc.c).
// The player's own file there stays as it is until he saves at a Save Block, which first makes a dated copy of it; what is
// kept beside it is put aside for that time. A note says so on the disk, for a program that ends in between.
#include "encore/borrowed_file.h"

#include <stdio.h>
#include <string.h>

#include <filesystem>
#include <string>
#include <vector>

#include "file_records/records.h"
#include "save_backups/keep.h"
#include "scene/manager.h"
#include "shared/save_files.h"
#include "shared/shared.h"

namespace pce {
namespace import_saves {
namespace {

int s_Slot = -1;       // the place, while its file isn't what is played
std::string s_Mark;    // of the save there; empty: there is none

std::filesystem::path GetNote() { return shared::GetSaveFolder() / "borrowed_file.txt"; }

void EraseNote() {
    std::error_code error;
    std::filesystem::remove(GetNote(), error);
}

/** The play has ended without a save. */
void GiveBack() {
    if (!s_Mark.empty()) {
        file_records::PutBack(s_Slot, s_Mark);
        EraseNote();
    } else {
        file_records::SetAside(s_Slot, "");
    }
    fprintf(stderr, "[borrowed] file %d is the player's own again\n", s_Slot + 1);
    s_Slot = -1;
    s_Mark.clear();
}

/** After a program that ended while a place was borrowed. */
void ReadNote() {
    const std::vector<std::string> lines = shared::ReadLines(GetNote());
    if (lines.size() >= 2 && lines[0].size() == 1 && lines[0][0] >= '0' && lines[0][0] <= '3') {
        s_Slot = lines[0][0] - '0';
        s_Mark = lines[1];
        // (saved to since: then what is there is the new file's)
        if (s_Mark == shared::GetSaveMark(s_Slot)) {
            GiveBack();
            return;
        }
        s_Slot = -1;
        s_Mark.clear();
        EraseNote();
    }
}

shared::EachFrame s_Frame([] {
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        ReadNote();
    }
    const scene::Manager* const manager = scene::g_Manager;
    if (s_Slot < 0 || manager == nullptr || manager->m_CurrentEntry == nullptr) {
        return;
    }
    const char* const scene = *reinterpret_cast<const char* const*>(manager->m_CurrentEntry);
    if (strcmp(scene, "B_Title") == 0 || strcmp(scene, "C_Load") == 0) {
        GiveBack();
    }
});

}  // namespace
}  // namespace import_saves
}  // namespace pce

void pce_BorrowFile(s32 slot) {
    using namespace pce;
    using namespace pce::import_saves;
    if (s_Slot >= 0 && s_Slot != slot) {
        GiveBack();
    }
    if (s_Slot < 0) {
        s_Slot = slot;
        s_Mark = shared::GetSaveMark(slot);
        if (!s_Mark.empty()) {
            shared::WriteLines(GetNote(), {std::to_string(slot), s_Mark});
        }
        file_records::SetAside(slot, s_Mark);
    } else {
        file_records::SetAside(slot, "");  // (a second play: the records there are the first one's)
    }
    fprintf(stderr, "[borrowed] plays as file %d, %s\n", slot + 1, s_Mark.empty() ? "which is empty" : "which stays as it is");
}

bool pce_IsFileCopy() { return pce::import_saves::s_Slot >= 0; }
bool pce_IsFileBorrowed() { return pce_IsFileCopy() && !pce::import_saves::s_Mark.empty(); }

void pce_FileIsWritten(s32 slot) {
    using namespace pce::import_saves;
    if (slot != s_Slot || slot < 0) {
        return;
    }
    if (!s_Mark.empty()) {
        pce::save_backups::KeepNow(slot);
        EraseNote();
    }
    fprintf(stderr, "[borrowed] file %d is what is played from now on\n", slot + 1);
    s_Slot = -1;
    s_Mark.clear();
}
