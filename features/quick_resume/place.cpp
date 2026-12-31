// The place that is kept for quick resume and after a crash, as in Paper Cut (src/manager/cardmgr.c portCardSnapshotHeld and
// src/sequence/seq_mapchange.c portLoadPlaceLost).
#include "place.h"

#include <stdio.h>
#include <string.h>

#include <string>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "angelscript.h"
#include "as/context.h"
#include "as/manager.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/chr/style_mode.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/player.h"

void pce_SetHouse(const char* id);  // from the houses' script (game/src/script/dbg.cpp)

namespace pce {
namespace quick_resume {
namespace {

using wld::fld::player::Player;
namespace player = wld::fld::player;

const f32 LOST_DEPTH = 8.0f;    // so far below the place he fell out of it
const int LOST_FRAMES = 90;     // and so long without a floor, at 30 a second
const int STAND_FRAMES = 10;

struct Watched {
    std::string map, entrance;
    math::Vec3 at;
    bool isThere = false;
    int airFrames = 0, standFrames = 0, falls = 0;
    bool isFalling = false;
};
Watched s_Watched;  // no map: nothing to watch

bool Stands(const Player& mario) {
    const s32 state = mario.getStateId();
    return (mario.m_StatusFlags & wld::chr::STATUS_GROUND) != 0 &&
           (state == player::STATE_STAY || state == player::STATE_WALK || state == player::STATE_RUN);
}

/** Mario stands in the entrance that he had come in by, or in the room's first way. */
void PutInWay(Player* mario) {
    wld::fld::maplink::Manager* const links = wld::fld::maplink::g_Instance;
    const wld::fld::maplink::LinkNode* way = links != nullptr ? links->find(s_Watched.entrance.c_str()) : nullptr;
    for (size_t i = 0; links != nullptr && way == nullptr && i < links->m_Count; i++) {
        way = links->m_Links[i] != nullptr && links->m_Links[i]->getType() != wld::fld::maplink::LINK_TYPE_EVENT ? links->m_Links[i] : nullptr;
    }
    if (way == nullptr) {
        return;
    }
    f32 x = 0.0f, y = 0.0f, z = 0.0f;
    links->getPos(links->findIndex(way->m_Name.c_str()), x, y, z, true);
    fprintf(stderr, "[resume] no floor there any more: Mario stands at %s, %.1f %.1f %.1f\n", way->m_Name.c_str(), x, y, z);
    mario->setPos(x, y, z);
}

features::EachFrame s_Frame([] {
    if (s_Watched.map.empty()) {
        return;
    }
    if (!features::IsInGame()) {
        s_Watched.map.clear();
        return;
    }
    Player* const mario = features::GetPlayer();
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    if (mario == nullptr || field == nullptr || !field->m_MapLoaded || field->isBattle()) {
        return;
    }
    if (s_Watched.map != pouch::g_PouchData->mapName) {
        if (s_Watched.isThere) {
            s_Watched.map.clear();  // he has gone on
        }
        return;
    }
    if (!s_Watched.isThere) {
        s_Watched.isThere = true;
        s_Watched.at = mario->m_Position;
    }
    if (Stands(*mario)) {
        s_Watched.airFrames = 0;
        s_Watched.isFalling = false;
        if (++s_Watched.standFrames >= STAND_FRAMES) {
            s_Watched.map.clear();
        }
        return;
    }
    s_Watched.standFrames = 0;
    s_Watched.airFrames++;
    const bool isBelow = mario->m_Position.get_y() < s_Watched.at.get_y() - LOST_DEPTH;
    // A fall ends in the same place again, so the second one goes on for ever.
    s_Watched.falls += isBelow && !s_Watched.isFalling ? 1 : 0;
    s_Watched.isFalling = isBelow;
    if (s_Watched.falls >= 2 || (isBelow && s_Watched.airFrames >= LOST_FRAMES)) {
        PutInWay(mario);
        s_Watched.map.clear();
    }
});

// The house whose door is open for Mario, and where he stood before he went in. Both belong to a map.
std::string s_House, s_HouseMap, s_OutsideMap, s_Outside;

bool IsInHouse() { return !s_House.empty() && s_HouseMap == pouch::g_PouchData->mapName.c_str(); }

std::string WritePlace(const Player& mario) {
    char place[96];
    const math::Vec3 at = const_cast<Player&>(mario).getPos();
    // "*X,Y,Z,DIRECTION", as after a Save Block
    snprintf(place, sizeof(place), "*%.2f,%.2f,%.2f,%.2f", at.get_x(), at.get_y(), at.get_z(), mario.m_Dir);
    return place;
}

/**
 * Keelhaul Key's shop and inn have no door of the houses' script: the room's own opens their front as Mario walks in, and they are
 * shut again when the room loads.
 */
void FollowKeelhaulHouses() {
    static const struct { const char* function; const char* house; } EVENTS[] = {
        {"mise_open_event", "mise"}, {"yado_open_event", "yado"}, {"mise_close_event", ""}, {"yado_close_event", ""}};
    if (as::g_Manager == nullptr || pouch::g_PouchData == nullptr || pouch::g_PouchData->mapName != "muj_01") {
        return;
    }
    for (as::Context* list : as::g_Manager->m_ContextLists) {
        for (as::Context* context = list; context != nullptr; context = context->m_Next) {
            asIScriptContext* const script = context->m_State == as::Context::STATE_RUNNING ? context->m_ScriptContext : nullptr;
            for (asUINT level = 0; script != nullptr && level < script->GetCallstackSize(); level++) {
                const asIScriptFunction* const function = script->GetFunction(level);
                for (const auto& event : EVENTS) {
                    if (function != nullptr && strcmp(function->GetName(), event.function) == 0) {
                        pce_SetHouse(event.house);
                    }
                }
            }
        }
    }
}

features::EachFrame s_FollowOutside([] {
    FollowKeelhaulHouses();
    // Mario may leave a house without its door (fast travel, a mode): with its map it is closed again.
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    if (!s_House.empty() && (field == nullptr || !field->m_MapLoaded || !IsInHouse())) {
        s_House.clear();
    }
    const Player* const mario = features::IsInGame() ? features::GetPlayer() : nullptr;
    if (mario != nullptr && features::IsFieldFree() && !IsInHouse() && Stands(*mario) && IsSafe()) {
        s_OutsideMap = pouch::g_PouchData->mapName.c_str();
        s_Outside = WritePlace(*mario);
    }
});

}  // namespace

std::string GetPlace() {
    const Player* const mario = features::GetPlayer();
    if (mario == nullptr) {
        return "";
    }
    // (an outside place of another map would put him anywhere)
    const bool hasOutside = s_OutsideMap == pouch::g_PouchData->mapName.c_str();
    if (IsBehindScenery()) {
        return hasOutside ? s_Outside : std::string(pouch::g_PouchData->beroName.c_str());
    }
    return IsInHouse() && hasOutside ? s_Outside : WritePlace(*mario);
}

bool IsBehindScenery() {
    const Player* const mario = features::GetPlayer();
    return mario != nullptr && mario->m_Pera != nullptr && mario->m_Pera->m_Type == wld::chr::PERA_BACKGROUND;
}

bool IsSafe() {
    const Player* const mario = features::GetPlayer();
    // (on Yoshi's back too, once he has ground under his feet: Mario stands there on his own then)
    if (mario == nullptr || !Stands(*mario) || mario->isModeChange()) {
        return false;
    }
    const s32 shape = mario->m_Pera != nullptr ? mario->m_Pera->m_Type : 0;
    if (shape != 0 && shape != wld::chr::PERA_SLIT && shape != wld::chr::PERA_ROLL && shape != wld::chr::PERA_SHIP) {
        return false;
    }
    if (IsInHouse() && s_OutsideMap != pouch::g_PouchData->mapName.c_str()) {
        return false;  // (he came into the room inside a house)
    }
    return mario->m_GroundInfo == nullptr || !mario->m_GroundInfo->moving;
}

bool IsMatchBooked() { return pouch::g_Switch != nullptr && pouch::g_Switch->getGswf("GSWF_TOU_MATCH_MAKE"); }

void Watch(const char* map, const char* entrance) {
    s_Watched = Watched();
    s_Watched.map = map;
    s_Watched.entrance = entrance;
}

}  // namespace quick_resume
}  // namespace pce

void pce_SetHouse(const char* id) {
    using namespace pce::quick_resume;
    s_House = id;
    s_HouseMap = pouch::g_PouchData->mapName.c_str();
}
