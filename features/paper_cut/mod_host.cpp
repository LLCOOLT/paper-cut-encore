// The drawings of mods and the list of mods, as Paper Cut's own code asks for them (port/include/port/mod_host.h,
// mods.h), answered with this game's mods (features/mods).
#include <mutex>
#include <string>
#include <vector>

#include "paper_cut/imgui_layer.h"
#include "mods/mods.h"
#include "port/linked_tex.h"
#include "port/mod_host.h"
#include "port/mods.h"
#include "port/settings.h"

namespace pce {
namespace paper_cut {
void RunBeforeScan();
}  // namespace paper_cut
}  // namespace pce

namespace {

struct Draw {
    void (*run)(void*);
    void* user;
};
std::vector<Draw>& GetDraws() {
    static std::vector<Draw> s_Draws;
    return s_Draws;
}

void DrawAll(int) {
    // By number: one of them may add another.
    for (size_t i = 0; i < GetDraws().size(); i++) {
        const Draw draw = GetDraws()[i];
        draw.run(draw.user);
    }
}

void (*s_BeforeScan)(const char* userPath) = nullptr;

}  // namespace

/** Before the mods folder is looked into for the first time, on whichever thread that is. */
void pce::paper_cut::RunBeforeScan() {
    static std::once_flag s_Once;
    std::call_once(s_Once, [] {
        if (s_BeforeScan != nullptr) {
            s_BeforeScan(portSettingsUserPath());
        }
    });
}

extern "C" {

void portModHostAddDraw(void (*fn)(void* user), void* user) {
    if (fn == nullptr) {
        return;
    }
    if (GetDraws().empty()) {
        pce::paper_cut::AddOverlay(DrawAll);
    }
    GetDraws().push_back({fn, user});
}

void portModsReloadTextures(void) {
    pce::mods::RefreshPictures(true);
    portLinkedTexApply();
}
// The remake's own pictures are the game's here, so there is no set of them to put in or take out.
void portModsRemakeTexturesAgain(void) {}

// Missing: a file of the game made while it runs.
void portModsSetHostFile(const char*, const void*, size_t) {}

void portModsSetBeforeScan(void (*fn)(const char* userPath)) { s_BeforeScan = fn; }


}  // extern "C"
