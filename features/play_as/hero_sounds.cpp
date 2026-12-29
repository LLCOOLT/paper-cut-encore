// Whom one hears while Luigi, Peach or Bowser is played: every clip of Mario's voice becomes the pick's for the same moment, and
// his steps, landings and Bowser's jump sound like theirs do where the game itself plays them.
//
// The sound list names a moment's sound after the scene ("V_EVT_gor_MAR_Nod1") and says in it which clip that is
// ("SE_VOICE_MARIO_NOD1_4"), so the clip decides, not the name. A list of clips of which one is taken at random (a jump, a
// Stylish cheer) counts by the clip whose turn it is. Peach and Bowser have the game's own clips. The game has two of
// Luigi's voice alone, so his are Mario's, a little higher and quieter.
//
// A character pack can have other sounds than its base (paper_cut/character_sounds.h).
//
// Nothing waits for a voice in the game, so a moment without one of theirs (Peach's snore) is just silent.
#include "encore/hero_moves.h"
#include "encore/hero_sounds.h"

#include <string.h>

#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "../brothers/brothers.h"
#include "../framework/kit.h"
#include "luigi_clips.h"
#include "../paper_cut/character_sounds.h"
#include "../framework/ready.h"
#include "../versus/sides.h"
#include "port/luigi.h"
#include "snd/actor.h"
#include "snd/data/data.h"
#include "snd/fade.h"
#include "snd/handle_ptr.h"
#include "snd/manager.h"
#include "snd/voice.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/model.h"

