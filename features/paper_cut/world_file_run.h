#pragma once
// The randomizer or seed file that a save file is played with (world_file_run.cpp).

#include <string>

/** The save with the mark `to` (shared/save_files.h) is a copy of the one with the mark `from`: it is played with the same. */
void pce_CopyFileRun(const std::string& from, const std::string& to);
