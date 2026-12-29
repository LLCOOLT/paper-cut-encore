// Paper Cut's "Quick resume": keeps where the player is beside the saves, and goes on there after the program was closed.
//
// It is what a Save Block would write (save/data/pouch.cpp), only not into the player's file: "resume_N.json" in the
// save folder for file N, and "resume_N.mark" with the mark of the save that it goes on from. When the file has another
// save by then, from a Save Block or from outside, that one is newer or not of this game, and counts.
#include "quick_resume.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../framework/mode.h"
#include "../paper_cut/comfort_setting.h"
#include "../shared/places.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "encore/borrowed_file.h"
#include "encore/restart.h"
#include "nn/nlib/MemoryStream.h"
#include "nn/os/os_Thread.h"
#include "place.h"
#include "pouch/pouch.h"
#include "save/data/archive.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "scene/manager.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace quick_resume {
namespace {

namespace stdfs = std::filesystem;
typedef std::chrono::steady_clock Clock;

// The window can be closed at any moment without a word to the game, so it is written while playing.
const std::chrono::seconds PAUSE(20);
// Mario has to be free for so long: between two parts of a scene he may be for a moment.
const int FREE_FRAMES = 45;
// As large as the game's own buffer for a save.
const size_t SIZE_MAX_SAVE = 0x100000;

const paper_cut::Setting s_IsOn("quick_resume");

/** The player goes on from a resume file; for the notice. */
bool s_IsResumed = false;

stdfs::path GetFile(int slot, const char* kind) {
    return shared::GetSaveFolder() / ("resume_" + std::to_string(slot) + kind);
}

void Forget(int slot) {
    std::error_code error;
    stdfs::remove(GetFile(slot, ".mark"), error);
    stdfs::remove(GetFile(slot, ".json"), error);
}

/** The files whose resume file counts at their next loading in any case. */
const int FILES = 4;
bool s_IsChosen[FILES] = {};

/** The player's file as the text that a save has encrypted; empty when it can't be written. */
std::string WritePouch() {
    std::vector<u8> buffer(SIZE_MAX_SAVE);
    nn::nlib::MemoryOutputStream stream(buffer.data(), buffer.size());
    save::data::JsonWriter writer;
    writer.m_Generator = new save::data::JsonWriter::Generator();
    // The settings that the game writes its own saves with.
    const nn::nlib::msgpack::JsonStreamGeneratorSettings settings = {0x100};
    writer.m_Generator->Init(settings);
    writer.m_Generator->Open(&stream);
    writer.writeRoot(*pouch::g_PouchData);
    return writer.m_Generator->GetErrorValue() == 0 ? std::string(reinterpret_cast<const char*>(buffer.data()), stream.Pos()) : "";
}

/** Puts the text beside the save of the file. False: the file was never saved, or it can't be written. */
bool Put(int slot, const std::string& text) {
    const std::string mark = shared::GetSaveMark(slot);
    if (mark.empty() || text.empty()) {
        return false;  // a new file has to be saved once: the title screen can only load one that is there
    }
    // Without the mark the text means nothing. While the save is the same one the old place counts until the new one is whole,
    // whenever the program ends; with another save the mark goes first, so that no place is taken for one of that save.
    const std::vector<std::string> old = shared::ReadLines(GetFile(slot, ".mark"));
    if (!old.empty() && old[0] == mark) {
        return shared::WriteLines(GetFile(slot, ".json"), {text});
    }
    std::error_code error;
    stdfs::remove(GetFile(slot, ".mark"), error);
    return shared::WriteLines(GetFile(slot, ".json"), {text}) && shared::WriteLines(GetFile(slot, ".mark"), {mark});
}

bool s_IsFirst = true;  // no file has been loaded since the program, or the launcher over the game, began

/** The player has chosen the file, and the game has read its save. */
void Load(int slot) {
    // Only once: who goes back to the title screen and loads again wants the save.
    const bool isFirst = s_IsFirst;
    s_IsFirst = false;
    s_IsResumed = false;
    if (slot < 0 || slot >= FILES) {
        return;
    }
    const bool isChosen = s_IsChosen[slot];
    s_IsChosen[slot] = false;
    if (!isChosen && (!isFirst || !IsOn())) {
        return;
    }
    const std::vector<std::string> mark = shared::ReadLines(GetFile(slot, ".mark"));
    if (mark.empty() || mark[0].empty() || mark[0] != shared::GetSaveMark(slot)) {
        return;
    }
    std::ifstream file(GetFile(slot, ".json"), std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    nn::nlib::MemoryInputStream stream(text.c_str(), text.size() + 1);
    save::data::JsonReader reader(&stream);
    if (text.empty() || reader.error() != 0) {
        fprintf(stderr, "[resume] file %d can't be read\n", slot);
        return;
    }
    pouch::PouchData* pouch = pouch::g_PouchData;
    reader.readRoot(*pouch);
    pouch->upgrade();
    // As the file list does it (scene/scenes/c_load.cpp, LOAD_STEP_CONTINUE).
    // (not Mario's shape: as a boat, a tube or sideways he goes on as he was, at a place where he only fits like that)
    pouch->requestSide = pouch->side;
    pouch->config.saveSlot = slot;
    pouch->startMode = pouch::START_LOAD_GAME;
    scene::g_Manager->m_Params->set("mapId", "%s", pouch->mapName.c_str());
    scene::g_Manager->m_Params->set("linkId", "%s", pouch->beroName.c_str());
    // "Try again" after a game over goes back to the file in memory, which still has the save.
    save::g_Manager->m_Pouch->save(save::data::Pouch::SLOT_TEMP, nullptr);
    s_IsResumed = true;
    if (!IsOn()) {
        Forget(slot);  // chosen for this once
    }
    std::string way;  // the entrance that he had come in by
    for (const std::string& line : shared::ReadLines(GetFile(slot, ".way"))) {
        const std::string map = std::string(pouch->mapName.c_str()) + " ";
        way = line.compare(0, map.size(), map) == 0 ? line.substr(map.size()) : "";
    }
    Watch(pouch->mapName.c_str(), way.c_str());
    fprintf(stderr, "[resume] file %d: %s at %s\n", slot, pouch->mapName.c_str(), pouch->beroName.c_str());
}

/** Once in a row of failures: whoever closes the game now relies on it. */
void Tell(bool isKept) {
    static bool s_IsTold = false;
    if (!isKept && !s_IsTold) {
        shared::ShowNotice(shared::GetText("QUICK_RESUME_FAILED"));
    }
    s_IsTold = !isKept;
}

/**
 * A new game in an empty place: the title screen can only go on with a file that is there, so it gets its first save by itself.
 * Without one, a phone that ends the program would take everything up to the first Save Block with it.
 */
void SaveFirst() {
    save::g_Manager->m_Pouch->save(save::data::Pouch::SLOT_CURRENT, nullptr);
    // The save thread reads the player's file while it writes, and Mario isn't held as at a Save Block.
    while (shared::IsSaving()) {
        nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(1));
    }
    const bool isGood = save::g_Manager->m_Storage->m_Result.IsSuccess();
    fprintf(stderr, "[resume] the first save of file %d: %s\n", shared::GetSlot() + 1, isGood ? "written" : "failed");
    Tell(isGood);
}

void Update() {
    static int s_FreeFrames = 0;
    static Clock::time_point s_Last;
    if ((!IsOn() && !s_IsResumed) || !IsPlaceGood()) {
        s_FreeFrames = 0;
        return;
    }
    if (++s_FreeFrames < FREE_FRAMES || shared::IsSaving()) {
        return;
    }
    if (s_IsResumed) {
        s_IsResumed = false;
        shared::ShowNotice(shared::GetText("QUICK_RESUME_DONE"));
    }
    if (IsOn() && Clock::now() - s_Last >= PAUSE) {
        s_Last = Clock::now();
        const bool isSaved = !shared::GetSaveMark(shared::GetSlot()).empty();
        if (!isSaved && !pce_IsFileCopy()) {
            SaveFirst();
        } else if (isSaved) {  // (a save warp in an empty place has a place to go back to once the player saves it)
            Tell(KeepNow());
        }
    }
}

shared::EachFrame s_EachFrame(Update);
shared::WhenLoaded s_WhenLoaded(Load);
// The launcher tells a save that came from elsewhere (another device, a backup) from the last one made here by this mark.
shared::WhenSaved s_WhenSaved([](int slot, const std::string&) {
    if (slot >= 0 && slot < FILES) {
        shared::WriteLines(GetFile(slot, ".own"), {shared::GetSaveMark(slot)});
    }
});

}  // namespace