namespace {

enum Rest { REST_NONE, REST_JUMP, REST_ATTACK, REST_PANT, REST_COUNT };
// How long a group is quiet after one of its clips, in frames of 1/60 second, so that a cheer isn't heard twice over.
const s32 REST_FRAMES[REST_COUNT] = {0, 45, 30, 720};

// How much higher Luigi speaks, in octaves (one and a half semitones), and how loud against Mario.
const f32 LUIGI_PITCH = 0.125f;
const f32 LUIGI_VOLUME = 240.0f / 256.0f;
const f32 CUT_FADE = 80.0f;  // milliseconds

struct Moment {
    const char* mario;     // the clip, after "SE_VOICE_MARIO_"
    const char* peach[2];  // after "V_PCH_", in turn
    const char* bowser[2]; // after "V_KPA_"
    u8 cut[2];             // frames of 1/60 second before Peach's and Bowser's clip fades, 0: all of it is heard
    u8 rest;
};

const Moment kMoments[] = {
    // A surprise, and noticing something.
    {"SURPRISED1", {"SURPRISED1_1"}, {"SURPRISED1_1"}, {0, 0}, REST_NONE},
    {"SURPRISED1_2", {"SURPRISED1_2"}, {"SURPRISED1_2"}, {0, 0}, REST_NONE},
    {"SURPRISED1_3", {"SURPRISED1_3"}, {"SURPRISED1_1"}, {0, 0}, REST_NONE},
    {"SURPRISED2", {"SURPRISED2_1"}, {"SURPRISED2_1"}, {0, 0}, REST_NONE},
    {"SURPRISED2_2", {"SURPRISED2_2"}, {"SURPRISED2_2"}, {0, 0}, REST_NONE},
    {"SURPRISED2_3", {"SURPRISED1_3"}, {"SURPRISED1_1"}, {0, 0}, REST_NONE},
    {"FIND1", {"SURPRISED1_3"}, {"QUESTION1"}, {0, 0}, REST_NONE},
    {"FIND1_2", {"SURPRISED1_3"}, {"QUESTION1"}, {0, 0}, REST_NONE},
    {"FIND1_3", {"SURPRISED1_3"}, {"SURPRISED1_2"}, {0, 0}, REST_NONE},
    // Yes and no.
    {"NOD1", {"HAPPY1_1"}, {"HAPPY1_1"}, {0, 0}, REST_NONE},
    {"NOD1_2", {"HAPPY1_2"}, {"HAPPY1_2"}, {0, 0}, REST_NONE},
    {"NOD1_3", {"HAPPY1_1"}, {"HAPPY1_1"}, {0, 0}, REST_NONE},
    {"NOD1_4", {"HAPPY1_1", "HAPPY1_2"}, {"HAPPY1_1", "HAPPY1_2"}, {0, 0}, REST_NONE},
    {"NOD1_5", {"HAPPY1_2"}, {"HAPPY1_2"}, {0, 0}, REST_NONE},
    {"NOD1_6", {"HAPPY1_1"}, {"HAPPY1_1"}, {0, 0}, REST_NONE},
    {"NO1", {"SAD1_1"}, {"VEXATIOUS1_1"}, {0, 0}, REST_NONE},
    {"NO2", {"SAD1_2"}, {"VEXATIOUS1_2"}, {0, 0}, REST_NONE},
    {"NO3", {"SAD1_1"}, {"VEXATIOUS1_1"}, {0, 0}, REST_NONE},
    // A question, a thought.
    {"QUESTION1", {"QUESTION1"}, {"QUESTION1"}, {0, 0}, REST_NONE},
    {"QUESTION1_2", {"QUESTION1"}, {"QUESTION1"}, {0, 0}, REST_NONE},
    {"THINK1", {"QUESTION1"}, {"THINK1_1"}, {0, 0}, REST_NONE},
    {"THINK1_2", {"QUESTION1"}, {"THINK2_1"}, {0, 0}, REST_NONE},
    // A raised hand, joy.
    {"HAND_UP1_1", {"HAPPY2_1"}, {"HAPPY2_1"}, {0, 0}, REST_NONE},
    {"HAND_UP1_2", {"HAPPY2_2"}, {"HAPPY2_2"}, {0, 0}, REST_NONE},
    {"HAND_UP1_3", {"HAPPY2_1"}, {"HAPPY2_1"}, {0, 0}, REST_NONE},
    {"HAND_UP1_4", {"HAPPY2_1", "HAPPY2_2"}, {"HAPPY2_1", "HAPPY2_2"}, {0, 0}, REST_NONE},
    {"HAPPY1", {"HAPPY2_1"}, {"LAUGH2_1"}, {0, 0}, REST_NONE},
    {"HAPPY2", {"LAUGH1_1"}, {"LAUGH1_1"}, {0, 0}, REST_NONE},
    // Jumps outside battles.
    {"FLD_JUMP1", {"HAPPY1_1"}, {"ANGRY1_1"}, {20, 20}, REST_JUMP},
    {"FLD_JUMP2", {"HAPPY1_2"}, {"ANGRY2_1"}, {20, 20}, REST_JUMP},
    {"FLD_JUMP3", {"HAPPY1_1"}, {"ANGRY1_1"}, {20, 20}, REST_JUMP},
    {"FLD_JUMP4", {"HAPPY1_2"}, {"ANGRY2_1"}, {20, 20}, REST_JUMP},
    {"FLD_JUMP5", {"HAPPY1_1"}, {"ANGRY1_1"}, {20, 20}, REST_JUMP},
    // Battles: the attacks and the Stylish moves.
    {"BATTLE_JUMP1", {"HAPPY1_1", "HAPPY1_2"}, {"ANGRY1_1", "ANGRY2_1"}, {20, 20}, REST_JUMP},
    {"POWER1", {"HAPPY1_2"}, {"ANGRY2_1"}, {20, 24}, REST_ATTACK},
    {"POWER2", {"HAPPY1_1"}, {"ANGRY1_1"}, {20, 24}, REST_ATTACK},
    {"AC1_1", {"HAPPY1_1"}, {"ANGRY1_1"}, {20, 24}, REST_ATTACK},
    {"AC1_2", {"HAPPY1_2"}, {"ANGRY2_1"}, {20, 24}, REST_ATTACK},
    {"AC1_3", {"HAPPY1_1"}, {"ANGRY1_2"}, {20, 24}, REST_ATTACK},
    {"AC1_4", {"HAPPY1_2"}, {"ANGRY2_2"}, {20, 24}, REST_ATTACK},
    {"AC1_5", {"HAPPY1_1"}, {"ANGRY1_1"}, {20, 24}, REST_ATTACK},
    {"AC2_1", {"HAPPY1_2"}, {"ANGRY2_1"}, {20, 24}, REST_ATTACK},
    {"AC2_2", {"HAPPY1_1"}, {"ANGRY1_2"}, {20, 24}, REST_ATTACK},
    {"AC2_3", {"HAPPY1_2"}, {"ANGRY2_2"}, {20, 24}, REST_ATTACK},
    {"AC2_4", {"HAPPY1_1"}, {"ANGRY1_1"}, {20, 24}, REST_ATTACK},
    {"AC2_5", {"HAPPY1_2"}, {"ANGRY2_1"}, {20, 24}, REST_ATTACK},
    {"AC3_1", {"LAUGH1_1"}, {"LAUGH1_1"}, {30, 30}, REST_ATTACK},
    {"AC3_2", {"LAUGH1_2"}, {"LAUGH1_2"}, {30, 30}, REST_ATTACK},
    {"AC3_3", {"LAUGH2_1"}, {"LAUGH2_1"}, {30, 30}, REST_ATTACK},
    {"AC3_4", {"LAUGH2_2"}, {"LAUGH2_2"}, {30, 30}, REST_ATTACK},
    {"AC3_5", {"LAUGH1_1"}, {"LAUGH1_1"}, {30, 30}, REST_ATTACK},
    // Pain.
    {"LAND_DAMAGE1", {"SURPRISED2_1"}, {"SURPRISED2_1"}, {0, 0}, REST_NONE},
    {"LAND_DAMAGE2", {"SURPRISED2_2"}, {"SURPRISED2_2"}, {0, 0}, REST_NONE},
    {"DAMAGED1", {"SURPRISED2_1"}, {"SURPRISED2_1"}, {0, 0}, REST_NONE},
    {"DAMAGED2", {"SURPRISED2_2"}, {"SURPRISED2_2"}, {0, 0}, REST_NONE},
    {"DOWN1", {"SAD2_1"}, {"VEXATIOUS2_1"}, {0, 0}, REST_NONE},
    // The victory pose; out of breath in danger.
    {"PAUSE1", {"LAUGH2_1"}, {"LAUGH2_1"}, {0, 0}, REST_NONE},
    {"PAUSE2", {"HAPPY2_1"}, {"LAUGH2_2"}, {0, 0}, REST_NONE},
    {"PAUSE3", {"LAUGH1_1"}, {"LAUGH1_1"}, {0, 0}, REST_NONE},
    {"RELIEF1", {"SAD2_2"}, {"SATIATED1_1"}, {0, 0}, REST_PANT},
    {"RELIEF2", {"SAD2_2"}, {"SATIATED2_1"}, {0, 0}, REST_PANT},
    // The night at an inn.
    {"SLEEP1", {}, {}, {0, 0}, REST_NONE},
    {"YAWN1", {}, {"SATIATED1_2"}, {0, 0}, REST_NONE},
    {"AWAKE1", {"QUESTION1"}, {"QUESTION1"}, {0, 0}, REST_NONE},
};
const size_t MOMENT_COUNT = sizeof(kMoments) / sizeof(kMoments[0]);

// In their own parts of the story Mario stands for the one who is played for him, and speaks for them: their clip, and his.
struct Back {
    const char* own;    // after "SE_VOICE_PEACH_" or "SE_VOICE_KOOPA_"
    const char* mario;  // after "V_MAR_"; null: nothing is heard
};
const Back kPeachBack[] = {
    {"SURPRISED1_1", "SURPRISED1"}, {"SURPRISED1_2", "SURPRISED1_2"}, {"SURPRISED1_3", "SURPRISED2_3"},
    {"SURPRISED2_1", "SURPRISED2"}, {"SURPRISED2_2", "SURPRISED2_2"}, {"HAPPY1_1", "NOD1_4"}, {"HAPPY1_2", "NOD1_2"},
    {"HAPPY2_1", "HAND_UP1_1"}, {"HAPPY2_2", "HAND_UP1_4"}, {"LAUGH1_1", "HAPPY2"}, {"LAUGH1_2", "HAPPY2"},
    {"LAUGH2_1", "HAPPY1"}, {"LAUGH2_2", "HAPPY1"}, {"QUESTION1", "QUESTION1"}, {"SAD1_1", "NO1"}, {"SAD1_2", "NO2"},
    {"SAD2_1", "RELIEF1"}, {"SAD2_2", "RELIEF2"}, {"HAMMING1", nullptr}, {"HAMMING2", nullptr}, {"HAMMING3", nullptr},
};
const Back kBowserBack[] = {
    {"SURPRISED1_1", "SURPRISED1"}, {"SURPRISED1_2", "SURPRISED1_2"}, {"SURPRISED2_1", "SURPRISED2"},
    {"SURPRISED2_2", "SURPRISED2_2"}, {"HAPPY1_1", "NOD1_4"}, {"HAPPY1_2", "NOD1_2"}, {"HAPPY2_1", "HAND_UP1_1"},
    {"HAPPY2_2", "HAND_UP1_4"}, {"LAUGH1_1", "HAPPY2"}, {"LAUGH1_2", "HAPPY2"}, {"LAUGH2_1", "HAPPY1"},
    {"LAUGH2_2", "HAPPY1"}, {"QUESTION1", "QUESTION1"}, {"THINK1_1", "THINK1"}, {"THINK1_2", "THINK1_2"},
    {"THINK2_1", "THINK1"}, {"THINK2_2", "THINK1_2"}, {"SATIATED1_1", "RELIEF1"}, {"SATIATED1_2", "RELIEF2"},
    {"SATIATED2_1", "RELIEF1"}, {"SATIATED2_2", "RELIEF2"}, {"VEXATIOUS1_1", "NO1"}, {"VEXATIOUS1_2", "NO2"},
    {"VEXATIOUS2_1", "NO1"}, {"VEXATIOUS2_2", "NO2"}, {"ANGRY1_1", nullptr}, {"ANGRY1_2", nullptr}, {"ANGRY2_1", nullptr},
    {"ANGRY2_2", nullptr},
};

std::mutex s_Mutex;  // sounds may begin on any thread
u8 s_Turns[MOMENT_COUNT];
s32 s_RestLeft[REST_COUNT];
u32 s_ListTurn = 0;

/** What the voice that is made next gets; a sound's own thread makes it. */
struct Next {
    bool isLuigi = false;
    bool isPacks = false;  // a character pack's, with a pitch and a volume of its own
    f32 pitch = 0.0f, volume = 1.0f;
    s32 cut = 0;
};
thread_local Next s_Next;
thread_local std::string s_Name;

struct Cut {
    snd::VoiceHandle voice;
    s32 left;
};
std::vector<Cut> s_Cuts;

bool StartsWith(const char* text, const char* start) {
    return strncmp(text, start, strlen(start)) == 0;
}

bool IsKnown(const std::string& name) {
    return snd::g_Manager->FindData(name.c_str()) != static_cast<u32>(-1);
}

/** The clip that `name` stands for, or null when it is none of a voice. */
const char* FindClip(const char* name) {
    std::string label = name;
    // One entry may stand for another one.
    for (s32 i = 0; i < 4; i++) {
        const u32 id = snd::g_Manager->FindData(label.c_str());
        if (id == static_cast<u32>(-1)) {
            return nullptr;
        }
        if ((id & snd::Manager::DATA_SEQ_VOICE) != 0) {
            snd::data::SeqVoiceInfo* info;
            const snd::data::SeqVoiceData* list = snd::data::GetSeqVoiceData(id, &info, false);
            return list->elementNum > 0 ? list->elements[s_ListTurn++ % list->elementNum].soundLabel : nullptr;
        }
        if ((id & snd::Manager::DATA_VOICE) == 0) {
            return nullptr;
        }
        snd::data::VoiceInfo* info;
        const snd::data::VoiceData* data = snd::data::GetVoiceData(id, &info, false);
        if (data->isAlias == 0) {
            return data->soundLabel;
        }
        label = data->soundLabel;
    }
    return nullptr;
}

/** Whose sound it is: in a battle of both brothers, or of one against the other, each has his own. */
s32 GetHero(const snd::Actor* actor) {
    wld::btl::unit::BTLUNIT* const luigi = pce::versus::HasSides() ? pce::versus::GetHero(pce::versus::SIDE_LUIGI) : pce::brothers::GetLuigi();
    if (luigi != nullptr) {
        wld::btl::unit::UNITPARTS* body = luigi->findBodyParts();
        wld::btl::unit::Model* model = body != nullptr ? body->m_Model.get() : nullptr;
        if (actor != nullptr && model != nullptr && snd::Handle(model->m_SoundActor).Get<snd::Actor>() == actor) {
            return PORT_PLAY_AS_LUIGI;
        }
    }
    return portPlayAs();
}

const char* GetVoice(const char* name, s32 who) {
    const char* clip = FindClip(name);
    if (clip == nullptr || !StartsWith(clip, "SE_VOICE_MARIO_")) {
        return name;
    }
    std::string mario = clip + strlen("SE_VOICE_MARIO_");
    // The Moon has the same clips with its echo.
    if (mario.size() > 4 && mario.compare(mario.size() - 4, 4, "_moo") == 0) {
        mario.resize(mario.size() - 4);
    }
    if (who == PORT_PLAY_AS_LUIGI) {
        s32 rest = REST_NONE;
        for (const Moment& moment : kMoments) {
            rest = mario == moment.mario ? moment.rest : rest;
        }
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            if (s_RestLeft[rest] > 0) {
                return nullptr;
            }
        }
        if (!pce::luigi_clips::Say(mario)) {
            s_Next.isLuigi = true;
            return name;
        }
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_RestLeft[rest] = REST_FRAMES[rest];
        return nullptr;
    }
    for (size_t i = 0; i < MOMENT_COUNT; i++) {
        const Moment& moment = kMoments[i];
        if (mario != moment.mario) {
            continue;
        }
        const bool isPeach = who == PORT_PLAY_AS_PEACH;
        const char* const* clips = isPeach ? moment.peach : moment.bowser;
        const s32 count = clips[0] == nullptr ? 0 : clips[1] == nullptr ? 1 : 2;
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (count == 0 || s_RestLeft[moment.rest] > 0) {
            return nullptr;
        }
        s_Name = std::string(isPeach ? "V_PCH_" : "V_KPA_") + clips[s_Turns[i] % count];
        if (!IsKnown(s_Name)) {
            return name;
        }
        s_Turns[i]++;
        s_RestLeft[moment.rest] = REST_FRAMES[moment.rest];
        s_Next.cut = moment.cut[isPeach ? 0 : 1];
        return s_Name.c_str();
    }
    return name;
}

