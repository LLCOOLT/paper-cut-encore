#include "volume.h"

#include <string.h>

#include <algorithm>

#include "paper_cut/device_mixer.h"

// How loud each part of the game's sound is, as the player has it on Paper Cut's page (Audio > Volume). Its keys are Paper
// Cut's actions "Volume down", "Volume up" and "Mute".
void pce::volume::Update() { paper_cut::UpdateMixer(); }

f32 pce_GetSlotVolume(const char* name) {
    // The slots above all others (snd::Game::GetBGMSlotName and those after it). Fanfares are music too.
    using namespace pce::paper_cut;
    const size_t length = strlen(name);
    if (length < 9 || strcmp(name + length - 7, "_Master") != 0) {
        return 1.0f;
    }
    if (strcmp(name, "BGM_Master") == 0 || strcmp(name, "FF_Master") == 0) {
        // Never quite 0: the game only counts music with a volume as heard, and the sound gallery would miss it for good.
        return std::max(GetCategoryGain(CATEGORY_MUSIC), 0.000001f);
    }
    if (strcmp(name, "SE_Master") == 0 || strstr(name, "Talk") != nullptr || strstr(name, "Voice") != nullptr) {
        return GetCategoryGain(CATEGORY_SFX);
    }
    return strcmp(name, "AMB_Master") == 0 ? GetCategoryGain(CATEGORY_AMBIENCE) : 1.0f;
}
