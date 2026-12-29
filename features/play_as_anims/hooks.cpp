// Where the game asks for the motions of the one played in Mario's place. The files of that one are behind Mario's in the model
// (features/play_as/looks.cpp puts them there); Mario's animations go on out of sight, and each is answered with the same motion.
#include <string.h>

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "encore/play_as.h"
#include "encore/play_as_anims.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/pera_chara.h"
#include "../play_as/battle_fire.h"
#include "clips.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "show.h"
#include "wld/chr/chr.h"
#include "wld/fld/data.h"

namespace pce {
namespace play_as_anims {
namespace {

using wld::fld::data::ModelFile;
using wld::fld::data::ModelSet;

/** A model's files with the hammer's behind them. It is kept, since a model points at it as long as it lives. */
struct Record {
    ModelSet set;
    std::vector<ModelFile> files;
};
std::map<const ModelSet*, std::unique_ptr<Record>> s_Records;
std::mutex s_RecordMutex;  // a battle's models can be made on another thread

struct Pick {
    const char* front;
    const char* back;  // null: the front shows from behind too
    bool hasSides;     // the poses "..1" face left and have a twin "..2" that faces right
    u8 scale;          // in percent
};
const Pick kPicks[] = {
    {"LUG", nullptr, true, 100},
    {"PCH", "PCH_Back", false, 100},
    // Drawn as big as in his own chapters he would not fit under Mario's doors.
    {"KPA", "KPA_Back", false, 70},
};

/** Luigi's partners and in whose places they come (features/play_as/looks.cpp puts their files there). */
const char* const kFriends[][2] = {{"KURS", "GESK"}, {"BOMB", "BOMC"}, {"NOKT", "METT"}, {"CLDA", "RKG"}, {"VVA", "SKR"}};

/** The place of the render object of the file `name` in `model`, the last one if there are more; 0: none. */
u32 FindObj(const wld::base::Model* model, const char* name) {
    for (size_t i = model->m_Objs.size(); i-- > 1;) {
        const auto& unit = model->m_Objs[i];
        if (i <= 0xff && unit != nullptr && unit->obj != nullptr && strcmp(unit->obj->m_G3dFile->GetName(), name) == 0) {
            return static_cast<u32>(i);
        }
    }
    return 0;
}

/** The model shows the file `name` now. (It keeps those of whoever stood there before in this room.) */
bool IsWanted(const wld::chr::ModelCtrl& loads, const char* name) {
    const ModelSet* const set = loads.m_MotionSource;
    for (u32 i = 0; set != nullptr && i < set->m_FileCount; i++) {
        if (strcmp(set->m_Files[i].m_Name, name) == 0) {
            return true;
        }
    }
    return false;
}

/** The look of the paper that scripts and effects give Mario: grey, gold, the white back, the flip. */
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

/** Runs a pose of his own by Mario's clock: what plays once for Mario takes as long. */
void FitClock(gfx::ModelAnim* pose, const gfx::ModelAnim* own) {
    gfx::AnimFrameCtrl* ctrl = pose->m_FrameCtrl;
    const gfx::AnimFrameCtrl* ownCtrl = own->m_FrameCtrl;
    if (ctrl == nullptr || ownCtrl == nullptr) {
        return;
    }
    const bool isOwnOnce = ownCtrl->m_PlayPolicy == nn::g3d::PlayPolicy_Onetime;
    const f32 length = ownCtrl->m_EndFrame - ownCtrl->m_StartFrame;
    pose->m_IsPaused = own->m_IsPaused;
    if (ctrl->m_PlayPolicy == nn::g3d::PlayPolicy_Onetime && isOwnOnce && length > 0.0f) {
        pose->m_Speed = 0.0f;
        pose->setFrame(ctrl->m_StartFrame + (ownCtrl->m_Frame - ownCtrl->m_StartFrame) / length * (ctrl->m_EndFrame - ctrl->m_StartFrame));
    } else {
        pose->m_Speed = isOwnOnce ? 1.0f : own->m_Speed;
    }
}

/** Plays the character's own animation `pose` (without "N_"), its twin for the other side if it has one. */
gfx::ModelAnim* PlayOwn(gfx::models::DefaultObj* obj, const std::string& pose, bool turns) {
    std::string name = "N_" + pose;
    if (turns && name.back() == '1') {
        std::string twin = name;
        twin.back() = '2';
        name = obj->m_AnimSet->hasAnime(twin.c_str()) ? twin : name;
    }
    gfx::ModelAnim* anim = obj->m_AnimSet->getAnime(0);
    if (anim != nullptr && name == anim->m_Name) {
        return anim;
    }
    return obj->m_AnimSet->hasAnime(name.c_str()) ? obj->m_AnimSet->play(name.c_str(), 0, 0) : nullptr;
}

/** A friend of Luigi's in the place of the partner whose file is `ownFile`. False: he isn't there, or the partner is flat. */
bool UpdateFriend(wld::chr::ModelCtrl& loads, gfx::models::DefaultObj* own, const char* ownFile) {
    for (const auto& [host, name] : kFriends) {
        if (strncmp(ownFile, host, strlen(host)) != 0 || (ownFile[strlen(host)] != '\0' && strcmp(ownFile + strlen(host), "_Back") != 0)) {
            continue;
        }
        wld::base::Model* model = loads.m_Model.get();
        const u32 index = IsWanted(loads, name) ? FindObj(model, name) : 0;
        if (index == 0) {
            return false;
        }
        const gfx::ModelAnim* ownAnim = own->m_AnimSet->getAnime(0);
        const bool isTalking = !loads.m_AnimeNames.empty() && (loads.m_AnimeNames[0] == "会話" || loads.m_AnimeNames[0] == "話し掛ける");
        Showing showing = {};
        showing.front = name;
        showing.clip = GetClip(ownAnim->m_Name);
        showing.isBattle = pouch::g_PouchData->inBattle;
        showing.scale = 1.0f;
        showing.stand = "N_StopA1";
        showing.obj = model->m_Objs[index]->obj;
        showing.own = ownAnim;
        std::string pose = "TalkA1";
        const Shown shown = isTalking ? SHOWN_POSE : Show(showing, &pose);
        if (shown == SHOWN_NOTHING) {
            return false;
        }
        if (shown == SHOWN_POSE) {
            gfx::ModelAnim* anim = PlayOwn(showing.obj, pose, false);
            if (anim == nullptr) {
                return false;
            }
            FitClock(anim, ownAnim);
        }
        CopyPaper(showing.obj, own);
        pce_Look look = {};
        look.obj = static_cast<u8>(index);
        look.scale = 100;
        pce_SetLook(model, look);
        own->m_UpdateOptimizeMode = gfx::models::DefaultObj::UPDATE_OPTIMIZE_NONE;
        return true;
    }
    return false;
}

}  // namespace
}  // namespace play_as_anims
}  // namespace pce

