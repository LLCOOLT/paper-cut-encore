#include "settings.h"

#include "old_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

#include "encore/features.h"
#include "kit.h"
#include "package.h"
#include "ready.h"
#include "pce/files.h"

namespace pce {
namespace features {
namespace {

namespace stdfs = std::filesystem;

const char FILE_NAME[] = "settings.txt";

/**
 * The file as it is, line by line. Lines that mean nothing here (of a feature that isn't installed, say) stay in it. One
 * that can't be read is never written over.
 */
struct Store {
    std::vector<std::string> lines;
    bool isReadable;

    Store() {
        const stdfs::path path = stdfs::u8path(files::GetSaveDirectory()) / FILE_NAME;
        std::error_code error;
        const bool exists = stdfs::exists(path, error);
        std::ifstream file(path, std::ios::binary);
        isReadable = !error && (!exists || file.is_open());
        for (std::string line; std::getline(file, line);) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines.push_back(line);
        }
    }

    /** The line "KEY = VALUE", or null; `value` becomes what is behind the '='. */
    std::string* find(const std::string& key, std::string* value) {
        for (std::string& line : lines) {
            // "KEY = VALUE" as this program writes it, or "KEY=VALUE" as others may.
            const size_t equals = line.find('=');
            std::string name;
            if (equals != std::string::npos && std::stringstream(line.substr(0, equals)) >> name && name == key) {
                value->clear();
                std::stringstream(line.substr(equals + 1)) >> *value;
                return &line;
            }
        }
        return nullptr;
    }

    /** Writes another file and puts it in this one's place, so that there is always a whole one. */
    bool write() {
        if (!isReadable) {
            return false;
        }
        return WriteLines(FILE_NAME, lines);
    }
};

Store& GetStore() {
    static Store s_Store;
    return s_Store;
}

/**
 * True once the folder of the saves is known. Global objects may ask for an option before main has begun. The file can't be
 * found then: read all the same, every option would keep its standard value, and the next change would write over the file.
 */
bool HasFile() {
    static std::atomic<bool> s_HasFile{false};
    if (!s_HasFile.load(std::memory_order_acquire)) {
        s_HasFile.store(!files::GetSaveDirectory().empty(), std::memory_order_release);
    }
    return s_HasFile.load(std::memory_order_acquire);
}

/** Reads a value of the file. False: it is none this option can have. */
bool Parse(const Option& option, const std::string& text, int* value) {
    if (option.kind == Option::KIND_NUMBER) {
        char* end;
        *value = static_cast<int>(strtol(text.c_str(), &end, 10));
        return !text.empty() && *end == '\0' && option.minimum <= *value && *value <= option.maximum;
    }
    for (size_t i = 0; i < option.choices.size(); i++) {
        if (option.choices[i] == text) {
            *value = static_cast<int>(i);
            return true;
        }
    }
    return false;
}

/** The value of every option there is. Only the values change after the first call, so that reading needs no lock. */
std::atomic<bool> s_ConsoleAccurate{false};
typedef std::map<std::string, std::atomic<int>, std::less<>> Values;
Values& GetValues() {
    static Values s_Values = [] {
        Values values;
        for (const Package& package : GetAllPackages()) {
            const bool isReady = IsReady(package.id);
            for (const Option& option : package.options) {
                if (option.kind == Option::KIND_BUTTON) {
                    continue;
                }
                if (!isReady) {
                    // As if the feature weren't there; the player's own line stays in the file for the day it is ready.
                    values[option.key] = option.kind == Option::KIND_SWITCH ? 0 : option.standard;
                    continue;
                }
                std::string text;
                int value;
                if (GetStore().find(option.key, &text) == nullptr) {
                    value = option.standard;
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
                    if (option.key == "touch.show") {
                        value = 2;  // "always" on mobile touch devices unless explicitly changed in settings.txt
                    }
#endif
                } else if (!Parse(option, text, &value)) {
                    fprintf(stderr, "[feature] settings.txt: %s can't be %s\n", option.key.c_str(), text.c_str());
                    value = option.standard;
                }
                values[option.key] = value;
                if (option.key == "console_accurate.on") {
                    s_ConsoleAccurate.store(value != 0, std::memory_order_relaxed);
                }
            }
        }
        return values;
    }();
    return s_Values;
}

}  // namespace

const Option* FindOption(const std::string& key) {
    const Package* package = FindPackage(key.substr(0, key.find('.')));
    if (package != nullptr) {
        for (const Option& option : package->options) {
            if (option.key == key) {
                return &option;
            }
        }
    }
    return nullptr;
}

static bool IsMaskedByConsoleAccurate(const std::string& key) {
    static const char* const kPrefixes[] = {
        "partner_care.", "shopping.", "rank_up_moves.", "randomizer.", "directors_cut.", "restored_content.", "tactics_extras.",
    };
    for (const char* p : kPrefixes) {
        const size_t n = strlen(p);
        if (key.size() >= n && key.compare(0, n, p) == 0) {
            return true;
        }
    }
    return false;
}

int GetSetting(const char* key) {
    if (key == nullptr) {
        return 0;
    }
    if (!HasFile()) {
        const Option* const option = FindOption(key);
        return option != nullptr && (option->kind != Option::KIND_SWITCH || IsReady(std::string(key, strcspn(key, ".")))) ? option->standard : 0;
    }
    Values& values = GetValues();
    if (s_ConsoleAccurate.load(std::memory_order_relaxed) && IsMaskedByConsoleAccurate(key)) {
        const Option* opt = FindOption(key);
        return opt != nullptr ? opt->standard : 0;
    }
    const auto found = values.find(key);
    const int val = found != values.end() ? found->second.load(std::memory_order_relaxed) : 0;
    if (strcmp(key, "console_accurate.on") == 0) {
        s_ConsoleAccurate.store(val != 0, std::memory_order_relaxed);
    }
    return val;
}

void HoldSetting(const std::string& key, int value) {
    if (!HasFile()) {
        return;
    }
    const auto found = GetValues().find(key);
    if (found != GetValues().end()) {
        found->second = value;
    }
}

std::string ReadOldSetting(const std::string& key) {
    std::string text;
    return HasFile() && GetStore().find(key, &text) != nullptr ? text : std::string();
}

bool SetSetting(const std::string& key, int value) {
    const Option* option = FindOption(key);
    if (!HasFile() || option == nullptr || option->kind == Option::KIND_BUTTON || value < option->minimum || value > option->maximum) {
        return false;
    }
    GetValues().find(key)->second = value;
    if (key == "console_accurate.on") {
        s_ConsoleAccurate.store(value != 0, std::memory_order_relaxed);
    }
    Store& store = GetStore();
    const std::string text = option->kind == Option::KIND_NUMBER ? std::to_string(value) : option->choices[value];
    const std::string line = key + " = " + text;
    std::string old;
    if (std::string* found = store.find(key, &old)) {
        *found = line;
    } else {
        store.lines.push_back(line);
    }
    const bool isWritten = store.write();
    fprintf(stderr, "[feature] %s%s\n", line.c_str(), isWritten ? "" : ": can't write the settings file");
    return isWritten;
}

}  // namespace features
}  // namespace pce

s32 pce_GetOption(const char* key) { return pce::features::GetSetting(key); }
