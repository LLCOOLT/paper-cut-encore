// Another character in the place of Mario ("Play as") or of a partner ("Luigi's partners").
//
// Mario's own model stays and goes on playing his animations, out of sight. Everything that waits for them, that is tied to
// his hands or that starts a sound by them works as ever. The character shown instead comes along as further render objects
// of the same model: its files are put behind Mario's as the model is loaded (pce_AddLooks), and in every frame
// (pce_UpdateLook) it takes the pose that fits Mario's, from the tables below. Where it has none that would do, such as for
// a paper plane or the thrown hammer, Mario's own picture shows.
//
// In the paper mode the game draws the character's front and back into a texture. Which files those are is part of the
// record (m_SlitPart), so there the character needs no more than its files marked in the place of Mario's.
//
// Whoever is played is met in the story as well: there he is shown as Mario, who plays his part, and Mario as he.
//
// A pick counts from the next time the model is made: the next room or the next battle.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "encore/features.h"
#include "encore/hero_looks.h"
#include "encore/play_as.h"
#include "framework/ready.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/pera_chara.h"
#include "nn/g3d/g3d_AnimObj.h"
#include "paper_cut/linked_members.h"
#include "port/gold_look.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "wld/chr/chr.h"
#include "wld/fld/data.h"

namespace pce {
namespace play_as {
namespace {

using wld::fld::data::ModelFile;
using wld::fld::data::ModelSet;

/** The pose for the animations whose names begin with `from` (both without "N_"). A null pose: the own model shows. */
struct Pose {
    const char* from;
    const char* to;
};

/** A character that can stand in: its files, and its poses. The first row that fits counts; the last fits always. */
struct Cast {
    const char* front;
    const char* back;  // null: the front shows from behind too
    const Pose* frontPoses;
    const Pose* backPoses;
    bool hasSides;  // the poses "..1" face left and have a twin "..2" that faces right
    bool hops;      // it has no steps of its own, and hops along
    int scale;      // in percent
};

// Luigi has no animation for the hammer, the rods and the belt.
const Pose kLuigi[] = {
    {"HammerStop", nullptr}, {"HammerShake", nullptr}, {"Title", "Title_StopA1"}, {"Ending", "Ending_StopA1"},
    {"WaitA", "WaitA1"},     {"Stop", "StopA1"},       {"Walk", "WalkA1"},        {"Push", "WalkA1"},
    {"Run", "RunA1"},        {"JumpA2", "JumpB1"},     {"JumpB", "JumpB1"},       {"KururinA2", "JumpB1"},
    {"Trampling", "JumpB1"}, {"Jump", "JumpA1"},       {"Kururin", "JumpA1"},     {"Rod", "JumpA1"},
    {"Damage", "DamageA1"},  {"Down", "DamageA1"},     {"Dead", "DamageA1"},      {"Crash", "DamageA1"},
    {"Bound", "DamageA1"},   {"Confusion", "DamageA1"}, {"Item", "TakeA1"},       {"Geton", "Sit_WaitA1"},
    {"Getup", "SurpriseA1"}, {"Get", "TakeA1"},        {"ReceiveMail", "Letter_ReadA1"}, {"Receive", "TakeA1"},
    {"StoneGet", "TakeA1"},  {"OpenBox", "TakeA1"},    {"OpenKey", "TakeA1"},     {"RaiseHand", "TakeA1"},
    {"Throw", "TakeA1"},     {"Appeal", "TakeA1"},     {"SACPose", "TakeA1"},     {"ThumbsUp", "TakeA1"},
    {"Letter", "Letter_ReadA1"}, {"Nod", "NodA1"},     {"Surprise", "SurpriseA1"}, {"OpenMouth", "SurpriseA1"},
    {"LookUp", "SurpriseB1"}, {"Panic", "ScaredA1"},   {"Shake", "ScaredA1"},     {"Stagger", "ScaredB1"},
    {"Sit", "Sit_WaitA1"},   {"Photo", "PhotoA1"},     {"Call", "TalkA1"},        {"Explain", "TalkA1"},
    {"PointTo", "TalkA1"},   {"Greet", "TalkA1"},      {"Hammer", "TakeA1"},      {"SP_Hammer", "TakeA1"},
    {"ULT_Hammer", "TakeA1"}, {"", "WaitA1"},
};

const Pose kPeach[] = {
    {"HammerStop", nullptr}, {"HammerShake", nullptr}, {"Title", "Title_StopA1"}, {"Ending", "Ending_StopA1"},
    {"WaitD", "WaitF1"},     {"Wait", "WaitA1"},       {"Stop", "StopA1"},        {"WalkB", "WalkH1"},
    {"Walk", "WalkA1"},      {"Push", "WalkA1"},       {"RunB", "RunF1"},         {"Run", "RunA1"},
    {"Jump", "RunI1"},       {"Kururin", "RunI1"},     {"Trampling", "RunI1"},    {"Rod", "RunI1"},
    {"Damage", "DamageA1"},  {"Bound", "DamageA1"},    {"Down", "DeadA1"},        {"Dead", "DeadA1"},
    {"Crash", "DeadA1"},     {"Confusion", "PanicA1"}, {"Panic", "PanicA1"},      {"Shake", "PanicA1"},
    {"Stagger", "PanicA1"},  {"ItemA2", "ItemA2"},     {"Item", "ItemA1"},        {"Geton", "Sit_WaitA1"},
    {"Getup", "SurpriseA1"}, {"Get", "TakeA1"},        {"ReceiveMail", "WaitH1"}, {"Receive", "TakeA1"},
    {"StoneGet", "TakeA1"},  {"OpenBox", "TakeA1"},    {"OpenKey", "TakeA1"},     {"RaiseHand", "HappyA1"},
    {"Throw", "WaitH1"},     {"Letter", "WaitH1"},     {"Surprise", "SurpriseA1"}, {"LookUp", "SurpriseA1"},
    {"OpenMouth", "SurpriseA1"}, {"Sit", "Sit_WaitA1"}, {"Sleep", "SleepA1"},     {"Guard", "ReadyA1"},
    {"Fight", "ReadyA1"},    {"Gaze", "ReadyA1"},      {"Refuse", "AngryA1"},     {"Think", "DoubtA1"},
    {"Why", "DoubtA1"},      {"Appeal", "HappyA1"},    {"ThumbsUp", "HappyA1"},   {"SACPose", "HappyA1"},
    {"Call", "TalkA1"},      {"Explain", "TalkA1"},    {"Greet", "TalkA1"},       {"Nod", "TalkA1"},
    {"PointTo", "TalkA1"},   {"Tired", "WaitD1"},      {"Wind", "WaitD1"},        {"Yawn", "StretchA1"},
    {"Photo", "WaitG1"},     {"Hammer", "AttackA1"},   {"SP_Hammer", "AttackA1"}, {"ULT_Hammer", "AttackA1"},
    {"", "WaitA1"},
};
const Pose kPeachBack[] = {
    {"Walk", "WalkA1"}, {"Run", "RunA1"}, {"Stop", "StopA1"},   {"Sleep", "SleepA1"},
    {"Push", "PushA1"}, {"Jump", "RunA1"}, {"Stagger", "PanicA1"}, {"", "WaitA1"},
};

// Bowser breathes fire where Mario swings the hammer.
const Pose kBowser[] = {
    {"HammerStop", nullptr}, {"HammerShake", nullptr}, {"WaitD", "WaitD1"},       {"Wait", "WaitA1"},
    {"Stop", "StopA1"},      {"Title", "StopA1"},      {"Ending", "StopA1"},      {"Walk", "WalkA1"},
    {"Push", "WalkA1"},      {"Run", "RunA1"},         {"JumpA2", "JumpA2"},      {"JumpB", "JumpA2"},
    {"Jump", "JumpA1"},      {"Rod", "JumpA1"},        {"KururinA1", "AttackB2"}, {"KururinA2", "AttackB3"},
    {"Kururin", "AttackB4"}, {"Trampling", "AttackB3"}, {"Damage", "DamageA1"},   {"Bound", "DamageA1"},
    {"Down", "DamageB1"},    {"Crash", "DamageB1"},    {"Dead", "DamageC1"},      {"Confusion", "ConfuseB1"},
    {"ItemA2", "ItemA2"},    {"Item", "ItemA1"},       {"Geton", "WaitH1"},       {"Getup", "SurpriseA1"},
    {"Get", "ItemA1"},       {"Receive", "ItemA1"},    {"StoneGet", "ItemA1"},    {"OpenBox", "ItemA1"},
    {"OpenKey", "ItemA1"},   {"RaiseHand", "SmileA1"}, {"Throw", "WaitF1"},       {"Sleep", "SleepA1"},
    {"Tired", "TiredA1"},    {"Wind", "TiredA1"},      {"SurpriseC", "SurpriseC1"}, {"Surprise", "SurpriseA1"},
    {"LookUp", "SurpriseB1"}, {"OpenMouth", "SurpriseB1"}, {"Panic", "DamageF1"}, {"Shake", "DamageF1"},
    {"Stagger", "DamageF1"}, {"Guard", "FightingA2"},  {"Fight", "FightingA2"},   {"Gaze", "FightingA2"},
    {"Refuse", "WaitD1"},    {"Think", "WaitG1"},      {"Why", "WaitG1"},         {"Appeal", "SmileA1"},
    {"ThumbsUp", "SmileA1"}, {"SACPose", "SmileA1"},   {"PointTo", "PointingA1"}, {"Call", "TalkA1"},
    {"Explain", "TalkA1"},   {"Greet", "TalkA1"},      {"Nod", "TalkA1"},         {"Sit", "WaitH1"},
    {"Hammer", "AttackA2"},  {"SP_Hammer", "AttackA2"}, {"ULT_Hammer", "AttackA2"}, {"", "WaitA1"},
};
const Pose kBowserBack[] = {
    {"Walk", "WalkA1"},   {"Run", "RunA1"},     {"Stop", "StopA1"},      {"JumpA2", "JumpA2"},
    {"Jump", "JumpA1"},   {"Sleep", "SleepA1"}, {"Stagger", "TiredA1"}, {"", "WaitA1"},
};

// The partners of Luigi stand, talk and show what they feel; nothing else is drawn of them.
#define PARTNER_POSES(GLAD, CROSS, WORRIED)                                                                                  \
    {"Damage", "DamageA1"}, {"Dead", "DamageA1"}, {"Crash", "DamageA1"}, {"Bound", "DamageA1"}, {"Fall", "DamageA1"},        \
        {"Down", "DamageA1"}, {"Overturn", "DamageA1"}, {"Talk", "TalkA1"}, {"Stop", "StopA1"}, {"Title", "StopA1"},         \
        {"Appeal", GLAD}, {"Joy", GLAD}, {"Fun", GLAD}, {"Happy", GLAD}, {"Kiss", GLAD}, {"Anger", CROSS},                   \
        {"Fighting", CROSS}, {"Command", CROSS}, {"Anxiety", WORRIED}, {"Trouble", WORRIED}, {"Sorrow", WORRIED},            \
        {"Surprise", WORRIED}, {"Panic", WORRIED}, {"Tired", WORRIED}, {                                                     \
        "", "WaitA1"                                                                                                         \
    }
const Pose kBlooey[] = {PARTNER_POSES("HappyA1", "AngryA1", "AngryA1")};
const Pose kJerry[] = {PARTNER_POSES("DetermineA1", "DetermineA1", "FearA1")};
const Pose kTorque[] = {PARTNER_POSES("StubbornA1", "AngryA1", "StubbornA1")};
const Pose kHayzee[] = {PARTNER_POSES("HappyA1", "SmileA1", "SmileA1")};
const Pose kScreamy[] = {PARTNER_POSES("MustA1", "MustA1", "ThinkA1")};
#undef PARTNER_POSES

// Mario in the parts of the three, in the order in which the first row that fits counts.
const Pose kMario[] = {
    {"Invisible", nullptr},       {"Title", "TitleA1"},         {"Ending", "Ending_StopA1"}, {"Letter_Walk", "WalkA1"},
    {"Letter_Run", "RunA1"},      {"Letter_Talk", "ExplainA1"}, {"Letter_Wait", "WaitA1"},   {"Letter_Stop", "StopA1"},
    {"Letter_Pass", "GetA1"},     {"Letter", "LetterA2"},       {"Sit_Sleep", "SleepA1"},    {"Sit", "SitB1"},
    {"Fall_Talk", "ExplainA1"},   {"Fall_Wakeup", "GetupA1"},   {"Fall", "DownA1"},          {"Wait", "WaitA1"},
    {"Stop", "StopA1"},           {"Walk", "WalkA1"},           {"Run", "RunA1"},            {"Talk", "ExplainA1"},
    {"JumpA2", "JumpA2"},         {"JumpB2", "JumpA2"},         {"JumpB3", "JumpA2"},        {"Jump", "JumpA1"},
    {"AttackA", "PointToA1"},     {"AttackB1", "JumpA1"},       {"AttackB", "JumpA2"},       {"Attack", "FightA1"},
    {"Damage", "DamageA1"},       {"Dead", "DeadA1"},           {"Sleep", "SleepA1"},        {"Surprise", "SurpriseA1"},
    {"Change", "SurpriseA1"},     {"SmallA", "SurpriseA1"},     {"BigA", "SurpriseA1"},      {"Heatup", "SurpriseA1"},
    {"Angry", "RefuseA1"},        {"Stress", "RefuseA1"},       {"Doubt", "WhyA1"},          {"Warry", "ThinkA1"},
    {"Drink", "ItemA1"},          {"ItemA2", "ItemA2"},         {"Item", "ItemA1"},          {"Take", "GetA1"},
    {"Happy", "ThumbsUpA1"},      {"Smile", "ThumbsUpA1"},      {"Panic", "PanicA1"},        {"Scared", "PanicA1"},
    {"Ready", "FightA1"},         {"Fighting", "FightA1"},      {"Stretch", "YawnA1"},       {"Command", "PointToA1"},
    {"Pointing", "PointToA1"},    {"Confuse", "ConfusionA1"},   {"Regrettable", "StaggerA1"}, {"Tired", "TiredA1"},
    {"Nod", "NodA1"},             {"Photo", "PhotoA1"},         {"", "StopA1"},
};
const Pose kMarioBack[] = {
    {"Invisible", nullptr}, {"Walk", "WalkA1"},   {"Run", "RunA1"},     {"Stop", "StopA1"},    {"Sleep", "SleepA1"},
    {"Push", "PushA1"},     {"JumpA2", "JumpA2"}, {"Jump", "JumpA1"},   {"Panic", "PanicB1"},  {"Stretch", "YawnA1"},
    {"Make", "OpenBoxA1"},  {"", "WaitA1"},
};
const Cast kDouble = {"MAR", "MAR_Back", kMario, kMarioBack, false, false, 100};
// Mario's back is Luigi's while Luigi is played (play_as_anims/hooks.cpp), and the story's Luigi never turns his.
const Cast kLuigisDouble = {"MAR", nullptr, kMario, nullptr, false, false, 100};

const Cast kPicks[] = {
    {"LUG", nullptr, kLuigi, nullptr, true, false, 100},
    {"PCH", "PCH_Back", kPeach, kPeachBack, false, false, 100},
    // Drawn as big as in his own chapters he would not fit under Mario's doors.
    {"KPA", "KPA_Back", kBowser, kBowserBack, false, false, 70},
};

/** The partner whose file is `host`, and Luigi's partner who may take the place (features/paper_cut/linked_members.h). */
struct Partner {
    const char* host;
    s32 place;
    s32 number;
    Cast cast;
};
const Partner kPartners[] = {
    {"KURS", pouch::PARTY_CHRISTINE, 1, {"GESK", nullptr, kBlooey, nullptr, false, true, 100}},
    {"BOMB", pouch::PARTY_BARREL, 2, {"BOMC", nullptr, kJerry, nullptr, false, true, 100}},
    {"NOKT", pouch::PARTY_NOKOTARO, 3, {"METT", nullptr, kTorque, nullptr, false, true, 100}},
    {"CLDA", pouch::PARTY_CLOUD, 4, {"RKG", nullptr, kHayzee, nullptr, false, true, 100}},
    {"VVA", pouch::PARTY_VIVIAN, 5, {"SKR", nullptr, kScreamy, nullptr, false, true, 100}},
};

/** The models that are Mario's or a partner's: the field's, then the battle's. */
const char* const kModels[] = {
    "P_MAR",   "チビヨッシー", "クリスチーヌ", "ノコタロウ", "クラウダ", "ビビアン", "バレル",
    "b_mario", "c_pkr",        "c_koura",      "c_clauda",   "c_vivian", "c_bomt_n",
};

/** A model's record with the files of the one shown instead. It is kept, since a model points at it as long as it lives. */
struct Record {
    ModelSet set;
    std::vector<ModelFile> files;
    s32 ownCount;  // the files before are the model's own
    const Cast* cast;
};
std::map<std::pair<const ModelSet*, const Cast*>, std::unique_ptr<Record>> s_Records;
std::map<const ModelSet*, const Record*> s_BySet;
std::mutex s_Mutex;  // a battle's models can be made on another thread

bool StartsWith(const char* text, const char* start) {
    return strncmp(text, start, strlen(start)) == 0;
}

/** Who is in the place of the one in the story whose files these are: Mario for the one who is played, and the other way round. */
const Cast* FindDouble(const ModelSet* set) {
    const s32 who = portPlayAs();  // (Mario while the brothers play)
    if (who <= 0 || who > static_cast<s32>(sizeof(kPicks) / sizeof(kPicks[0])) || set->m_FileCount == 0) {
        return nullptr;
    }
    const char* const first = set->m_Files[0].m_Name;
    if (strcmp(first, kPicks[who - 1].front) == 0) {
        return who == PORT_PLAY_AS_LUIGI ? &kLuigisDouble : &kDouble;
    }
    return strcmp(first, "MARD") == 0 || (strcmp(first, "MAR") == 0 && set->m_FileCount == 1) ? &kPicks[who - 1] : nullptr;
}

const Cast* FindCast(const ModelSet* set) {
    for (u32 i = 0; i < set->m_FileCount; i++) {
        const char* name = set->m_Files[i].m_Name;
        if (strcmp(name, "MAR") == 0) {
            const s32 who = portPlayAs();  // (Mario while the brothers play)
            return who > 0 && who <= static_cast<s32>(sizeof(kPicks) / sizeof(kPicks[0])) ? &kPicks[who - 1] : nullptr;
        }
        for (const Partner& partner : kPartners) {
            if (strcmp(name, partner.host) == 0) {
                return linked::GetWornLuigi(partner.place) == partner.number ? &partner.cast : nullptr;
            }
        }
    }
    return nullptr;
}

const Record* FindRecord(const ModelSet* set) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto found = s_BySet.find(set);
    return found != s_BySet.end() ? found->second : nullptr;
}

/** 0: the render object `file` is one the cast doesn't stand in for, 1: a front, 2: a back. */
int GetSide(const char* file) {
    for (const char* front : {"MAR", "MAR_HammerR", "MAR_Front", "MARD", "LUG", "PCH", "PCH_High", "KPA", "KPA_Brothers", "KURS", "BOMB", "NOKT", "CLDA", "VVA"}) {
        if (strcmp(file, front) == 0) {
            return 1;
        }
    }
    for (const char* back : {"MAR_Back", "PCH_Back", "PCH_High_Back", "KPA_Back", "KURS_Back", "BOMB_Back", "NOKT_Back", "CLDA_Back", "VVA_Back"}) {
        if (strcmp(file, back) == 0) {
            return 2;
        }
    }
    return strcmp(file, "MAR_HammerFB") == 0 ? 3 : 0;
}

const char* FindPose(const Pose* poses, const char* anime) {
    while (!StartsWith(anime, poses->from)) {
        poses++;
    }
    return poses->to;
}

gfx::models::DefaultObj* GetObj(wld::base::Model* model, s32 index) {
    if (index < 0 || static_cast<size_t>(index) >= model->m_Objs.size() || model->m_Objs[index] == nullptr) {
        return nullptr;
    }
    return model->m_Objs[index]->obj;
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

/** Runs the pose by the clock of the hidden animation: what plays once for him takes as long as his. */
void FitClock(gfx::ModelAnim* pose, const gfx::ModelAnim* own) {
    gfx::AnimFrameCtrl* ctrl = pose->m_FrameCtrl;
    const gfx::AnimFrameCtrl* ownCtrl = own->m_FrameCtrl;
    if (ctrl == nullptr || ownCtrl == nullptr) {
        return;
    }
    const bool isOnce = ctrl->m_PlayPolicy == nn::g3d::PlayPolicy_Onetime;
    const bool isOwnOnce = ownCtrl->m_PlayPolicy == nn::g3d::PlayPolicy_Onetime;
    const f32 length = ownCtrl->m_EndFrame - ownCtrl->m_StartFrame;
    pose->m_IsPaused = own->m_IsPaused;
    if (isOnce && isOwnOnce && length > 0.0f) {
        const f32 part = (ownCtrl->m_Frame - ownCtrl->m_StartFrame) / length;
        pose->m_Speed = 0.0f;
        pose->setFrame(ctrl->m_StartFrame + part * (ctrl->m_EndFrame - ctrl->m_StartFrame));
    } else {
        pose->m_Speed = isOwnOnce ? 1.0f : own->m_Speed;
    }
}

/** The height of a hop, in 1/100, while the hidden animation walks or runs: two hops in each round of it. */
u8 GetHop(const gfx::ModelAnim* own, const char* anime) {
    const gfx::AnimFrameCtrl* ctrl = own->m_FrameCtrl;
    if (ctrl == nullptr || ctrl->m_EndFrame <= ctrl->m_StartFrame || !(StartsWith(anime, "Walk") || StartsWith(anime, "Run"))) {
        return 0;
    }
    const f32 part = (ctrl->m_Frame - ctrl->m_StartFrame) / (ctrl->m_EndFrame - ctrl->m_StartFrame);
    return static_cast<u8>(30.0f * fabsf(sinf(part * 6.2831853f)));
}

/** From 200 on a look's scale goes on in steps of ten: 207 is 270 percent, 255 is 750. */
f32 GetScale(const pce_Look& look) { return (look.scale < 200 ? look.scale : 200 + (look.scale - 200) * 10) / 100.0f; }

/** Shows the cast's pose for what `own` plays. False: it has none, the own model shows. */
bool ShowCast(wld::chr::ModelCtrl& loads, const Record& record, gfx::models::DefaultObj* own, bool isLeft) {
    wld::base::Model* model = loads.m_Model.get();
    const int side = GetSide(own->m_G3dFile->GetName());
    const gfx::ModelAnim* ownAnim = own->m_AnimSet->getAnime(0);
    if (side == 0 || ownAnim == nullptr) {
        return false;
    }
    const char* anime = StartsWith(ownAnim->m_Name, "N_") ? ownAnim->m_Name + 2 : ownAnim->m_Name;
    const Cast& cast = *record.cast;
    const bool isDouble = &cast == &kDouble || &cast == &kLuigisDouble;
    int scale = cast.scale;
    if (isDouble) {
        // Bowser's stages have him in four sizes; Mario is as large as he is beside his usual one, as GetScale reads it.
        const bool isStage = strcmp(own->m_G3dFile->GetName(), "KPA_Brothers") == 0;
        scale = isStage ? 207 : scale;
        const struct {
            const char* start;
            int scale;
        } SIZES[] = {{"Small_", 85}, {"Big_", 215}, {"Oversized_", 255}, {"Hair2_", scale}};
        for (const auto& size : SIZES) {
            if (StartsWith(anime, size.start)) {
                anime += strlen(size.start);
                scale = size.scale;
                break;
            }
        }
    }
    const bool isBack = cast.back != nullptr && (side == 2 || (side == 3 && StartsWith(anime, "HammerBack")));
    std::string pose;
    if (!isDouble && !loads.m_AnimeNames.empty() && !isBack && (loads.m_AnimeNames[0] == "会話" || loads.m_AnimeNames[0] == "話し掛ける")) {
        pose = "TalkA1";
    } else if (const char* found = FindPose(isBack ? cast.backPoses : cast.frontPoses, anime)) {
        pose = found;
    } else {
        return false;
    }
    if (cast.hasSides && !isLeft && pose.back() == '1' && !StartsWith(pose.c_str(), "Title") && !StartsWith(pose.c_str(), "Ending")) {
        pose.back() = '2';
    }
    pose.insert(0, "N_");
    // The render objects are numbered in the order of the files that were loaded.
    const auto index = loads.m_ObjIndices.find(record.ownCount + (isBack ? 1 : 0));
    gfx::models::DefaultObj* obj = index != loads.m_ObjIndices.end() ? GetObj(model, index->second) : nullptr;
    if (obj == nullptr || index->second <= 0 || index->second > 0xff) {
        return false;
    }
    gfx::ModelAnim* anim = obj->m_AnimSet->getAnime(0);
    if (anim == nullptr || pose != anim->m_Name) {
        anim = obj->m_AnimSet->hasAnime(pose.c_str()) ? obj->m_AnimSet->play(pose.c_str(), 0, 0) : nullptr;
        if (anim == nullptr) {
            return false;
        }
    }
    FitClock(anim, ownAnim);
    CopyPaper(obj, own);
    pce_Look look = {};
    look.obj = static_cast<u8>(index->second);
    look.scale = static_cast<u8>(scale);
    look.hop = cast.hops ? GetHop(ownAnim, anime) : 0;
    pce_SetLook(model, look);
    return true;
}

}  // namespace
}  // namespace play_as
}  // namespace pce