/** Mario's for a clip of the one who is played. What isn't in the tables stays, such as Bowser's own fire. */
const char* GetMarioVoice(const char* name, s32 who) {
    const char* const clip = FindClip(name);
    const char* const start = who == PORT_PLAY_AS_PEACH ? "SE_VOICE_PEACH_" : "SE_VOICE_KOOPA_";
    if (clip == nullptr || !StartsWith(clip, start)) {
        return name;
    }
    const auto find = [&](const Back* begin, const Back* end) -> const char* {
        for (const Back* back = begin; back != end; back++) {
            if (strcmp(back->own, clip + strlen(start)) == 0) {
                s_Name = std::string("V_MAR_") + (back->mario != nullptr ? back->mario : "");
                return back->mario == nullptr ? nullptr : IsKnown(s_Name) ? s_Name.c_str() : name;
            }
        }
        return name;
    };
    return who == PORT_PLAY_AS_PEACH ? find(std::begin(kPeachBack), std::end(kPeachBack)) : find(std::begin(kBowserBack), std::end(kBowserBack));
}

/** Hard floors: the only steps that the game has of Peach's shoes. */
bool IsHardFloor(const std::string& material) {
    for (const char* hard : {"Plain", "Stone", "StonePlate", "StoneProcess", "StoneProcess_mri", "Concrete", "Tile", "Brick",
                             "GenericHard", "GenericHard_mri"}) {
        if (material == hard) {
            return true;
        }
    }
    return false;
}

