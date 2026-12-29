// The scenes that Paper Cut's settings shorten. "Skip any scene", its pause and B held for the texts are done by
// features/paper_cut/field_scenes.cpp; here are the game's own skips (they leave everything as the scene would have), and the
// walks and trips that come again and again ("Shorter Glitz Pit and train trips").

#include <cstring>

#include "angelscript.h"
#include "as/context.h"
#include "as/manager.h"
#include "fast_forward/fast_forward.h"
#include "framework/kit.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/field_scenes.h"
#include "port/statesync.h"
#include "pouch/switch.h"
#include "ui/manager.h"
#include "wld/fld/manager.h"

bool pce_SkipsRepeated(asIScriptContext* context);  // repeated.cpp

namespace {

enum { ANY_OFF, ANY_HOLD, ANY_AUTOMATIC };        // the choices of "skip_any_scene"
enum { SCENES_OFF, SCENES_SEEN, SCENES_ALWAYS };  // and of "skip_scenes": the game itself lets seen ones be skipped

const int RACE_SPEED = 8;

const pce::paper_cut::Setting s_Any("skip_any_scene"), s_Scenes("skip_scenes"), s_Trips("pace_trims");
bool s_Races = false;  // the guard's walk runs to its end

bool HasTrips() { return s_Trips.IsOn() && !portStateSyncOn(); }

// The later trips by train and airship; the first ones, with their stories, are other functions.
struct Function {
    const char* space;
    const char* name;
};
const Function TRIPS[] = {
    {"gor_04", "evt_train2"},          {"hom_00", "evt_train_nidome"},     {"hom_00", "evt_hom_touchaku_nidome"},
    {"rsh_02", "evt_nidome"},          {"rsh_02", "evt_nidome_touchaku"},  {"pik_00", "evt_pik_00_arrival"},
    {"hom_11", "init_evt"},            {"hom_12", "init_evt"},
};
const Function GUARD[] = {{"tou_main", "evt_gardman"}, {"tou_main", "talk_gardman"}};

template <size_t N>
bool IsIn(asIScriptContext* context, const Function (&functions)[N]) {
    for (asUINT level = 0; level < context->GetCallstackSize(); level++) {
        const asIScriptFunction* function = context->GetFunction(level);
        if (function == nullptr) {
            continue;
        }
        for (const Function& one : functions) {
            if (strcmp(function->GetName(), one.name) == 0 && strcmp(function->GetNamespace(), one.space) == 0) {
                return true;
            }
        }
    }
    return false;
}

/** The guard of the Glitz Pit brings Mario to the ring, not for the first time. */
bool IsWithGuard() {
    if (!HasTrips() || as::g_Manager == nullptr || pouch::g_Switch == nullptr ||
        !pouch::g_Switch->getGswf("GSWF_TOU_1ST_LEAGU_1ST_MATCH")) {
        return false;
    }
    for (as::Context* context : as::g_Manager->m_ContextLists) {
        for (; context != nullptr; context = context->m_Next) {
            if (context->m_State == as::Context::STATE_RUNNING && context->m_ScriptContext != nullptr &&
                IsIn(context->m_ScriptContext, GUARD)) {
                return true;
            }
        }
    }
    return false;
}

/** The black bars are in: the game plays a scene. */
bool IsInScene() {
    return pce::features::IsInGame() && wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_CinemaIsOut &&
           !wld::fld::g_Manager->isBattle();
}

/** The player has to choose something. */
bool IsChoosing() {
    if (ui::g_Manager != nullptr && ui::g_Manager->m_Keyboard != nullptr) {
        return true;
    }
    if (msg::g_Manager == nullptr) {
        return false;
    }
    for (const auto& message : msg::g_Manager->m_Messages) {
        if (message.m_State == msg::Message::STATE_SELECT_WAIT || message.m_State == msg::Message::STATE_SELECT) {
            return true;
        }
    }
    return false;
}

pce::features::EachFrame s_Frame([] {
    s_Races = IsInScene() && !IsChoosing() && IsWithGuard();
    if (s_Races) {
        pce::features::RequestSpeed(RACE_SPEED);
    }
});

}  // namespace

/** For the text windows: pages appear whole and turn by themselves. */
bool pce_RacesText() { return s_Races || pce::field::IsRacingText(); }

/** For the scenes that the game lets one skip once they were seen: whether they can be from the first time on. */
bool pce_SkipsFirstTime() { return s_Scenes.Get() == SCENES_ALWAYS || s_Any.Get() == ANY_AUTOMATIC; }

/** For the game's own skip, as it asks for the + Button: whether to skip without it. */
bool pce_SkipsScene() {
    const bool isSkipping = pce::field::IsSkippingScene();
    as::Context* current = as::Context::current();
    asIScriptContext* context = current != nullptr ? current->m_ScriptContext : nullptr;
    const asIScriptFunction* function = context != nullptr ? context->GetFunction(0) : nullptr;
    if (function == nullptr || function->GetNamespace() == nullptr || strstr(function->GetNamespace(), "evt_skip") == nullptr) {
        return false;  // another script that looks at the button
    }
    return isSkipping || (HasTrips() && IsIn(context, TRIPS)) || pce_SkipsRepeated(context);
}