namespace pce {
namespace play_as {
namespace {

/** `set` with the files of the cast behind its own. */
const ModelSet* AddCast(const ModelSet* set, const Cast* cast) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    std::unique_ptr<Record>& record = s_Records[{set, cast}];
    if (record != nullptr) {
        return &record->set;
    }
    record.reset(new Record());
    memcpy(static_cast<void*>(&record->set), set, sizeof(ModelSet));
    record->files.assign(set->m_Files, set->m_Files + set->m_FileCount);
    record->ownCount = static_cast<s32>(set->m_FileCount);
    record->cast = cast;
    // The two files of the paper mode. A cast without a back gives its front twice.
    s32 parts[2] = {0, 0};
    for (ModelFile& file : record->files) {
        if (file.m_SlitPart == 1 || file.m_SlitPart == 2) {
            parts[file.m_SlitPart - 1] = file.m_SlitPart;
            file.m_SlitPart = 0;
        }
    }
    const char* names[2] = {cast->front, cast->back != nullptr ? cast->back : cast->front};
    for (int i = 0; i < 2; i++) {
        ModelFile file = {};
        file.m_Directory = "character/pera";
        file.m_Name = names[i];
        file.m_SlitPart = parts[i];
        record->files.push_back(file);
    }
    record->set.m_Files = record->files.data();
    record->set.m_FileCount = static_cast<u32>(record->files.size());
    s_BySet[&record->set] = record.get();
    return &record->set;
}

}  // namespace
}  // namespace play_as
}  // namespace pce

