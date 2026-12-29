// The Tattle Log's picture frame turns gold once an enemy was defeated a hundred times, as in Paper Cut (port/tlog_ledger.h).
// The frame is the game's own; only its colour changes. And the right stick turns the picture like the paper it is, or brings
// it nearer (port/tattle_view.h).
#include <math.h>
#include <string.h>
#include <algorithm>
#include <string>

#include "book.h"
#include "encore/adventure_book.h"
#include "encore/features.h"
#include "gfx/models/default_obj.h"
#include "hud/keys.h"
#include "nn/g3d/g3d_MaterialObj.h"
#include "nn/g3d/g3d_ModelObj.h"
#include "pce/input.h"
#include "port/tlog_ledger.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "ui/layer.h"

namespace {

const f32 TURN_RATE = 0.11f;   // radians in a frame with the stick held all the way, at 30 frames a second
const f32 ZOOM_RATE = 1.05f;   // times in a frame
const f32 ZOOM_MIN = 0.7f;
const f32 ZOOM_MAX = 1.6f;     // larger, the picture would leave the book's page
const f32 EASE = 0.5f;         // of the way that is left, in each frame
const f32 STICK_DEAD = 0.2f;

f32 s_Yaw = 0.0f, s_Zoom = 1.0f;            // where the picture is going
f32 s_ShownYaw = 0.0f, s_ShownZoom = 1.0f;  // where it is drawn
f32 s_StickX = 0.0f, s_StickY = 0.0f;
bool s_IsListRunning = false;  // the log's list had its frame since the pad was last read
pce::keys::Presses s_Presses;

f32 GetTilt(int stick) {
    const f32 tilt = static_cast<f32>(stick) / 32767.0f;
    return fabsf(tilt) < STICK_DEAD ? 0.0f : tilt;
}

pce::keys::Filter s_Filter([] { return s_IsListRunning; }, [](pce::input::PlayerState& pad) {
    s_IsListRunning = false;
    s_StickX = GetTilt(pad.rightX);
    s_StickY = GetTilt(pad.rightY);
    if ((s_Presses.update(pad.buttons) & pce::input::Button_StickL) != 0) {
        // As it was, by the shorter way. (The right stick's press opens the guard notes.)
        s_Yaw = roundf(s_ShownYaw / 6.2831853f) * 6.2831853f;
        s_Zoom = 1.0f;
    }
});

}  // namespace

/** Each frame of the open log: the right stick turns the enemy's picture and changes its size. */
void pce_TurnTattlePicture(ui::Layer* log) {
    s_IsListRunning = pce_GetOption("adventure_book.turn") != 0;
    if (!s_IsListRunning) {
        s_StickX = s_StickY = 0.0f;
        s_Yaw = 0.0f;
        s_Zoom = 1.0f;
    }
    ui::BindModel* const thumb = log->findPartModel("Lct_Thumb");
    if (thumb == nullptr) {
        return;
    }
    s_Yaw += s_StickX * TURN_RATE;
    s_Zoom = std::clamp(s_Zoom * powf(ZOOM_RATE, s_StickY), ZOOM_MIN, ZOOM_MAX);
    s_ShownYaw += (s_Yaw - s_ShownYaw) * EASE;
    s_ShownZoom += (s_Zoom - s_ShownZoom) * EASE;
    thumb->m_Rotate = math::Vec3(0.0f, s_ShownYaw, 0.0f)._v;
    thumb->m_Scale = math::Vec3(s_ShownZoom, s_ShownZoom, 1.0f)._v;
}

/** The log shows the enemy `kind` (null: one that isn't known yet). */
void pce_PaintTattleFrame(ui::Layer* log, const char* kind) {
    s_Yaw = s_ShownYaw = 0.0f;  // another enemy, another picture
    s_Zoom = s_ShownZoom = 1.0f;
    ui::BindModel* const thumb = log->findPartModel("Lct_Thumb");
    if (thumb == nullptr || thumb->m_Obj == nullptr) {
        return;
    }
    const bool isGold = kind != nullptr && pce_GetOption("adventure_book.defeats") != 0 && pce::adventure_book::IsOwnFile() &&
                        pouch::g_Switch->getGsw(("GSW_PCE_DEFEATED_" + std::string(kind)).c_str()) >= PORT_TLOG_GOLD;
    // The frame's picture is white, so its material's own colour is the one that is seen.
    nn::g3d::ModelObj& shapes = thumb->m_Obj->m_G3dModel;
    for (int i = 0; i < shapes.GetMaterialCount(); i++) {
        nn::g3d::MaterialObj* const material = shapes.GetMaterial(i);
        if (strcmp(material->GetResource()->GetName(), "Mt_Frame") != 0) {
            continue;
        }
        const nn::g3d::ResDic* const dic = material->GetResource()->GetShaderParamDic();
        const int index = dic != nullptr ? dic->FindIndex("diffuse") : -1;
        if (index >= 0) {
            f32* const color = static_cast<f32*>(material->EditShaderParam(index));
            color[0] = 1.0f;
            color[1] = isGold ? 0.72f : 1.0f;
            color[2] = isGold ? 0.16f : 1.0f;
        }
    }
}
