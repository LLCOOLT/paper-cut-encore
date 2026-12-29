// Tells Paper Cut's "Captions for sounds" (settings/features/accessibility.cpp) of the sounds that mean something. It knows them by
// the GameCube version's names; the ones of this version's sound list are matched to those here. The balloons over the
// characters' heads have no sound of their own, so the characters tell of them.
#include <string.h>

#include <algorithm>
#include <mutex>
#include <vector>

#include "encore/feature_events.h"
#include "framework/kit.h"
#include "gfx/camera.h"
#include "hud/hud.h"
#include "port/captions.h"
#include "wide_picture/wide_picture.h"
#include "wld/cam/manager.h"
#include "wld/chr/chr.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace {

struct Cue {
    const char* name;  // the sound's name has both parts in it
    const char* part;
    const char* cue;   // Paper Cut's
};

const Cue s_Cues[] = {
    {"BlockTomeiHatena", "", "PORT_HIDDEN_BLOCK"},
    {"SE_CMN_StarPiece_Landing", "", "SFX_STAR_PIECE_LEAPED1"},
    {"Door", "_Open1", "SFX_DOOR_OPEN1"},
    {"Door", "_Close1", "SFX_DOOR_SHUT1"},
    {"SE_MOBJ_Switch", "Hit", "SFX_MOBJ_SWITCH_ON1"},
    {"SE_MOBJ_CMN_Switch", "_Hit", "SFX_MOBJ_SWITCH_ON1"},
    {"SwitchRide_Down", "", "SFX_MOBJ_SWITCH_ON1"},
    {"BlueSwitch_Hit", "", "SFX_MOBJ_SWITCH_ON1"},
    {"SE_EVT_hei_Switch_On", "", "SFX_MOBJ_SWITCH_ON1"},
    {"SE_MOBJ_CMN_Lock_Open", "", "SFX_MOBJ_UNLOCK1"},
    {"Chain", "_Unlock", "SFX_MOBJ_UNLOCK1"},
    {"Door", "_Unlock", "SFX_MOBJ_UNLOCK1"},
};

/** A sound as it was heard: sounds may start on another thread, so it is looked at in the next frame. */
struct Heard {
    const char* cue;
    bool hasPlace;
    f32 place[3];
};
const size_t HEARD_MAX = 8;
std::mutex s_Mutex;
std::vector<Heard> s_Heard;

void Hear(const char* cue, const f32* place) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (s_Heard.size() < HEARD_MAX) {
        s_Heard.push_back({cue, place != nullptr, {}});
        if (place != nullptr) {
            memcpy(s_Heard.back().place, place, sizeof(s_Heard.back().place));
        }
    }
}

const char* FindCue(const char* name) {
    // The two guards have one name for each result; "_Miss" is another's.
    if (strcmp(name, "SE_BTL_SYS_Guard") == 0) {
        return "PORT_GUARD";
    }
    if (strcmp(name, "SE_BTL_SYS_SuperGuard") == 0) {
        return "PORT_SUPERGUARD";
    }
    for (const Cue& cue : s_Cues) {
        const char* found = strstr(name, cue.name);
        if (found != nullptr && strstr(found, cue.part) != nullptr) {
            return cue.cue;
        }
    }
    return nullptr;
}

/** What is behind the camera has a side too: the one it has seen from the camera's own way of looking. */
int GetSideBehind(const Heard& heard) {
    const gfx::Camera* const camera = wld::cam::GetCamera();
    if (camera == nullptr || camera->m_View == nullptr) {
        return PORT_CAPTION_OFF_SCREEN;
    }
    const auto& eye = camera->m_View->m_Eye;
    const auto& goal = camera->m_View->m_At;
    const f32 x = goal.GetX() - eye.GetX(), z = goal.GetZ() - eye.GetZ();
    const f32 side = (heard.place[2] - eye.GetZ()) * x - (heard.place[0] - eye.GetX()) * z;
    // (a point beside what the camera looks at says which side of the picture that is, also in a mirrored one)
    pce::hud::Point middle, beside;
    if (side == 0.0f || !pce::hud::Project(math::Vec3(goal.GetX(), goal.GetY(), goal.GetZ()), &middle) ||
        !pce::hud::Project(math::Vec3(goal.GetX() - z * 0.1f, goal.GetY(), goal.GetZ() + x * 0.1f), &beside) || beside.x == middle.x) {
        return PORT_CAPTION_OFF_SCREEN;
    }
    return (beside.x > middle.x) == (side > 0.0f) ? PORT_CAPTION_OFF_RIGHT : PORT_CAPTION_OFF_LEFT;
}

int GetWhere(const Heard& heard) {
    pce::hud::Point at;
    if (!heard.hasPlace) {
        return PORT_CAPTION_NO_POS;
    }
    if (!pce::hud::Project(math::Vec3(heard.place[0], heard.place[1], heard.place[2]), &at)) {
        return GetSideBehind(heard);
    }
    const f32 edge = (std::max(wide_picture::GetWidth(), 1.0f) - 1.0f) * pce::hud::WIDTH * 0.5f;
    return at.x < -edge ? PORT_CAPTION_OFF_LEFT : at.x > pce::hud::WIDTH + edge ? PORT_CAPTION_OFF_RIGHT
           : at.y < 0.0f || at.y > pce::hud::HEIGHT ? PORT_CAPTION_OFF_SCREEN : PORT_CAPTION_ON_SCREEN;
}

pce::features::EachFrame s_Frame([] {
    std::vector<Heard> heard;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        heard.swap(s_Heard);
    }
    if (!pce::hud::IsInGame()) {
        return;
    }
    for (const Heard& sound : heard) {
        if (gPortSfxHeard != nullptr) {
            gPortSfxHeard(sound.cue);  // the controller's own speaker says it too
        }
        int isOnlyUnseen = 0;
        const int entry = portCaptionLookup(sound.cue, &isOnlyUnseen);
        const int where = entry >= 0 ? GetWhere(sound) : PORT_CAPTION_NO_POS;
        // A sound without a place can't be said to be out of sight.
        if (entry >= 0 && (!isOnlyUnseen || where > PORT_CAPTION_ON_SCREEN)) {
            portCaptionPush(entry, where);
        }
    }
});

/** Mario and his partners: a balloon over them tells nothing about anyone else. */
bool IsOurs(const wld::chr::Chr* chr) {
    if (wld::fld::player::g_Manager != nullptr) {
        for (const wld::chr::Chr& player : wld::fld::player::g_Manager->m_ChrList) {
            if (&player == chr) {
                return true;
            }
        }
    }
    if (wld::fld::party::g_Manager != nullptr) {
        for (const wld::fld::party::Party* party : wld::fld::party::g_Manager->m_PartyList) {
            if (party == chr) {
                return true;
            }
        }
    }
    return false;
}

}  // namespace

void pce_SoundPlays(const char* name, const f32* place) {
    if (const char* cue = name != nullptr ? FindCue(name) : nullptr) {
        Hear(cue, place);
    }
}

void pce_BalloonShows(const wld::chr::Chr* chr, bool isQuestion) {
    if (!IsOurs(chr)) {
        const f32 place[3] = {chr->m_Position.get_x(), chr->m_Position.get_y(), chr->m_Position.get_z()};
        Hear(isQuestion ? "SFX_EVT_NPC_QUESTION_MARK1" : "SFX_EVT_NPC_BIKKURI_MARK1", pce::hud::IsInBattle() ? nullptr : place);
    }
}