bool IsOn() { return s_IsOn.IsOn(); }

bool IsPlaceGood() {
    // Bowser's parts begin and end by themselves, and nothing can be saved there. A game that was started from
    // the title for a mode has no place of its own (title_menu), nor has one of another player or from a save state.
    return shared::GetSlot() < 4 && pce_MaySaveFile() && !pce_IsPractice() && !pce_IsFileBorrowed() && !IsMatchBooked() && !shared::IsGoingToTitle() && shared::IsFieldFree() && !shared::IsPageOpen() &&
           pouch::g_PouchData->side != pouch::SIDE_KOOPA && IsSafe();
}

std::string WriteState() {
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        (void)chr;
        const std::string entrance = pouch::g_PouchData->beroName;
        pouch::g_PouchData->beroName = GetPlace();
        const std::string text = WritePouch();
        pouch::g_PouchData->beroName = entrance;
        return text;
    }
    return "";
}

bool KeepNow() {
    if (!IsPlaceGood() || shared::IsSaving()) {
        return false;
    }
    const int slot = shared::GetSlot();
    // For the launcher and the page after a crash: when and where this was.
    const std::string map = pouch::g_PouchData->mapName;
    shared::WriteLines(GetFile(slot, ".txt"), {std::to_string(slot), "time=" + std::to_string(static_cast<long long>(time(nullptr))),
                                               "map=" + map, "area=" + shared::GetAreaName(map)});
    const std::string way = pouch::g_PouchData->beroName;
    if (!way.empty() && way[0] != '*') {  // (after a load it is the place itself)
        shared::WriteLines(GetFile(slot, ".way"), {map + " " + way});
    }
    return Put(slot, WriteState());
}

bool GoOnFrom(int slot, const std::string& state) {
    if (!Put(slot, state)) {
        return false;
    }
    UseNextTime(slot);
    return true;
}

void BeginAgain() { s_IsFirst = true; }

void UseNextTime(int slot) {
    if (slot >= 0 && slot < FILES) {
        s_IsChosen[slot] = true;
    }
}

}  // namespace quick_resume
}  // namespace pce
