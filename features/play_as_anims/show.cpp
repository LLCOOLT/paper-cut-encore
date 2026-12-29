#include "show.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <map>

#include "clips.h"
#include "framework/kit.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "rigs.h"
#include "recipes.h"
#include "wld/base/model.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace play_as_anims {
namespace {

std::string s_TestClip;
f32 s_TestFrame = -1.0f;

/** Puts the recipe where Mario's animation is. */
void SetClock(gfx::ModelAnim* anim, const gfx::ModelAnim* own, Choice::How how, Choice::Carry carry) {
    gfx::AnimFrameCtrl* ctrl = anim->m_FrameCtrl;
    const gfx::AnimFrameCtrl* ownCtrl = own->m_FrameCtrl;
    if (ctrl == nullptr) {
        return;
    }
    anim->m_IsPaused = own->m_IsPaused;
    const f32 length = ctrl->m_EndFrame - ctrl->m_StartFrame;
    if (s_TestFrame >= 0.0f) {
        anim->m_Speed = 0.0f;
        anim->setFrame(s_TestFrame);
        return;
    }
    if (carry == Choice::STANDS && (how == Choice::END || how == Choice::BEGIN || how == Choice::MIDDLE)) {
        anim->m_Speed = 0.0f;
        // (A round's last frame would be its first again.)
        const bool isRound = ctrl->m_PlayPolicy != nn::g3d::PlayPolicy_Onetime;
        anim->setFrame(how == Choice::BEGIN    ? ctrl->m_StartFrame
                       : how == Choice::MIDDLE ? ctrl->m_StartFrame + 0.5f * length
                                               : ctrl->m_EndFrame - (isRound ? 0.01f : 0.0f));
        return;
    }
    if (ownCtrl == nullptr) {
        return;
    }
    const f32 frame = ownCtrl->m_Frame - ownCtrl->m_StartFrame, ownLength = ownCtrl->m_EndFrame - ownCtrl->m_StartFrame;
    const bool isOnce = ctrl->m_PlayPolicy == nn::g3d::PlayPolicy_Onetime;
    const bool isOwnOnce = ownCtrl->m_PlayPolicy == nn::g3d::PlayPolicy_Onetime;
    if (!s_TestClip.empty()) {
        anim->m_Speed = 1.0f;
    } else if (carry != Choice::STANDS) {
        anim->m_Speed = 0.0f;  // it is as long as Mario's
        anim->setFrame(frame);
    } else if (how == Choice::BACK && ownLength > 0.0f) {
        anim->m_Speed = 0.0f;
        anim->setFrame((1.0f - frame / ownLength) * length);
    } else if (isOnce && ownLength > 0.0f && (how == Choice::FIT || (isOwnOnce && length > ownLength))) {
        // Mario is ready sooner: so is he.
        anim->m_Speed = 0.0f;
        anim->setFrame(frame / ownLength * length);
    } else if (isOnce && isOwnOnce) {
        anim->m_Speed = 0.0f;
        anim->setFrame(fminf(frame, length));
    } else {
        anim->m_Speed = isOwnOnce ? 1.0f : own->m_Speed;
    }
}

}  // namespace

Shown Show(const Showing& showing, std::string* pose) {
    const std::string clip = !s_TestClip.empty() ? s_TestClip : (showing.isSpin ? SPIN : "") + std::string(showing.clip);
    Choice choice;
    if (!Choose(showing.front, showing.isBack, showing.isBattle, clip.c_str(), &choice)) {
        return SHOWN_NOTHING;
    }
    if (choice.own != nullptr) {
        *pose = choice.own;
        return SHOWN_POSE;
    }
    const std::string file = std::string(showing.front) + (showing.isBack ? "_Back" : "");
    // Which recipe it is is in the name; so the same one goes on when Mario turns to another animation that it is for.
    std::string name = std::string("R_") + choice.recipe + (strcmp(showing.stand, "N_StopA2") == 0 ? "/2" : "/1");
    name += showing.isSpin ? "/" + std::string(SPIN) : choice.carry != Choice::STANDS ? "/" + clip : "";
    Order order = {};
    order.file = file.c_str();
    order.recipe = choice.recipe;
    order.isBackRecipe = showing.isBack && GetPack(strcmp(showing.front, "PCH") == 0 ? "peach_r" : "bowser_r").find(choice.recipe) != nullptr;
    order.stand = showing.stand;
    order.name = name.c_str();
    order.scale = showing.scale;
    order.drop = showing.isSpin ? SPIN_HEIGHT / showing.scale : 0.0f;
    order.how = choice.how;
    order.carry = choice.carry;
    order.own = showing.own;
    gfx::ModelAnim* anim = showing.obj->m_AnimSet->getAnime(0);
    const bool isNew = anim == nullptr || name != anim->m_Name;
    if (isNew) {
        anim = Play(showing.obj, order);
        if (anim == nullptr) {
            return SHOWN_NOTHING;
        }
    }
    SetClock(anim, showing.own, choice.how, choice.carry);
    if (showing.hammer == nullptr) {
        return SHOWN_RECIPE;
    }
    gfx::ModelAnim* held = showing.hammer->m_AnimSet->getAnime(0);
    const std::string heldName = "H" + name;
    if (isNew || held == nullptr || heldName != held->m_Name) {
        // (When the recipe has no hammer, the model plays something of its own, and this asks again at the next change only.)
        if (!isNew && held != nullptr) {
            return SHOWN_RECIPE;
        }
        if (!PlayHammer(showing.hammer, showing.obj, order, heldName.c_str())) {
            showing.hammer->m_AnimSet->play("N_StopA1", 0, 0);
            return SHOWN_RECIPE;
        }
        held = showing.hammer->m_AnimSet->getAnime(0);
    }
    if (held->m_FrameCtrl != nullptr && anim->m_FrameCtrl != nullptr) {
        held->m_Speed = anim->m_Speed;
        held->m_IsPaused = anim->m_IsPaused;
        held->m_FrameCtrl->m_Frame = anim->m_FrameCtrl->m_Frame;
    }
    return SHOWN_WITH_HAMMER;
}

