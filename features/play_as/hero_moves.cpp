// Shows the picks' own moves on the field: the pick's files stand behind Mario's in the model (looks.cpp puts them there), and one
// of them is shown in the pose that the move asks for, while Mario's animation goes on out of sight.
#include "hero_moves.h"

#include <string.h>

#include "../framework/kit.h"
#include "../play_as_anims/clips.h"
#include "../play_as_anims/recipes.h"
#include "encore/hero_moves.h"
#include "encore/play_as.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/pera_chara.h"
#include "wld/base/model.h"
#include "wld/chr/chr.h"

namespace {

using namespace pce::hero_moves;

u32 FindFile(const wld::base::Model* model, const std::string& name) {
    for (size_t i = model->m_Objs.size(); i-- > 1;) {
        const auto& unit = model->m_Objs[i];
        if (i <= 0xff && unit != nullptr && unit->obj != nullptr && name == unit->obj->m_G3dFile->GetName()) {
            return static_cast<u32>(i);
        }
    }
    return 0;
}

/** Shadows, and the look of the paper: grey, gold, turned over. */
void CopyPaper(gfx::models::DefaultObj* to, const gfx::models::DefaultObj* from) {
    to->m_CastShadow = from->m_CastShadow;
    to->m_CastOmniShadow = from->m_CastOmniShadow;
    to->m_CastStencilShadow = from->m_CastStencilShadow;
    if (!to->isPeraChara() || !from->isPeraChara()) {
        return;
    }
    auto* pera = static_cast<gfx::models::PeraChara*>(to);
    const auto* own = static_cast<const gfx::models::PeraChara*>(from);
    pera->m_IsFlipped = own->m_IsFlipped;
    pera->m_ShowsWhiteBack = own->m_ShowsWhiteBack;
    pera->m_UsesWhiteBackValue = own->m_UsesWhiteBackValue;
    pera->m_WhiteBackValue = own->m_WhiteBackValue;
    pera->m_Param0f = own->m_Param0f;
    memcpy(pera->m_YFlipBits, own->m_YFlipBits, sizeof(pera->m_YFlipBits));
}

gfx::ModelAnim* PlayRecipe(gfx::models::DefaultObj* obj, const Pose& pose, bool isBack, const gfx::ModelAnim* own) {
    using namespace pce::play_as_anims;
    const std::string name = std::string("R_") + pose.recipe + "/move";
    gfx::ModelAnim* anim = obj->m_AnimSet->getAnime(0);
    if (anim != nullptr && name == anim->m_Name) {
        return anim;
    }
    const std::string file = std::string(pose.file) + (isBack ? "_Back" : "");
    const std::string recipe = std::string(pose.recipe) + (isBack ? "R" : "");
    Order order = {};
    order.file = file.c_str();
    order.recipe = recipe.c_str();
    order.isBackRecipe = isBack;
    order.stand = "N_StopA1";
    order.name = name.c_str();
    order.scale = pose.scale / 100.0f;
    order.how = Choice::PLAY;
    order.carry = Choice::STANDS;
    order.own = own;
    return Play(obj, order);
}

gfx::ModelAnim* PlayOwn(gfx::models::DefaultObj* obj, const Pose& pose) {
    gfx::ModelAnim* anim = obj->m_AnimSet->getAnime(0);
    if (anim == nullptr || strcmp(anim->m_Name, pose.own) != 0) {
        anim = obj->m_AnimSet->hasAnime(pose.own) ? obj->m_AnimSet->play(pose.own, 0, 0) : nullptr;
    }
    if (anim != nullptr && anim->m_FrameCtrl != nullptr) {
        const f32 start = anim->m_FrameCtrl->m_StartFrame;
        anim->m_Speed = 0.0f;
        anim->setFrame(start + pose.share * (anim->m_FrameCtrl->m_EndFrame - start));
    }
    return anim;
}

pce::features::EachFrame s_Blow(pce_UpdateHammerBlow);

}  // namespace

bool pce_ShowHeroMove(wld::chr::ModelCtrl& loads, bool left) {
    Pose pose = GetFloatPose();
    if (pose.file == nullptr) {
        pose = GetFirePose(left);
    }
    wld::base::Model* model = pose.file != nullptr ? loads.m_Model.get() : nullptr;
    if (model == nullptr || model->m_CurrentObj >= model->m_Objs.size() || model->m_Objs[model->m_CurrentObj] == nullptr) {
        return false;
    }
    gfx::models::DefaultObj* own = model->m_Objs[model->m_CurrentObj]->obj;
    if (own == nullptr || strncmp(own->m_G3dFile->GetName(), "MAR", 3) != 0) {
        return false;
    }
    // The flame goes to the side, so its breath is only seen from there.
    const bool isBack = pose.recipe != nullptr && strcmp(own->m_G3dFile->GetName(), "MAR_Back") == 0;
    const u32 index = FindFile(model, std::string(pose.file) + (isBack ? "_Back" : ""));
    if (index == 0) {
        return false;
    }
    gfx::models::DefaultObj* obj = model->m_Objs[index]->obj;
    if ((pose.recipe != nullptr ? PlayRecipe(obj, pose, isBack, own->m_AnimSet->getAnime(0)) : PlayOwn(obj, pose)) == nullptr) {
        return false;
    }
    CopyPaper(obj, own);
    if (pose.recipe != nullptr) {
        HoldParasol(*obj);
    }
    pce_Look look = {};
    look.obj = static_cast<u8>(index);
    look.scale = pose.scale;
    pce_SetLook(model, look);
    // Mario's bones go on moving out of sight: hands, sounds and effects follow them.
    own->m_UpdateOptimizeMode = gfx::models::DefaultObj::UPDATE_OPTIMIZE_NONE;
    return true;
}
