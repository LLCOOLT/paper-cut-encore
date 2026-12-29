#include "hammer.h"

#include <stdio.h>
#include <string.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "encore/play_as.h"
#include "encore/play_as_anims.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "play_as_anims/clips.h"
#include "pouch/pouch.h"
#include "wld/base/model.h"
#include "wld/chr/chr.h"
#include "wld/fld/data.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace brothers {
namespace {

using wld::fld::data::ModelFile;
using wld::fld::data::ModelSet;

const char LUIGI[] = "LUG", HAMMER[] = "MAR";  // the files; the hammer is a part of Mario's

/** The figure's files with the hammer's behind them. They are kept: a model points at them as long as it lives. */
struct Record {
    ModelSet set;
    std::vector<ModelFile> files;
};

const ModelSet* AddHammer(const ModelSet* set) {
    static std::map<const ModelSet*, std::unique_ptr<Record>>& s_Records = *new std::map<const ModelSet*, std::unique_ptr<Record>>;
    for (u32 i = 0; i < set->m_FileCount; i++) {
        if (strcmp(set->m_Files[i].m_Name, HAMMER) == 0) {
            return set;
        }
    }
    std::unique_ptr<Record>& record = s_Records[set];
    if (record == nullptr) {
        record.reset(new Record());
        memcpy(static_cast<void*>(&record->set), set, sizeof(ModelSet));
        record->files.assign(set->m_Files, set->m_Files + set->m_FileCount);
        ModelFile hammer = {};
        hammer.m_Directory = "character/pera";
        hammer.m_Name = HAMMER;
        record->files.push_back(hammer);
        record->set.m_Files = record->files.data();
        record->set.m_FileCount = static_cast<u32>(record->files.size());
    }
    return &record->set;
}

int FindObj(const wld::base::Model* model, const char* name) {
    for (size_t i = 0; i < model->m_Objs.size() && i <= 0xff; i++) {
        if (model->m_Objs[i] != nullptr && strcmp(model->m_Objs[i]->obj->m_G3dFile->GetName(), name) == 0) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

/** Puts the clip where the swing is: it takes SWING_FRAMES, whatever its own length. */
void SetFrame(gfx::ModelAnim* anim, int frame) {
    if (anim != nullptr && anim->m_FrameCtrl != nullptr) {
        const gfx::AnimFrameCtrl& ctrl = *anim->m_FrameCtrl;
        anim->m_Speed = 0.0f;
        anim->setFrame(ctrl.m_StartFrame + (ctrl.m_EndFrame - ctrl.m_StartFrame) * static_cast<f32>(frame) / SWING_FRAMES);
    }
}

}  // namespace

bool ShowSwing(wld::fld::npc::Npc* figure, int frame) {
    wld::chr::ModelCtrl& loads = figure->m_ModelLoads;
    wld::base::Model* const model = loads.m_Model.get();
    if (model == nullptr || loads.m_MotionSource == nullptr) {
        return false;
    }
    const ModelSet* const set = AddHammer(loads.m_MotionSource);
    if (set != loads.m_MotionSource) {
        pce_ChangeFiles(loads, set, figure->m_Name);
    }
    const int own = FindObj(model, LUIGI), held = FindObj(model, HAMMER);
    if (own < 0 || own != static_cast<int>(model->m_CurrentObj)) {
        return false;
    }
    gfx::models::DefaultObj* const obj = model->m_Objs[own]->obj;
    // The swing with the hammer that he has: Mario's, as in battle.
    const s32 level = pouch::g_PouchData->hammerLv;
    play_as_anims::Order order = {};
    order.file = LUIGI;
    order.recipe = level >= 3 ? "M_H_7" : level == 2 ? "M_H_4" : "M_H_1";
    order.stand = "N_StopA2";
    order.name = level >= 3 ? "R_Swing3" : level == 2 ? "R_Swing2" : "R_Swing1";
    order.scale = 1.0f;
    order.how = play_as_anims::Choice::PLAY;
    order.carry = play_as_anims::Choice::STANDS;
    gfx::ModelAnim* anim = obj->m_AnimSet->getAnime(0);
    pce_Look look = {};
    if (anim == nullptr || strcmp(anim->m_Name, order.name) != 0) {
        anim = play_as_anims::Play(obj, order);
        if (anim == nullptr) {
            return false;
        }
        const bool hasHammer = held > 0 && play_as_anims::PlayHammer(model->m_Objs[held]->obj, obj, order, (std::string("H") + order.name).c_str());
        look.reserved = static_cast<u8>(hasHammer ? held : 0);
        pce_SetLook(model, look);
        fprintf(stderr, "[brothers] Luigi swings %s%s\n", order.recipe, hasHammer ? "" : ", without a hammer to be seen");
    }
    SetFrame(anim, frame);
    look = pce_GetLook(model);
    if (look.reserved != 0) {
        gfx::models::DefaultObj* const hammer = model->m_Objs[look.reserved]->obj;
        SetFrame(hammer->m_AnimSet->getAnime(0), frame);
        hammer->m_CastShadow = obj->m_CastShadow;
        hammer->m_CastOmniShadow = obj->m_CastOmniShadow;
        hammer->m_CastStencilShadow = obj->m_CastStencilShadow;
    }
    return true;
}

void EndSwing(wld::fld::npc::Npc* figure) {
    if (wld::base::Model* const model = figure->m_ModelLoads.m_Model.get()) {
        pce_SetLook(model, pce_Look());
    }
}

}  // namespace brothers
}  // namespace pce
