#pragma once
// The sounds of a character pack (character_sounds.cpp).

namespace linked {

/** What a pack has for one of Mario's sounds. */
struct PackSound {
    bool isGiven = false;        // false: the pack says nothing about it, so its base's is heard
    const char* name = nullptr;  // what to play, for as long as the program runs; null: nothing
    float pitch = 0.0f;          // in octaves
    float volume = 1.0f;
};

/** `step`: what follows "SE_MAR_" ("FSL_Plain", "LND_Stone"). From any thread. */
PackSound GetPackStep(const char* step);
/** `clip`: a clip of Mario's voice ("SE_VOICE_MARIO_NOD1"). From any thread. */
PackSound GetPackVoice(const char* clip);

}  // namespace linked