const wld::fld::data::ModelSet* pce_AddHammer(const char* id, const wld::fld::data::ModelSet* set) {
    using namespace pce::play_as_anims;
    if (id == nullptr || set == nullptr || (strcmp(id, "P_MAR") != 0 && strcmp(id, "b_mario") != 0) || portPlayAs() <= 0) {
        return set;
    }
    const ModelFile* own = nullptr;
    for (u32 i = 0; i < set->m_FileCount; i++) {
        own = strcmp(set->m_Files[i].m_Name, "MAR") == 0 ? &set->m_Files[i] : own;
    }
    if (own == nullptr) {
        return set;
    }
    std::lock_guard<std::mutex> lock(s_RecordMutex);
    std::unique_ptr<Record>& record = s_Records[set];
    if (record == nullptr) {
        record.reset(new Record());
        memcpy(static_cast<void*>(&record->set), set, sizeof(ModelSet));
        record->files.assign(set->m_Files, set->m_Files + set->m_FileCount);
        ModelFile hammer = {};
        hammer.m_Directory = own->m_Directory;
        hammer.m_Name = own->m_Name;
        record->files.push_back(hammer);
        record->set.m_Files = record->files.data();
        record->set.m_FileCount = static_cast<u32>(record->files.size());
    }
    return &record->set;
}

