#include "scripts.h"

#include <stdio.h>
#include <stdlib.h>

#include <sstream>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/features.h"
#include "kit.h"
#include "package.h"
#include "settings.h"

namespace pce {
namespace features {
namespace {

struct OptionScript {
    std::string id;
    as::ScriptHandle script;
};
std::vector<OptionScript> s_OptionScripts;
s32 s_Value;

void Call(const OptionScript& option, const char* name) {
    const std::string function = "void " + option.id + "::" + name + "()";
    if (as::g_Manager->findFunction(option.script.get(), function.c_str(), nullptr, true) == nullptr) {
        return;
    }
    const as::ContextHandle context = as::g_Manager->createContext(name, option.script, function.c_str(), 0, 0, as::CONTEXT_MAIN_THREAD);
    as::g_Manager->executeContext(context);
    if (context.get() != nullptr && context->m_State == as::Context::STATE_RUNNING) {
        fprintf(stderr, "[feature] %s waits, which it can't in an event\n", function.c_str());
        as::g_Manager->stopContext(context, false);
    }
}

s32 GetValue() {
    as::Context::current()->done();
    return s_Value;
}
void SetValue(s32 value) {
    s_Value = value;
    as::Context::current()->done();
}

/** An option that isn't there is a mistake in the script, which the log should show. */
const Option* AskFor(const as::string& key) {
    const Option* option = FindOption(key.c_str());
    if (option == nullptr) {
        fprintf(stderr, "[feature] there is no option %s\n", key.c_str());
    }
    return option;
}
s32 GetOption(const as::string& key) {
    as::Context::current()->done();
    return AskFor(key) != nullptr ? GetSetting(key.c_str()) : 0;
}
bool SetOption(const as::string& key, s32 value) {
    as::Context::current()->done();
    return AskFor(key) != nullptr && SetSetting(key.c_str(), value);
}
bool IsOn(const as::string& key) { return GetOption(key) != 0; }
bool IsChoice(const as::string& key, const as::string& choice) {
    as::Context::current()->done();
    const Option* option = AskFor(key);
    return option != nullptr && option->kind == Option::KIND_CHOICE && option->choices[GetSetting(key.c_str())] == choice.c_str();
}

as::RegisterNamespace s_EventNamespace("event");
as::RegisterGlobalFunction s_GetValue("event", asFUNCTION(GetValue), "int GetValue()");
as::RegisterGlobalFunction s_SetValue("event", asFUNCTION(SetValue), "void SetValue(int value)");
as::RegisterNamespace s_OptionNamespace("option");
as::RegisterGlobalFunction s_GetOption("option", asFUNCTION(GetOption), "int Get(const string& key)");
as::RegisterGlobalFunction s_SetOption("option", asFUNCTION(SetOption), "bool Set(const string& key, int value)");
as::RegisterGlobalFunction s_IsOn("option", asFUNCTION(IsOn), "bool IsOn(const string& key)");
as::RegisterGlobalFunction s_IsChoice("option", asFUNCTION(IsChoice), "bool Is(const string& key, const string& choice)");

}  // namespace

as::ScriptHandle LoadScript(const std::string& file) {
    const as::ScriptHandle script = as::g_Manager->openScriptNow(("features:/" + file).c_str(), true, true);
    if (script.get() == nullptr || !as::g_Manager->buildScript(script, true)) {
        fprintf(stderr, "[feature] %s: %s\n", file.c_str(), script.get() == nullptr ? "no such script" : "does not compile");
        UnloadScript(script);
        return as::ScriptHandle();
    }
    return script;
}

void UnloadScript(const as::ScriptHandle& script) {
    if (script.get() != nullptr) {
        as::g_Manager->stopScript(script, false);
        as::g_Manager->releaseScript(script);
    }
}

void RunOptionScript(const std::string& id, const std::string& name) {
    for (const OptionScript& option : s_OptionScripts) {
        if (option.id == id) {
            Call(option, name.c_str());
        }
    }
}

void LoadOptionScripts() {
    for (const Package& package : GetPackages()) {
        if (!package.optionsScript.empty()) {
            const as::ScriptHandle script = LoadScript(package.id + "/" + package.optionsScript);
            if (script.get() != nullptr) {
                s_OptionScripts.push_back({package.id, script});
            }
        }
    }
    // For the tests: the scripts named here, such as "short_rush/short_rush.as", are compiled and stay
    // loaded, more at once than any player's game has.
    if (const char* names = getenv("PCE_CHECK_SCRIPTS")) {
        int good = 0, all = 0;
        std::istringstream files(names);
        for (std::string file; files >> file; all++) {
            good += LoadScript(file).get() != nullptr ? 1 : 0;
        }
        fprintf(stderr, "[mode] scripts: %d of %d\n", good, all);
    }
}

}  // namespace features
}  // namespace pce

s32 pce_RunEvent(const char* name, s32 value) {
    using namespace pce::features;
    s_Value = RunEventFunctions(name, value);
    for (const OptionScript& option : s_OptionScripts) {
        Call(option, name);
    }
    return s_Value;
}
