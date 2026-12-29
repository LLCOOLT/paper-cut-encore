// Hands Paper Cut's settings of the textures to the renderer.
#include "framework/kit.h"
#include "paper_cut/comfort_setting.h"
#include "pce/display.h"

namespace {

// By the settings' choices (settings/features/display.cpp).
const f32 ANISOTROPY[] = {0.0f, 2.0f, 4.0f, 8.0f, 16.0f};
const f32 LOD_BIAS[] = {0.0f, -0.5f, -1.0f, -1.5f, 0.5f};

const pce::paper_cut::Setting s_AnisotropySetting("aniso");
const pce::paper_cut::Setting s_DetailSetting("lod_bias");
const pce::paper_cut::Setting s_FilterSetting("tex_filter");

pce::features::EachFrame s_Frame([] {
    static s32 s_Anisotropy = 0, s_Detail = 0, s_Filter = 0;
    const s32 anisotropy = s_AnisotropySetting.Get(), detail = s_DetailSetting.Get(), filter = s_FilterSetting.Get();
    if (anisotropy != s_Anisotropy || detail != s_Detail || filter != s_Filter) {
        s_Anisotropy = anisotropy;
        s_Detail = detail;
        s_Filter = filter;
        pce::gfx::SetTextureSampling(ANISOTROPY[anisotropy], LOD_BIAS[detail], filter != 0);
    }
});

}  // namespace
