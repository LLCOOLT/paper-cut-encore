// What Paper Cut's pages and tools ask of the program around the game: its threads, its window's graphics, its card's files.
#include <aurora/aurora.h>
#include <dolphin/vi.h>

#include "imgui_layer.h"
#include "enhancement_presets.h"
#include "pce/controls.h"
#include "port/save_files.h"
#include "port/settings.h"
#include "settings_ui.h"

extern "C" {
#include "port/platform.h"
}

namespace {

u32 s_Frames = 0;
const bool s_IsCounting = (pce::paper_cut::AddOverlay([](int) { s_Frames++; }), true);

}  // namespace

extern "C" {

// The layer is asked for once in each of the game's frames, 30 a second; Paper Cut counts a television's 60.
u32 VIGetRetraceCount(void) { return s_Frames * 2; }

// The host's handlers are the process's: a thread needs none of its own.
void portCrashThreadInit(void) {}
// Missing: a watchdog that tells what the main thread waits for.
void portStallWait(const char*) {}

AuroraBackend aurora_get_backend(void) { return BACKEND_VULKAN; }
// Missing: the host doesn't count how often it makes its swapchain (host/src/vulkan/present.cpp).
unsigned aurora_get_surface_configure_count(void) { return 0; }

// No settings file of this game has names from before Paper Cut's regroupings, so there is nothing to carry over.
void portSettingsCarryOvers(void) {}
// Missing: the settings kept with each save file (settings/features/save_files.cpp is the memory card's).
void portSaveFilesUpgrading(int) {}

// The first player's cues go to the phone itself while the game's rumble does.
int portRumbleOnDevice(unsigned int player) { return player == 0 && pce::input::IsDeviceShaking() ? 1 : 0; }

}  // extern "C"

