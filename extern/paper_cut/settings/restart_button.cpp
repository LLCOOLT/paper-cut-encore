// "Restart now" after a setting (core/include/port/restart.h). Cut out of features/restart.cpp, which does the restart.
#include "port/restart.h"
#include "port/tr.h"

#include <imgui.h>

// the last requested restart that didn't happen, as shown; "" for none (portRestartRequest clears it)
extern "C" const char* portRestartFailed(void);

extern "C" void portRestartButton(void) {
  if (!portRestartSupported()) {
    ImGui::SameLine();
    ImGui::TextDisabled("%s", portTr("Close and reopen the app to apply it."));
    return;
  }
  ImGui::SameLine();
  if (portRestartWaiting()) {
    ImGui::TextDisabled("%s", portTr("Restarting when the game has finished saving..."));
    return;
  }
  if (ImGui::SmallButton(portTrLabel("Restart now##restart"))) {
    portRestartRequest(1);
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("%s", portTr("Starts the game again with this disc; quick resume brings you back here."));
  }
  if (const char* failed = portRestartFailed(); failed[0] != '\0') {
    ImGui::TextWrapped("%s", failed);
  }
}
