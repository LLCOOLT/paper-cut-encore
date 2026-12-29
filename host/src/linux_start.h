#pragma once

#include <string>

/** Linux only, nothing elsewhere: begins start_linux.txt in the player's folder with the system, the session and the graphics drivers. */
void pce_LinuxStartBegin(const std::string& folder);
/** How far the start got, or why it stopped. */
void pce_LinuxStartSay(const std::string& text);
