#include "buttons.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

#include "coop.h"
#include "port/settings.h"

namespace pce {
namespace coop {
namespace {

const char* const NAMES[PAD_PLACES] = {"a", "b", "x", "y", "ls", "rs", "l", "r", "zl", "zr", "plus", "minus", "left", "up", "right", "down"};

struct Layout {
    int* buttons[PAD_PLACES];  // 0: none, else the place and 1
    int* isSwapped;
    int* half;
};

Layout& GetLayout(int player) {
    static Layout* const s_Layouts = [] {
        Layout* const layouts = new Layout[PLAYER_COUNT];
        for (int i = 1; i < PLAYER_COUNT; i++) {
            // (the settings keep the names, not copies of them)
            const auto declare = [i](const std::string& name, int first, int most) {
                const std::string* const kept = new std::string("p" + std::to_string(i + 1) + "_" + name);
                return portSettingsDeclare(kept->c_str(), first, 0, most);
            };
            for (int k = 0; k < PAD_PLACES; k++) {
                layouts[i].buttons[k] = declare(std::string("button_") + NAMES[k], k + 1, PAD_PLACES);
            }
            layouts[i].isSwapped = declare("sticks_swapped", 0, 1);
            layouts[i].half = declare("one_half", HALF_BOTH, HALF_RIGHT);
        }
        return layouts;
    }();
    return s_Layouts[player];
}

bool HasLayout(int player) { return player > 0 && player < PLAYER_COUNT; }

}  // namespace

int GetPlayerButton(int player, int button) {
    return HasLayout(player) && button >= 0 && button < PAD_PLACES ? *GetLayout(player).buttons[button] - 1 : -1;
}

void SetPlayerButton(int player, int button, int place) {
    if (!HasLayout(player) || button < 0 || button >= PAD_PLACES || place >= PAD_PLACES) {
        return;
    }
    Layout& layout = GetLayout(player);
    for (int k = 0; place >= 0 && k < PAD_PLACES; k++) {
        if (k != button && *layout.buttons[k] == place + 1) {
            *layout.buttons[k] = *layout.buttons[button];
        }
    }
    *layout.buttons[button] = place + 1;
    portSettingsSave();
}

bool IsPlayerSwapped(int player) { return HasLayout(player) && *GetLayout(player).isSwapped != 0; }

void SetPlayerSwapped(int player, bool isOn) {
    if (HasLayout(player)) {
        *GetLayout(player).isSwapped = isOn ? 1 : 0;
        portSettingsSave();
    }
}

Half GetPlayerHalf(int player) { return HasLayout(player) ? static_cast<Half>(*GetLayout(player).half) : HALF_BOTH; }

void SetPlayerHalf(int player, Half half) {
    if (!HasLayout(player)) {
        return;
    }
    // As player 1's (features/paper_cut/controllers_pads.cpp): what the game can do without has no button.
    static const int HALVES[2][PAD_PLACES] = {
        {15, 14, 12, 13, -1, -1, 6, -1, 4, 8, 11, -1, -1, -1, -1, -1},
        {0, 1, 2, 3, -1, -1, 7, -1, 5, 9, 10, -1, -1, -1, -1, -1},
    };
    Layout& layout = GetLayout(player);
    for (int k = 0; k < PAD_PLACES; k++) {
        *layout.buttons[k] = (half == HALF_BOTH ? k : HALVES[half - HALF_LEFT][k]) + 1;
    }
    *layout.half = half;
    *layout.isSwapped = half == HALF_RIGHT ? 1 : 0;
    portSettingsSave();
}

input::PlayerState MapPlayer(int player, const input::PlayerState& state) {
    if (!HasLayout(player)) {
        return state;
    }
    const Layout& layout = GetLayout(player);
    input::PlayerState mapped = state;
    mapped.buttons = 0;
    for (int k = 0; k < PAD_PLACES; k++) {
        const int place = *layout.buttons[k] - 1;
        mapped.buttons |= place >= 0 && (state.buttons & 1u << place) != 0 ? 1u << k : 0;
    }
    if (*layout.isSwapped != 0) {
        std::swap(mapped.leftX, mapped.rightX);
        std::swap(mapped.leftY, mapped.rightY);
    }
    return mapped;
}

}  // namespace coop
}  // namespace pce
