#pragma once
// What a save of this game holds, for the lists that offer one: chapter, level and time played.

#include <filesystem>

#include "port/save_files.h"

/** Reads a save wherever it lies. False: there is none, or it is damaged. */
bool ReadSaveInfo(const std::filesystem::path& file, PortSaveInfo* info);
