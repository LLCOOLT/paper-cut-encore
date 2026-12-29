// Hints, 3D projected puzzle step markers, safe floor guide overlays, and guided assist toggle.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../add_on/scriptarray/scriptarray.h"
#include "angelscript.h"
#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/script.h"
#include "as/string.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/scripts.h"
#include "framework/settings.h"
#include "gfx/anim/anim_set.h"
#include "gfx/manager.h"
#include "gfx/model_obj.h"
#include "hud/hud.h"
#include "paper_cut/text_tags.h"
#include "port/tr.h"
#include "story_extras/people.h"
#include "tool_kit/tools.h"
#include "port/discover.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/chr/chr.h"
#include "wld/chr/handle.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

using namespace pce::features;

namespace {

struct Puzzle {
    const char* room;
    const char* label;
    const char* flag;
    const char* event;
    bool isOnlyBefore;
    const char* needsFlag;
};
const Puzzle PUZZLES[] = {
    {"eki_06", "EKI_06", nullptr, "STG6_35", true, nullptr},
    {"mri_09", "MRI_09", "GSWF_MRI_09_WALL", nullptr, false, nullptr},
    {"muj_05", "MUJ_05", "GSWF_MUJ_05_FUTA", nullptr, false, "GSWF_MUJ_05_DOKURO"},
    {"aji_02", "AJI_02", nullptr, "STG7_09", false, nullptr},
    {"aji_05", "AJI_05", "GSWF_AJI_05_SHIKAKE", nullptr, false, nullptr},
    {"aji_12", "AJI_12", "GSWF_AJI_12_SHIKAKE", nullptr, false, nullptr},
    {"las_07", "LAS_08", nullptr, "STG8_02", true, nullptr},
    {"las_08", "LAS_08", nullptr, "STG8_02", true, nullptr},
    {"las_13", "LAS_13", "GSWF_LAS_13_SWITCH", nullptr, false, nullptr},
    {"las_17", "LAS_17", "GSWF_LAS_17_ENEMY", nullptr, false, nullptr},
    {"las_20", "LAS_20", nullptr, "STG8_11", false, nullptr},
};

// Paper Cut's measures: so many tries that went wrong before the first hint is offered, the second, and to solve it. A minute and
// a half at the puzzle counts as a try, and so do eight hits of a switch where no single one is wrong.
enum { STAGE_NONE, STAGE_HINT, STAGE_ANSWER, STAGE_SOLVE };
const s32 TRIES[] = {0, 3, 5, 7};
const s32 FRAMES_PER_TRY = 30 * 90;
const s32 QUIET_FRAMES = 45;  // that Mario has been free before an offer
const s32 HITS_PER_TRY = 8;

struct Progress {
    s32 frames = 0;
    s32 tries = 0;
    s32 hits = 0;
    s32 offered = STAGE_NONE;
};
std::map<std::string, Progress> s_Progress;
s32 s_Tick = 0;

const Puzzle* FindPuzzle() {
    if (pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        return nullptr;
    }
    for (const Puzzle& puzzle : PUZZLES) {
        if (pouch::g_PouchData->mapName != puzzle.room) {
            continue;
        }
        if (puzzle.needsFlag != nullptr && !pouch::g_Switch->getGswf(puzzle.needsFlag)) {
            return nullptr;
        }
        if (puzzle.flag != nullptr) {
            return pouch::g_Switch->getGswf(puzzle.flag) ? nullptr : &puzzle;
        }
        const pouch::GswEvent event;
        const bool isOpen = puzzle.isOnlyBefore ? event.CompareE(pouch::GetGswEventNo(puzzle.event, -1))
                                                : event.CompareS(pouch::GetGswEventNo(puzzle.event, 0));
        return isOpen ? &puzzle : nullptr;
    }
    return nullptr;
}

std::vector<s32> GetPanelHitCounts() {
    static const s32 WANTED[] = {3, 2, 0, 1};
    std::vector<s32> counts;
    wld::chr::Chr* panels = wld::chr::GetManagerHandle("Mobj_MonumentPuniCounterB", wld::chr::ChrHandle()).get();
    for (s32 i = 0; i < 4; i++) {
        s32 picture = 0;
        const gfx::models::DefaultObj* model =
            panels != nullptr && panels->m_ModelLoads.m_Model.get() != nullptr ? panels->m_ModelLoads.m_Model->getCurrentObj() : nullptr;
        if (model != nullptr && model->m_AnimSet != nullptr && i < static_cast<s32>(model->m_AnimSet->m_Anims.size())) {
            const gfx::anim::Anim* anim = model->m_AnimSet->m_Anims[i].get();
            if (anim != nullptr && anim->m_FrameCtrl != nullptr) {
                picture = static_cast<s32>(anim->m_FrameCtrl->m_Frame / 30.0f + 0.5f) % 4;
            }
        }
        counts.push_back((WANTED[i] - picture + 4) % 4);
    }
    return counts;
}

std::vector<std::u16string> GetPanelHits() {
    std::vector<std::u16string> hits;
    for (s32 c : GetPanelHitCounts()) {
        hits.push_back(pce::hud::ToText(c));
    }
    return hits;
}

// ---------------------------------------------------------------------------------------------------------------------
// 3D Puzzle Step Markers & Floor Guide
// ---------------------------------------------------------------------------------------------------------------------

template <typename List>
wld::chr::Chr* FindIn(List& list, const std::string& name) {
    for (wld::chr::Chr& chr : list) {
        if (chr.m_Name != nullptr && name == chr.m_Name) {
            return &chr;
        }
    }
    return nullptr;
}

/** The room's thing of this name, null while it isn't to be seen. */
wld::chr::Chr* FindThing(const std::string& name) {
    wld::chr::Chr* const found = wld::fld::mobj::g_Manager != nullptr ? FindIn(wld::fld::mobj::g_Manager->m_ChrList, name) : nullptr;
    return found != nullptr && found->isVisible() && !static_cast<const wld::fld::mobj::Mobj*>(found)->m_Hidden ? found : nullptr;
}

/** A variable of the room's own script, by its short name; null when there is none of this kind. */
void* FindVariable(const char* room, const char* name, const char* kind) {
    for (as::Script* script = as::g_Manager != nullptr ? as::g_Manager->m_Scripts : nullptr; script != nullptr; script = script->m_Next) {
        if (!script->m_Built || script->m_Module == nullptr || script->m_Path == nullptr || strstr(script->m_Path, room) == nullptr) {
            continue;
        }
        for (asUINT i = 0; i < script->m_Module->GetGlobalVarCount(); i++) {
            const char* own = nullptr;
            const char* space = nullptr;
            int type = 0;
            if (script->m_Module->GetGlobalVar(i, &own, &space, &type) < 0 || own == nullptr || strcmp(own, name) != 0 || space == nullptr ||
                strcmp(space, room) != 0) {
                continue;
            }
            void* const address = script->m_Module->GetAddressOfGlobalVar(i);
            const asITypeInfo* const info = script->m_Module->GetEngine()->GetTypeInfoById(type);
            if (address == nullptr || strcmp(info != nullptr ? info->GetName() : "int", kind) != 0) {
                continue;
            }
            // The address of an array's variable is that of a handle to it.
            return (type & asTYPEID_OBJHANDLE) != 0 ? *static_cast<void**>(address) : address;
        }
    }
    return nullptr;
}
CScriptArray* FindList(const char* room, const std::string& name) {
    return static_cast<CScriptArray*>(FindVariable(room, name.c_str(), "array"));
}
s32 GetVariable(const char* room, const char* name) {
    const auto* const value = static_cast<const s32*>(FindVariable(room, name, "int"));
    return value != nullptr ? *value : 0;
}
s32 GetEntry(CScriptArray* list, s32 index) {
    return list != nullptr && index >= 0 && index < static_cast<s32>(list->GetSize()) ? *static_cast<const s32*>(list->At(index)) : -1;
}

/** The panels of an X-Naut floor to step on, by the script of the room: all of them, or the next ones where they keep changing. */
std::vector<wld::chr::Chr*> FindSafePanels(const std::string& room) {
    std::vector<s32> numbers;
    const char* format = "Mobj_DeviceBaseTileA_%02d";
    if (room == "aji_02") {
        format = "Mobj_DeviceBaseTileA%02d";
        CScriptArray* const way = FindList("aji_02", "root_" + std::to_string(GetVariable("aji_02", "root_no")));
        for (s32 i = 0; GetEntry(way, i) > 0; i++) {
            numbers.push_back(GetEntry(way, i));
        }
    } else if (room == "aji_05") {
        format = "Mobj_DeviceBaseTileA_%03d";
        CScriptArray* const panels = FindList("aji_05", "yuka_data");
        for (s32 i = 0; GetEntry(panels, i) >= 0; i++) {
            if (GetEntry(panels, i) == 1) {
                numbers.push_back(i + 1);
            }
        }
    } else if (room == "aji_12") {
        const s32 AHEAD = 3;
        CScriptArray* const way = FindList("aji_12", "root_data");
        const s32 now = GetVariable("aji_12", "root_index");
        for (s32 i = now; i <= now + AHEAD && GetEntry(way, i) > 0; i++) {
            numbers.push_back(GetEntry(way, i));
        }
    }
    std::vector<wld::chr::Chr*> panels;
    for (const s32 number : numbers) {
        char name[40];
        snprintf(name, sizeof(name), format, number);
        if (wld::chr::Chr* const panel = FindThing(name); panel != nullptr) {
            panels.push_back(panel);
        }
    }
    return panels;
}

void DrawMarker(pce::hud::Canvas& canvas, const math::Vec3& world, const std::u16string& text, pce::hud::Color bg,
                pce::hud::Color fg, f32 bob) {
    const math::Vec3 raised(world.get_x(), world.get_y() + 5.2f + bob, world.get_z());
    pce::hud::Point pt;
    if (pce::hud::Project(raised, &pt)) {
        canvas.plate(pt.x, pt.y, text, {.size = 20.0f, .color = fg, .align = pce::hud::ALIGN_CENTER}, bg);
    }
    pce::hud::Point base;
    if (pce::hud::Project(world, &base) && pce::hud::Project(raised, &pt)) {
        canvas.line({base.x, base.y}, {pt.x, pt.y + 26.0f}, 2.5f, bg);
    }
}

void DrawFloorGuidePad(pce::hud::Canvas& canvas, const math::Vec3& center, f32 half, pce::hud::Color color) {
    const f32 y = center.get_y() + 0.16f;
    std::vector<pce::hud::Point> quad(4);
    if (pce::hud::Project(math::Vec3(center.get_x() - half, y, center.get_z() - half), &quad[0]) &&
        pce::hud::Project(math::Vec3(center.get_x() + half, y, center.get_z() - half), &quad[1]) &&
        pce::hud::Project(math::Vec3(center.get_x() + half, y, center.get_z() + half), &quad[2]) &&
        pce::hud::Project(math::Vec3(center.get_x() - half, y, center.get_z() + half), &quad[3])) {
        canvas.polygon(quad, (color & 0xffffff00u) | 0x48u, color, 3.0f);
    }
}

pce::hud::Updater s_TickUpdater([] {
    if (pce::hud::IsFieldFree()) {
        s_Tick++;
    }
});

pce::hud::Painter s_PuzzleOverlay([](pce::hud::Canvas& canvas) {
    const bool showMarkers = pce_GetOption("puzzle_help.markers") != 0;
    const bool showFloor = pce_GetOption("puzzle_help.floor_guide") != 0;
    if ((!showMarkers && !showFloor) || !pce::hud::IsFieldFree()) {
        return;
    }
    const Puzzle* puzzle = FindPuzzle();
    if (puzzle == nullptr) {
        return;
    }
    const std::string label = puzzle->label;
    const f32 bob = sinf(static_cast<f32>(s_Tick) * 0.14f) * 0.45f;

    if (showMarkers) {
        const auto mark = [&](const std::string& name, const std::u16string& text, pce::hud::Color bg = pce::hud::YELLOW,
                              pce::hud::Color fg = pce::hud::INK) {
            if (const wld::chr::Chr* const thing = FindThing(name); thing != nullptr) {
                DrawMarker(canvas, thing->m_Position, text, bg, fg, bob);
            }
        };
        if (label == "EKI_06") {
            mark("sw3", u"3x");
            mark("sw10", u"10x");
            mark("sw1", u"1x");
        } else if (label == "MRI_09") {
            static const char* const SWITCHES[] = {"スイッチ白１", "スイッチ白２", "スイッチ白３", "スイッチ白４"};
            const auto hits = GetPanelHitCounts();
            for (size_t i = 0; i < std::size(SWITCHES) && i < hits.size(); i++) {
                mark(SWITCHES[i], hits[i] == 0 ? u"OK" : pce::hud::ToText(hits[i]) + u"x", hits[i] == 0 ? 0x44ee88f0 : pce::hud::YELLOW);
            }
        } else if (label == "MUJ_05") {
            mark("Mobj_MonumentBeardRed", u"#1: 3x", 0xff4858f0, pce::hud::WHITE);
            mark("Mobj_MonumentBeardBlue", u"#2: 4x", 0x4899fff0, pce::hud::WHITE);
        } else if (label == "LAS_13") {
            mark("switch2", u"#1: 3x");
            mark("switch1", u"#2: 2x");
        } else if (label == "LAS_20") {
            // The stars to light; the others stay dark.
            static const bool WANT[] = {true, false, true, true, false, true, false};
            for (size_t i = 0; i < std::size(WANT); i++) {
                const std::string name = "hosi_0" + std::to_string(i + 2) + "_sw";
                mark(name, WANT[i] ? u"OK" : u"X", WANT[i] ? pce::hud::YELLOW : 0x403850e0, WANT[i] ? pce::hud::INK : pce::hud::WHITE);
            }
        } else if (label == "LAS_17" && wld::fld::npc::g_Manager != nullptr) {
            // In the order that the room's script asks for.
            CScriptArray* const order = FindList("las_17", "order_list");
            for (asUINT i = 0; order != nullptr && i < order->GetSize(); i++) {
                auto* const npc = wld::fld::npc::g_Manager->find(static_cast<const as::string*>(order->At(i))->c_str());
                if (npc != nullptr && npc->isVisible() && !npc->m_Dead) {
                    DrawMarker(canvas, npc->m_Position, u"#" + pce::hud::ToText(static_cast<s32>(i + 1)), 0xff5566f0, pce::hud::WHITE, bob);
                }
            }
        } else if (label == "LAS_08") {
            // The one candle that burns.
            const s32 candle = GetEntry(FindList("las_08", "mugen_kairou_list"), pouch::g_Switch->getGsw("GSW_LAS_08_DOOR"));
            if (candle >= 0) {
                mark("Mobj_CandlestickC_" + std::to_string(candle + 1), u"!", 0xffb830e0);
            }
        }
    }

    if (showFloor) {
        for (const wld::chr::Chr* const panel : FindSafePanels(puzzle->room)) {
            DrawFloorGuidePad(canvas, panel->m_Position, 1.8f, 0xffe048ff);
        }
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// Solving it: each room's own ending, by the functions of its own script
// ---------------------------------------------------------------------------------------------------------------------

as::ContextHandle s_Shown;  // what the room shows
std::string s_PanelRoom;    // whose floor the script is about
std::string s_SafeRoom;     // where the partner made it safe
s32 s_WonIn = 0;            // frames until the partner says that the floor is safe

bool IsRunning(const as::ContextHandle& handle) {
    const as::Context* const context = handle.get();
    return context != nullptr && context->m_State == as::Context::STATE_RUNNING;
}

/** Starts a function of the room's own scripts. False: there is none of that name. */
bool RunRoom(const char* function, as::ContextHandle* started = nullptr) {
    const std::string declaration = std::string("void ") + function + "()";
    for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        if (script->m_Built && script->m_Module != nullptr && script->m_Module->GetFunctionByDecl(declaration.c_str()) != nullptr) {
            const as::ContextHandle context =
                as::g_Manager->createNamedContext("puzzle_help_room", as::ScriptHandle(script), declaration.c_str(), 0, 0, as::CONTEXT_MAIN_THREAD);
            if (started != nullptr) {
                *started = context;
            }
            return context.get() != nullptr;
        }
    }
    fprintf(stderr, "[puzzle help] the room's script has no %s\n", function);
    return false;
}

void RunOwn(const char* function) {
    static as::ScriptHandle& s_Script = *new as::ScriptHandle(LoadScript("puzzle_help/puzzle_help.as"));
    if (s_Script.get() != nullptr) {
        as::g_Manager->createNamedContext("puzzle_help", s_Script, (std::string("void puzzle_help::") + function + "()").c_str(), 0, 0,
                                          as::CONTEXT_MAIN_THREAD);
    }
}

void SetVariable(const char* room, const char* name, s32 value) {
    if (auto* const variable = static_cast<s32*>(FindVariable(room, name, "int"))) {
        *variable = value;
    }
}

const char* const COUNTERS[] = {"sw1", "sw10", "sw3"};  // the Riverside switches: work 0 what each wants, work 1 its hits

/** The panels of the room whose floor it is: their count, and the names' format. */
s32 GetPanelTotal(const std::string& room) { return room == "aji_02" ? 40 : room == "aji_05" ? 64 : room == "aji_12" ? 88 : 0; }
std::string MakePanelName(const std::string& room, s32 number) {
    char name[40];
    snprintf(name, sizeof(name), room == "aji_02" ? "Mobj_DeviceBaseTileA%02d" : room == "aji_05" ? "Mobj_DeviceBaseTileA_%03d" : "Mobj_DeviceBaseTileA_%02d",
             number);
    return name;
}

/** The floor's own rule finds every panel right from now on. */
void MakeFloorSafe(const std::string& room) {
    s_PanelRoom = s_SafeRoom = room;
    const s32 total = GetPanelTotal(room);
    if (room == "aji_02") {
        if (CScriptArray* const way = FindList("aji_02", "root_" + std::to_string(GetVariable("aji_02", "root_no")))) {
            way->Resize(total);
            for (s32 i = 0; i < total; i++) {
                *static_cast<s32*>(way->At(i)) = i + 1;
            }
        }
    } else if (room == "aji_05") {
        CScriptArray* const panels = FindList("aji_05", "yuka_data");
        for (s32 i = 0; panels != nullptr && i < static_cast<s32>(panels->GetSize()); i++) {
            *static_cast<s32*>(panels->At(i)) = 1;
        }
    } else {
        // There a panel is right while it is lit. The light that walks is stopped, and finds no first panel to begin at again.
        RunRoom("aji_12::evt_safe_yuka_on");
        if (CScriptArray* const way = FindList("aji_12", "root_data"); way != nullptr && way->GetSize() > 0) {
            *static_cast<s32*>(way->At(0)) = -1;
        }
    }
    RunOwn("LightPanels");
    s_WonIn = QUIET_FRAMES;
}

void Solve(const Puzzle* puzzle) {
    const std::string label = puzzle->label;
    fprintf(stderr, "[puzzle help] %s solved by the partner\n", puzzle->label);
    s_Progress.erase(label);
    pouch::Switch* const words = pouch::g_Switch;
    if (label == "EKI_06") {
        for (const char* const name : COUNTERS) {
            if (wld::chr::Chr* const counter = FindThing(name)) {
                counter->m_Works[1]->setInt(counter->m_Works[0]->getInt());
            }
        }
        RunRoom("eki_06::evt_sw_complete");
    } else if (label == "MRI_09") {
        // The room waits for this picture itself.
        static const f32 PICTURE[] = {90.0f, 60.0f, 0.0f, 30.0f};
        wld::chr::Chr* const panels = wld::chr::GetManagerHandle("Mobj_MonumentPuniCounterB", wld::chr::ChrHandle()).get();
        gfx::models::DefaultObj* const model =
            panels != nullptr && panels->m_ModelLoads.m_Model.get() != nullptr ? panels->m_ModelLoads.m_Model->getCurrentObj() : nullptr;
        for (size_t i = 0; model != nullptr && model->m_AnimSet != nullptr && i < std::size(PICTURE) && i < model->m_AnimSet->m_Anims.size(); i++) {
            gfx::anim::Anim* const anim = model->m_AnimSet->m_Anims[i].get();
            if (anim != nullptr && anim->m_FrameCtrl != nullptr) {
                anim->m_FrameCtrl->m_Frame = PICTURE[i];
            }
        }
    } else if (label == "MUJ_05") {
        RunRoom("muj_05::answer_event");
    } else if (GetPanelTotal(puzzle->room) > 0) {
        MakeFloorSafe(puzzle->room);
    } else if (label == "LAS_08") {
        words->setGsw("GSW_LAS_08_DOOR", 7);
        pouch::GswEvent().set_v("STG8_02");
        pce::people::GoTo("las_09", "w_bero");
    } else if (label == "LAS_13") {
        SetVariable("las_13", "sw1_count", 2);
        SetVariable("las_13", "sw2_count", 3);
        RunRoom("las_13::switch_check");
    } else if (label == "LAS_17") {
        // The function that counts each one beaten, said by the last of them: the order is right and complete.
        CScriptArray* const order = FindList("las_17", "order_list");
        wld::fld::npc::Npc* const last =
            order != nullptr && order->GetSize() >= 4 ? wld::fld::npc::g_Manager->find(static_cast<const as::string*>(order->At(3))->c_str()) : nullptr;
        as::ContextHandle ending;
        if (last != nullptr) {
            RunOwn("HideEnemies");
            SetVariable("las_17", "defeat_count", 3);
            if (RunRoom("las_17::enemy_dead_evt_core", &ending)) {
                ending->m_Npc = wld::fld::npc::NpcHandle(last);
            }
        }
    } else if (label == "LAS_20") {
        static const bool WANT[] = {true, false, true, true, false, true, false};
        for (size_t i = 0; i < std::size(WANT); i++) {
            words->setLswf("COURCE", ("LSWF_LAS_20_HOSI_0" + std::to_string(i + 2)).c_str(), WANT[i]);
        }
        RunRoom("las_20::evt_hosi_seikai");
    }
}

/** The bigger hint of the X-Naut Fortress' floors: the way itself. */
void ShowFloor(const std::string& room) {
    s_PanelRoom = room;
    if (room == "aji_02") {
        if (RunRoom("aji_02::hikaru_yuka", &s_Shown)) {
            RunOwn("Wait");
        }
    } else if (room == "aji_05") {
        RunOwn("ShowPanels");
    }
}

bool IsShowing() {
    as::Context::current()->done();
    return IsRunning(s_Shown);
}
s32 GetPanelCount() {
    as::Context::current()->done();
    return GetPanelTotal(s_PanelRoom);
}
as::string GetPanelName(s32 number) {
    as::Context::current()->done();
    return as::string(MakePanelName(s_PanelRoom, number).c_str());
}
bool IsPanelSafe(s32 number) {
    as::Context::current()->done();
    return GetEntry(FindList(s_PanelRoom.c_str(), "yuka_data"), number - 1) == 1;
}
as::string GetEnemyName(s32 index) {
    as::Context::current()->done();
    CScriptArray* const order = FindList("las_17", "order_list");
    return order != nullptr && index < static_cast<s32>(order->GetSize()) ? *static_cast<const as::string*>(order->At(index)) : as::string("");
}
as::RegisterNamespace s_Namespace("puzzle_help");
as::RegisterGlobalFunction s_IsShowing("puzzle_help", asFUNCTION(IsShowing), "bool IsShowing()");
as::RegisterGlobalFunction s_GetPanelCount("puzzle_help", asFUNCTION(GetPanelCount), "int GetPanelCount()");
as::RegisterGlobalFunction s_GetPanelName("puzzle_help", asFUNCTION(GetPanelName), "string GetPanelName(int number)");
as::RegisterGlobalFunction s_IsPanelSafe("puzzle_help", asFUNCTION(IsPanelSafe), "bool IsPanelSafe(int number)");
as::RegisterGlobalFunction s_GetEnemyName("puzzle_help", asFUNCTION(GetEnemyName), "string GetEnemyName(int index)");

// ---------------------------------------------------------------------------------------------------------------------
// Tries that went wrong
// ---------------------------------------------------------------------------------------------------------------------

/** What the room looked like a frame ago, in numbers whose changes tell a try. */
struct Watched {
    std::string room;
    std::vector<s32> before;
    s32 visits = 0;  // of the hall that goes round
    s32 doors = 0;
    bool wasLoading = false;
};
Watched s_Watched;

std::vector<s32> Look(const std::string& label) {
    std::vector<s32> now;
    pouch::Switch* const words = pouch::g_Switch;
    if (label == "EKI_06") {
        for (const char* const name : COUNTERS) {
            wld::chr::Chr* const counter = FindThing(name);
            now.push_back(counter != nullptr && counter->m_Works[1]->getInt() >= counter->m_Works[0]->getInt() ? counter->m_Works[0]->getInt() : 0);
            now.push_back(counter != nullptr ? counter->m_Works[1]->getInt() : 0);
        }
    } else if (label == "MRI_09") {
        now = GetPanelHitCounts();
    } else if (label == "MUJ_05") {
        now.push_back(words->getGsw("GSW_MUJ_05_FAILURE_COUNT"));
    } else if (label == "LAS_13") {
        now.push_back(GetVariable("las_13", "hit_count") >= 5);
    } else if (label == "LAS_17") {
        now.push_back(words->getGswf("GSWF_HINT_LAS_17_MISSED"));
    } else if (label == "LAS_20") {
        for (s32 i = 2; i <= 8; i++) {
            now.push_back(words->getLswf("COURCE", ("LSWF_LAS_20_HOSI_0" + std::to_string(i)).c_str()));
        }
    } else if (label.compare(0, 4, "AJI_") == 0) {
        const wld::fld::player::Player* const player = GetPlayer();
        now.push_back(player != nullptr && player->m_InDamageEvent);
    }
    return now;
}

void AddTry(const Puzzle* puzzle) {
    Progress& progress = s_Progress[puzzle->label];
    progress.tries++;
    fprintf(stderr, "[puzzle help] %s: try %d\n", puzzle->label, progress.tries);
}

/** Runs each frame in the room, also while a scene plays: a shock is one. */
void CountTries(const Puzzle* puzzle) {
    const std::string label = puzzle->label;
    std::vector<s32> now = Look(label);
    std::vector<s32>& before = s_Watched.before;
    if (s_Watched.room != puzzle->room || before.size() != now.size()) {
        s_Watched.room = puzzle->room;
        before = now;
        return;
    }
    if (now == before) {
        return;
    }
    if (label == "MRI_09" || label == "LAS_20") {
        if (++s_Progress[label].hits >= HITS_PER_TRY) {
            s_Progress[label].hits = 0;
            AddTry(puzzle);
        }
    } else if (label == "EKI_06") {
        // One hit too many: the count begins again.
        for (size_t i = 0; i + 1 < now.size(); i += 2) {
            if (before[i] > 0 && now[i + 1] == 0) {
                AddTry(puzzle);
            }
        }
    } else if (now[0] > before[0]) {
        AddTry(puzzle);
    }
    before = std::move(now);
}

/** The hall of the Palace of Shadow: a door that doesn't add to the count was a wrong one. */
void CountDoors() {
    const bool isLoading = pce::tools::IsLoadingMap();
    const bool isIn = pouch::g_PouchData->mapName == "las_08" || pouch::g_PouchData->mapName == "las_07";
    if (!isLoading && s_Watched.wasLoading && isIn) {
        const Puzzle* const puzzle = FindPuzzle();
        const s32 doors = pouch::g_Switch->getGsw("GSW_LAS_08_DOOR");
        if (puzzle != nullptr && s_Watched.visits > 0 && doors <= s_Watched.doors) {
            AddTry(puzzle);
        }
        s_Watched.doors = doors;
        s_Watched.visits += pouch::g_PouchData->mapName == "las_08" ? 1 : 0;
    } else if (!isIn && !isLoading) {
        s_Watched.visits = 0;
    }
    s_Watched.wasLoading = isLoading;
}

// ---------------------------------------------------------------------------------------------------------------------
// What the partner says
// ---------------------------------------------------------------------------------------------------------------------

/** A line of Paper Cut's, in the menu's language. */
std::u16string GetLine(const char* english) {
    std::string text = portTr(english);
    const size_t mark = text.rfind("<o>");
    if (mark != std::string::npos) {
        text.erase(mark);
    }
    return pce::paper_cut::ToGameText(text.c_str());
}

void Say(const char* english) {
    Page page;
    page.text = [english] { return GetLine(english); };
    page.rows = [] { return std::vector<Page::Row>(); };
    page.speaker = "party";
    OpenPage(page);
}

const Puzzle* s_Solving = nullptr;      // as soon as his words are over
const Puzzle* s_ShowingFloor = nullptr;

void ShowHint(const Puzzle* puzzle, s32 hint) {
    s32& offered = s_Progress[puzzle->label].offered;
    offered = std::max(offered, hint);
    if (hint == STAGE_SOLVE) {
        s_Solving = puzzle;
        Say("Leave it to me!<k>");
        return;
    }
    const std::string room = puzzle->room;
    if (hint == STAGE_ANSWER && (room == "aji_02" || room == "aji_05")) {
        s_ShowingFloor = puzzle;
        Say(room == "aji_02" ? "Watch the floor. I'll light up the safe way for you again!<k>"
                             : "Watch the floor. I'll light up every safe panel for a moment!<k>");
        return;
    }
    const std::string label = std::string("PUZZLE_HELP_") + puzzle->label + "_" + std::to_string(hint);
    const std::vector<std::u16string> values = label == "PUZZLE_HELP_MRI_09_2" ? GetPanelHits() : std::vector<std::u16string>();
    Page page;
    page.text = [label, values] { return GetText(label, values); };
    page.rows = [] { return std::vector<Page::Row>(); };
    page.speaker = "party";
    OpenPage(page);
}

void Offer(const Puzzle* puzzle, s32 stage) {
    s_Progress[puzzle->label].offered = stage;
    static const char* const QUESTIONS[] = {"", "Stuck on this one? I think I can help. Want a hint?<o>",
                                            "Still stuck? I've got a better idea now. Want a bigger hint?<o>",
                                            "This one's a real head-scratcher. Want me to just solve it?<o>"};
    Page page;
    page.text = [stage] { return GetLine(QUESTIONS[stage]); };
    page.rows = [puzzle, stage] {
        return std::vector<Page::Row>{{GetText("PUZZLE_HELP_YES"),
                                       [puzzle, stage] {
                                           ClosePage();
                                           portDiscoverUsed("puzzle_help");
                                           ShowHint(puzzle, stage);
                                       }},
                                      {GetText("PUZZLE_HELP_LATER"), [] {
                                           ClosePage();
                                           Say("OK! If you change your mind, just ask me.<k>");
                                       }}};
    };
    page.speaker = "party";
    OpenPage(page);
}

EachFrame s_Frame([] {
    static s32 s_Quiet = 0;
    if (!IsInGame() || pce_GetOption("puzzle_help.offers") == 0 || IsModeOn()) {
        s_Solving = s_ShowingFloor = nullptr;
        s_Watched = {};
        s_WonIn = 0;
        if (!IsInGame()) {
            s_Progress.clear();  // the tries were that file's
        }
        return;
    }
    CountDoors();
    if (s_SafeRoom != pouch::g_PouchData->mapName || pce::tools::IsLoadingMap()) {
        s_SafeRoom.clear();  // the floor is as before when he comes back
        s_WonIn = 0;
    }
    const Puzzle* puzzle = pce::tools::IsLoadingMap() ? nullptr : FindPuzzle();
    if (puzzle != nullptr) {
        CountTries(puzzle);
        portDiscoverReady("puzzle_help");
    }
    if (!IsFieldFree() || IsPageOpen()) {
        s_Quiet = 0;
        return;
    }
    s_Quiet++;
    if (s_WonIn > 0 && --s_WonIn == 0 && GetPanelTotal(pouch::g_PouchData->mapName) > 0) {
        Say("There! The floor's safe now. The chest is all yours.<k>");
        return;
    }
    if (puzzle == nullptr || (strcmp(puzzle->label, "MRI_09") == 0 && FindThing("スイッチ白１") == nullptr)) {
        s_Solving = s_ShowingFloor = nullptr;
        return;
    }
    if (const Puzzle* const solving = std::exchange(s_Solving, nullptr)) {
        if (solving == puzzle) {
            Solve(solving);
        }
        return;
    }
    if (const Puzzle* const shown = std::exchange(s_ShowingFloor, nullptr)) {
        ShowFloor(shown->room);
        return;
    }
    if (s_SafeRoom == puzzle->room) {
        return;  // only the chest is left
    }
    Progress& progress = s_Progress[puzzle->label];
    static const char* const s_Tries = getenv("TTYD_PUZZLE_TRIES");  // for tests: so many before the first
    if (progress.tries == 0 && s_Tries != nullptr) {
        progress.tries = atoi(s_Tries);
    }
    if (++progress.frames >= FRAMES_PER_TRY) {
        progress.frames = 0;
        AddTry(puzzle);
    }
    s32 due = STAGE_NONE;
    while (due < STAGE_SOLVE && progress.tries >= TRIES[due + 1]) {
        due++;
    }
    if (due > progress.offered && s_Quiet >= QUIET_FRAMES && pouch::g_PouchData->followingParty != 0) {
        Offer(puzzle, due);
    }
});

}  // namespace
