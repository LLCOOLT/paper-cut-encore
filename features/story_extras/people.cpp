// Puts the people on their maps, and runs their talks and fights (people.as has the parts that wait).
#include "people.h"
#include "clear_spot.h"

#include <stdio.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/features.h"
#include "encore/open_world.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/scripts.h"
#include "mode_kit/kit.h"
#include "pages/pages.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace people {
namespace {

struct Known {
    Person person;
    bool isGone = false;      // dismissed, or handed back to the game
    int tries = 0;            // how often he was to come into this room, and did not
    bool isSwitched = false;  // somebody of the game's own has our talk
    // The talk that he had before: a function of the map's script, and that script.
    std::string usualTalk;
    as::ScriptHandle usualScript;
    math::Vec3 place = math::Vec3(0.0f, 0.0f, 0.0f);  // where he stands on the map
};
std::vector<Known>& GetPeople() {
    static std::vector<Known> s_People;
    return s_People;
}

const int MOST_TRIES = 20;
Known* s_Coming = nullptr;   // the one the script is putting on the map
Known* s_Talking = nullptr;  // the one Mario talks to
std::string s_Battle;
std::function<void(bool)> s_After;
std::string s_HandedOver, s_SaidAfter;
bool s_IsDismissed = false;
bool s_IsUsualWanted = false;
as::ScriptHandle s_Script;
as::ContextHandle s_Context;
int s_Rest = 0;  // frames in which nobody can be bumped into: after a talk, and as Mario comes to a map

wld::fld::npc::Npc* Find(const Person& person) { return wld::fld::g_Manager->m_NpcManager->find(person.name); }

const int BUMP_REST = 180;  // three seconds, as after a battle that one ran away from

bool IsBumped(wld::fld::npc::Npc* npc, f32 reach) {
    const auto* const mario = features::GetPlayer();
    if (mario == nullptr || !npc->m_StateReady) {
        return false;
    }
    const f32 x = mario->m_Position.get_x() - npc->m_Position.get_x(), z = mario->m_Position.get_z() - npc->m_Position.get_z();
    const f32 y = mario->m_Position.get_y() - npc->m_Position.get_y();
    // Somebody wide keeps Mario farther away than that: then it is where the two touch.
    reach = std::max(reach, (npc->m_HitWidth + mario->m_HitWidth) * 0.5f + 0.5f);
    return x * x + z * z < reach * reach && y > -3.0f && y < 3.0f;
}

/** The script runs the function with the person in s_Coming. */
void Run(const char* function, Known* known) {
    if (s_Script.get() == nullptr) {
        static bool s_IsTried = false;
        if (s_IsTried) {
            return;
        }
        s_IsTried = true;
        s_Script = features::LoadScript("story_extras/story_extras_people.as");
    }
    const as::Context* context = s_Context.get();
    if (s_Script.get() != nullptr && (context == nullptr || context->m_State != as::Context::STATE_RUNNING)) {
        s_Coming = known;
        s_Context = as::g_Manager->createNamedContext("people", s_Script, function, 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

void Update() {
    if (!features::IsInGame()) {
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    static std::string s_Map;
    // A map that is entered again under the same name has to be noticed too, so any time without the field counts.
    const wld::fld::Manager* field = wld::fld::g_Manager;
    const bool isEntering = s_Map != map || (field->m_MaplinkManager != nullptr && field->m_MaplinkManager->m_Step != wld::fld::maplink::Manager::STEP_FIELD);
    if (isEntering) {
        s_Map = map;
        s_Rest = BUMP_REST;
        for (Known& known : GetPeople()) {
            known.isGone = known.isSwitched = false;
            known.tries = 0;
        }
        return;
    }
    if (!features::IsFieldFree() || features::IsModeOn()) {
        return;
    }
    s_Rest -= s_Rest > 0 ? 1 : 0;
    for (Known& known : GetPeople()) {
        if (known.isGone || map != known.person.map) {
            continue;
        }
        wld::fld::npc::Npc* npc = Find(known.person);
        if (npc != nullptr && known.person.reach > 0.0f && s_Rest == 0 && known.person.isWanted() && IsBumped(npc, known.person.reach)) {
            s_Rest = BUMP_REST;
            npc->changeState(wld::fld::npc::NPC_STATE_TALKING, false);
            return;
        }
        if (npc != nullptr && known.person.kind != nullptr && npc->m_StateReady && npc->isVisible() && !known.person.isWanted()) {
            fprintf(stderr, "[people] %s isn't wanted any more\n", known.person.name);
            npc->hide();
            npc->changeState(wld::fld::npc::NPC_STATE_ZOMBIE, true);
            npc->m_Dispos.setDefeat(false);  // (the game notes him as beaten, and he would never be seen here again)
            return;
        }
        if (known.person.kind == nullptr) {
            if (npc != nullptr && !known.isSwitched && known.person.isWanted()) {
                const wld::chr::ScriptFunc& talk = npc->m_ActionWork.m_Actions[wld::fld::npc::ACTION_TYPE_TALK];
                if (talk.m_FuncName != "people::Talk") {
                    known.usualTalk = talk.m_FuncName;
                    known.usualScript = talk.m_Script;
                }
                Run("void people::TakeOver()", &known);
                return;
            }
        } else if (npc == nullptr && known.person.isWanted() &&
                   (known.person.findPlace == nullptr || known.person.findPlace(&known.person.x, &known.person.y, &known.person.z))) {
            // (an enemy walks about, and those whose place a map tells stand where it says)
            known.place = math::Vec3(known.person.x, known.person.y, known.person.z);
            if (known.person.ready == nullptr && known.person.findPlace == nullptr) {
                known.place = FindClearSpot(known.place, known.person.name);
            }
            const as::Context* const context = s_Context.get();
            if (context == nullptr || context->m_State != as::Context::STATE_RUNNING) {
                // The next one in the row comes in once he is there. Whom the map does not take must not keep the others out.
                if (++known.tries > MOST_TRIES) {
                    fprintf(stderr, "[people] %s can't come in\n", known.person.name);
                    known.isGone = true;
                    continue;
                }
                Run("void people::Enter()", &known);
            }
            return;
        }
    }
}
features::EachFrame s_Frame(Update);

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, in the namespace "people"
// ---------------------------------------------------------------------------------------------------------------------

as::string GetName() {
    as::Context::current()->done();
    return as::string(s_Coming != nullptr ? s_Coming->person.name : "");
}
as::string GetKind() {
    as::Context::current()->done();
    return as::string(s_Coming != nullptr && s_Coming->person.kind != nullptr ? s_Coming->person.kind : "");
}
enum Place { PLACE_X, PLACE_Y, PLACE_Z, PLACE_DIRECTION, PLACE_SCALE };
f32 GetPlace(s32 what) {
    as::Context::current()->done();
    if (s_Coming == nullptr) {
        return 0.0f;
    }
    const Person& person = s_Coming->person;
    const f32 values[] = {s_Coming->place.get_x(), s_Coming->place.get_y(), s_Coming->place.get_z(), person.direction, person.scale};
    return values[what];
}
bool IsEnemyComing() { return s_Coming != nullptr && s_Coming->person.ready != nullptr; }
bool IsDark() {
    as::Context::current()->done();
    return s_Coming != nullptr && s_Coming->person.isDark;
}
/** Red, green, blue and how strong the tint is, each up to 1. */
f32 GetTint(s32 part) {
    as::Context::current()->done();
    const u32 tint = s_Coming != nullptr ? s_Coming->person.tint : 0;
    return part == 3 ? (tint != 0 ? 0.35f : 0.0f) : (tint >> (16 - 8 * part) & 0xff) / 255.0f;
}
/**
 * Whether the character is on the map but not ready yet. Our scripts go on when the map changes, and the game's own
 * npc::WaitIsReady can't take a character who is gone.
 */
bool IsComing(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    const wld::fld::npc::Npc* npc = handle.get();
    return npc != nullptr && !npc->m_StateReady;
}
bool IsThere(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    return handle.get() != nullptr;
}
bool IsEnemy() {
    as::Context::current()->done();
    return s_Coming != nullptr && s_Coming->person.ready != nullptr;
}
void SetReady(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    if (IsEnemyComing() && handle.get() != nullptr) {
        s_Coming->person.ready(handle.get());
    }
}
/** What Mario gets in this talk, once; "" for nothing. */
as::string TakeHandedOver() {
    as::Context::current()->done();
    return as::string(std::exchange(s_HandedOver, "").c_str());
}
/** The last words of the talk are open now, if there are any. */
void OpenAfter() {
    as::Context::current()->done();
    if (!s_SaidAfter.empty()) {
        pages::OpenText(modes::MakePages(std::exchange(s_SaidAfter, "")));
    }
}
void SetSwitched() {
    as::Context::current()->done();
    if (s_Coming != nullptr) {
        s_Coming->isSwitched = true;
    }
}

/** The talk with the character begins. */
void Open(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    pages::CloseAll();
    s_Talking = nullptr;
    s_Battle.clear();
    s_HandedOver.clear();
    s_SaidAfter.clear();
    s_After = nullptr;
    s_IsDismissed = false;
    s_IsUsualWanted = false;
    for (Known& known : GetPeople()) {
        if (handle.get() != nullptr && pouch::g_PouchData->mapName == known.person.map && Find(known.person) == handle.get()) {
            s_Talking = &known;
            if (known.person.kind == nullptr && !known.person.isWanted()) {
                // Nothing to say any more, for example because the option was turned off on this map.
                TalkAsUsual();
                HandBack();
                return;
            }
            known.person.open();
            return;
        }
    }
}

bool HasFight() {
    as::Context::current()->done();
    return !s_Battle.empty();
}

std::string GetArea(const std::string& name) { return name.substr(0, name.find('_')); }

/** Gives the enemy that nobody sees the battle. False: there is no such battle. */
bool BeginFight(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    wld::fld::npc::Npc* enemy = handle.get();
    if (enemy == nullptr) {
        return false;
    }
    wld::btl::data::LoadMapDispos(GetArea(s_Battle).c_str());
    enemy->m_BattleSetData.m_Group = nullptr;
    enemy->setBattleSetIdDirect(s_Battle);
    if (enemy->m_BattleSetData.m_Group == nullptr) {
        fprintf(stderr, "[people] no battle is called %s\n", s_Battle.c_str());
        return false;
    }
    enemy->m_BattleSetData.m_Flags |= wld::btl::BATTLESET_FLAG_LOSS_ALLOWED;
    // An enemy of the room that touched Mario during the talk waits in this list, and the battle would be against that one.
    wld::fld::npc::g_Manager->m_BattleEntries.clear();
    return true;
}

void EndFight(bool isWon) {
    as::Context::current()->done();
    if (GetArea(s_Battle) != GetArea(pouch::g_PouchData->mapName)) {
        wld::btl::data::LoadMapDispos(GetArea(pouch::g_PouchData->mapName).c_str());
    }
    s_Battle.clear();
    const std::function<void(bool)> after = std::move(s_After);
    s_After = nullptr;
    if (after) {
        after(isWon);
    }
}

bool IsDismissed() {
    as::Context::current()->done();
    return s_IsDismissed;
}

/** The name of the game's own function for the talk that goes on, if it is wanted now; else nothing. */
as::string GetUsualTalk() {
    as::Context::current()->done();
    return as::string(s_IsUsualWanted && s_Talking != nullptr ? s_Talking->usualTalk.c_str() : "");
}
/** The script which has that function. */
as::ScriptHandle GetUsualScript() {
    as::Context::current()->done();
    return s_Talking != nullptr ? as::ScriptHandle(s_Talking->usualScript.get()) : as::ScriptHandle();
}

as::RegisterNamespace s_Namespace("people");
as::RegisterGlobalFunction s_GetName("people", asFUNCTION(GetName), "string GetName()");
as::RegisterGlobalFunction s_GetKind("people", asFUNCTION(GetKind), "string GetKind()");
as::RegisterGlobalFunction s_GetPlace("people", asFUNCTION(GetPlace), "as_f32 GetPlace(int what)");
as::RegisterGlobalFunction s_IsDark("people", asFUNCTION(IsDark), "bool IsDark()");
as::RegisterGlobalFunction s_GetTint("people", asFUNCTION(GetTint), "as_f32 GetTint(int part)");
as::RegisterGlobalFunction s_IsComing("people", asFUNCTION(IsComing), "bool IsComing(npc::Handle person)");
as::RegisterGlobalFunction s_IsThere("people", asFUNCTION(IsThere), "bool IsThere(npc::Handle person)");
as::RegisterGlobalFunction s_IsEnemy("people", asFUNCTION(IsEnemy), "bool IsEnemy()");
as::RegisterGlobalFunction s_SetReady("people", asFUNCTION(SetReady), "void SetReady(npc::Handle person)");
as::RegisterGlobalFunction s_TakeHandedOver("people", asFUNCTION(TakeHandedOver), "string TakeHandedOver()");
as::RegisterGlobalFunction s_OpenAfter("people", asFUNCTION(OpenAfter), "void OpenAfter()");
as::RegisterGlobalFunction s_SetSwitched("people", asFUNCTION(SetSwitched), "void SetSwitched()");
as::RegisterGlobalFunction s_Open("people", asFUNCTION(Open), "void Open(npc::Handle person)");
as::RegisterGlobalFunction s_HasFight("people", asFUNCTION(HasFight), "bool HasFight()");
as::RegisterGlobalFunction s_BeginFight("people", asFUNCTION(BeginFight), "bool BeginFight(npc::Handle enemy)");
as::RegisterGlobalFunction s_EndFight("people", asFUNCTION(EndFight), "void EndFight(bool is_won)");
as::RegisterGlobalFunction s_IsDismissedFunction("people", asFUNCTION(IsDismissed), "bool IsDismissed()");
as::RegisterGlobalFunction s_GetUsualTalk("people", asFUNCTION(GetUsualTalk), "string GetUsualTalk()");
as::RegisterGlobalFunction s_GetUsualScript("people", asFUNCTION(GetUsualScript), "as::ScriptHandle GetUsualScript()");

}  // namespace

Register::Register(const Person& person) { GetPeople().push_back({person}); }

void Fight(const std::string& battle, std::function<void(bool isWon)> after) {
    s_Battle = battle;
    s_After = std::move(after);
}

bool IsOurs(const wld::fld::npc::Npc* npc) {
    for (const Known& known : GetPeople()) {
        if (known.person.kind != nullptr && npc != nullptr && wld::fld::npc::g_Manager->find(known.person.name) == npc) {
            return true;
        }
    }
    return false;
}

void HandOver(const std::string& item) { s_HandedOver = item; }
void SayAfter(const std::string& text) { s_SaidAfter = text; }

void Dismiss() {
    s_IsDismissed = true;
    if (s_Talking != nullptr) {
        s_Talking->isGone = true;
    }
}

void HandBack() {
    if (s_Talking != nullptr) {
        s_Talking->isGone = true;
        if (wld::fld::npc::Npc* npc = Find(s_Talking->person)) {
            // Npc::resetSwitch doesn't know the functions that a map's script gives a character, so not that one.
            if (!s_Talking->usualTalk.empty()) {
                npc->setTalkEvent(s_Talking->usualTalk.c_str(), s_Talking->usualScript);
            }
        }
    }
}

void TalkAsUsual() { s_IsUsualWanted = true; }

bool GoTo(const char* map, const char* entrance) {
    if (!features::IsFieldFree() || features::IsModeOn()) {
        return false;
    }
    // The way out is a link of the kind that the game's own events use, made for this. As in the game's own tables, no
    // text is missing: "" and "none" stand for the default. The strings have to stay as long as the link.
    static std::string s_From, s_Map, s_Entrance;
    s_From = wld::fld::g_Manager->m_MapData->m_Name;
    s_Map = map;
    s_Entrance = entrance;
    wld::fld::maplink::LinkData data = {};
    data.m_Locate = data.m_ExitFadeOut = data.m_NextFadeIn = data.m_DirSub = "";
    data.m_GoalLocate = data.m_EnterLocate = data.m_Dir = data.m_EnterFunc = data.m_ExitFunc = "none";
    data.m_DokanLobj = data.m_DokanAnim = data.m_DokanCamera = "";
    data.m_OnOff = "OFF";
    data.m_Map = s_From.c_str();
    data.m_Name = "people_exit";
    data.m_NextMap = s_Map.c_str();
    data.m_NextName = s_Entrance.c_str();
    data.m_ForceChange = true;
    data.m_PlayerKind = "マリオ";
    data.m_Kind = "イベント";
    wld::fld::maplink::Manager* links = wld::fld::g_Manager->m_MaplinkManager;
    links->addLink(data);
    links->exitEvent(wld::fld::g_Manager->m_GmapManager->getGmap(), data.m_Name, wld::fld::maplink::Manager::EXIT_EVENT_PRIORITY);
    return true;
}

void AddCoins(s32 number) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    pouch->coin = static_cast<s16>(std::min<s32>(pouch->coin + number, pouch::COIN_MAX));
}

bool IsStoryAt(const char* event) { return pce_HasStoryReached(event); }

}  // namespace people
}  // namespace pce