/** The pick's for "SE_MAR_<step>_<material>". */
const char* GetStep(const char* name, s32 who) {
    const char* rest = name + strlen("SE_MAR_");
    if (who == PORT_PLAY_AS_BOWSER && StartsWith(rest, "KururinJump")) {
        // The Spring Jump and the Spin Jump come down like his ground pound.
        s_Name = strcmp(rest, "KururinJump") == 0           ? "SE_KPA_HipAttack_Fall"
                 : strcmp(rest, "KururinJump_Landing") == 0 ? "SE_KPA_HipAttack_Landing"
                                                            : name;
        return IsKnown(s_Name) ? s_Name.c_str() : name;
    }
    if (StartsWith(rest, "Hammer") && pce_IsSwingFire()) {
        return nullptr;  // his swing is a breath of fire, which has its own sound
    }
    const char* line = strchr(rest, '_');
    if (line == nullptr) {
        return name;
    }
    const std::string kind(rest, line);
    const std::string material = line + 1;
    const bool isStep = kind == "FSL" || kind == "FSR" || kind == "FSWL" || kind == "FSWR";
    if (!isStep && kind != "LND" && kind != "Jump") {
        return name;
    }
    switch (who) {
    case PORT_PLAY_AS_LUIGI:
        s_Name = "SE_LUG_" + kind + "_" + material;
        break;
    case PORT_PLAY_AS_PEACH:
        if (kind == "Jump" || !IsHardFloor(material)) {
            return name;
        }
        s_Name = "SE_PCH_" + kind + "_Plain";
        break;
    case PORT_PLAY_AS_BOWSER:
        if (isStep) {
            s_Name = "SE_KPA_" + kind + (material.compare(0, 5, "Water") == 0 ? "_Mid_Water" : "_Mid");
        } else {
            s_Name = "SE_KPA_" + kind + "_" + material;
            if (!IsKnown(s_Name)) {
                s_Name = "SE_KPA_" + kind + "_Plain";
            }
        }
        break;
    default:
        return name;
    }
    return IsKnown(s_Name) ? s_Name.c_str() : name;
}

