// What the player has of the states: ten slots for this run and named states, one file each, in folders. The pages, the keys
// and the switch are Paper Cut's (Practice > Save states, Quick states and Named states; paper_cut/field_states.cpp).
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "encore/borrowed_file.h"
#include "encore/features.h"
#include "encore/restart.h"
#include "framework/package.h"
#include "port/ap_native.h"
#include "port/playmodes.h"
#include "port/practice_states.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "shared/places.h"
#include "slots.h"
#include "state.h"
#include "tool_kit/tools.h"

namespace pce {
namespace states {
namespace {

namespace fs = std::filesystem;

const int SLOT_COUNT = 10;
const s32 NAMED_SLOT = 3;  // file 4
State s_Slots[SLOT_COUNT];
int s_LastSlot = 0;

const char FILE_END[] = ".ttydstate";  // as Paper Cut's page of named states looks for
const char STATE_LINE[] = "\nstate\n";
const size_t HEADER_SIZE = 0x40 + 0x2000 + 0x4000;
unsigned s_Changes = 0;  // of the named states' files
const size_t FILE_SIZE_MAX = 2 << 20;

void Say(const char* label, const std::string& value = std::string()) {
    tools::Notify(tools::Format(tools::GetText(label), {features::ToWide(value)}));
}

/** Why the player can't save or load a state now. One from inside a level would bring the level into the file. */
const char* GetWhyNot() { return pce_KeepsFile() ? "SAVE_STATES_NOT_IN_LEVEL" : GetRefusal(); }
/**
 * A hardcore file has one life: no state is put back over it, whatever file the state is of. And an Archipelago server keeps
 * what was sent and received, so a game that went back would get things twice, or lose them.
 */
const char* GetWhyNoLoad() { return portHardcoreActive() ? "SAVE_STATES_HARDCORE" : portApSessionOn() ? "SAVE_STATES_ARCHIPELAGO" : GetWhyNot(); }

std::string FormatClock(s64 seconds, const char* format) {
    const time_t time = static_cast<time_t>(seconds);
    const tm* local = localtime(&time);
    char text[32] = "";
    if (local != nullptr) {
        strftime(text, sizeof(text), format, local);
    }
    return text;
}

// ---------------------------------------------------------------------------------------------------------------------
// The slots
// ---------------------------------------------------------------------------------------------------------------------

void SaveSlot(int slot) {
    const char* refusal = GetWhyNot();
    if (refusal != nullptr) {
        Say(refusal);
    } else if (Take(&s_Slots[slot])) {
        s_LastSlot = slot;
        Say("SAVE_STATES_SAVED", std::to_string(slot + 1));
    } else {
        Say("SAVE_STATES_FAILED");
    }
}

/** What is played from now on has the number `slot` in the list of files. */
void UseFile(s32 slot) {
    save::g_Manager->m_Pouch->m_Slot = slot;
    pouch::g_PouchData->config.saveSlot = slot;
}

void LoadSlot(int slot) {
    const State& state = s_Slots[slot];
    const char* refusal = GetWhyNoLoad();
    if (state.isEmpty()) {
        Say("SAVE_STATES_NO_STATE", std::to_string(slot + 1));
    } else if (refusal != nullptr) {
        Say(refusal);
    } else if (Load(state, true, [slot] { UseFile(s_Slots[slot].slot); })) {
        // (one of another file goes on as that file again)
        s_LastSlot = slot;
    } else {
        Say("SAVE_STATES_FAILED");
    }
}

// What was chosen in a list, done once the list is gone and Mario can walk again.
std::function<void()> s_Chosen;
int s_ChosenFrames = 0;

void ChooseThen(const std::function<void()>& action) {
    s_Chosen = action;
    s_ChosenFrames = 0;
    tools::CloseLists();
}

void UpdateChosen() {
    // A list that ended in an event keeps him from walking: five seconds later nobody means it any more.
    if (s_Chosen && (tools::IsFieldFree() || ++s_ChosenFrames > 150)) {
        const std::function<void()> action = std::move(s_Chosen);
        s_Chosen = nullptr;
        action();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The named states
// ---------------------------------------------------------------------------------------------------------------------

/** What the player typed as a name that every file system takes. */
std::string CleanName(std::string name, const char* otherwise) {
    for (char& c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x80 && !isalnum(u) && strchr(" -_().", c) == nullptr) {
            c = '_';
        }
    }
    // Windows drops blanks and dots at the end; a dot in front would make ".." possible.
    const size_t first = name.find_first_not_of(" .");
    if (first == std::string::npos) {
        return otherwise;
    }
    name = name.substr(first, name.find_last_not_of(" .") - first + 1);
    // Names of devices on Windows stay such with any ending.
    static const char* const DEVICES[] = {"con", "prn", "aux", "nul"};
    std::string lower = name.substr(0, name.find('.'));
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    const bool isNumbered = lower.size() == 4 && (lower.compare(0, 3, "com") == 0 || lower.compare(0, 3, "lpt") == 0);
    if (isNumbered || std::any_of(std::begin(DEVICES), std::end(DEVICES), [&](const char* device) { return lower == device; })) {
        name = "_" + name;
    }
    return name;
}

fs::path GetFile(const std::string& folder, const std::string& name) {
    return fs::u8path(portPracticeStatesDir()) / fs::u8path(folder) / fs::u8path(name + FILE_END);
}

/**
 * A file as Paper Cut's page reads it (port/practice_states.h): the game it is of, room for the GameCube's save, and lines
 * for the list. This game's state comes after them.
 */
std::string MakeFile(const State& state, const std::string& folder, const std::string& name) {
    std::string file(HEADER_SIZE, '\0');
    file.replace(0, strlen(PORT_GAME_ID), PORT_GAME_ID);
    file += PORT_PSTATE_MAGIC;
    file += "name=" + name + "\nfolder=" + folder + "\nmap=" + state.map + "\ntime=" + std::to_string(state.time) + "\nportable=1\nbattle=0";
    return file + STATE_LINE + Write(state, name);
}

bool ReadFile(const std::string& file, State* state) {
    const size_t line = file.size() > HEADER_SIZE ? file.find(STATE_LINE, HEADER_SIZE) : std::string::npos;
    std::string name;
    return line != std::string::npos && Read(file.substr(line + strlen(STATE_LINE)), state, &name);
}

void SaveNamed(const std::string& folder, const std::string& name) {
    State state;
    if (const char* refusal = GetWhyNot()) {
        Say(refusal);
        return;
    }
    if (!Take(&state)) {
        Say("SAVE_STATES_FAILED");
        return;
    }
    const fs::path file = GetFile(folder, name);
    fs::path part = file;
    part += ".part";
    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    // First under another name: an old state is only replaced by a whole one.
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    out << MakeFile(state, folder, name);
    out.close();
    if (out) {
        fs::rename(part, file, error);
    }
    if (!out || error) {
        fs::remove(part, error);
        Say("SAVE_STATES_FAILED");
        return;
    }
    s_Changes++;
    Say("SAVE_STATES_SAVED_NAMED", name);
}

void LoadNamed(const std::string& folder, const std::string& name) {
    const fs::path file = GetFile(folder, name);
    std::error_code error;
    const auto size = fs::file_size(file, error);
    State state;
    if (error || size > FILE_SIZE_MAX) {
        Say("SAVE_STATES_BROKEN");
        return;
    }
    std::ifstream in(file, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!ReadFile(text, &state)) {
        Say("SAVE_STATES_BROKEN");
    } else if (const char* refusal = GetWhyNoLoad()) {
        Say(refusal);
    } else if (!Load(state, true, [] {
                   // As Paper Cut's portable states: a game of its own in file 4, whichever file it was made in.
                   pce_BorrowFile(NAMED_SLOT);
                   UseFile(NAMED_SLOT);
               })) {
        Say("SAVE_STATES_FAILED");
    }
}

tools::Task s_Task(UpdateChosen);

std::string s_Infos[SLOT_COUNT], s_Labels[SLOT_COUNT];

bool IsSlot(int slot) { return slot >= 0 && slot < SLOT_COUNT; }

}  // namespace

const char* GetSlotInfo(int slot) {
    if (!IsSlot(slot) || s_Slots[slot].isEmpty()) {
        return nullptr;
    }
    const std::string area = shared::GetAreaName(s_Slots[slot].map);
    s_Infos[slot] = FormatClock(s_Slots[slot].time, "%H:%M") + "  " + (area.empty() ? s_Slots[slot].map : area);
    return s_Infos[slot].c_str();
}
void RequestSave(int slot) {
    if (IsSlot(slot)) {
        ChooseThen([slot] { SaveSlot(slot); });
    }
}
void RequestLoad(int slot) {
    if (IsSlot(slot)) {
        ChooseThen([slot] { LoadSlot(slot); });
    }
}
const char* GetSlotLabel(int slot) { return IsSlot(slot) ? s_Labels[slot].c_str() : ""; }
void SetSlotLabel(int slot, const char* label) {
    if (IsSlot(slot)) {
        s_Labels[slot] = label;
    }
}

}  // namespace states
}  // namespace pce

// --- Paper Cut's page "Named states" ---

extern "C" {

const char* portPracticeStatesDir(void) {
    static const std::string s_Folder = [] {
        const std::string folder = pce::tools::GetUserPath("states");
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::u8path(folder), error);
        return folder;
    }();
    return s_Folder.c_str();
}

const char* portPracticeStatesRefusal(void) {
    if (portStateSyncOn()) {
        return "Not while playing online.";
    }
    return portReplayActive() ? "Not in a replay." : nullptr;
}

unsigned portPracticeStatesChanged(void) { return pce::states::s_Changes; }
// (the notices say how it went)
const char* portPracticeStateStatus(void) { return nullptr; }
// (every state here is one that another run can load; none is a copy of this run's memory)
int portPracticeStateHeld(const char*) { return 0; }

int portPracticeStateSave(const char* folder, const char* name, const char** why) {
    using namespace pce::states;
    *why = portPracticeStatesRefusal();
    if (*why == nullptr && (name == nullptr || name[0] == '\0')) {
        *why = "Give the state a name first.";
    }
    if (*why != nullptr) {
        return 0;
    }
    const std::string inFolder = CleanName(folder != nullptr ? folder : "", "General"), file = CleanName(name, "State");
    ChooseThen([inFolder, file] { SaveNamed(inFolder, file); });
    return 1;
}

int portPracticeStateLoad(const char* folder, const char* name, const char** why) {
    using namespace pce::states;
    *why = portPracticeStatesRefusal();
    if (*why != nullptr) {
        return 0;
    }
    const std::string inFolder = folder, file = name;
    ChooseThen([inFolder, file] { LoadNamed(inFolder, file); });
    return 1;
}

}  // extern "C"
