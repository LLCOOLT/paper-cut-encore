// Core's story player (extern/core) in this game: what it asks the engine for, and the start of a run at any place.
// PCE_SCRIPT names the script. PCE_START="map=gor_02,w_bero story=11 party=1 level=2 items=ITEM_MUSHROOM,..." turns the
// new game that the file select starts into one at that place. PCE_AUTO_TEXT=0 leaves the messages alone.
// PCE_CHOICE="LABEL:N,*:N" answers a choice of the text LABEL with its N-th option (0 the first, which is the default).
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif

#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/string.h"
#include "gfx/camera.h"
#include "gfx/lct/locator.h"
#include "gfx/models/default_obj.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "pcc/story.h"
#include "pcc/story_events.h"
#include "pce/input.h"
#include "pce/testing.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "scene/manager.h"
#include "scene/scene.h"
#include "sw/sw.h"
#include "ui/hud/message_window.h"
#include "ui/hud/selector.h"
#include "wld/cam/manager.h"
#include "wld/fld/col/manager.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/map/mri.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "wld/manager.h"
#include "collision/hit/check_c_tree.h"
#include "collision/hit/hit_info.h"
#include "collision/hit/relay_point.h"
#include "collision/hit/shape_obj.h"
#include "collision/object/obj_root.h"
#include "global/c_collision_scene.h"

const char* pce_GetWaitingFunction(asIScriptContext* script);
void pce_PrintCalls(asIScriptContext* script);
bool pce_PilotCheck(const std::string& what);  // pilot_checks.cpp
bool pce_PilotReadsMessages();
bool pce_PilotIsHandsOff();
bool pce_PilotTypes(std::string* text);
extern void (*pce_DescribeCrash)();

namespace {

using pcc::story::Message;
using pcc::story::Screen;
using wld::fld::player::Player;

/** Core counts in the GameCube game's units, ten to one of this game's. */
const float SCALE = 10.0f;
math::Vec3 Scaled(const math::Vec3& at) { return math::Vec3(at.get_x() * SCALE, at.get_y() * SCALE, at.get_z() * SCALE); }

const char* Env(const char* name) {
    const char* value = getenv(name);
    return value != nullptr ? value : "";
}
bool IsSet(const char* name) { return *Env(name) != '\0' && strcmp(Env(name), "0") != 0; }

const char* GetSceneName() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr
               ? *reinterpret_cast<const char* const*>(manager->m_CurrentEntry) : "";
}
bool IsInGame() { return strcmp(GetSceneName(), "D_GamePlay") == 0 && wld::fld::g_Manager != nullptr; }
int GetFieldState() {
    if (!IsInGame() || wld::fld::g_Manager->m_StateManager == nullptr || wld::fld::g_Manager->m_StateManager->m_Current == nullptr) {
        return -1;
    }
    return wld::fld::g_Manager->m_StateManager->m_Current->m_Id;
}
bool IsBattle() { return IsInGame() && wld::fld::g_Manager->isBattle(); }
const char* GetMapName() {
    return IsInGame() && pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName.c_str() : "";
}
/**
 * The story's place by the GameCube game's numbers, which scripts use: the events are the same and in the same order, but
 * this game counts them without the gaps. The two it alone has
 * (STG6_49_00, STG6_71_01) count as the ones before them.
 */
s32 GetStory() {
    std::string name = pouch::g_PouchData->gswEvent;
    for (; !name.empty(); name.resize(name.find_last_of('_') == std::string::npos ? 0 : name.find_last_of('_'))) {
        for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
            if (name == event.name) {
                return event.number;
            }
        }
    }
    return 0;
}
void SetStory(int number) {
    for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
        if (event.number == number) {
            strcpy(pouch::g_PouchData->gswEvent, event.name);
            return;
        }
    }
    fprintf(stderr, "[pilot] no story event %d\n", number);
}

Player* GetPlayer() {
    if (!IsInGame() || wld::fld::player::g_Manager == nullptr) {
        return nullptr;
    }
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        return static_cast<Player*>(&chr);
    }
    return nullptr;
}

/** Whether the player can walk now, and why not. */
bool HasControl(const char** why = nullptr) {
    const char* reason = nullptr;
    Player* player = GetPlayer();
    if (IsBattle()) {
        reason = "a battle";
    } else if (GetFieldState() != wld::fld::STATE_FIELD_MAIN) {
        reason = "not in the field";
    } else if (player == nullptr) {
        reason = "no player";
    } else if (!player->isFree()) {
        reason = "an event";
    }
    if (why != nullptr) {
        *why = reason;
    }
    return reason == nullptr;
}

template <class Manager>
wld::chr::Chr* FindChr(Manager* manager, const std::string& name) {
    if (manager != nullptr) {
        for (wld::chr::Chr& chr : manager->m_ChrList) {
            if (name == chr.m_Name) {
                return &chr;
            }
        }
    }
    return nullptr;
}

/**
 * What stands here in the place of the GameCube game's `name` on this map: PCE_PLACES names a file with the lines
 * "MAP NAME = OTHER" and "MAP NAME = X Y Z" (GameCube units).
 */
const std::string* FindOther(const std::string& name) {
    static std::map<std::string, std::string> s_Others;
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        std::ifstream file(Env("PCE_PLACES"));
        for (std::string line; std::getline(file, line);) {
            const size_t equals = line.find(" = ");
            if (line[0] != '#' && equals != std::string::npos) {
                std::string value = line.substr(equals + 3);
                value = value.substr(0, value.find("  #"));
                while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) {
                    value.pop_back();
                }
                s_Others[line.substr(0, equals)] = value;
            }
        }
    }
    const auto found = s_Others.find(std::string(GetMapName()) + " " + name);
    return found != s_Others.end() ? &found->second : nullptr;
}

