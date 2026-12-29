#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "shared/shared.h"

namespace pce {
namespace audio_output {
namespace {

int s_LastRate = -1;

void Update() {
    const int cur = pce_GetOption("audio_output.rate");
    if (cur == s_LastRate) return;
    const bool changed = s_LastRate >= 0;
    s_LastRate = cur;
    const char* text = cur == 1 ? "44100" : cur == 2 ? "48000" : "auto";
    shared::WriteLines(shared::GetSaveFolder() / "audio_rate.txt", {text});
    if (changed) {
        shared::ShowNotice(u"Audio output rate saved (restart to apply)");
    }
}

features::EachFrame s_Frame(Update);

}  // namespace
}  // namespace audio_output
}  // namespace pce