bool pce_UpdateMotion(wld::chr::ModelCtrl& loads, bool left) {
    using namespace pce::play_as_anims;
    wld::base::Model* model = loads.m_Model.get();
    if (model == nullptr || model->m_CurrentObj >= model->m_Objs.size() || model->m_Objs[model->m_CurrentObj] == nullptr) {
        return false;
    }
    gfx::models::DefaultObj* own = model->m_Objs[model->m_CurrentObj]->obj;
    const gfx::ModelAnim* ownAnim = own != nullptr ? own->m_AnimSet->getAnime(0) : nullptr;
    const char* ownFile = own != nullptr ? own->m_G3dFile->GetName() : "";
    // Mario on foot; as a plane, a boat, a tube or a roll he has other files.
    if (ownAnim == nullptr) {
        return false;
    }
    if (strncmp(ownFile, "MAR", 3) != 0) {
        return UpdateFriend(loads, own, ownFile);
    }
    const bool isFromBehind = strcmp(ownFile, "MAR_Back") == 0;
    if (!isFromBehind && strcmp(ownFile, "MAR") != 0 && strcmp(ownFile, "MAR_Front") != 0 && strcmp(ownFile, "MAR_HammerR") != 0 &&
        strcmp(ownFile, "MAR_HammerFB") != 0) {
        return false;
    }
    for (const Pick& pick : kPicks) {
        const u32 front = IsWanted(loads, pick.front) ? FindObj(model, pick.front) : 0;
        if (front == 0) {
            continue;
        }
        if (isFromBehind && pick.back == nullptr && model->m_CurrentObj > 0 && model->m_CurrentObj <= 0xff) {
            // Luigi has no pictures from behind. Mario's have his colours meanwhile (features/wardrobe), and he is taller.
            pce_Look look = {};
            look.obj = static_cast<u8>(model->m_CurrentObj);
            look.scale = 107;
            pce_SetLook(model, look);
            own->m_UpdateOptimizeMode = gfx::models::DefaultObj::UPDATE_OPTIMIZE_NONE;
            return true;
        }
        const char* clip = GetClip(ownAnim->m_Name);
        const u32 back = pick.back != nullptr && (isFromBehind || strncmp(clip, "HammerBack", 10) == 0) ? FindObj(model, pick.back) : 0;
        const u32 index = back != 0 ? back : front;
        gfx::models::DefaultObj* obj = model->m_Objs[index]->obj;
        const u32 hammer = FindObj(model, "MAR");
        const bool turns = pick.hasSides && !left;
        const bool isTalking = back == 0 && !loads.m_AnimeNames.empty() && (loads.m_AnimeNames[0] == "会話" || loads.m_AnimeNames[0] == "話し掛ける");
        Showing showing = {};
        showing.front = pick.front;
        showing.clip = clip;
        showing.isBack = back != 0;
        showing.isSpin = strcmp(ownFile, "MAR_HammerR") == 0;
        showing.scale = pick.scale / 100.0f;
        showing.isBattle = pouch::g_PouchData->inBattle;
        showing.stand = turns ? "N_StopA2" : "N_StopA1";
        showing.obj = obj;
        showing.hammer = hammer != 0 && hammer != model->m_CurrentObj ? model->m_Objs[hammer]->obj : nullptr;
        showing.own = ownAnim;
        const bool isBowser = strcmp(pick.front, "KPA") == 0;
        if (strncmp(clip, "HammerStop", 10) == 0 && (isBowser || strcmp(pick.front, "PCH") == 0) && showing.hammer != nullptr &&
            PlayThrownParasol(showing.hammer, isBowser ? -1 : clip[10] - 'A')) {
            // (The game keeps it after the hit, out of sight.)
            if (isBowser && model->m_Visible) {
                pce::hero_moves::ShowFireball(*own);
            }
            CopyPaper(showing.hammer, own);
            pce_Look look = {};
            look.obj = static_cast<u8>(hammer);
            look.scale = 100;
            pce_SetLook(model, look);
            own->m_UpdateOptimizeMode = gfx::models::DefaultObj::UPDATE_OPTIMIZE_NONE;
            return true;
        }
        pce::hero_moves::Act act;
        if (isBowser && showing.isBattle && back == 0 && ownAnim->m_FrameCtrl != nullptr) {
            const gfx::AnimFrameCtrl& clock = *ownAnim->m_FrameCtrl;
            act = pce::hero_moves::GetBattleAct(clip, clock.m_Frame - clock.m_StartFrame, clock.m_EndFrame - clock.m_StartFrame,
                                                 showing.isSpin && !loads.m_AnimeNames.empty() ? loads.m_AnimeNames[0].c_str() : nullptr);
        }
        std::string pose = act.pose != nullptr ? act.pose : "TalkA1";
        const Shown shown = isTalking || act.pose != nullptr ? SHOWN_POSE : Show(showing, &pose);
        if (shown == SHOWN_NOTHING) {
            return false;
        }
        if (shown == SHOWN_POSE) {
            gfx::ModelAnim* anim = PlayOwn(obj, pose, turns);
            if (anim == nullptr) {
                return false;
            }
            if (act.pose == nullptr) {
                FitClock(anim, ownAnim);
            } else if (act.share >= 0.0f && anim->m_FrameCtrl != nullptr) {
                const gfx::AnimFrameCtrl& clock = *anim->m_FrameCtrl;
                anim->m_Speed = 0.0f;
                anim->setFrame(clock.m_StartFrame + act.share * (clock.m_EndFrame - clock.m_StartFrame));
            } else {
                anim->m_Speed = 1.0f;
            }
        }
        CopyPaper(obj, own);
        pce_Look look = {};
        look.obj = static_cast<u8>(index);
        look.scale = pick.scale;
        look.hop = act.hop;
        look.reserved = isBowser && showing.isBattle && back == 0 ? pce::hero_moves::GetStandBack() : 0;
        if (shown == SHOWN_WITH_HAMMER) {
            CopyPaper(showing.hammer, own);
            look.reserved = static_cast<u8>(hammer);
        }
        pce_SetLook(model, look);
        // Mario's bones go on moving out of sight: hands, sounds and effects follow them.
        own->m_UpdateOptimizeMode = gfx::models::DefaultObj::UPDATE_OPTIMIZE_NONE;
        return true;
    }
    PlayTestClip(own);
    return false;
}
