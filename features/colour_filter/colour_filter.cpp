// Colour-blind correction adapter: computes the 3x3 daltonization matrix in extern/core.
#include "hud/hud.h"
#include "paper_cut/comfort_setting.h"
#include "pcc/colour_filter.h"
#include "pce/finish.h"

static const pce::paper_cut::Setting s_KindSetting("colorblind");
static const pce::paper_cut::Setting s_StrengthSetting("colorblind_strength");

namespace {

pce::hud::Updater s_Updater([] {
    static s32 s_Kind = 0, s_Strength = 0;
    const s32 kind = s_KindSetting.Get();
    const s32 strength = s_StrengthSetting.Get();
    if (kind == s_Kind && strength == s_Strength) {
        return;
    }
    s_Kind = kind;
    s_Strength = strength;
    float matrix[9];
    pce::gfx::SetColorMatrix(pcc::colour_filter::ComputeMatrix(kind, strength, matrix) ? matrix : nullptr);
});

}  // namespace
