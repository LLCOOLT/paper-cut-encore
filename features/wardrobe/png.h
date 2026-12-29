#pragma once
// Reads and writes .png pictures, by the format's public description. It needs nothing of the game or of the system.

#include <stdint.h>

#include <filesystem>
#include <vector>

namespace pce {
namespace png {

struct Picture {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels;  // red, green, blue, alpha; rows from the top
};

/** False: there is no such file, it is damaged, or its rows are interlaced or have 16 bits for a colour. */
bool Read(const std::filesystem::path& file, Picture* picture);
/** Writes the picture without packing it. */
bool Write(const std::filesystem::path& file, const Picture& picture);

}  // namespace png
}  // namespace pce