void SetTestClip(const char* clip, f32 frame) {
    // "FormPlane", "FormShip" and "FormRoll": he folds himself wherever he stands; with a frame: the boat and the roll open again.
    if (clip != nullptr && strncmp(clip, "Form", 4) == 0) {
        using namespace wld::fld::player;
        Player* player = features::GetPlayer();
        const bool isEnd = frame >= 0.0f;
        if (player != nullptr && strcmp(clip, "FormPlane") == 0) {
            player->toPlaneMode(90.0f);
        } else if (player != nullptr) {
            const bool isShip = strcmp(clip, "FormShip") == 0;
            player->m_StateManager->change(isShip ? (isEnd ? STATE_SHIP_MODE_END : STATE_SHIP_MODE_START)
                                                  : (isEnd ? STATE_ROLL_MODE_END : STATE_ROLL_MODE_START));
        }
        return;
    }
    s_TestClip = clip != nullptr ? clip : "";
    s_TestFrame = clip != nullptr ? frame : -1.0f;
}

void PlayTestClip(gfx::models::DefaultObj* mario) {
    const std::string name = "N_" + s_TestClip;
    if (s_TestClip.empty() || !mario->m_AnimSet->hasAnime(name.c_str())) {
        return;
    }
    gfx::ModelAnim* anim = mario->m_AnimSet->getAnime(0);
    if (anim == nullptr || name != anim->m_Name) {
        anim = mario->m_AnimSet->play(name.c_str(), 0, 0);
    }
    if (anim != nullptr && s_TestFrame >= 0.0f) {
        anim->m_Speed = 0.0f;
        anim->setFrame(s_TestFrame);
    }
}

s32 CheckAll(wld::base::Model* model, const char* front, bool isBattle) {
    // Every animation of Mario's files that this model has, front and back.
    s32 missing = 0, own = 0, recipes = 0;
    std::map<std::string, gfx::models::DefaultObj*> objs;
    for (const auto& unit : model->m_Objs) {
        if (unit != nullptr && unit->obj != nullptr) {
            objs.emplace(unit->obj->m_G3dFile->GetName(), unit->obj);
        }
    }
    for (const char* file : {"MAR", "MAR_Front", "MAR_Back", "MAR_HammerR", "MAR_HammerFB"}) {
        const auto from = objs.find(file);
        if (from == objs.end()) {
            fprintf(stderr, "[recipes] %s: not in this model\n", file);
            continue;
        }
        for (const gfx::AnimTableEntry& entry : from->second->m_AnimSet->m_Table->m_AnimEntries) {
            const std::string name = (strcmp(file, "MAR_HammerR") == 0 ? SPIN : "") + std::string(GetClip(entry.m_Name.c_str()));
            const char* clip = name.c_str();
            const std::string back = std::string(front) + "_Back";
            const bool isBack = objs.count(back) != 0 && (strcmp(file, "MAR_Back") == 0 || strncmp(clip, "HammerBack", 10) == 0);
            Choice choice;
            const bool isFound = Choose(front, isBack, isBattle, clip, &choice);
            const auto to = objs.find(isBack ? back : front);
            const char* result = "NOTHING";
            if (isFound && choice.own != nullptr) {
                const bool has = to != objs.end() && to->second->m_AnimSet->hasAnime((std::string("N_") + choice.own).c_str());
                result = has ? choice.own : "NO SUCH POSE";
                own += has;
                missing += !has;
            } else if (isFound) {
                result = choice.recipe;
                recipes++;
            } else {
                missing++;
            }
            fprintf(stderr, "[recipes] %s %s %s -> %s%s\n", front, file, clip, choice.own != nullptr ? "own " : "", result);
        }
    }
    fprintf(stderr, "[recipes] %s: %d recipes, %d of his own, %d without\n", front, recipes, own, missing);
    fflush(stderr);
    return missing;
}

}  // namespace play_as_anims
}  // namespace pce
