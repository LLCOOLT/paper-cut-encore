#include "encore/features.h"
#include "framework/kit.h"
#include "pce/launcher.h"
#include "pce/system.h"
#include "shared/shared.h"

namespace pce {
namespace launcher_prefs {
namespace {

features::OnButton s_Back("launcher_prefs.back", [] {
    RequestBackToLauncher();
    RequestExit();
});

int s_LastSounds = -1;
features::EachFrame s_SyncSounds([] {
    const int cur = pce_GetOption("launcher_prefs.sounds");
    if (cur == s_LastSounds) return;
    s_LastSounds = cur;
    shared::WriteLines(shared::GetSaveFolder() / "launcher_sounds.txt", {cur != 0 ? "1" : "0"});
});

}  // namespace
}  // namespace launcher_prefs
}  // namespace pce
