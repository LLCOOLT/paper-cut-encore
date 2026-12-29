// Princess Peach's ponytail wherever she appears: in her parts of the story, in talks, scenes and battles, and while she
// is played. The switch is on Paper Cut's Wardrobe page (port/peach_hair.h).
//
// The game has a set of animations with it ("N_Hair2_..", after her shower in the X-Naut Fortress): standing, walking,
// running, stopping, talking and falling asleep. While she walks about she gets that set. All her other animations show the
// same model, with the parts of the ponytail hidden: there these are shown instead of her long hair.
#include <string.h>

#include <mutex>
#include <string>
#include <unordered_map>

#include "peach_hair.h"

#include "framework/kit.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "port/peach_hair.h"
#include "pouch/pouch.h"
#include "wld/chr/chr.h"
#include "wld/fld/data.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace peach_hair {
namespace {

const char PONYTAIL[] = "ポニーテール";

/** Changes the set as chr::SetAnimeState does. */
void SetMotion(wld::chr::Chr* chr, const char* name) {
    chr->m_ModelLoads.m_MotionName = name;
    chr->m_ModelLoads.reload();
}

// Her usual set comes back as soon as a scene or a talk begins, since the other one lacks the rest: from then on Dress
// keeps the ponytail.
void Update() {
    static const wld::chr::Chr* s_Changed = nullptr;
    static std::string s_Usual;
    wld::chr::Chr* chr = features::IsInGame() ? features::GetPlayer() : nullptr;
    const wld::fld::data::ModelSet* set = chr != nullptr ? chr->m_ModelLoads.m_MotionSource : nullptr;
    if (set == nullptr || set->m_MotionCount == 0 || pouch::g_PouchData->side != pouch::SIDE_PEACH) {
        s_Changed = nullptr;
        return;
    }
    const bool isWanted = portPeachPonytailOn() != 0 && features::IsFieldFree();
    const std::string& now = chr->m_ModelLoads.m_MotionName;
    // Only the usual set, the first, gives way: invisible or disguised she stays as the story has her.
    if (isWanted && (now.empty() || now == set->m_Motions[0].name)) {
        s_Usual = now;
        s_Changed = chr;
        SetMotion(chr, PONYTAIL);
    } else if (!isWanted && s_Changed == chr) {
        // Not if the story has changed it since, or after her shower, when it isn't ours.
        if (now == PONYTAIL) {
            SetMotion(chr, s_Usual.c_str());
        }
        s_Changed = nullptr;
    }
}
features::EachFrame s_Update(Update);

/** Bones that show or hide a part of her, as the usual animations and those with the ponytail have them. */
struct Part {
    const char* bone;
    bool isUsual, isPonytail;
};
const Part kFront[] = {{"Ponytail_Front", false, true}, {"Hair_C", false, true}, {"Hair_D", true, false}, {}};
const Part kBack[] = {{"Ponytail_Back", false, true}, {"Hair_Back_B", true, false}, {"Hair_Back_D", true, false},
                      {"Face_Back", false, true},     {"Ear_Back", false, true},    {"EarringL_Back", false, true}, {}};

/** Her models whose hair is ours at the moment, with the counter of the last frame they were seen in. */
std::unordered_map<const void*, u32> s_Dressed;
std::mutex s_Mutex;  // models are got ready on several threads

}  // namespace

void Dress(::gfx::models::DefaultObj& model) {
    nn::g3d::ModelObj& object = model.m_G3dModel;
    const char* name = object.GetResource()->GetName();
    const Part* parts = strcmp(name, "PCH") == 0 ? kFront : strcmp(name, "PCH_Back") == 0 ? kBack : nullptr;
    if (parts == nullptr) {
        return;
    }
    const bool isWanted = portPeachPonytailOn() != 0;
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto found = s_Dressed.find(&model);
    // Another model may have been made in the same place since.
    const bool isDressed = found != s_Dressed.end() && sys::g_Counter - found->second <= 600;
    if (!isWanted && !isDressed) {
        return;
    }
    const gfx::anim::Anim* anim =
        model.m_AnimSet != nullptr && !model.m_AnimSet->m_Anims.empty() ? model.m_AnimSet->m_Anims[0].get() : nullptr;
    const nn::g3d::ResSkeleton* skeleton = object.GetResource()->GetSkeleton();
    const s32 hair = skeleton->FindBoneIndex(parts == kFront ? "Hair_A" : "Hair_Back_A");
    // The story's own ponytail, and Peach when nobody sees her, stay as they are.
    if (anim == nullptr || strstr(anim->m_Name, "Hair2") != nullptr || hair < 0 || !object.IsBoneVisible(hair)) {
        s_Dressed.erase(&model);
        return;
    }
    for (const Part* part = parts; part->bone != nullptr; part++) {
        const s32 bone = skeleton->FindBoneIndex(part->bone);
        if (bone >= 0) {
            object.SetBoneVisibility(bone, isWanted ? part->isPonytail : part->isUsual);
        }
    }
    // Seen from the front it lies on her shoulder, as in the game's own animations with it.
    const s32 tail = skeleton->FindBoneIndex("B_Ponytail_Front");
    if (tail >= 0) {
        const auto& rest = skeleton->GetBone(tail)->GetTranslate();
        object.GetSkeleton()->GetLocalMtxArray()[tail].mtx._m.val[3] =
            float32x4_t{rest.x, isWanted ? 1.54f : rest.y, isWanted ? -0.03f : rest.z, 0.0f};
    }
    if (isWanted) {
        s_Dressed[&model] = sys::g_Counter;
    } else {
        s_Dressed.erase(&model);
    }
}

}  // namespace peach_hair
}  // namespace pce