void Run() {
    const s32 step = 2;  // a frame of the game is two of the clips' counts
    std::vector<snd::VoiceHandle> ending;  // stopped without the lock, since the sound library has one of its own
    std::unique_lock<std::mutex> lock(s_Mutex);
    for (s32& left : s_RestLeft) {
        left = left > step ? left - step : 0;
    }
    for (size_t i = 0; i < s_Cuts.size();) {
        Cut& cut = s_Cuts[i];
        cut.left -= step;
        if (!cut.voice.isValid()) {
            s_Cuts.erase(s_Cuts.begin() + i);
        } else if (cut.left <= 0) {
            ending.push_back(cut.voice);
            s_Cuts.erase(s_Cuts.begin() + i);
        } else {
            i++;
        }
    }
    lock.unlock();
    for (snd::VoiceHandle& voice : ending) {
        voice.Get<snd::Voice>()->Stop(snd::Fade(CUT_FADE), false);
    }
}
pce::features::EachFrame s_Run(Run);

}  // namespace

const char* pce_GetHeroSound(const char* name, const snd::Actor* actor) {
    s_Next = Next();
    if (name == nullptr || !pce::features::IsReady("play_as")) {
        return name;
    }
    const s32 pick = portPlayAs();
    if ((pick == PORT_PLAY_AS_PEACH || pick == PORT_PLAY_AS_BOWSER) && StartsWith(name, "V_") &&
        strstr(name, pick == PORT_PLAY_AS_PEACH ? "PCH" : "KPA") != nullptr && strcmp(name, "V_KPA_Fire") != 0) {
        return GetMarioVoice(name, pick);
    }
    const bool isStep = StartsWith(name, "SE_MAR_");
    if (!isStep && (!StartsWith(name, "V_") || strstr(name, "MAR") == nullptr)) {
        return name;
    }
    const s32 who = GetHero(actor);
    if (who == pick) {
        const char* const clip = isStep ? nullptr : FindClip(name);
        const linked::PackSound sound = isStep          ? linked::GetPackStep(name + strlen("SE_MAR_"))
                                        : clip != nullptr ? linked::GetPackVoice(clip)
                                                          : linked::PackSound();
        if (sound.isGiven) {
            s_Next.isPacks = sound.name != nullptr;
            s_Next.pitch = sound.pitch;
            s_Next.volume = sound.volume;
            return sound.name;
        }
    }
    if (who != PORT_PLAY_AS_LUIGI && who != PORT_PLAY_AS_PEACH && who != PORT_PLAY_AS_BOWSER) {
        return name;
    }
    return isStep ? GetStep(name, who) : GetVoice(name, who);
}

void pce_HeroSoundMade(snd::Voice* voice) {
    if (voice == nullptr || (!s_Next.isLuigi && !s_Next.isPacks && s_Next.cut == 0)) {
        return;
    }
    if (s_Next.isPacks) {
        voice->SetPitch(s_Next.pitch, snd::Fade(0.0f));
        voice->SetVolumeRate(s_Next.volume);
    }
    if (s_Next.isLuigi) {
        voice->SetPitch(LUIGI_PITCH, snd::Fade(0.0f));
        voice->SetVolumeRate(LUIGI_VOLUME);
    }
    if (s_Next.cut > 0) {
        Cut cut;
        cut.voice.Set(voice);
        cut.left = s_Next.cut;
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Cuts.push_back(cut);
    }
    s_Next = Next();
}
