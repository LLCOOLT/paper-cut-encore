// Where the values of Paper Cut's settings stay in this game. Its own code keeps them in memory (src/common/settings_extra.c
// and src/aurora/settings_fields.c); here is their file, paper_cut/settings.txt in the save folder, in Paper Cut's own form
// ("key=value"). This game's settings.txt holds other keys and is written whole by framework/settings.cpp, so the two never
// share a file. A value that is an option of this game too (settings_links.h) is only in this game's.
#include "character_packs.h"
#include "settings_store.h"

#include <cstdio>
#include <cstdlib>
#include <climits>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/old_settings.h"
#include "framework/ready.h"
#include "framework/settings.h"
#include "imgui_layer.h"
#include "pce/files.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/settings_fields.h"
#include "port/soft_crash.h"
#include "port/tr.h"
#include <SDL3/SDL_stdinc.h>
#include "settings_links.h"
#include "settings_rows.h"

namespace pce {
namespace paper_cut {
namespace {

namespace stdfs = std::filesystem;

const char FOLDER[] = "paper_cut";
const char FILE_NAME[] = "paper_cut/settings.txt";
const int FRAMES_BETWEEN_LOOKS = 60;
const int FRAMES_AFTER_FAILURE = 600;  // a write that failed isn't tried again at once

bool s_IsLoaded = false;
/** The file as it is, line by line, with what means nothing here: a later version's keys, a player's own remarks. */
std::vector<std::string> s_Lines;
bool s_IsReadable = true;  // one that is there and can't be read is never written over
bool s_IsFound = false;
/** What Paper Cut's code would write, as of the last look: a value it put in place itself is no change of the player's. */
std::string s_Written;
int s_FramesToLook = FRAMES_BETWEEN_LOOKS;
bool s_HasFailed = false;  // the last write

struct State {
    int* value = nullptr;  // null until Paper Cut's code declares the setting
    int last = 0;          // the value when it was last looked at
    int option = 0;        // the option's
    bool isAwake = false;
    bool isOld = false;  // the option was changed while the setting was held for a run
};
State s_States[sizeof(LINKS) / sizeof(LINKS[0])];

/** Runs through the pairs "KEY:OPTION"; false when none has `number` on its side. */
bool Translate(const char* pairs, int number, bool fromOption, int* result) {
    if (pairs == nullptr) {
        *result = number;
        return true;
    }
    int key, option, size;
    for (const char* at = pairs; sscanf(at, "%d:%d%n", &key, &option, &size) == 2; at += size) {
        if ((fromOption ? option : key) == number) {
            *result = fromOption ? key : option;
            return true;
        }
    }
    return false;
}

/** The setting is at a value for this run (an online host's, a replay's, a test's): not the player's. */
bool IsHeld(const char* key) {
    if (portSettingsSavesHeld() != 0 || portSettingsExtraHeld(key) != 0) {
        return true;
    }
    int count;
    const PortSettingsField* const fields = portSettingsFields(&count);
    for (int i = 0; i < count; i++) {
        if (strcmp(fields[i].key, key) == 0) {
            return portSettingsFieldHeld(i) != 0;
        }
    }
    return false;
}

std::string GetKey(const std::string& line) {
    const size_t equals = line.find('=');
    return equals != std::string::npos ? line.substr(0, equals) : std::string();
}

/**
 * Whether the line says the same as Paper Cut's own `made` for that key. Its code holds numbers alone, so a remark with a
 * '=' in it, or a later version's text, comes back from it as 0: such a line stays as it is.
 */
bool SaysTheSame(const std::string& line, const std::string& made) {
    const std::string key = GetKey(made);
    return line == made || (key != "framerate" && atoi(line.c_str() + key.size() + 1) == atoi(made.c_str() + key.size() + 1));
}

/** The lines as one text. */
std::string Join(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += line + "\n";
    }
    return text;
}

std::string MakeText() {
    char* const made = portSettingsTextMake();
    const std::string text = made != nullptr ? made : "";
    free(made);
    return text;
}

void Read() {
    const stdfs::path path = stdfs::u8path(files::GetSaveDirectory()) / stdfs::u8path(FILE_NAME);
    std::error_code error;
    const bool exists = stdfs::exists(path, error);
    s_IsReadable = !error && (!exists || std::ifstream(path, std::ios::binary).is_open());
    s_IsFound = exists && s_IsReadable;
    s_Lines = s_IsFound ? features::ReadLines(FILE_NAME) : std::vector<std::string>();
    if (!s_Lines.empty() && s_Lines[0].compare(0, 3, "\xEF\xBB\xBF") == 0) {
        s_Lines[0].erase(0, 3);  // some editors begin a file with this mark
    }
}

/** Puts the values into the lines: each in its own line, a new one at the end. Every other line stays. */
bool Write(const std::string& text) {
    if (!s_IsReadable) {
        return false;
    }
    std::vector<std::string> lines = s_Lines;
    std::set<std::string> written;
    std::istringstream values(text);
    for (std::string line; std::getline(values, line);) {
        const std::string key = GetKey(line);
        if (key.empty() || IsLinked(key.c_str())) {
            continue;
        }
        written.insert(key);
        bool isIn = false;
        for (std::string& old : lines) {
            if (GetKey(old) == key) {
                old = SaysTheSame(old, line) ? old : line;
                isIn = true;
            }
        }
        if (!isIn) {
            lines.push_back(line);
        }
    }
    // A setting that is back at its default has no line in Paper Cut's file. One that nobody declared may be of a feature
    // that isn't in this version: its line stays.
    std::vector<std::string> kept;
    for (const std::string& line : lines) {
        const std::string key = GetKey(line);
        if (key.empty() || written.count(key) != 0 || IsLinked(key.c_str()) || portSettingsFind(key.c_str()) == nullptr) {
            kept.push_back(line);
        }
    }
    if (kept != s_Lines && !features::WriteLines(FILE_NAME, kept)) {
        fprintf(stderr, "[paper cut] can't write %s\n", FILE_NAME);
        return false;
    }
    s_Lines = kept;
    return true;
}

/** The player's own line for this option is in this game's settings.txt. */
bool HasLine(const std::vector<std::string>& lines, const std::string& option) {
    for (const std::string& line : lines) {
        std::string name;
        if (std::istringstream(GetKey(line)) >> name && name == option) {
            return true;
        }
    }
    return false;
}

/**
 * A key whose option takes part only since this version, or that came with a player's file from Paper Cut: what they chose
 * goes to the option, unless they have set that one too. A value at Paper Cut's default is no choice: it writes some of them.
 */
void PassLinesOn() {
    const std::string text = Join(s_Lines);
    const std::vector<std::string> own = features::ReadLines("settings.txt");
    for (size_t i = 0; i < sizeof(LINKS) / sizeof(LINKS[0]); i++) {
        const Link& link = LINKS[i];
        int standard, number;
        const int value = portSettingsTextValue(text.c_str(), link.key, 0);
        if (!s_States[i].isAwake || value != portSettingsTextValue(text.c_str(), link.key, 1) || HasLine(own, link.option) ||
            (portSettingsDefault(link.key, &standard) != 0 && value == standard)) {
            continue;
        }
        if (Translate(link.values, value, false, &number) && number != pce_GetOption(link.option)) {
            features::SetSetting(link.option, number);
        }
    }
}

features::EachFrame s_Frame([] {
    LoadSettings();
    SyncOptions();
    portSettingsAutoSaveTick();
});

}  // namespace

bool IsLinked(const char* key) {
    for (size_t i = 0; i < sizeof(LINKS) / sizeof(LINKS[0]); i++) {
        if (s_States[i].isAwake && strcmp(LINKS[i].key, key) == 0) {
            return true;
        }
    }
    return false;
}

void SyncOptions() {
    for (size_t i = 0; i < sizeof(LINKS) / sizeof(LINKS[0]); i++) {
        const Link& link = LINKS[i];
        State& state = s_States[i];
        if (!state.isAwake) {
            continue;
        }
        const int option = pce_GetOption(link.option);
        const bool isNew = state.value == nullptr;
        if (isNew) {
            state.value = portSettingsFieldValue(link.key);
            state.value = state.value != nullptr ? state.value : portSettingsFind(link.key);
            if (state.value == nullptr) {
                continue;
            }
        }
        if (IsHeld(link.key)) {
            state.isOld = state.isOld || isNew || option != state.option;
            state.option = option;
            state.last = *state.value;
            continue;
        }
        int number;
        if (isNew || state.isOld || option != state.option) {
            if (Translate(link.values, option, true, &number)) {
                *state.value = number;
            }
        } else if (*state.value != state.last && Translate(link.values, *state.value, false, &number) && number != option) {
            // (an option with more choices than the setting: one that already shows as this value stays)
            int shown;
            if (!Translate(link.values, option, true, &shown) || shown != *state.value) {
                features::SetSetting(link.option, number);
            }
        }
        state.isOld = false;
        state.option = pce_GetOption(link.option);
        state.last = *state.value;
    }
}

/**
 * Rows that were this game's own options before they became Paper Cut's: a player's choice of that time still counts, until
 * the row has a line of its own. `text` is Paper Cut's file.
 */
void TakeOldOptions(const char* text) {
    static const char* const s_Areas[] = {"rogueport", "petal", "boggly", "glitzville", "twilight", "keelhaul", "express", "fahr", "palace", "pit"};
    static const char* const s_Music[] = {"own", "petal", "boggly", "glitzville", "twilight", "keelhaul", "express", "fahr", "moon", "pit",
                                          "strong_foe", "big_battle", "hooktail", "magnus", "sirens", "rawk_hawk", "macho_grubba", "atomic_boo", "doopliss",
                                          "cortez", "lord_crump", "smorg", "magnus_2", "grodus", "bowser", "shadow_queen", "last_stand"};
    const auto set = [text](const std::string& key, int value) {
        int* const now = portSettingsFind(key.c_str());
        if (now != nullptr && portSettingsTextValue(text, key.c_str(), INT_MIN) == INT_MIN) {
            *now = value;
        }
    };
    for (size_t i = 0; i < std::size(s_Areas); i++) {
        const std::string old = features::ReadOldSetting(std::string("battle_music.") + s_Areas[i]);
        for (size_t pick = 1; pick < std::size(s_Music); pick++) {
            if (old == s_Music[pick]) {
                set("pg_battle_theme_" + std::to_string(i), static_cast<int>(pick));
            }
        }
    }
    for (const char* const key : {"flip_3d", "flip_secrets"}) {
        if (features::ReadOldSetting(std::string("spm_guests.") + key) == "off") {
            set(key, 0);
        }
    }
}

void LoadSettings() {
    if (s_IsLoaded) {
        return;
    }
    s_IsLoaded = true;
    for (size_t i = 0; i < sizeof(LINKS) / sizeof(LINKS[0]); i++) {
        const std::string option = LINKS[i].option;
        s_States[i].isAwake = features::IsReady(option.substr(0, option.find('.'))) && features::FindOption(option) != nullptr;
    }
    portSettingsDefaultsTake();
    Read();
    std::string text = Join(s_Lines);
    TakeOldOptions(text.c_str());
    portSettingsTextRead(&text[0]);
    // (only the steps for the files of older versions that ask nothing of a game: a player may bring Paper Cut's own file)
    portSettingsCarryBegin();
    portLabsCarryOver();
    portSettingsCarryEnd();
    PassLinesOn();
    portSettingsRunOverridesTake();
    if (portSettings()->widescreen < 0) {
        portSettings()->widescreen = 1;  // not in the file yet: this game's picture is 16:9
    }
    SyncOptions();
    s_Written = MakeText();
    ReadCharacterPacks();
}

thread_local const char* s_LentPath = nullptr;

void WithUserPath(const char* path, void (*run)()) {
    s_LentPath = path;
    run();
    s_LentPath = nullptr;
}

}  // namespace paper_cut
}  // namespace pce

