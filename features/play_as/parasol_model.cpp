// The parasol in Peach's hands while she floats (parasol.cpp): the one on the beach of Keelhaul Key, with its own cloth and
// wood. It is part of that map's model, so the model is loaded once more, only while Peach is played, and all but the
// parasol's two bones are hidden.
#include <math.h>
#include <string.h>

#include <memory>

#include "../framework/kit.h"
#include "../framework/ready.h"
#include "game_ui/game_ui.h"
#include "gfx/manager.h"
#include "gfx/models/default_obj.h"
#include "gfx/scene_obj.h"
#include "hero_moves.h"
#include "math/matrix.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "sys/system.h"
#include "tool_kit/tools.h"
#include "wld/base/model.h"
#include "wld/chr/chr.h"
#include "wld/fld/player/player.h"
#include "wld/manager.h"

namespace pce {
namespace hero_moves {
namespace {

using wld::chr::ModelCtrl;

// On the beach it leans: the foot of its pole and the other end.
const f32 FOOT[3] = {32.55f, 0.25f, 5.65f};
const f32 END[3] = {30.05f, 8.0f, 5.0f};
const f32 GRIP = 0.2f;   // the share of the pole below her hands
const f32 SCALE = 0.45f;
const f32 BEHIND = 0.15f;  // of her hands, so that the pole doesn't go through her crown

std::unique_ptr<ModelCtrl> s_Parasol;
f32 s_Hands[3];         // from her feet
bool s_IsBuilt = false;
u32 s_HeldFrame = 0;    // the last frame in which she held it

wld::base::Model* GetModel() { return s_Parasol != nullptr ? s_Parasol->m_Model.get() : nullptr; }

void Build() {
    ::gfx::SceneObj* const scene = s_Parasol->m_Scene;
    auto* model = new wld::base::Model(scene);
    scene->addUpdateObj(model);
    static_cast<::util::HandleBase&>(s_Parasol->m_Model) =
        ::util::Handle<wld::base::Model>(model, ::util::Handle<wld::base::Model>::SetTag());
    model->m_Visible = false;
    s_Parasol->m_Set->build(model, "pce_parasol", 0);
    ::gfx::models::DefaultObj* obj = model->m_Objs.empty() || model->m_Objs[0] == nullptr ? nullptr : model->m_Objs[0]->obj;
    if (obj == nullptr) {
        return;
    }
    // Its grass is among the plants of whatever map is there: it must go before the game looks through them.
    for (::gfx::models::BatchObj* batch : obj->m_BatchObjs) {
        obj->m_Manager->m_GobjManager->removeBatchObj(batch);
    }
    obj->m_BatchObjs.clear();
    const nn::g3d::ResSkeleton* skeleton = obj->m_G3dModel.GetResource()->GetSkeleton();
    for (int i = 0; i < skeleton->GetBoneCount(); i++) {
        obj->m_G3dModel.SetBoneVisibility(i, false);
    }
    // A hidden bone hides those that hang on it, so what the parasol hangs on stays.
    for (int i = 0; i < skeleton->GetBoneCount(); i++) {
        if (strncmp(skeleton->GetBone(i)->GetName(), "Parasol", 7) == 0) {
            for (int k = i; k >= 0 && k < skeleton->GetBoneCount(); k = skeleton->GetBone(k)->GetParentIndex()) {
                obj->m_G3dModel.SetBoneVisibility(k, true);
            }
        }
    }
}

/** The pole upright with its grip in her hands. */
void Place(const math::Vec3& feet) {
    f32 axis[3], side[3], front[3];
    f32 length = 0.0f;
    for (int i = 0; i < 3; i++) {
        axis[i] = END[i] - FOOT[i];
        length += axis[i] * axis[i];
    }
    length = sqrtf(length);
    for (f32& value : axis) {
        value /= length;
    }
    // What points to the camera at the beach goes on doing so.
    const f32 rest = sqrtf(1.0f - axis[2] * axis[2]);
    for (int i = 0; i < 3; i++) {
        front[i] = ((i == 2 ? 1.0f : 0.0f) - axis[2] * axis[i]) / rest;
    }
    for (int i = 0; i < 3; i++) {
        const int j = (i + 1) % 3, k = (i + 2) % 3;
        side[i] = axis[j] * front[k] - axis[k] * front[j];
    }
    f32 place[3] = {feet.get_x() + s_Hands[0], feet.get_y() + s_Hands[1], feet.get_z() + s_Hands[2] - BEHIND};
    math::Mtx43 world;
    for (int i = 0; i < 3; i++) {
        const f32 row[3] = {SCALE * side[i], SCALE * axis[i], SCALE * front[i]};
        world._m.val[i] = float32x4_t{row[0], row[1], row[2], 0.0f};
        for (int k = 0; k < 3; k++) {
            place[k] -= (FOOT[i] + GRIP * length * axis[i]) * row[k];
        }
    }
    world._m.val[3] = float32x4_t{place[0], place[1], place[2], 1.0f};
    wld::base::Srt& srt = GetModel()->getSrt();
    srt.setWorldMatrix(world);
    srt.m_KeepMatrix = true;
}

void Drop() {
    s_Parasol.reset();
    s_IsBuilt = false;
}
// Its file is freed with the map, but the scene it stands in stays: without this it would be drawn from freed memory.
features::OnEvent s_MapEnds("map_ends", [](s32 value) {
    Drop();
    return value;
});
game_ui::SceneEnd s_SceneEnd(Drop);

void Update() {
    if (g_Wld == nullptr || !features::IsInGame()) {
        return;  // (after a game over the map is still there for a while: Drop comes with its end)
    }
    const bool isPeach =
        features::IsReady("play_as") && portPlayAs() == PORT_PLAY_AS_PEACH && pouch::g_PouchData->side == pouch::SIDE_MARIO;
    if (!isPeach) {
        Drop();
        return;
    }
    if (s_Parasol == nullptr) {
        if (!tools::IsLoadingMap()) {
            s_Parasol.reset(new ModelCtrl(nullptr));
            s_Parasol->request("map/field", "muj_01", false, true, nullptr, nullptr);
        }
        return;
    }
    if (GetModel() == nullptr) {
        if (s_IsBuilt) {
            Drop();  // (somebody else took it out of the scene: it is loaded again)
        } else if (s_Parasol->m_Set->isDone()) {
            Build();
            s_IsBuilt = true;
        }
        return;
    }
    const wld::fld::player::Player* player = features::GetPlayer();
    const bool isHeld = player != nullptr && sys::g_Counter - s_HeldFrame <= 1;
    if (isHeld) {
        Place(player->m_Position);
    }
    GetModel()->m_Visible = isHeld;
}
features::EachFrame s_Update(Update);

}  // namespace

void HoldParasol(const ::gfx::models::DefaultObj& peach) {
    const nn::g3d::SkeletonObj* skeleton = peach.m_G3dModel.GetSkeleton();
    const nn::g3d::ResSkeleton* bones = peach.m_G3dModel.GetResource()->GetSkeleton();
    const bool isBack = bones->FindBoneIndex("HandL") < 0;
    const s32 left = bones->FindBoneIndex(isBack ? "HandL_Back" : "HandL"), right = bones->FindBoneIndex(isBack ? "HandR_Back" : "HandR");
    if (left < 0 || right < 0 || skeleton->GetWorldMtxArray() == nullptr) {
        return;
    }
    const auto* worlds = skeleton->GetWorldMtxArray();
    for (int i = 0; i < 3; i++) {
        s_Hands[i] = 0.5f * (worlds[left]._m.val[3][i] + worlds[right]._m.val[3][i]) - worlds[0]._m.val[3][i];
    }
    s_HeldFrame = sys::g_Counter;
}

}  // namespace hero_moves
}  // namespace pce
