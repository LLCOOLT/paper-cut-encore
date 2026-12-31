// The options that change the game, kept with each save: "file_settings/MARK.txt" in the save folder, by the mark of the
// save (shared/save_files.h). So they come back with every copy of that save, from a backup or the library too. Which ones
// they are, and the switch of it, is Paper Cut's (Saves > Settings per save file).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "file_settings.h"

#include "../framework/mode.h"
#include "encore/borrowed_file.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "port/save_files.h"
#include "port/settings.h"
#include "port/statesync.h"

extern "C" int portConsoleAccurateCovers(const char* key);                // extern/paper_cut/settings/features/console_accurate.cpp
extern "C" int portConsoleAccurateKept(const char* key, int* value);

namespace pce {
namespace file_settings {
namespace {

namespace stdfs = std::filesystem;

// Each save has another mark, so the files of old saves are taken away at some time. They are small.
const size_t FILES_KEPT = 500;

stdfs::path GetFolder() { return shared::GetSaveFolder() / "file_settings"; }

/** In a mode, and as a guest of an online game, the values may not be the player's. */
bool IsOthers() { return features::IsModeOn() || portStateSyncOn() != 0; }

void RemoveOldest() {
    std::vector<std::pair<stdfs::file_time_type, stdfs::path>> files;
    std::error_code error;
    for (stdfs::directory_iterator it(GetFolder(), error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        files.emplace_back(it->last_write_time(ignored), it->path());
    }
    std::sort(files.begin(), files.end());
    for (size_t i = 0; i + FILES_KEPT < files.size(); i++) {
        stdfs::remove(files[i].second, error);
    }
}

// A day's seed has put its own rules in place of the player's (port/save_files.h). Until they are back this file is there: what the
// saves keep is their own, and what is set is no change of the player's.
stdfs::path GetDayFile() { return shared::GetSaveFolder() / "file_settings_day.txt"; }
bool IsDay() {
    std::error_code error;
    return stdfs::exists(GetDayFile(), error);
}
bool s_IsLoadedSince = false;  // a file was loaded since then: its rules are its own
bool s_IsOwnBack = false;      // the settings that are put back are another file's

std::string GetPlayed() { return shared::IsInGame() ? "file " + std::to_string(shared::GetSlot()) : "title"; }

/** The values as they are now, a line each. */
std::vector<std::string> GetLines() {
    std::vector<std::string> lines;
    // (none at all while the switch is off)
    for (int i = 0; const char* key = portSaveFilesPerFileKeyAt(i); i++) {
        const int* const value = portSettingsFind(key);
        if (value != nullptr) {
            int own = *value;
            portConsoleAccurateKept(key, &own);  // (while the original's are in place, the player's own)
            lines.push_back(std::string(key) + "=" + std::to_string(own));
        }
    }
    return lines;
}

// As they were when a file was played last. What differs from it at the next loading was changed since then, in the launcher
// or on the title screen, and is newer than what the save has.
stdfs::path GetSeenFile() { return shared::GetSaveFolder() / "file_settings_seen.txt"; }
std::vector<std::string> s_Seen;  // while a file is played: what was written last

void Keep(int slot, const std::string&) {
    if (IsOthers() || (IsDay() && !s_IsLoadedSince)) {
        return;
    }
    const std::vector<std::string> lines = GetLines();
    if (lines.empty()) {
        return;
    }
    s_Seen = lines;
    shared::WriteLines(GetSeenFile(), lines);
    const std::string mark = shared::GetSaveMark(slot);
    const bool isKept = !mark.empty() && shared::WriteLines(GetFolder() / (mark + ".txt"), lines);
    fprintf(stderr, "[file settings] file %d: %d settings %s\n", slot, static_cast<int>(lines.size()), isKept ? "kept" : "not kept");
    RemoveOldest();
}

std::map<std::string, std::string> ReadValues(const stdfs::path& file) {
    std::map<std::string, std::string> values;
    for (const std::string& line : shared::ReadLines(file)) {
        const size_t equals = line.find('=');
        if (equals != std::string::npos) {
            values[line.substr(0, equals)] = line.substr(equals + 1);
        }
    }
    return values;
}

/** The settings that a save has, put in place; what was changed since it was played stays, if `keepsNewer`. */
int Put(const stdfs::path& file, bool keepsNewer) {
    const std::map<std::string, std::string> values = ReadValues(file), seen = ReadValues(GetSeenFile());
    int changed = 0;
    for (int i = 0; const char* key = portSaveFilesPerFileKeyAt(i); i++) {
        const auto found = values.find(key);
        int* const value = portSettingsFind(key);
        const auto before = seen.find(key);
        const bool isNewer = keepsNewer && value != nullptr && before != seen.end() && atoi(before->second.c_str()) != *value;
        if (found != values.end() && value != nullptr && !isNewer && portConsoleAccurateCovers(key) == 0 &&
            *value != atoi(found->second.c_str())) {
            *value = atoi(found->second.c_str());
            changed++;
        }
    }
    if (changed != 0) {
        portSettingsApply();
        portSettingsSaveSoon();
    }
    return changed;
}

/** A setting the save knows nothing of (saved before there was one, or elsewhere) stays as it is set now. */
void Load(int slot) {
    if (IsOthers() || portSaveFilesPerFileKeyAt(0) == nullptr) {
        return;
    }
    s_IsLoadedSince = true;
    const std::string mark = shared::GetSaveMark(slot);
    const stdfs::path file = GetFolder() / (mark + ".txt");
    std::error_code error;
    if (mark.empty() || !stdfs::exists(file, error)) {
        return;
    }
    const int changed = Put(file, !IsDay());
    fprintf(stderr, "[file settings] file %d: its settings are set, %d are others than before\n", slot, changed);
}

/** What is changed while the file is played belongs to its save at once, not only after the next one. */
void Watch() {
    static int s_Frames = 0;
    if (!shared::IsInGame() || IsOthers()) {
        s_Seen.clear();
        return;
    }
    if (++s_Frames < 60 || shared::IsSaving() || pce_IsFileCopy()) {
        return;
    }
    s_Frames = 0;
    const std::vector<std::string> lines = GetLines();
    if (lines != s_Seen) {
        Keep(shared::GetSlot(), "");
    }
}

shared::EachFrame s_Frame(Watch);
shared::WhenSaved s_WhenSaved(Keep);
shared::WhenLoaded s_WhenLoaded(Load);

}  // namespace

int GetOfFile(int slot, const char* key, int otherwise) {
    const std::string mark = portSaveFilesPerFileKeyAt(0) != nullptr ? shared::GetSaveMark(slot) : "";
    if (mark.empty()) {
        return otherwise;
    }
    const std::map<std::string, std::string> values = ReadValues(GetFolder() / (mark + ".txt"));
    const auto found = values.find(key);
    return found != values.end() ? atoi(found->second.c_str()) : otherwise;
}

}  // namespace file_settings
}  // namespace pce

extern "C" {

const char* portSaveFilesSettingsOf(void) {
    static std::string s_Of;
    s_Of = pce::file_settings::GetPlayed();
    return s_Of.c_str();
}

int portSaveFilesSettingsDay(void) {
    using namespace pce::file_settings;
    if (pce::shared::IsInGame() && !IsDay()) {
        Keep(pce::shared::GetSlot(), "");  // (as they are now, before the day's)
    }
    s_IsLoadedSince = false;
    return pce::shared::WriteLines(GetDayFile(), {"day"}) ? 1 : 0;
}

int portSaveFilesPutBackBegin(const char* of, int day) {
    using namespace pce::file_settings;
    std::error_code error;
    const std::string mark = pce::shared::IsInGame() ? pce::shared::GetSaveMark(pce::shared::GetSlot()) : "";
    s_IsOwnBack = of[0] != '\0' && GetPlayed() != of && !mark.empty() && (day == 0 || s_IsLoadedSince) &&
                  stdfs::exists(GetFolder() / (mark + ".txt"), error) && portSaveFilesPerFileKeyAt(0) != nullptr;
    return s_IsOwnBack ? 0 : 1;
}

int portSaveFilesPerFile(const char* key) {
    for (int i = 0; const char* own = portSaveFilesPerFileKeyAt(i); i++) {
        if (strcmp(own, key) == 0) {
            return 1;
        }
    }
    return 0;
}

int portSaveFilesPutBackEnd(void) {
    using namespace pce::file_settings;
    std::error_code error;
    if (s_IsOwnBack) {
        Put(GetFolder() / (pce::shared::GetSaveMark(pce::shared::GetSlot()) + ".txt"), false);
        portSettingsSave();
    }
    s_IsOwnBack = false;
    if (portSettingsSaved() == 0) {
        return 0;
    }
    stdfs::remove(GetDayFile(), error);
    const std::vector<std::string> lines = GetLines();
    if (!lines.empty()) {
        pce::shared::WriteLines(GetSeenFile(), lines);  // (no change of the player's: the next file has its own)
    }
    return 1;
}

}  // extern "C"