const wld::fld::data::ModelSet* pce_AddLooks(const char* id, const wld::fld::data::ModelSet* set) {
    using namespace pce::play_as;
    if (id == nullptr || set == nullptr) {
        return set;
    }
    bool isKnown = false;
    for (const char* model : kModels) {
        isKnown = isKnown || strcmp(model, id) == 0;
    }
    const Cast* const cast = isKnown ? FindCast(set) : FindDouble(set);
    return cast != nullptr ? AddCast(set, cast) : set;
}

const wld::fld::data::ModelSet* pce_AddDouble(const wld::fld::data::ModelSet* set) {
    using namespace pce::play_as;
    const Cast* const cast = set != nullptr ? FindDouble(set) : nullptr;
    return cast != nullptr ? AddCast(set, cast) : set;
}

const wld::fld::data::ModelSet* pce_AddHero(const wld::fld::data::ModelSet* set, s32 who) {
    using namespace pce::play_as;
    const bool isOne = set != nullptr && who > 0 && who <= static_cast<s32>(sizeof(kPicks) / sizeof(kPicks[0]));
    return isOne ? AddCast(set, &kPicks[who - 1]) : set;
}

void pce_UpdateLook(wld::chr::ModelCtrl& loads, bool left) {
    using namespace pce::play_as;
    const Record* record = loads.m_MotionSource != nullptr ? FindRecord(loads.m_MotionSource) : nullptr;
    wld::base::Model* model = loads.m_Model.get();
    if (record == nullptr || model == nullptr) {
        return;
    }
    gfx::models::DefaultObj* own = GetObj(model, static_cast<s32>(model->m_CurrentObj));
    const bool isShown = own != nullptr && ShowCast(loads, *record, own, left);
    if (!isShown) {
        pce_SetLook(model, pce_Look());
    }
    if (own != nullptr) {
        // His bones go on moving out of sight: hands, sounds and effects follow them.
        own->m_UpdateOptimizeMode =
            isShown ? gfx::models::DefaultObj::UPDATE_OPTIMIZE_NONE : gfx::models::DefaultObj::UPDATE_OPTIMIZE_WORLD_ONLY;
    }
}

