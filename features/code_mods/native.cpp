#include "native.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <utility>

#if !defined(_WIN32)
#include <dlfcn.h>
#endif

#include "encore/mod_hooks.h"
#include "framework/kit.h"
#include "game.h"
#include "hud/hud.h"
#include "lua_host.h"
#include "papercut_mod_api.h"
#include "pce/files.h"

#if defined(_WIN32)
// Three functions of the system's, without its header: that one does not go together with the console processor's names.
extern "C" {
__declspec(dllimport) void* __stdcall LoadLibraryExW(const wchar_t* path, void* file, unsigned long flags);
__declspec(dllimport) void* __stdcall GetProcAddress(void* library, const char* name);
__declspec(dllimport) unsigned long __stdcall GetLastError();
}
#endif

namespace pce {
namespace code_mods {
namespace native {
namespace {

namespace stdfs = std::filesystem;

typedef uint32_t (*GetVersionFunction)();
typedef int (*InitFunction)(const PcModHost*);

static_assert(static_cast<int>(game::STAT_COUNT) == static_cast<int>(PCMOD_STAT_COUNT), "the stats of both lists");

struct Library {
    PcModHost host = {};  // what the mod holds on to; `reserved` leads back here
    std::string id, folder, reason;
    std::vector<PcModEvents> events;
    std::vector<std::pair<pce_ModHook*, void*>> hooks;
    std::vector<std::string> hookNames;
    bool isRunning = false;
};

std::vector<std::unique_ptr<Library>> s_Libraries;  // they never go away: the mods keep pointers to them
hud::Canvas* s_Canvas = nullptr;                    // while the mods may draw
// Flags and words have numbers in the API. Here a number is the place of the name in this list.
std::vector<std::string> s_Names;

Library* GetLibrary(const PcModHost* host) { return static_cast<Library*>(host->reserved); }

// ---------------------------------------------------------------------------------------------------------------------
// The tables
// ---------------------------------------------------------------------------------------------------------------------

void Log(const PcModHost* host, const char* format, ...) {
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    lua::Print("[" + GetLibrary(host)->id + "] " + text, false);
}

int SetEvents(const PcModHost* host, const PcModEvents* events) {
    if (events == nullptr || events->size < offsetof(PcModEvents, frame) || events->size > 4096) {
        return -1;
    }
    // A mod built with an older or newer header has a shorter or longer list: what both know counts.
    PcModEvents known = {};
    memcpy(&known, events, std::min<size_t>(events->size, sizeof(known)));
    if (known.messageLookup != nullptr || known.shop != nullptr || known.formation != nullptr) {
        lua::Print("[" + GetLibrary(host)->id + "] messageLookup, shop and formation are never called in this version", false);
    }
    GetLibrary(host)->events.push_back(known);
    return 0;
}

int SetText(const PcModHost*, const char* tag, const char* text) { return tag != nullptr && game::SetMessage(tag, text); }

void DrawText(const PcModHost*, float x, float y, float size, uint32_t color, const char* text) {
    if (s_Canvas != nullptr && text != nullptr) {
        lua::PaintDrawing(*s_Canvas, {true, x, y, 0.0f, 0.0f, size, color, false, text});
    }
}

void DrawBox(const PcModHost*, float x, float y, float width, float height, uint32_t color) {
    if (s_Canvas != nullptr) {
        lua::PaintDrawing(*s_Canvas, {false, x, y, width, height, 0.0f, color, false, ""});
    }
}

int GetNumber(const char* name) {
    if (name == nullptr || *name == '\0') {
        return -1;
    }
    const auto found = std::find(s_Names.begin(), s_Names.end(), name);
    if (found == s_Names.end()) {
        s_Names.push_back(name);
        return static_cast<int>(s_Names.size()) - 1;
    }
    return static_cast<int>(found - s_Names.begin());
}
const char* GetName(int number) { return number >= 0 && number < static_cast<int>(s_Names.size()) ? s_Names[number].c_str() : nullptr; }

const PcModCoreApi CORE = {sizeof(PcModCoreApi), Log, SetEvents, SetText};
const PcModDrawApi DRAW = {sizeof(PcModDrawApi), DrawText, DrawBox};

const PcModGameApi GAME = {
    sizeof(PcModGameApi),
    [](const PcModHost*) -> int { return game::IsReady(); },
    [](const PcModHost*, int stat) { return game::GetStat(stat); },
    [](const PcModHost*, int stat, int value) { return game::SetStat(stat, value) ? 0 : -1; },
    [](const PcModHost*, const char* name) { return game::FindItem(name); },
    [](const PcModHost*, int item) { return game::CountItem(game::GetItemName(item)); },
    [](const PcModHost*, int item) -> int { return game::GiveItem(game::GetItemName(item)); },
    [](const PcModHost*, int item) -> int { return game::TakeItem(game::GetItemName(item)); },
    [](const PcModHost*) { return game::GetStory(); },
    [](const PcModHost*, int value) { return game::SetStory(value) ? 0 : -1; },
    [](const PcModHost*, const char* name) { return GetNumber(name); },
    [](const PcModHost*, int id) -> int { return GetName(id) != nullptr && game::GetFlag(GetName(id)); },
    [](const PcModHost*, int id, int isOn) { return GetName(id) != nullptr && game::SetFlag(GetName(id), isOn != 0) ? 0 : -1; },
    [](const PcModHost*, const char* name) { return GetNumber(name); },
    [](const PcModHost*, int id) { return GetName(id) != nullptr && game::IsReady() ? game::GetWord(GetName(id)) : -1; },
    [](const PcModHost*, int id, int value) { return GetName(id) != nullptr && game::SetWord(GetName(id), value) ? 0 : -1; },
    [](const PcModHost*, float place[3]) -> int { return game::GetPosition(place); },
    [](const PcModHost*, float x, float y, float z) -> int {
        const f32 place[3] = {x, y, z};
        return game::SetPosition(place);
    },
    [](const PcModHost*) -> const char* {
        static std::string s_Map;
        s_Map = game::GetMap();
        return s_Map.c_str();
    },
    [](const PcModHost*) -> const char* {
        static std::string s_Area;
        s_Area = game::GetArea();
        return s_Area.c_str();
    },
    [](const PcModHost*) -> int { return game::IsInBattle(); },
    // What this version doesn't have answers as the header says for "refused".
    [](const PcModHost*) { return 0; },
    [](const PcModHost*, const char*, int, int) { return -1; },
    [](const PcModHost*, const char*) { return -1; },
    [](const PcModHost*, const char*) { return 0; },
    [](const PcModHost*, const char*) { return 0; },
};

int AddOption(const PcModHost* host, const char* key, const char* label, ModOption option) {
    const int LIMIT = 1000000000;  // as for the numbers of mod.json: the menu's steps have to stay numbers
    option.minimum = std::min(std::max(option.minimum, -LIMIT), LIMIT);
    option.maximum = std::min(std::max(option.maximum, -LIMIT), LIMIT);
    Mod* mod = FindMod(GetLibrary(host)->id);
    if (mod == nullptr || key == nullptr || *key == '\0' || strpbrk(key, " \t\r\n=") != nullptr || option.maximum < option.minimum) {
        return -1;
    }
    for (const ModOption& other : mod->options) {
        if (other.key == key) {
            return -1;  // mod.json's counts
        }
    }
    option.key = key;
    option.label = label != nullptr ? label : key;
    option.standard = std::min(std::max(option.standard, option.minimum), option.maximum);
    mod->options.push_back(option);
    return 0;
}

const PcModSettingsApi SETTINGS = {
    sizeof(PcModSettingsApi),
    [](const PcModHost* host, const char* key, const char* label, int standard) {
        return AddOption(host, key, label, {ModOption::KIND_SWITCH, "", "", {}, 0, 1, standard != 0});
    },
    [](const PcModHost* host, const char* key, const char* label, int minimum, int maximum, int standard) {
        return AddOption(host, key, label, {ModOption::KIND_NUMBER, "", "", {}, minimum, maximum, standard});
    },
    [](const PcModHost* host, const char* key, const char* label, const char* const* choices, int count, int standard) {
        ModOption option = {ModOption::KIND_CHOICE, "", "", {}, 0, count - 1, standard};
        for (int i = 0; choices != nullptr && i < count; i++) {
            option.choices.push_back(choices[i] != nullptr ? choices[i] : "");
        }
        return option.choices.empty() ? -1 : AddOption(host, key, label, option);
    },
    [](const PcModHost* host, const char* key, int fallback) { return key != nullptr ? GetModOption(GetLibrary(host)->id, key, fallback) : fallback; },
};

/** A mod's code at a game function; false when the function isn't one of those that take it. */
bool AddHook(const PcModHost* host, const char* function, void* code, std::vector<void*> pce_ModHook::*list) {
    pce_ModHook* const hook = pce_GetModHook(function);
    if (hook == nullptr || code == nullptr || (list == nullptr && hook->instead != nullptr)) {
        lua::Print("[" + GetLibrary(host)->id + "] no hook on " + (function != nullptr ? function : "?") +
                       (hook != nullptr && hook->instead != nullptr ? ": another mod replaces it" : ": the game has none of that name"), true);
        return false;
    }
    if (list != nullptr) {
        (hook->*list).push_back(code);
    } else {
        hook->instead = code;
    }
    hook->isWanted = true;
    GetLibrary(host)->hooks.push_back({hook, code});
    GetLibrary(host)->hookNames.push_back(function);
    return true;
}
/** Those of a mod that failed to start are taken out again. */
void RemoveHooks(Library* library) {
    for (const auto& [hook, code] : library->hooks) {
        for (std::vector<void*>* list : {&hook->before, &hook->after}) {
            list->erase(std::remove(list->begin(), list->end(), code), list->end());
        }
        hook->instead = hook->instead == code ? nullptr : hook->instead;
        hook->isWanted = !hook->before.empty() || !hook->after.empty() || hook->instead != nullptr;
    }
    library->hooks.clear();
    library->hookNames.clear();
}

// Which functions have hooks: hooks.cpp. Others can't be reached: they have no names in the finished program.
const PcModAdvancedApi ADVANCED = {
    sizeof(PcModAdvancedApi),
    [](const PcModHost*, const char*) -> void* { return nullptr; },
    [](const PcModHost* host, const char* function, void* code) { return AddHook(host, function, code, &pce_ModHook::before) ? 0 : -1; },
    [](const PcModHost* host, const char* function, void* code) { return AddHook(host, function, code, &pce_ModHook::after) ? 0 : -1; },
    [](const PcModHost* host, const char* function, void* code) { return AddHook(host, function, code, nullptr) ? 0 : -1; },
    [](const PcModHost*, const char* function) -> void* {
        pce_ModHook* const hook = pce_GetModHook(function);
        return hook != nullptr ? hook->original : nullptr;
    },
};

// ---------------------------------------------------------------------------------------------------------------------
// Loading
// ---------------------------------------------------------------------------------------------------------------------

void* Open(const stdfs::path& path, std::string* reason) {
    std::error_code error;
    const stdfs::path whole = stdfs::absolute(path, error);
#if defined(_WIN32)
    const unsigned long SEARCH_BESIDE_IT = 8;  // LOAD_WITH_ALTERED_SEARCH_PATH: what it needs may lie in its folder
    void* library = LoadLibraryExW(whole.c_str(), nullptr, SEARCH_BESIDE_IT);
    if (library == nullptr) {
        *reason = "its library can't be loaded (error " + std::to_string(GetLastError()) + ")";
    }
#else
    void* library = dlopen(whole.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
        *reason = std::string("its library can't be loaded: ") + dlerror();
    }
#endif
    return library;
}

void* Find(void* library, const char* name) {
#if defined(_WIN32)
    return GetProcAddress(library, name);
#else
    return dlsym(library, name);
#endif
}

void Load(const Mod& mod, Library* library) {
    void* file = Open(mod.library, &library->reason);
    if (file == nullptr) {
        return;
    }
    const auto getVersion = reinterpret_cast<GetVersionFunction>(Find(file, "papercut_mod_api_version"));
    const auto init = reinterpret_cast<InitFunction>(Find(file, "papercut_mod_init"));
    if (getVersion == nullptr || init == nullptr) {
        library->reason = "its library was not built with the mod SDK";
        return;
    }
    if (getVersion() > PCMOD_API_VERSION) {
        library->reason = "it needs a newer version of this program";
        return;
    }
    std::string name = mod.id;  // which mod.json may choose freely
    std::replace_if(name.begin(), name.end(), [](char c) { return !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.'); }, '_');
    name = name.find_first_not_of('.') == std::string::npos ? "_" : name;
    const stdfs::path folder = stdfs::u8path(files::GetSaveDirectory()) / "mod_data" / name;
    std::error_code error;
    stdfs::create_directories(folder, error);
    library->folder = folder.u8string();
    library->host = {sizeof(PcModHost), PCMOD_API_VERSION, "SWITCH", library->id.c_str(), library->folder.c_str(),
                     &CORE, &DRAW, &GAME, &SETTINGS, &ADVANCED, library};
    if (init(&library->host) != 0) {
        library->events.clear();
        RemoveHooks(library);
        library->reason = "its code failed to start";
        return;
    }
    library->isRunning = true;
}

template <class Function>
void ForEach(const Function& function) {
    for (const auto& library : s_Libraries) {
        for (size_t i = 0; library->isRunning && i < library->events.size(); i++) {
            function(PcModEvents(library->events[i]));  // a copy: the mod may add a table while it is called
        }
    }
}

const Value& Get(const Values& values, size_t index) { return values.begin()[index]; }

}  // namespace

void Start() {
    if (!s_Libraries.empty()) {
        return;
    }
    for (const Mod& mod : std::vector<Mod>(GetMods())) {  // a copy: the mods add options to the list
        if (!mod.library.empty()) {
            s_Libraries.emplace_back(new Library);
            Library* library = s_Libraries.back().get();
            library->id = mod.id;
            Load(mod, library);
            lua::Print(mod.id + (library->isRunning ? ": its native code is running" : " was not started: " + library->reason), !library->isRunning);
        }
    }
}

void Tell(const char* event, const Values& values) {
    if (s_Libraries.empty()) {
        return;
    }
    const std::string name = event;
    ForEach([&](const PcModEvents& events) {
        void* user = events.user;
        const auto call = [user](void (*function)(void*)) {
            if (function != nullptr) {
                function(user);
            }
        };
        if (name == "frame") {
            call(events.frame);
        } else if (name == "frame_end") {
            call(events.frameEnd);
        } else if (name == "battle_start") {
            call(events.battleStart);
        } else if (name == "battle_end") {
            call(events.battleEnd);
        } else if (name == "map_load" && events.mapLoad != nullptr) {
            events.mapLoad(user, Get(values, 0).text.c_str());
        } else if (name == "map_unload" && events.mapUnload != nullptr) {
            events.mapUnload(user, Get(values, 0).text.c_str());
        } else if ((name == "area_enter" || name == "area_leave") && events.area != nullptr) {
            events.area(user, Get(values, 0).text.c_str(), name == "area_enter");
        } else if (name == "item_get" && events.itemGet != nullptr) {
            events.itemGet(user, game::FindItem(Get(values, 0).text.c_str()));
        }
    });
}

int Change(const char* event, int number, const Values& values) {
    if (strcmp(event, "damage") == 0) {
        ForEach([&](const PcModEvents& events) {
            if (events.damage != nullptr) {
                // A hit from nobody (poison, the stage) counts as the stage's.
                const int side = game::GetUnitSide(Get(values, 0).number);
                number = events.damage(events.user, number, side >= 0 ? side : 2, game::GetUnitSide(Get(values, 1).number));
            }
        });
    }
    return number;
}

void Paint(hud::Canvas& canvas) {
    s_Canvas = &canvas;
    ForEach([](const PcModEvents& events) {
        if (events.renderOverlay != nullptr) {
            events.renderOverlay(events.user);
        }
    });
    s_Canvas = nullptr;
}

std::vector<std::string> GetHooks(const std::string& id) {
    for (const auto& library : s_Libraries) {
        if (library->id == id) {
            return library->hookNames;
        }
    }
    return {};
}

bool IsRunning(const std::string& id, std::string* reason) {
    for (const auto& library : s_Libraries) {
        if (library->id == id) {
            *reason = library->reason;
            return library->isRunning;
        }
    }
    reason->clear();
    return false;
}

}  // namespace native
}  // namespace code_mods
}  // namespace pce