/** The place called `name`: a door or exit, an area, a character or object, or a part of the map's model. */
bool FindPlace(std::string name, math::Vec3* out, const char** kind = nullptr) {
    // No map is loaded at the title, and none while one changes to the next.
    if (!IsInGame() || GetFieldState() < 0) {
        return false;
    }
    if (const std::string* other = FindOther(name)) {
        float x, y, z;
        if (sscanf(other->c_str(), "%f %f %f", &x, &y, &z) == 3) {
            *out = math::Vec3(x / SCALE, y / SCALE, z / SCALE);
            return true;
        }
        name = *other;
    }
    wld::fld::Manager* field = wld::fld::g_Manager;
    const char* what = "";
    const auto found = [&](const char* k) {
        what = k;
        if (kind != nullptr) {
            *kind = what;
        }
        return true;
    };
    const s32 link = field->m_MaplinkManager != nullptr ? field->m_MaplinkManager->findIndex(name.c_str()) : -1;
    if (link >= 0) {
        f32 x = 0.0f, y = 0.0f, z = 0.0f;
        field->m_MaplinkManager->getPos(link, x, y, z, false);
        *out = math::Vec3(x, y, z);
        return found("link");
    }
    wld::chr::Chr* chr = FindChr(wld::fld::npc::g_Manager, name);
    if (chr != nullptr) {
        *out = chr->getPos();
        return found("npc");
    }
    chr = FindChr(wld::fld::mobj::g_Manager, name);
    if (chr != nullptr) {
        *out = chr->getPos();
        return found("mobj");
    }
    chr = FindChr(field->m_ItemManager, name);
    if (chr != nullptr) {
        *out = chr->getPos();
        return found("item");
    }
    if (field->m_ColManager->isExistBoundingShape(name)) {
        *out = field->m_ColManager->getBoundingShapePos(name);
        return found("area");
    }
    wld::fld::gmap::Gmap* gmap = field->m_GmapManager->getGmap();
    if (gmap != nullptr && gmap->m_ModelLoads.m_Model.operator->() != nullptr) {
        gfx::models::DefaultObj* model = gmap->m_ModelLoads.m_Model->getCurrentObj();
        if (model != nullptr && model->m_Locators != nullptr) {
            const s32 bone = model->m_Locators->findBoneIndex(name.c_str());
            if (bone >= 0) {
                *out = math::Vec3(model->m_Locators->m_Skeleton->GetWorldMtxArray()[bone]._m.val[3]);
                return found("part");
            }
        }
    }
    return false;
}

/** The scripts that run, innermost call first, and the function of the game each one waits in. */
void ListScripts() {
    for (s32 i = 0; as::g_Manager != nullptr && i < as::PRIORITY_COUNT; i++) {
        for (as::Context* context = as::g_Manager->m_ContextLists[i]; context != nullptr; context = context->m_Next) {
            asIScriptContext* script = context->m_ScriptContext;
            if (script == nullptr) {
                continue;
            }
            const char* native = pce_GetWaitingFunction(script);
            fprintf(stderr, "[pilot]   script waits in %s:", native != nullptr ? native : "-");
            for (asUINT level = 0; level < script->GetCallstackSize() && level < 6; level++) {
                asIScriptFunction* function = script->GetFunction(level);
                if (function != nullptr) {
                    fprintf(stderr, " %s::%s", function->GetNamespace() != nullptr ? function->GetNamespace() : "", function->GetName());
                }
            }
            fprintf(stderr, "\n");
            // PCE_CALLS=NAME: the calls of the function NAME, to see which one it is that does not end.
            const char* wanted = getenv("PCE_CALLS");
            if (wanted != nullptr && script->GetFunction(0) != nullptr && strcmp(script->GetFunction(0)->GetName(), wanted) == 0) {
                pce_PrintCalls(script);
            }
        }
    }
}