using namespace pce::paper_cut;

extern "C" {

const char* portSettingsUserPath(void) {
    if (s_LentPath != nullptr) {
        return s_LentPath;
    }
    // A file's own start-up code may ask through a text, long before the host has said where the saves are. That mustn't
    // settle the place: everything would be kept beside the program.
    if (pce::files::GetSaveDirectory().empty()) {
        return "";
    }
    // Paper Cut's code opens files right in it, so it has to be there. No slash at the end.
    static const std::string s_Path = [] {
        const stdfs::path path = stdfs::u8path(pce::files::GetSaveDirectory()) / FOLDER;
        std::error_code error;
        stdfs::create_directories(path, error);
        return path.generic_u8string();
    }();
    return s_Path.c_str();
}

int portSettingsFileFound(void) {
    LoadSettings();
    return s_IsFound ? 1 : 0;
}

int portSettingsPeek(const char* userPath, const char* key, int def) {
    std::ifstream file(stdfs::u8path(userPath != nullptr ? userPath : portSettingsUserPath()) / "settings.txt", std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    int value = portSettingsTextValue(text.str().c_str(), key, def);
    for (const Link& link : LINKS) {
        // (an option of this game: its file is read by the first question for it)
        const std::string option = link.option;
        if (strcmp(link.key, key) == 0 && pce::features::IsReady(option.substr(0, option.find('.'))) && pce::features::FindOption(option) != nullptr) {
            Translate(link.values, pce_GetOption(link.option), true, &value);
        }
    }
    const char* const over = portSettingsRunOverride(key);
    return over != nullptr ? atoi(over) : value;
}

// The options do their work when the game asks for them; nothing has to be told that a value is another one now.
void portSettingsApply(void) {
    portSettingsSyncChoicesOf();
    SyncOptions();
}

void portSettingsSave(void) {
    LoadSettings();
    portSettingsApply();
    portTrSettingsSync();  // the menu language's pack, by its code
    if (portSettingsSavesHeld() != 0) {
        return;
    }
    const std::string text = MakeText();
    s_HasFailed = text.empty() || !Write(text);
    if (!s_HasFailed) {
        // (a setting that then ends the game badly is offered back at the next start)
        portSettingsChangesNote(s_Written.empty() ? nullptr : s_Written.c_str(), text.c_str());
        s_Written = text;
    }
}

int portSettingsSaveIfChanged(void) {
    if (!s_IsLoaded || portSettingsSavesHeld() != 0 || MakeText() == s_Written) {
        return 0;
    }
    portSettingsSave();
    return MakeText() == s_Written ? 1 : 0;
}

int portSettingsSaved(void) { return s_IsLoaded && portSettingsSavesHeld() == 0 && MakeText() == s_Written ? 1 : 0; }

char* portSettingsText(int* held) {
    *held = portSettingsSavesHeld() != 0 ? 1 : 0;
    if (!s_IsLoaded) {
        return nullptr;
    }
    const std::string text = *held != 0 ? s_Written : MakeText();  // (held: the values are another player's for now)
    return text.empty() ? nullptr : SDL_strdup(text.c_str());
}

void portSettingsSaveSoon(void) { s_FramesToLook = 0; }

void portSettingsAutoSaveTick(void) {
    if (--s_FramesToLook <= 0) {
        portSettingsSaveIfChanged();
        s_FramesToLook = s_HasFailed ? FRAMES_AFTER_FAILURE : FRAMES_BETWEEN_LOOKS;
    }
}

// The saves are synced by features/save_sync, which sees by itself that the switch or the folder has changed.
void portSettingsCloudPush(int) {}

// Every choice is allowed: the memory of a phone isn't measured here (Paper Cut's settings/features/mem_guard.cpp).

}  // extern "C"
