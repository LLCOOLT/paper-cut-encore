#include "keys.h"

#include <stdio.h>
#include <stdlib.h>

#include <vector>

#include "framework/ready.h"
#include "hud.h"

namespace pce {
namespace keys {
namespace {

struct Entry {
    const char* file;
    std::function<bool()> isOn;
    std::function<void(input::PlayerState&)> change;
};

std::vector<Entry>& GetEntries() {
    static std::vector<Entry>* entries = new std::vector<Entry>;
    return *entries;
}

bool s_IsNewFrame = true;
bool s_IsChanged = false;
input::PlayerState s_State;  // what the game got in this frame

const bool s_Traces = getenv("PCE_KEYS_TRACE") != nullptr;  // a test asks who takes the buttons

/** The game may read the controller several times in a frame: it gets the same each time. */
void Run(input::PlayerState* state) {
    if (s_IsNewFrame) {
        s_IsNewFrame = false;
        s_IsChanged = false;
        s_State = *state;
        for (const Entry& entry : GetEntries()) {
            if (entry.isOn()) {
                const u64 before = s_State.buttons;
                entry.change(s_State);
                if (s_Traces && (before & ~static_cast<u64>(s_State.buttons)) != 0) {
                    fprintf(stderr, "[keys] %s keeps %llx\n", entry.file, static_cast<unsigned long long>(before & ~static_cast<u64>(s_State.buttons)));
                }
                s_IsChanged = true;
            }
        }
    }
    if (s_IsChanged) {
        *state = s_State;
    }
}

hud::Updater s_Updater([] { s_IsNewFrame = true; });

}  // namespace

Filter::Filter(std::function<bool()> isOn, std::function<void(input::PlayerState&)> change, const char* file) {
    if (!features::IsReadyFile(file)) {
        return;
    }
    GetEntries().push_back({file, isOn, change});
    input::SetFilter(Run);
}

void NextFrame() { s_IsNewFrame = true; }

void KeepAll(input::PlayerState& pad) {
    pad.buttons = 0;
    pad.leftX = pad.leftY = pad.rightX = pad.rightY = 0;
}

}  // namespace keys
}  // namespace pce