/** Whether a script is in its function `name` ("space::name"), in one that it called, or waits in the game's `name`. */
bool IsScriptIn(const char* name) {
    for (s32 i = 0; as::g_Manager != nullptr && i < as::PRIORITY_COUNT; i++) {
        for (as::Context* context = as::g_Manager->m_ContextLists[i]; context != nullptr; context = context->m_Next) {
            asIScriptContext* script = context->m_ScriptContext;
            const char* native = script != nullptr ? pce_GetWaitingFunction(script) : nullptr;
            if (native != nullptr && strstr(native, (std::string(" ") + name + "(").c_str()) != nullptr) {
                return true;
            }
            for (asUINT level = 0; script != nullptr && level < script->GetCallstackSize(); level++) {
                asIScriptFunction* function = script->GetFunction(level);
                if (function != nullptr) {
                    const char* space = function->GetNamespace() != nullptr ? function->GetNamespace() : "";
                    if (std::string(space) + "::" + function->GetName() == name) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

/** A script's value as text, and the members of a script object one level down. */
void PrintVariable(const char* name, int type, void* address, bool members) {
    if (address == nullptr) {
        return;
    }
    if ((type & asTYPEID_SCRIPTOBJECT) != 0 && members) {
        asIScriptObject* object = static_cast<asIScriptObject*>((type & asTYPEID_OBJHANDLE) != 0 ? *static_cast<void**>(address) : address);
        for (asUINT i = 0; object != nullptr && i < object->GetPropertyCount(); i++) {
            const std::string member = std::string(name) + "." + object->GetPropertyName(i);
            PrintVariable(member.c_str(), object->GetPropertyTypeId(i), object->GetAddressOfProperty(i), false);
        }
    } else if (type == asTYPEID_BOOL) {
        fprintf(stderr, "[pilot]   %s = %s\n", name, *static_cast<bool*>(address) ? "true" : "false");
    } else if (type == asTYPEID_INT32 || type == asTYPEID_UINT32) {
        fprintf(stderr, "[pilot]   %s = %d\n", name, *static_cast<int*>(address));
    } else if (type == asTYPEID_FLOAT) {
        fprintf(stderr, "[pilot]   %s = %g\n", name, *static_cast<float*>(address));
    }
}

/** `where vars NAME`: the numbers in the globals of the scripts whose module has NAME in its name. */
void ListVariables(const char* wanted) {
    for (asUINT i = 0; as::g_Engine != nullptr && i < as::g_Engine->GetModuleCount(); i++) {
        asIScriptModule* module = as::g_Engine->GetModuleByIndex(i);
        if (strstr(module->GetName(), wanted) == nullptr) {
            continue;
        }
        fprintf(stderr, "[pilot] vars of %s\n", module->GetName());
        for (asUINT j = 0; j < module->GetGlobalVarCount(); j++) {
            const char* name = nullptr;
            int type = 0;
            if (module->GetGlobalVar(j, &name, nullptr, &type) >= 0) {
                PrintVariable(name, type, module->GetAddressOfGlobalVar(j), true);
            }
        }
    }
}

/** The number `member` of the object `object` in the script module `module`; false when there is none. */
bool GetScriptNumber(const char* module, const char* space, const char* object, const char* member, float* out) {
    asIScriptModule* found = nullptr;
    for (asUINT i = 0; as::g_Engine != nullptr && i < as::g_Engine->GetModuleCount() && found == nullptr; i++) {
        asIScriptModule* one = as::g_Engine->GetModuleByIndex(i);
        const char* name = strrchr(one->GetName(), '/');
        const char* start = name != nullptr ? name + 1 : one->GetName();
        const size_t length = strlen(module);
        if (strncmp(start, module, length) == 0 && (start[length] == '\0' || start[length] == '.')) {
            found = one;
        }
    }
    for (asUINT i = 0; found != nullptr && i < found->GetGlobalVarCount(); i++) {
        const char *name = nullptr, *nameSpace = nullptr;
        int type = 0;
        if (found->GetGlobalVar(i, &name, &nameSpace, &type) < 0 || strcmp(name, object) != 0 || strcmp(nameSpace, space) != 0 ||
            (type & asTYPEID_SCRIPTOBJECT) == 0) {
            continue;
        }
        void* address = found->GetAddressOfGlobalVar(i);
        asIScriptObject* holder =
            static_cast<asIScriptObject*>((type & asTYPEID_OBJHANDLE) != 0 ? *static_cast<void**>(address) : address);
        for (asUINT j = 0; holder != nullptr && j < holder->GetPropertyCount(); j++) {
            if (strcmp(holder->GetPropertyName(j), member) != 0) {
                continue;
            }
            void* value = holder->GetAddressOfProperty(j);
            switch (holder->GetPropertyTypeId(j)) {
            case asTYPEID_BOOL: *out = *static_cast<bool*>(value) ? 1.0f : 0.0f; return true;
            case asTYPEID_INT32:
            case asTYPEID_UINT32: *out = static_cast<float>(*static_cast<int*>(value)); return true;
            case asTYPEID_FLOAT: *out = *static_cast<float*>(value); return true;
            default: return false;
            }
        }
    }
    return false;
}

/**
 * The Great Tree's Punies that follow Mario, counted as the game's own counter does (script/mri_puni.cpp): not the
 * strays. 0 off the tree's maps. `where punies [x z r]` also tells how many are within r of x z, and where the
 * strays are.
 */
int CountPunies(float x, float z, float r, int* within, bool lists) {
    if (strncmp(GetMapName(), "mri_", 4) != 0 || mri::g_PuniSystem == nullptr || mri::g_Punis == nullptr) {
        return 0;
    }
    int count = 0;
    for (s32 num = mri::MIKATA_NUM; num < mri::MIKATA_NUM + mri::MIKATA_KAZU; num++) {
        const mri::Puni& puni = mri::g_Punis[num];
        const u32 mask = mri::PUNI_FLAG_Event | mri::PUNI_FLAG_Dead | mri::PUNI_FLAG_Active | mri::PUNI_FLAG_ChibiToge;
        if ((puni.m_Flags & mask) != mri::PUNI_FLAG_Active) {
            continue;
        }
        const bool stray = (puni.m_Mode & ~1) == mri::PUNI_MODE_PREHAGURE || (puni.m_Flags & mri::PUNI_FLAG_Hagure) != 0;
        count += stray ? 0 : 1;
        const math::Vec3 at = Scaled(math::Vec3(puni.m_Pos));
        if (within != nullptr && hypotf(at.get_x() - x, at.get_z() - z) <= r) {
            *within += 1;
        }
        if (lists && stray) {
            fprintf(stderr, "[pilot]   stray puni %d: mode %d at %.0f %.0f %.0f\n", num, puni.m_Mode, at.get_x(), at.get_y(), at.get_z());
        }
    }
    return count;
}

/** `where floor X Z [HALF [STEP [TOP]]]`: the heights of the ground around X Z, looked down on from TOP. */
void DrawFloor(const char* words) {
    float x = 0.0f, z = 0.0f, half = 200.0f, step = 25.0f, top = 400.0f;
    if (g_CollisionScene == nullptr || sscanf(words, "%*s %f %f %f %f %f", &x, &z, &half, &step, &top) < 2 || step < 1.0f) {
        return;
    }
    fprintf(stderr, "[pilot] floor: x from %.0f in steps of %.0f, rows by z, from y %.0f ('.' none)\n", x - half, step, top);
    for (float row = z - half; row <= z + half; row += step) {
        fprintf(stderr, "[pilot]  z %5.0f:", row);
        for (float column = x - half; column <= x + half; column += step) {
            CollisionSegment segment;
            segment.m_Start = math::Vec3(column / SCALE, top / SCALE, row / SCALE);
            segment.m_End = math::Vec3(column / SCALE, (top - 1500.0f) / SCALE, row / SCALE);
            CollisionResult result;
            if (g_CollisionScene->checkSegment(&result, segment, nullptr, 0)) {
                fprintf(stderr, " %4.0f", result.m_Hit.m_Pos.get_y() * SCALE);
            } else {
                fprintf(stderr, "    .");
            }
        }
        fprintf(stderr, "\n");
    }
}

/** What a script function calls, in the order of its code. */
void NameCalls(asIScriptFunction* function) {
    asUINT length = 0;
    const asDWORD* const code = function->GetByteCode(&length);
    for (asUINT i = 0; code != nullptr && i + 1 < length; i += std::max(1, asBCTypeSize[asBCInfo[code[i] & 0xff].type])) {
        const asDWORD word = code[i] & 0xff;
        if (word == asBC_CALLSYS || word == asBC_CALL || word == asBC_Thiscall1) {
            const asIScriptFunction* const called = function->GetEngine()->GetFunctionById(static_cast<int>(code[i + 1]));
            fprintf(stderr, "    calls %s\n", called != nullptr ? called->GetDeclaration(true, true) : "?");
        }
    }
}

/** The script that a crash came out of: most often one that takes a character that is not there. */
void NameCrashedScript() {
    asIScriptContext* script = asGetActiveContext();
    for (asUINT level = 0; script != nullptr && level < script->GetCallstackSize(); level++) {
        asIScriptFunction* function = script->GetFunction(level);
        if (function != nullptr) {
            fprintf(stderr, "[pilot] crash in script %s::%s\n", function->GetNamespace() != nullptr ? function->GetNamespace() : "",
                    function->GetName());
            NameCalls(function);
        }
    }
}

/**
 * `where walls Y Z0 Z1 X0 X1 STEP`: for each x, the first thing of the map between z0 and z1 at the height y.
 * `where xwalls Y X0 X1 Z0 Z1 STEP`: the same for each z, between x0 and x1.
 */
void DrawWalls(const char* words) {
    const bool alongX = words[0] == 'x';
    float y, z0, z1, x0, x1, step;
    if (g_CollisionScene == nullptr || sscanf(words, "%*s %f %f %f %f %f %f", &y, &z0, &z1, &x0, &x1, &step) < 6 || step < 1.0f) {
        return;
    }
    fprintf(stderr, "[pilot] walls at y %.0f, from z %.0f to %.0f, x:z", y, z0, z1);
    for (float x = x0; x <= x1; x += step) {
        CollisionSegment segment;
        segment.m_Start = alongX ? math::Vec3(z0 / SCALE, y / SCALE, x / SCALE) : math::Vec3(x / SCALE, y / SCALE, z0 / SCALE);
        segment.m_End = alongX ? math::Vec3(z1 / SCALE, y / SCALE, x / SCALE) : math::Vec3(x / SCALE, y / SCALE, z1 / SCALE);
        CollisionResult result;
        if (g_CollisionScene->checkSegment(&result, segment, nullptr, 0)) {
            fprintf(stderr, " %.0f:%.0f", x, (alongX ? result.m_Hit.m_Pos.get_x() : result.m_Hit.m_Pos.get_z()) * SCALE);
        } else {
            fprintf(stderr, " %.0f:-", x);
        }
    }
    fprintf(stderr, "\n");
}

void Where(const std::string& what) {
    const bool isNear = what == "near";
    Player* player = GetPlayer();
    const char* why = nullptr;
    HasControl(&why);
    math::Vec3 pos = player != nullptr ? Scaled(player->getPos()) : math::Vec3(0.0f, 0.0f, 0.0f);
    fprintf(stderr, "[pilot] where: map %s, player at %.0f %.0f %.0f, story %d (%s), partner %d, %s\n", GetMapName(), pos.get_x(),
            pos.get_y(), pos.get_z(), GetStory(), pouch::g_PouchData->gswEvent, pouch::g_PouchData->followingParty, why != nullptr ? why : "control");
    if (player != nullptr && player->m_Pera != nullptr) {
        fprintf(stderr, "[pilot]   pera %d, paper mode %d, plane %d\n", player->m_Pera->m_Type, pouch::g_PouchData->checkItem("ITEM_KEY_SLIT"),
                pouch::g_PouchData->checkItem("ITEM_KEY_PLANE"));
    }
    if (what.compare(0, 6, "place ") == 0) {
        std::stringstream names(what.substr(6));
        for (std::string name; names >> name;) {
            math::Vec3 at(0.0f, 0.0f, 0.0f);
            const char* kind = "";
            if (FindPlace(name, &at, &kind)) {
                const math::Vec3 scaled = Scaled(at);
                fprintf(stderr, "[pilot]   %s '%s' at %.0f %.0f %.0f\n", kind, name.c_str(), scaled.get_x(), scaled.get_y(), scaled.get_z());
            } else {
                fprintf(stderr, "[pilot]   no place '%s'\n", name.c_str());
            }
        }
    }
    if (what.compare(0, 5, "walls") == 0 || what.compare(0, 6, "xwalls") == 0) {
        DrawWalls(what.c_str());
    }
    if (what.compare(0, 5, "floor") == 0) {
        DrawFloor(what.c_str());
    }
    if (what.compare(0, 5, "punie") == 0) {
        float x = 0.0f, z = 0.0f, r = 0.0f;
        sscanf(what.c_str(), "%*s %f %f %f", &x, &z, &r);
        int within = 0;
        const int count = CountPunies(x, z, r, &within, true);
        fprintf(stderr, "[pilot]   punies: %d follow, %d within %.0f of %.0f %.0f (max %d, area %d, mode %d)\n", count, within, r, x, z,
                pouch::g_Switch->getGsw("GSW_MRI_PUNI_MAX"), pouch::g_Switch->getGsw("GSW_MRI_AREA_CODE"),
                mri::g_PuniSystem != nullptr ? static_cast<int>(mri::g_PuniSystem->m_SystemMode) : -1);
        // The ones left behind on other maps, and how many the cage of mri_17 still holds.
        int trapped = 0;
        for (s32 num = mri::MIKATA_NUM; num < mri::MIKATA_NUM + mri::MIKATA_KAZU; num++) {
            char word[32];
            snprintf(word, sizeof(word), "GSW_MRI_TRAP_%d", num >> 3);
            trapped += (pouch::g_Switch->getGsw(word) >> (num & 7)) & 1;
            mri::LswData left;
            mri::GetLswData("LSW_MRI_GUIDE_HAGURE", num - 1, &left);
            if (left.m_Area != 0) {
                fprintf(stderr, "[pilot]   puni %d left on mri_%02d at %d %d %d\n", num, left.m_Area - 1, left.m_X, left.m_Y, left.m_Z);
            }
        }
        fprintf(stderr, "[pilot]   %d punies in the cage\n", trapped);
    }
    // While a map is loading, its characters are only half there.
    const bool isLoaded = GetFieldState() == wld::fld::STATE_FIELD_MAIN;
    const auto list = [&](const char* kind, auto* manager) {
        if (manager == nullptr || !isLoaded) {
            return;
        }
        for (wld::chr::Chr& chr : manager->m_ChrList) {
            const math::Vec3 at = Scaled(chr.getPos());
            if (isNear && fabsf(at.get_x() - pos.get_x()) + fabsf(at.get_z() - pos.get_z()) > 300.0f) {
                continue;
            }
            fprintf(stderr, "[pilot]   %s '%s' at %.0f %.0f %.0f%s\n", kind, chr.m_Name, at.get_x(), at.get_y(), at.get_z(),
                    (chr.m_HitCheckFlags & (wld::chr::CHECK_FLG_PLAYER_ACCESS | wld::chr::CHECK_FLG_PLAYER_FRONT_ACCESS)) != 0 ? " (A)" : "");
        }
    };
    if (isNear || what == "scripts" || what == "all") {
        ListScripts();
    }
    if (what == "npcs" || isNear || what == "all") {
        list("npc", wld::fld::npc::g_Manager);
        // Why an enemy does not see the player, or he does not meet one.
        if (player != nullptr) {
            for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
                wld::fld::npc::Npc& npc = static_cast<wld::fld::npc::Npc&>(chr);
                if (!isLoaded || !npc.m_IsEnemy || npc.m_StateMachine == nullptr || npc.m_StateMachine->m_Current == nullptr) {
                    continue;
                }
                as::Context* main = npc.m_ActionScripts.m_Funcs[wld::fld::npc::ACTION_TYPE_MAIN].m_Context.get();
                fprintf(stderr, "[pilot]   enemy '%s': state %d, %s%s%s%s%s%s, its script %s, finds him: %d\n", npc.m_Name, npc.m_StateMachine->m_Current->m_Id,
                        npc.m_FindDisabled ? "does not look, " : "", npc.m_FindPaused ? "paused, " : "", npc.m_StateLocked ? "locked, " : "",
                        npc.m_FallSpeed != 0.0f ? "falling, " : "", wld::fld::npc::IsInsideArea(npc.m_TraceArea, player) ? "in its area, " : "not in its area, ",
                        wld::fld::npc::IsInsideView(npc.m_View, &npc, player) ? "in its view" : "not in its view", main == nullptr ? "none" : main->m_PauseCount != 0 ? "paused" : "there",
                        wld::fld::npc::IsFindPlayer(&npc, player));
            }
            fprintf(stderr, "[pilot]   player: enemies %s him, status %x, event %x, outside %x, star %d\n", player->isEnableEncount() ? "see" : "do not see",
                    static_cast<u32>(player->m_StatusFlags), static_cast<u32>(player->m_Flags->event), static_cast<u32>(player->m_Flags->outside), player->m_Star);
        }
    }
    if (what == "mobjs" || isNear || what == "all") {
        list("mobj", wld::fld::mobj::g_Manager);
    }
    if (what == "items" || isNear || what == "all") {
        list("item", wld::fld::g_Manager->m_ItemManager);
    }
    if (isLoaded && (what == "links" || what == "hits" || isNear || what == "all")) {
        wld::fld::maplink::Manager* links = wld::fld::g_Manager->m_MaplinkManager;
        for (size_t i = 0; i < links->m_Count; i++) {
            f32 x = 0.0f, y = 0.0f, z = 0.0f;
            links->getPos(static_cast<s32>(i), x, y, z, false);
            if ((isNear || what == "hits") && x == 0.0f && y == 0.0f && z == 0.0f) {
                continue;  // not on this map
            }
            fprintf(stderr, "[pilot]   link '%s' (%s) to %s %s at %.0f %.0f %.0f\n", links->m_Links[i]->m_Name.c_str(),
                    links->m_Links[i]->m_Locate.c_str(), links->m_Links[i]->m_NextMap.c_str(), links->m_Links[i]->m_NextName.c_str(), x * SCALE, y * SCALE, z * SCALE);
        }
    }
}

/** The item that core's scripts call `name` (the GameCube game's names, a few of its numbers), in this game. */
bool GetItem(const std::string& name, std::string* id) {
    static const struct {
        const char* from;
        const char* to;
    } ITEMS[] = {
        {"ITEM_STRANGE_SACK", "ITEM_KEY_POUCH"},
        {"ITEM_PAPER_CURSE", "ITEM_KEY_SLIT"},
        {"ITEM_TUBE_CURSE", "ITEM_KEY_ROLL"},
        {"ITEM_PLANE_CURSE", "ITEM_KEY_PLANE"},
        {"ITEM_BOAT_CURSE", "ITEM_KEY_SHIP"},
        {"ITEM_BOOTS", "ITEM_KEY_BOOTS_LV1"},
        {"ITEM_SUPER_BOOTS", "ITEM_KEY_BOOTS_LV2"},
        {"ITEM_ULTRA_BOOTS", "ITEM_KEY_BELLOWS"},
        {"ITEM_HAMMER", "ITEM_KEY_HAMMER_LV1"},
        {"ITEM_SUPER_HAMMER", "ITEM_KEY_KAITEN_HAMMER"},
        {"ITEM_ULTRA_HAMMER", "ITEM_KEY_HAMMER_LV3"},
        {"ITEM_SHOP_KEY", "ITEM_KEY_KEY_SOUKO"},
        {"ITEM_BLACK_KEY_0x23", "ITEM_KEY_KEY_BLACK_3"},
        {"ITEM_STAR_KEY", "ITEM_KEY_KEY_STG8_DAIZA"},
        {"ITEM_PALACE_KEY_0x27", "ITEM_KEY_KEY_STG8_2"},
        {"ITEM_PALACE_KEY_0x28", "ITEM_KEY_KEY_STG8_3"},
        {"ITEM_PALACE_KEY_0x29", "ITEM_KEY_KEY_STG8_4"},
        {"ITEM_PALACE_KEY_0x2B", "ITEM_KEY_KEY_STG8_6"},
        {"ITEM_PALACE_KEY_0x2C", "ITEM_KEY_KEY_STG8_7"},
        {"ITEM_PALACE_KEY_0x2D", "ITEM_KEY_KEY_STG8_8"},
        {"ITEM_MAGICAL_MAP", "ITEM_KEY_TREASURE_MAP"},
        {"ITEM_BLIMP_TICKET", "ITEM_KEY_AIRSHIP_TICKET"},
        {"ITEM_NECKLACE", "ITEM_KEY_NECKLACE"},
        {"ITEM_PUNI_ORB", "ITEM_KEY_PUNIPUNI_BALL"},
        {"ITEM_CHUCKOLA_COLA", "ITEM_KEY_WINE"},
        {"ITEM_DIAMOND_STAR", "ITEM_KEY_DIAMOND_STAR"},
        {"ITEM_EMERALD_STAR", "ITEM_KEY_EMERALDSTAR"},
        {"ITEM_GOLD_STAR", "ITEM_KEY_GOLD_STAR"},
        {"ITEM_RUBY_STAR", "ITEM_KEY_RUBYSTAR"},
        {"ITEM_SAPPHIRE_STAR", "ITEM_KEY_SAPPHIRESTAR"},
        {"ITEM_GARNET_STAR", "ITEM_KEY_GARNETSTAR"},
        {"ITEM_CRYSTAL_STAR", "ITEM_KEY_CRYSTAL_STAR"},
        {"ITEM_THUNDER_BOLT", "ITEM_USE_KAMINARI_GOROGORO"},
        {"ITEM_THUNDER_RAGE", "ITEM_USE_KAMINARI_DOKKAN"},
        {"ITEM_FIRE_FLOWER", "ITEM_USE_FIRE_FLOWER"},
        {"ITEM_POW_BLOCK", "ITEM_USE_POW_BLOCK"},
        {"ITEM_MUSHROOM", "ITEM_USE_KINOKO"},
        {"ITEM_SUPER_SHROOM", "ITEM_USE_SUPER_KINOKO"},
        {"ITEM_ULTRA_SHROOM", "ITEM_USE_ULTRA_KINOKO"},
        {"ITEM_LIFE_SHROOM", "ITEM_USE_KINKYUU_KINOKO"},
        {"ITEM_HONEY_SYRUP", "ITEM_USE_HONEY_SYRUP"},
        {"ITEM_JAMMIN_JELLY", "ITEM_USE_ROYAL_JELLY"},
        {"ITEM_MULTIBOUNCE", "ITEM_BADGE_TUGITUGI_JUMP"},
        {"ITEM_POWER_BOUNCE", "ITEM_BADGE_RENZOKU_JUMP"},
        {"ITEM_POWER_SMASH", "ITEM_BADGE_GATSUN_NAGURI"},
        {"ITEM_QUAKE_HAMMER", "ITEM_BADGE_JISHIN_HAMMER"},
        {"ITEM_POWER_PLUS", "ITEM_BADGE_POWER_PLUS"},
        {"ITEM_DEFEND_PLUS", "ITEM_BADGE_BOUGYO_PLUS"},
        {"ITEM_DAMAGE_DODGE", "ITEM_BADGE_NICE_DE_BOUGYO"},
        {"ITEM_HP_PLUS", "ITEM_BADGE_HEART_FUERU"},
        {"ITEM_FP_PLUS", "ITEM_BADGE_FLOWER_FUERU"},
        {"8", "ITEM_KEY_BELLOWS"},
        {"25", "ITEM_KEY_EKI_01_KEY"},
        {"26", "ITEM_KEY_EKI_00_ELV_KEY"},
        {"132", "ITEM_USE_FIRE_FLOWER"},
        {"139", "ITEM_USE_POW_BLOCK"},
        {"148", "ITEM_USE_KINOKO"},
        {"154", "ITEM_USE_HONEY_SYRUP"},
    };
    *id = name;
    for (const auto& item : ITEMS) {
        if (name == item.from) {
            *id = item.to;
        }
    }
    if (wld::fld::item::GetData(id->c_str()) == nullptr) {
        fprintf(stderr, "[pilot] WARNING: no such item: %s\n", name.c_str());
        return false;
    }
    return true;
}

/** Core's view of this game. */
class World : public pcc::story::World {
public:
    const char* GetName() override { return "encore"; }
    int GetFramesPerUpdate() override { return 2; }
    [[noreturn]] void End(int code) override {
        fflush(stderr);
        fflush(stdout);
        _exit(code);
    }

    Screen GetScreen() override {
        if (IsBattle()) {
            return pcc::story::SCREEN_BATTLE;
        }
        if (GetFieldState() == wld::fld::STATE_FIELD_MAIN) {
            return pcc::story::SCREEN_FIELD;
        }
        if (strcmp(GetSceneName(), "B_Title") == 0 && scene::g_Manager->m_Scene != nullptr && scene::g_Manager->m_Scene->m_Step == 5) {
            return pcc::story::SCREEN_TITLE;
        }
        return strcmp(GetSceneName(), "C_Load") == 0 ? pcc::story::SCREEN_FILE_SELECT : pcc::story::SCREEN_OTHER;
    }
    std::string GetMap() override { return GetMapName(); }
    int GetStory() override { return ::GetStory(); }
    void SetStory(int story) override { ::SetStory(story); }

    bool HasControl(const char** why) override { return ::HasControl(why); }
    bool GetPlayer(pcc::story::Vec3* position) override {
        Player* player = ::GetPlayer();
        if (player == nullptr) {
            return false;
        }
        *position = Convert(player->getPos());
        return true;
    }
    bool IsGrounded() override { return ::GetPlayer() != nullptr && ::GetPlayer()->isGrounded(); }
    void GetView(float* x, float* z) override {
        const gfx::Camera* camera = wld::cam::GetCamera();
        if (camera != nullptr && camera->m_View != nullptr) {
            *x = camera->m_View->m_At.GetX() - camera->m_View->m_Eye.GetX();
            *z = camera->m_View->m_At.GetZ() - camera->m_View->m_Eye.GetZ();
        }
    }
    bool FindPlace(const std::string& name, pcc::story::Vec3* position) override {
        math::Vec3 at(0.0f, 0.0f, 0.0f);
        if (!::FindPlace(name, &at)) {
            return false;
        }
        *position = Convert(at);
        return true;
    }

    bool GetFloor(const pcc::story::Vec3& from, float depth, float* y) override {
        CollisionResult result;
        if (!Check(from, {from.x, from.y - depth, from.z}, &result) || result.m_Hit.m_Normal.get_y() < 0.5f) {
            return false;
        }
        *y = result.m_Hit.m_Pos.get_y() * SCALE;
        return true;
    }
    bool IsClear(const pcc::story::Vec3& from, const pcc::story::Vec3& to) override {
        CollisionResult result;
        return !Check(from, to, &result);
    }

    // LSWF_ and LSW_ names are the map's own flags and words, forgotten when the area is left. in:SPACE::NAME is set
    // while a script is in that function.
    bool GetFlag(const std::string& name) override {
        if (name.compare(0, 3, "in:") == 0) {
            return IsScriptIn(name.c_str() + 3);
        }
        return name.compare(0, 5, "LSWF_") == 0 ? pouch::g_Switch->getLswf(sw::LOCAL_GROUP, name.c_str())
                                                : pouch::g_Switch->getGswf(name.c_str());
    }
    void SetFlag(const std::string& name, bool value) override { pouch::g_Switch->setGswf(name.c_str(), value); }
    int GetValue(const std::string& name) override {
        return name.compare(0, 4, "LSW_") == 0 ? pouch::g_Switch->getLsw(sw::LOCAL_GROUP, name.c_str())
                                               : pouch::g_Switch->getGsw(name.c_str());
    }
    void Give(const std::string& item) override {
        std::string id;
        if (GetItem(item, &id)) {
            pouch::g_PouchData->getItem(id.c_str());
        }
    }
    void AddCoins(int count) override { pouch::g_PouchData->coin = static_cast<s16>(pouch::g_PouchData->coin + count); }
    int GetPartner() override { return pouch::g_PouchData->followingParty; }
    void AddPartner(int partner) override {
        if (partner > 0 && partner < pouch::PARTY_COUNT) {
            pouch::g_PouchData->party[partner].joined = true;
        }
    }
    int GetPunies() override { return CountPunies(0.0f, 0.0f, 0.0f, nullptr, false); }
    unsigned GetPrompt() override {
        // Peach's dance with TEC (script aji_17_Stg2_Dance): action_no is the step, and a button counts best 650 to 816 ms
        // after the step was shown. reaction_time is -1 until one was pressed.
        static const unsigned BUTTONS[] = {pcc::story::BUTTON_A, pcc::story::BUTTON_B, pcc::story::BUTTON_X, pcc::story::BUTTON_Y};
        if (strcmp(GetMapName(), "aji_17") != 0) {
            return 0;
        }
        const auto get = [](const char* member) {
            float value = 0.0f;
            return GetScriptNumber("aji_17_Stg2_Dance", "aji_17", "dance_dt", member, &value) ? value : 0.0f;
        };
        const float past = get("input_past_time");
        const int action = static_cast<int>(get("action_no"));
        return get("dancing") != 0.0f && get("reaction_time") < 0.0f && past >= 660.0f && past <= 1000.0f && action >= 0 && action < 4
                   ? BUTTONS[action] : 0;
    }
    void SwapTo(int partner) override {
        // What the ring of the partners does (ui/hud/party_select.cpp).
        as::ContextHandle context = as::g_Manager->createNamedContext(
            "ui_party_change", as::ScriptHandle(), "void party::ui_party_change()", 0, 0x40, 2);
        if (as::Context* running = context.get()) {
            running->m_LocalWork[0] = as::string(wld::fld::party::g_PartyNames[partner]);
            as::g_Manager->executeContext(context);
        }
    }

    void Save() override {
        fprintf(stderr, "[pilot] save: map %s, story %d\n", GetMapName(), GetStory());
        // A load puts Mario where he stands now, as after a save block; else he comes back by the last entrance,
        // which may be an event's.
        if (Player* player = ::GetPlayer()) {
            const math::Vec3 at = player->getPos();
            char place[64];
            snprintf(place, sizeof(place), "*%.2f,%.2f,%.2f,%.2f", at.get_x(), at.get_y(), at.get_z(), player->m_Dir);
            pouch::g_PouchData->beroName = place;
        }
        // The text is made here, on the main thread: how long the picture stands still for it.
        const auto start = std::chrono::steady_clock::now();
        save::g_Manager->m_Pouch->save(save::data::Pouch::SLOT_CURRENT, nullptr);
        fprintf(stderr, "[pilot] save: %.2f ms on the main thread\n",
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    bool IsSaving() override {
        const bool isSaving = !save::g_Manager->m_Storage->m_Tasks->isIdle();
        // PCE_SAVE_TEXT=FILE: FILE1, FILE2 ... get what each save step saved, as the text that the save file has encrypted.
        if (!isSaving && IsSet("PCE_SAVE_TEXT")) {
            static int s_Count = 0;
            std::ofstream(Env("PCE_SAVE_TEXT") + std::to_string(++s_Count), std::ios::binary)
                << reinterpret_cast<const char*>(save::g_Manager->m_Pouch->m_Buffer);
        }
        return isSaving;
    }

    bool GetMessage(Message* out) override {
        if (msg::g_Manager == nullptr || !pce_PilotReadsMessages()) {
            return false;
        }
        if (ui::hud::g_MessageWindowManager != nullptr) {
            for (ui::hud::MessageWindow& window : ui::hud::g_MessageWindowManager->m_Windows) {
                ui::hud::Selector* selector = window.m_Selector;
                if (selector != nullptr && selector->m_State == ui::hud::Selector::STATE_CHOOSE) {
                    out->id = selector;
                    out->label = selector->m_Label;
                    out->isChoice = true;
                    out->cursor = selector->m_CursorRow;  // getChoice() is set only when it is confirmed
                    return true;
                }
            }
        }
        for (msg::Message& message : msg::g_Manager->m_Messages) {
            out->isChoice = message.isSelect();
            if (out->isChoice || message.isKeyWait() || message.isPageKeyWait()) {
                out->id = &message;
                out->label = message.m_Label;
                return true;
            }
        }
        return false;
    }

    void Describe(const std::string& what) override {
        if (pce_PilotCheck(what)) {
            return;
        }
        if (IsInGame() && pouch::g_PouchData != nullptr) {
            Where(what);
            if (what.compare(0, 5, "vars ") == 0) {
                ListVariables(what.c_str() + 5);
            }
            if (what == "floor" || what.compare(0, 6, "floor:") == 0) {
                Floors(what.size() > 6 ? static_cast<float>(atof(what.c_str() + 6)) : 25.0f);
            }
        }
    }

    void SetPad(const pcc::story::Pad& pad) override {
        if (pce_PilotIsHandsOff()) {
            ClearPad();
            return;
        }
        using namespace pce::input;
        static const struct {
            uint32_t from, to;
        } BUTTONS[] = {
            {pcc::story::BUTTON_A, Button_A}, {pcc::story::BUTTON_B, Button_B}, {pcc::story::BUTTON_X, Button_X},
            {pcc::story::BUTTON_Y, Button_Y}, {pcc::story::BUTTON_L, Button_L}, {pcc::story::BUTTON_R, Button_ZR},
            {pcc::story::BUTTON_Z, Button_ZL}, {pcc::story::BUTTON_START, Button_Plus}, {pcc::story::BUTTON_LEFT, Button_Left},
            {pcc::story::BUTTON_RIGHT, Button_Right}, {pcc::story::BUTTON_UP, Button_Up}, {pcc::story::BUTTON_DOWN, Button_Down},
        };
        uint32_t buttons = 0;
        for (const auto& button : BUTTONS) {
            buttons |= (pad.buttons & button.from) != 0 ? button.to : 0;
        }
        SetOverride(buttons, static_cast<int32_t>(pad.x * STICK_MAX), static_cast<int32_t>(pad.y * STICK_MAX));
        m_HasPad = true;
    }
    void ClearPad() override {
        if (m_HasPad) {
            m_HasPad = false;
            pce::input::ClearOverride();
        }
    }

private:
    /** `where floor[:STEP]`: the height of the topmost floor around the player, east to the right, north up. */
    void Floors(float step) {
        pcc::story::Vec3 at;
        if (!GetPlayer(&at)) {
            return;
        }
        fprintf(stderr, "[pilot] floors: %.0f units apart, the player in the middle at %.0f %.0f %.0f\n", step, at.x, at.y, at.z);
        for (int row = -10; row <= 10; row++) {
            fprintf(stderr, "[pilot]  z %5.0f:", at.z + row * step);
            for (int column = -12; column <= 12; column++) {
                float y = 0.0f;
                const pcc::story::Vec3 from = {at.x + column * step, at.y + 500.0f, at.z + row * step};
                if (GetFloor(from, 900.0f, &y)) {
                    fprintf(stderr, " %4.0f", y);
                } else {
                    fprintf(stderr, "    .");
                }
            }
            fprintf(stderr, "\n");
        }
    }
    static bool Check(const pcc::story::Vec3& from, const pcc::story::Vec3& to, CollisionResult* result) {
        if (g_CollisionScene == nullptr) {
            return false;
        }
        CollisionSegment segment;
        segment.m_Start = Back(from);
        segment.m_End = Back(to);
        return g_CollisionScene->checkSegment(result, segment, nullptr, 0);
    }
    static math::Vec3 Back(const pcc::story::Vec3& at) { return math::Vec3(at.x / SCALE, at.y / SCALE, at.z / SCALE); }
    static pcc::story::Vec3 Convert(const math::Vec3& at) { return {at.get_x() * SCALE, at.get_y() * SCALE, at.get_z() * SCALE}; }

    bool m_HasPad = false;
};

/** Turns the new game that the file select starts into one at PCE_START's place. */
void ApplyStart() {
    static bool s_IsDone = !IsSet("PCE_START");
    scene::Manager* scenes = scene::g_Manager;
    if (s_IsDone || scenes == nullptr || !scenes->m_ChangeRequest || strcmp(GetSceneName(), "C_Load") != 0) {
        return;
    }
    s_IsDone = true;
    pouch::PouchData* pouch = pouch::g_PouchData;
    std::stringstream stream(Env("PCE_START"));
    std::string map = "gor_00", link;
    s32 follower = 0;
    for (std::string word; stream >> word;) {
        const size_t equals = word.find('=');
        const std::string key = word.substr(0, equals), value = equals == std::string::npos ? "" : word.substr(equals + 1);
        std::vector<std::string> list;
        std::stringstream values(value);
        for (std::string one; std::getline(values, one, ',');) {
            list.push_back(one);
        }
        const int number = atoi(value.c_str());
        if (key == "map") {
            map = list.empty() ? map : list[0];
            link = list.size() > 1 ? list[1] : "";
        } else if (key == "story") {
            SetStory(number);
        } else if (key == "party") {
            for (const std::string& one : list) {
                const int id = atoi(one.c_str());
                if (id > 0 && id < pouch::PARTY_COUNT) {
                    pouch->party[id].joined = true;
                    follower = follower == 0 ? id : follower;
                }
            }
        } else if (key == "ranks") {  // of all partners: 0, 1 Super, 2 Ultra
            for (pouch::PouchParty& party : pouch->party) {
                party.lv = static_cast<s16>(number);
            }
        } else if (key == "shines") {
            pouch->superCoin = static_cast<s16>(number);
        } else if (key == "guest") {
            // Who walks along besides the partner, by the save's number (12: Professor Frankly).
            pouch->exParty = number;
        } else if (key == "side") {
            // side=koopa: Bowser is played, as in his 2D stages. side=peach: Peach, in the X-Nauts' base.
            pouch->side = value == "koopa" ? pouch::SIDE_KOOPA : value == "peach" ? pouch::SIDE_PEACH : pouch::SIDE_MARIO;
            pouch->requestSide = pouch->side;
        } else if (key == "level") {
            pouch->level = static_cast<s16>(number);
        } else if (key == "hp") {
            pouch->maxHpBase = static_cast<s16>(number);
        } else if (key == "fp") {
            pouch->maxFpBase = static_cast<s16>(number);
        } else if (key == "coins") {
            pouch->coin = static_cast<s16>(number);
        } else if (key == "maxsp") {
            pouch->maxAp = static_cast<s16>(number);
        } else if (key == "sp") {
            pouch->ap = static_cast<s16>(number);
        } else if (key == "stars") {
            pouch->starStones = static_cast<u16>(number);
        } else if (key == "items" || key == "badges") {
            for (const std::string& one : list) {
                std::string id;
                if (!GetItem(one, &id)) {
                    continue;
                }
                pouch->getItem(id.c_str());
                if (key == "badges") {
                    pouch->equipBadge(id.c_str());
                }
            }
        } else if (key == "gsw") {
            for (const std::string& one : list) {
                const size_t colon = one.find(':');
                if (colon != std::string::npos && !isdigit(static_cast<unsigned char>(one[0]))) {
                    pouch::g_Switch->setGsw(one.substr(0, colon).c_str(), atoi(one.c_str() + colon + 1));
                }
            }
        } else if (key == "flags") {
            for (const std::string& one : list) {
                // Numbers and @groups are the GameCube game's: see tests/story/README.md.
                if (one[0] != '@' && !isdigit(static_cast<unsigned char>(one[0]))) {
                    pouch::g_Switch->setGswf(one.c_str(), true);
                }
            }
        } else {
            fprintf(stderr, "[pilot] PCE_START: %s is not known\n", key.c_str());
        }
    }
    pouch->followingParty = follower;
    pouch->reviseMarioParam();
    pouch->revisePartyParam();
    pouch->hp = pouch->maxHp;
    pouch->fp = pouch->maxFp;
    for (pouch::PouchParty& party : pouch->party) {
        party.hp = party.maxHp;
    }
    pouch->newGame = false;
    pouch->mapName = map;
    pouch->beroName = link;
    pouch->startMode = pouch::START_LOAD_GAME;
    scenes->m_Params->set("mapId", "%s", map.c_str());
    scenes->m_Params->set("linkId", "%s", link.c_str());
    fprintf(stderr, "[pilot] start: map %s, link '%s', story %d, partner %d\n", map.c_str(), link.c_str(), GetStory(), follower);
}

}  // namespace

/** Lists the scripts that run and what each waits in. */
void pce_ListScripts() { ListScripts(); }

/** Called by the main loop after each frame: sets the controller for the next one. */
void pce_PilotFrame() {
    static World s_World;
    static bool s_IsLoaded = false;
    if (!s_IsLoaded) {
        s_IsLoaded = true;
        if (IsSet("PCE_SCRIPT")) {
            pce_DescribeCrash = NameCrashedScript;
            pce::testing::Begin();
            // There is no one to type: a name the game asks for (Yoshi's) is given at once.
            pce::input::SetTextEntryCallback([](const pce::input::TextRequest&, std::string* text) {
                if (!pce_PilotTypes(text)) {
                    *text = "Yoshi";
                }
                return true;
            });
            pcc::story::Options options;
            options.script = Env("PCE_SCRIPT");
            options.readsMessages = strcmp(Env("PCE_AUTO_TEXT"), "0") != 0;
            options.choices = Env("PCE_CHOICE");
            options.leavesBattles = IsSet("PCE_AUTO_BATTLE");
            options.live = Env("PCE_LIVE");
            if (!pcc::story::Start(&s_World, options)) {
                s_World.End(5);
            }
        }
    }
    ApplyStart();
    pcc::story::Frame();
}
