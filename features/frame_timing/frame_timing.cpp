// Hands Paper Cut's settings of the timing to the window's side; each takes effect with the next picture.
#include "framework/kit.h"
#include "paper_cut/comfort_setting.h"
#include "pce/display.h"

namespace {

const pce::paper_cut::Setting s_VerticalSync("vsync");
const pce::paper_cut::Setting s_VariableRefresh("vrr");
const pce::paper_cut::Setting s_EvenPacing("even_pacing");

pce::features::EachFrame s_Frame([] {
    pce::gfx::SetVerticalSync(s_VerticalSync.IsOn());
    pce::gfx::SetVariableRefresh(s_VariableRefresh.IsOn());
    pce::gfx::SetEvenPacing(s_EvenPacing.IsOn());
});

}  // namespace
