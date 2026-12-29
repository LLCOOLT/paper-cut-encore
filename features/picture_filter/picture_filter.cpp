// Hands Paper Cut's Anti-aliasing and the chosen filter to the last step of the pictures. Paper Cut's choices are in the order of pce::gfx::Filter.
#include "framework/kit.h"
#include "paper_cut/comfort_setting.h"
#include "pce/finish.h"

static_assert(pce::gfx::FILTER_TELEVISION == 1 && pce::gfx::FILTER_FOLDED == 5, "the order of the setting's choices");

static const pce::paper_cut::Setting s_KindSetting("post_filter");
static const pce::paper_cut::Setting s_GrainSetting("paper_grain");
static const pce::paper_cut::Setting s_EdgesSetting("msaa");

static pce::features::EachFrame s_Frame([] {
    static s32 s_Kind = 0, s_Grain = 100;
    static bool s_HasSmoothEdges = false;
    if (s_EdgesSetting.IsOn() != s_HasSmoothEdges) {
        s_HasSmoothEdges = !s_HasSmoothEdges;
        pce::gfx::SetSmoothEdges(s_HasSmoothEdges);
    }
    const s32 kind = s_KindSetting.Get(), grain = s_GrainSetting.Get();
    if (kind != s_Kind || grain != s_Grain) {
        s_Kind = kind;
        s_Grain = grain;
        pce::gfx::SetFilter(static_cast<pce::gfx::Filter>(kind), static_cast<f32>(grain) / 100.0f);
    }
});
