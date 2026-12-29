// Luigi's own voice: with Super Paper Mario linked, Luigi speaks with that game's clips of his instead of Mario's bent up. Which clip
// is for which of Mario's moments, and how loud, is Paper Cut's.
#include "luigi_clips.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <mutex>

#include "../framework/kit.h"
#include "port/spm_sound.h"

namespace pce {
namespace luigi_clips {
namespace {

struct Clip {
    const char* mario;     // after "SE_VOICE_MARIO_"
    const char* luigi[2];  // after "SE1_P_V_LUIGI_", in turn
};
const Clip CLIPS[] = {
    {"SURPRISED1", {"BIKKURI1", nullptr}}, {"SURPRISED1_2", {"BIKKURI1", nullptr}}, {"SURPRISED2", {"PANIC1", nullptr}},
    {"SURPRISED2_2", {"PANIC1", nullptr}}, {"SURPRISED2_3", {"BIKKURI1", nullptr}}, {"FIND1", {"BIKKURI1", nullptr}},
    {"FIND1_2", {"BIKKURI1", nullptr}}, {"FIND1_3", {"BIKKURI1", nullptr}}, {"NOD1", {"NODS1", nullptr}},
    {"NOD1_2", {"NODS2", nullptr}}, {"NOD1_3", {"NODS1", nullptr}}, {"NOD1_4", {"NODS1", "NODS2"}},
    {"NOD1_5", {"NODS2", nullptr}}, {"NOD1_6", {"NODS1", nullptr}}, {"NO1", {"NO1", nullptr}}, {"NO2", {"NO2", nullptr}},
    {"QUESTION1", {"GIMON1", nullptr}}, {"QUESTION1_2", {"GIMON1", nullptr}}, {"THINK1", {"DOUBTFUL1", nullptr}},
    {"THINK1_2", {"DOUBTFUL1", nullptr}}, {"HAND_UP1_1", {"PLEASURE1", nullptr}}, {"HAND_UP1_2", {"HI1", nullptr}},
    {"HAND_UP1_3", {"PLEASURE1", nullptr}}, {"HAND_UP1_4", {"PLEASURE1", "HI1"}}, {"HAPPY1", {"PLEASURE1", nullptr}},
    {"HAPPY2", {"PLEASURE1", nullptr}}, {"FLD_JUMP1", {"ATTACK1", nullptr}}, {"FLD_JUMP2", {"ATTACK2", nullptr}},
    {"FLD_JUMP3", {"ATTACK1", nullptr}}, {"FLD_JUMP4", {"ATTACK2", nullptr}}, {"FLD_JUMP5", {"ATTACK1", nullptr}},
    {"BATTLE_JUMP1", {"ATTACK1", "ATTACK2"}}, {"POWER1", {"ATTACK3", nullptr}}, {"POWER2", {"ATTACK4", nullptr}},
    {"AC1_1", {"ATTACK1", nullptr}}, {"AC1_2", {"ATTACK2", nullptr}}, {"AC1_3", {"ATTACK3", nullptr}},
    {"AC1_4", {"ATTACK4", nullptr}}, {"AC1_5", {"ATTACK1", nullptr}}, {"AC2_1", {"ATTACK2", nullptr}},
    {"AC2_2", {"ATTACK3", nullptr}}, {"AC2_3", {"ATTACK4", nullptr}}, {"AC2_4", {"ATTACK1", nullptr}},
    {"AC2_5", {"ATTACK2", nullptr}}, {"AC3_1", {"ACRO1", nullptr}}, {"AC3_2", {"ACRO2", nullptr}},
    {"AC3_3", {"ACRO3", nullptr}}, {"AC3_4", {"ACRO4", nullptr}}, {"AC3_5", {"ACRO1", nullptr}},
    {"LAND_DAMAGE1", {"DAMEGE1", nullptr}}, {"LAND_DAMAGE2", {"DAMEGE2", nullptr}}, {"DAMAGED1", {"DAMEGE1", "DAMEGE3"}},
    {"DAMAGED2", {"DAMEGE2", nullptr}}, {"DOWN1", {"DOWN1", nullptr}}, {"PAUSE1", {"ACRO1", nullptr}},
    {"PAUSE2", {"PLEASURE1", nullptr}}, {"PAUSE3", {"ACRO2", nullptr}}, {"RELIEF1", {"DANGER1", nullptr}},
    {"RELIEF2", {"DANGER1", nullptr}}, {"SLEEP1", {"DOZE1", nullptr}}, {"YAWN1", {"YAWN1", nullptr}},
    {"AWAKE1", {"GIMON1", nullptr}},
};
const s32 COUNT = sizeof(CLIPS) / sizeof(CLIPS[0]);

/** What is quieter than it is on that game's disc, in decibels. */
const struct {
    const char* clip;
    f32 decibels;
} TRIMS[] = {
    {"ACRO2", -2.7f}, {"BIKKURI1", -6.6f}, {"DAMEGE2", -2.8f}, {"DANGER1", -9.1f}, {"DOUBTFUL1", -13.4f}, {"DOWN1", -5.6f},
    {"DOZE1", -8.1f}, {"GIMON1", -8.3f}, {"HI1", -9.2f}, {"NO1", -14.3f}, {"NO2", -7.2f}, {"NODS1", -6.1f}, {"PANIC1", -3.5f},
    {"YAWN1", -7.5f},
};

const s32 HANDOVER = 80;  // milliseconds in which his last line fades under the next one

std::mutex s_Mutex;  // sounds may begin on any thread
const char* s_Due = nullptr;
std::atomic<bool> s_IsReady{false};
s32 s_Turns[COUNT];

/** On the game's own thread. */
features::EachFrame s_Play([] {
    static int s_Frame = 0;
    if (++s_Frame % 60 == 0) {
        s_IsReady = features::IsInGame() && portSpmSfxReady() != 0;
    }
    const char* clip;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        clip = s_Due;
        s_Due = nullptr;
    }
    if (clip == nullptr) {
        return;
    }
    static int s_Playing = 0;
    if (s_Playing != 0 && portSpmSfxPlaying(s_Playing)) {
        portSpmSfxFadeOut(s_Playing, HANDOVER);
    }
    f32 share = 1.0f;
    for (const auto& trim : TRIMS) {
        share = strcmp(trim.clip, clip) == 0 ? powf(10.0f, trim.decibels / 20.0f) : share;
    }
    s_Playing = portSpmSfxPlay((std::string("SE1_P_V_LUIGI_") + clip).c_str(), static_cast<int>(127.0f * share + 0.5f), 64, 1.0f);
    fprintf(stderr, "[play_as] Luigi's own clip %s: %s\n", clip, s_Playing != 0 ? "plays" : "doesn't play");
});

}  // namespace

bool Say(const std::string& moment) {
    if (!s_IsReady) {
        return false;
    }
    for (s32 i = 0; i < COUNT; i++) {
        if (moment == CLIPS[i].mario) {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Due = CLIPS[i].luigi[CLIPS[i].luigi[1] != nullptr ? s_Turns[i]++ % 2 : 0];
            return true;
        }
    }
    return false;
}

}  // namespace luigi_clips
}  // namespace pce
