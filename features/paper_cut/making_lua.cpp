// The Lua mods as Paper Cut's console, Mods tab and challenge rules ask for them (extern/paper_cut/include/port/lua_mods.h),
// answered by the Lua host that this game already has (features/code_mods). Paper Cut's own host is not used beside it:
// each mod would run twice.
#include <SDL3/SDL_timer.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "code_mods/events.h"
#include "code_mods/lua_host.h"
#include "code_mods/mod_list.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "port/lua_mods.h"

namespace {

namespace lua = pce::code_mods::lua;

const char CHANGED[] = ": its files have changed";
const char STOPPED[] = " stopped: ";

bool s_IsStartAsked = false;
std::vector<std::string> s_Read;  // the console's lines as the last frame left them

std::string s_LastError;
unsigned long long s_LastErrorAt = 0;

std::string s_Changed;   // the mod whose files changed last, until it is known how its new start went
std::string s_Reloaded;  // the last one that runs again
unsigned s_ReloadedAt = 0;

/** How many of the console's lines were there in the last frame. The host keeps only the newest, so the first may be gone. */
size_t CountKnown(const std::vector<lua::Line>& lines) {
    for (size_t gone = 0; gone < s_Read.size(); gone++) {
        const size_t count = s_Read.size() - gone;
        if (count <= lines.size() && std::equal(s_Read.begin() + static_cast<std::ptrdiff_t>(gone), s_Read.end(), lines.begin(),
                                                [](const std::string& old, const lua::Line& line) { return old == line.text; })) {
            return count;
        }
    }
    return 0;
}

/** Finds in the new lines what the host tells nobody: when a mod stopped, and when one started again by itself. */
void ReadConsole() {
    const std::vector<lua::Line>& lines = lua::GetConsole();
    if (lines.size() == s_Read.size() && (lines.empty() || (lines.back().text == s_Read.back() && lines.front().text == s_Read.front()))) {
        return;
    }
    for (size_t i = CountKnown(lines); i < lines.size(); i++) {
        const std::string& text = lines[i].text;
        // An error's first line; those after it say where it was.
        if (lines[i].isError && (i == 0 || !lines[i - 1].isError || text.find(STOPPED) != std::string::npos)) {
            s_LastError = text;
            s_LastErrorAt = SDL_GetTicks();
        }
        const size_t end = text.size() - std::min(text.size(), strlen(CHANGED));
        if (!lines[i].isError && end > 0 && text.compare(end, std::string::npos, CHANGED) == 0) {
            s_Changed = text.substr(0, end);
        }
    }
    s_Read.clear();
    for (const lua::Line& line : lines) {
        s_Read.push_back(line.text);
    }
}

pce::features::EachFrame s_EachFrame([] {
    if (s_IsStartAsked) {
        s_IsStartAsked = false;
        if (lua::IsOn()) {
            lua::Start();
        }
    }
    ReadConsole();
    if (!s_Changed.empty() && lua::GetState(s_Changed) == lua::STATE_RUNNING) {
        s_Reloaded = s_Changed;
        s_ReloadedAt = lua::GetFrame();
    }
    s_Changed.clear();
});

}  // namespace

extern "C" {

int portLuaConsoleCount(void) { return static_cast<int>(lua::GetConsole().size()); }

const char* portLuaConsoleLine(int i, int* error) {
    if (i < 0 || i >= portLuaConsoleCount()) {
        return nullptr;
    }
    const lua::Line& line = lua::GetConsole()[static_cast<size_t>(i)];
    if (error != nullptr) {
        *error = line.isError ? 1 : 0;
    }
    return line.text.c_str();
}

void portLuaConsoleClear(void) {
    ReadConsole();  // what came since the last frame still counts as an error
    lua::ClearConsole();
    s_Read.clear();
}

const char* portLuaLastError(unsigned long long* ticks) {
    if (s_LastError.empty()) {
        return nullptr;
    }
    *ticks = s_LastErrorAt;
    return s_LastError.c_str();
}

// In the next frame: the page may ask in the middle of one.
void portLuaReloadAll(void) { s_IsStartAsked = true; }

int portLuaModState(const char* modId, const char** error) {
    static std::string s_Error;
    *error = nullptr;
    // (never paused: this game's rooms have no part in the Lua mods)
    switch (lua::GetState(modId)) {
        case lua::STATE_RUNNING:
            return PORT_LUA_RUNNING;
        case lua::STATE_STOPPED:
            s_Error = lua::GetError(modId);
            *error = s_Error.c_str();
            return PORT_LUA_FAILED;
        default:
            return PORT_LUA_NONE;
    }
}

int portLuaDevMode(void) { return lua::IsOn() && pce_GetOption("code_mods.dev") != 0 ? 1 : 0; }

int portLuaDevErrors(char* out, int size) {
    std::string text;
    int count = 0;
    if (portLuaDevMode()) {
        for (const pce::code_mods::Mod& mod : pce::code_mods::GetMods()) {
            if (lua::GetState(mod.id) == lua::STATE_STOPPED) {
                text += mod.id + "\t" + lua::GetError(mod.id) + "\n";
                count++;
            }
        }
    }
    if (out != nullptr && size > 0) {
        snprintf(out, static_cast<size_t>(size), "%s", text.c_str());
    }
    return count;
}

const char* portLuaDevReloaded(unsigned* framesAgo) {
    if (s_Reloaded.empty()) {
        return nullptr;
    }
    *framesAgo = lua::GetFrame() - s_ReloadedAt;
    return s_Reloaded.c_str();
}

int portLuaRule(const char* key, int* value) { return lua::IsOn() && lua::FindRule(key, value) ? 1 : 0; }

int portLuaGuardResult(int result) {
    if ((result != 2 && result != 4 && result != 5) || !pce::code_mods::IsHeard("guard_result")) {
        return result;
    }
    const int kind = result == 4 ? 1 : result == 5 ? 2 : 0;
    const int back = pce::code_mods::Change("guard_result", kind);
    return back == 1 ? 4 : back == 2 ? 5 : back == 0 ? 2 : result;
}

int portLuaCommandLevel(int level) {
    if (!pce::code_mods::IsHeard("command_level")) {
        return level;
    }
    return std::min(std::max(pce::code_mods::Change("command_level", level), 0), 6);
}

}  // extern "C"
