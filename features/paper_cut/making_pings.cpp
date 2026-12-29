// Pings and echoes as Paper Cut's pages and mouse ask for them (extern/paper_cut/include/port/ping.h, echoes.h). The arrows
// and silhouettes themselves are this game's own (features/online).
#include "math/vector.h"
#include "port/echoes.h"
#include "port/ping.h"
#include "port/settings.h"
#include "tool_kit/tools.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"
#include "encore/adventure.h"

namespace pce {
namespace online {
/** features/online/pings.cpp: this player's arrow at a place of his map, for everybody in the room. */
bool PlacePing(const math::Vec3& place);
}  // namespace online
}  // namespace pce

namespace {

const float NEAR_DEPTH = 0.0f, FAR_DEPTH = 1.0f;

/** The place as high as `height` that lies behind a point of the picture (0 to 1 from its top left). */
bool FindGround(float nx, float ny, float height, math::Vec3* place) {
    if (g_Wld == nullptr || g_Wld->m_GfxObj == nullptr || g_Wld->m_GfxObj->getCamera3d() == nullptr) {
        return false;
    }
    math::Vec3 screen(nx * 2.0f - 1.0f, 1.0f - ny * 2.0f, 0.0f);
    pce_MirrorScreenPos(&screen);  // turned over once more, it is where it was drawn
    math::Vec3 from, to;
    ::gfx::Camera* const camera = g_Wld->m_GfxObj->getCamera3d();
    if (!camera->calcWorldPos(&from, screen, NEAR_DEPTH) || !camera->calcWorldPos(&to, screen, FAR_DEPTH)) {
        return false;
    }
    const float fall = to.get_y() - from.get_y();
    const float part = fall != 0.0f ? (height - from.get_y()) / fall : -1.0f;
    if (!(part > 0.0f && part <= 1.0f)) {
        return false;  // the sky, or a view from the side
    }
    *place = math::Vec3(from.get_x() + (to.get_x() - from.get_x()) * part, height, from.get_z() + (to.get_z() - from.get_z()) * part);
    return true;
}

}  // namespace

extern "C" {

int portPingsOn(void) {
    static const int* const s_Setting = portSettingsDeclare("coop_pings", 1, 0, 1);
    return *s_Setting;
}

void portPingClick(float nx, float ny) {
    wld::fld::player::Player* const mario = portPingsOn() && pce::tools::IsFieldFree() ? pce::tools::GetMario() : nullptr;
    math::Vec3 place;
    if (mario != nullptr && FindGround(nx, ny, mario->m_Position.get_y(), &place)) {
        pce::online::PlacePing(place);
    }
}

// The prompts of the small Options window (option_prompt.h) take their clicks themselves (port/pou.h: portPouPointerDown).
int portPingPromptBox(float*) { return 0; }
void portPingOptionsClick(void) {}
int portEchoesPromptBox(float*) { return 0; }
void portEchoesOptionsClick(void) {}

}  // extern "C"
