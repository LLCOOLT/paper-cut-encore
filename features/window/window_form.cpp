// The window's rows on the settings' Display page and the Start menu's, where Paper Cut has its Window section: they change this
// feature's own options.
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <imgui.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <iterator>

#include "encore/features.h"
#include "framework/settings.h"
#include "pce/display.h"
#include "pce/window.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "settings_ui.h"
#include "wide_picture/wide_picture.h"

namespace {

enum Id { ID_SIZE, ID_FIT, ID_CENTER, ID_ON_TOP, ID_REMEMBER };

const int HEIGHTS[] = {540, 720, 900, 1080, 1440, 2160};
const int COUNT = static_cast<int>(std::size(HEIGHTS));

int GetWidth(int height) {
    return static_cast<int>(lroundf(static_cast<float>(height) * 16.0f / 9.0f * wide_picture::GetWidth() / wide_picture::GetHeight()));
}

/** The size that the window comes closest to now. */
int GetNearest() {
    int width = 0, height = 0, nearest = 0;
    pce::gfx::GetWindowSize(&width, &height);
    for (int i = 1; i < COUNT; i++) {
        nearest = abs(HEIGHTS[i] - height) < abs(HEIGHTS[nearest] - height) ? i : nearest;
    }
    return nearest;
}

int GetRows(PortPauseRow* out, int max) {
    const struct {
        const char *label, *note;
        int id;
    } rows[] = {
        {"Window size", "How large the picture's window is; left and right change it. You can also drag its edges.", ID_SIZE},
        {"Fit the picture", "The window's width to the picture's shape: no bars beside it.", ID_FIT},
        {"Centre", nullptr, ID_CENTER},
        {"Keep the window above others", nullptr, ID_ON_TOP},
        {"Remember the window's size and place", nullptr, ID_REMEMBER},
    };
    int count = 0;
    for (const auto& row : rows) {
        if (count >= max) {
            break;
        }
        PortPauseRow& to = out[count++];
        to = {};
        to.label = row.label;
        to.note = row.note;
        to.id = row.id;
        if (row.id == ID_SIZE) {
            int width = 0, height = 0;
            pce::gfx::GetWindowSize(&width, &height);
            snprintf(to.value, sizeof(to.value), "%d x %d", width, height);
        } else if (row.id == ID_ON_TOP || row.id == ID_REMEMBER) {
            to.valueTr = pce_GetOption(row.id == ID_ON_TOP ? "window.on_top" : "window.remember") != 0 ? "On" : "Off";
        }
    }
    return count;
}

const char* Act(int id, int dir) {
    const auto flip = [](const char* option) { pce::features::SetSetting(option, pce_GetOption(option) == 0 ? 1 : 0); };
    if (id == ID_SIZE) {
        // (the host keeps a size larger than the screen within it)
        const int to = (GetNearest() + (dir < 0 ? COUNT - 1 : 1)) % COUNT;
        pce::gfx::ResizeWindow(GetWidth(HEIGHTS[to]), HEIGHTS[to]);
    } else if (id == ID_FIT && dir == 0) {
        int width = 0, height = 0;
        if (pce::gfx::GetWindowSize(&width, &height)) {
            pce::gfx::ResizeWindow(GetWidth(height), height);
        }
    } else if (id == ID_CENTER && dir == 0) {
        pce::gfx::CenterWindow();
    } else if (id == ID_ON_TOP) {
        flip("window.on_top");
    } else if (id == ID_REMEMBER) {
        flip("window.remember");
    }
    return nullptr;
}

#if !defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
/** The same on the settings page, with the mouse. */
void DrawSection(int) {
    int width = 0, height = 0;
    // (the launcher has a window of its own size: these are the game's)
    const bool isOpen = pce::gfx::GetWindowSize(&width, &height);
    ImGui::TextUnformatted(portTr("Window size"));
    ImGui::BeginDisabled(!isOpen);
    for (int i = 0; i < COUNT; i++) {
        char label[32];
        snprintf(label, sizeof(label), "%d x %d", GetWidth(HEIGHTS[i]), HEIGHTS[i]);
        if (i > 0) {
            portui::sameLineOrButton(label);
        }
        if (ImGui::Button(label)) {
            pce::gfx::ResizeWindow(GetWidth(HEIGHTS[i]), HEIGHTS[i]);
        }
    }
    if (ImGui::Button(portTrLabel("Fit the picture"))) {
        Act(ID_FIT, 0);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", portTr("The window's width to the picture's shape: no bars beside it."));
    }
    portui::sameLineOrButton(portTrLabel("Centre"));
    if (ImGui::Button(portTrLabel("Centre"))) {
        Act(ID_CENTER, 0);
    }
    ImGui::EndDisabled();
    bool isRemembered = pce_GetOption("window.remember") != 0, isOnTop = pce_GetOption("window.on_top") != 0;
    if (ImGui::Checkbox(portTrLabel("Remember the window's size and place"), &isRemembered)) {
        Act(ID_REMEMBER, 0);
    }
    if (ImGui::Checkbox(portTrLabel("Keep the window above others"), &isOnTop)) {
        Act(ID_ON_TOP, 0);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", portTr("Drag the window's edges to any size; the picture keeps its shape. F11 or Alt+Enter: full "
                                    "screen. The window opens where you left it next time."));
    ImGui::PopStyleColor();
}

const PortPauseForm FORM = {"Display", "Window", GetRows, Act, PORT_PAUSE_FORM_OWN};
[[maybe_unused]] const bool s_IsAdded = [] {
    static const char* const SCREENS[] = {"Where it was", "Screen 1", "Screen 2", "Screen 3", "Screen 4"};
    portSettingsAddSection("Display", "Window", nullptr, 0, DrawSection,
                           "windowed size scale resize centre center fit bars maximize always on top remember position alt enter");
    portPauseAddForm(&FORM);
    portSettingsAddChoice("Display", "Start on screen",
                          "The screen the game opens on, full screen or windowed, numbered as the system numbers them. From the next start.",
                          PORT_SETTING_NEXT_START, "window_display", SCREENS, 5, "monitor display screen second start open multi");
    // (kept by this feature's options: settings_links.h)
    portSettingsDeclare("window_remember", 1, 0, 1);
    portSettingsDeclare("window_on_top", 0, 0, 1);
    return true;
}();
#endif

}  // namespace
