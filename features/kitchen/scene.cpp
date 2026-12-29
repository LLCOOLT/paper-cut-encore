// The cooking scene for a dish from the book: it is the one Zess T. plays for ingredients that are picked by hand.
#include "scene.h"

#include <stdio.h>
#include <string.h>

#include "angelscript.h"
#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/script.h"
#include "as/string.h"
#include "mode_kit/kit.h"
#include "port/discover.h"
#include "quick_resume/place.h"

namespace pce {
namespace {

as::string s_First, s_Second;  // the scene takes the names from here as it begins
as::ContextHandle s_Scene;

/** Her function `name`, with the script that has it. */
asIScriptFunction* Find(const char* name, as::Script** owner) {
    for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        if (!script->m_Built || script->m_Module == nullptr) {
            continue;
        }
        for (asUINT i = 0; i < script->m_Module->GetFunctionCount(); i++) {
            asIScriptFunction* const function = script->m_Module->GetFunctionByIndex(i);
            if (function != nullptr && strcmp(function->GetName(), name) == 0 && strcmp(function->GetNamespace(), "gor_01") == 0) {
                *owner = script;
                return function;
            }
        }
    }
    return nullptr;
}

/** Runs her function and lets the script wait until it is over. */
void Play(const char* name, bool hasIngredients) {
    as::Context* const context = as::Context::current();
    if (as::Context::running()->isFirstCall()) {
        as::Script* owner = nullptr;
        asIScriptFunction* const function = Find(name, &owner);
        if (function == nullptr) {
            fprintf(stderr, "[kitchen] %s is not here\n", name);
            context->done();
            return;
        }
        s_Scene = as::g_Manager->createContext("kitchen_scene", as::ScriptHandle(owner), "", function, 0, 0, as::CONTEXT_MAIN_THREAD);
        if (hasIngredients && s_Scene.get() != nullptr) {
            s_Scene->m_ScriptContext->SetArgObject(0, &s_First);
            s_Scene->m_ScriptContext->SetArgObject(1, &s_Second);
        }
    }
    const as::Context* const scene = s_Scene.get();
    if (scene != nullptr && scene->m_State == as::Context::STATE_RUNNING) {
        context->wait();
        return;
    }
    context->done();
}

void PlayStanding() { Play("cooking_evt_hosei", false); }
void PlayCooking() {
    if (as::Context::running()->isFirstCall()) {
        portDiscoverUsed("recipe_cook");
    }
    Play("cooking_result", true);
}

bool IsMarioStanding() {
    as::Context::current()->done();
    return quick_resume::IsSafe();
}

as::RegisterNamespace s_Namespace("kitchen");
as::RegisterGlobalFunction s_IsMarioStanding("kitchen", asFUNCTION(IsMarioStanding), "bool IsMarioStanding()");
as::RegisterGlobalFunction s_PlayStanding("kitchen", asFUNCTION(PlayStanding), "void PlayStanding()");
as::RegisterGlobalFunction s_PlayCooking("kitchen", asFUNCTION(PlayCooking), "void PlayCooking()");

}  // namespace

bool kitchen::PlayScene(const std::string& first, const std::string& second) {
    as::Script* owner = nullptr;
    if (Find("cooking_result", &owner) == nullptr) {
        return false;
    }
    s_First = first.c_str();
    s_Second = second.c_str();
    return modes::RunScript("kitchen/kitchen.as", "kitchen::Cook");
}

}  // namespace pce
