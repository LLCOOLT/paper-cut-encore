#pragma once

#include <vector>

#include "nn/gfx/gfx_Texture.h"

namespace fake {

struct Texture {
    nn::gfx::TextureInfo info;
    const uint8_t* memory = nullptr;
    uint8_t mapping[4] = {};
    int dimension = 0;
    int writes = 0;
    std::vector<std::vector<uint8_t>> layers;  // two channels a texel

    /** Unpacks a compressed texture. */
    void Decode();
};

/** Pools, textures and views that are not finalized. */
extern int g_LiveObjects;

const Texture* FromView(const nn::gfx::TextureView& view);

}  // namespace fake