const char* pce_GetMenuPick(bool isOpening) {
    using namespace pce::play_as;
    static s32 s_Who = 0;
    if (isOpening) {
        s_Who = pce::features::IsReady("play_as") ? portPlayAs() : 0;
    }
    return s_Who > 0 && s_Who <= static_cast<s32>(sizeof(kPicks) / sizeof(kPicks[0])) ? kPicks[s_Who - 1].front : nullptr;
}

bool pce_IsMenuGold() { return portGoldLookOn() != 0; }

nn::util::MatrixRowMajor4x3fType pce_PlaceLook(const pce_Look& look, const nn::util::MatrixRowMajor4x3fType& matrix) {
    nn::util::MatrixRowMajor4x3fType placed = matrix;
    if (look.scale != 0 && look.scale != 100) {
        for (int i = 0; i < 3; i++) {
            placed._m.val[i] = vmulq_n_f32(placed._m.val[i], pce::play_as::GetScale(look));
        }
    }
    if (look.reserved >= PCE_LOOK_BACK) {
        const f32 left[4] = {(look.reserved - PCE_LOOK_BACK) / -PCE_LOOK_BACK_STEPS, 0.0f, 0.0f, 0.0f};
        placed._m.val[3] = vaddq_f32(placed._m.val[3], vld1q_f32(left));
    }
    if (look.hop == PCE_LOOK_STRAIGHT) {
        for (int i = 0; i < 3; i++) {
            const float32x4_t row = placed._m.val[i];
            f32 straight[4] = {};
            const f32 length = sqrtf(row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
            straight[i] = i == 0 ? -length : length;  // (he looks to the left by himself; mirrored, his pieces stay in their order)
            placed._m.val[i] = vld1q_f32(straight);
        }
    } else if (look.hop != 0) {
        const f32 up[4] = {0.0f, (look.hop <= 100 ? look.hop / 100.0f : 1.0f + (look.hop - 100) * 0.03f), 0.0f, 0.0f};
        placed._m.val[3] = vaddq_f32(placed._m.val[3], vld1q_f32(up));
    }
    return placed;
}
