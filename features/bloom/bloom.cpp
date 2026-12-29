// How strong the game's own glow is mixed into the picture. A scene without a glow stays without one.
#include "encore/feature_events.h"
#include "encore/features.h"
#include "encore/picture_events.h"

f32 pce_GetBloomStrength(f32 strength) {
    // The place of each choice in options.txt. How the last three look side by side has not been judged on the screen yet.
    static const f32 s_Factors[] = {1.0f, 0.0f, 0.5f, 1.75f, 3.0f};
    const s32 choice = pce_GetOption("bloom.strength");
    return choice > 0 && choice < 5 ? strength * s_Factors[choice] : strength * pce_GetGlowShare();
}
