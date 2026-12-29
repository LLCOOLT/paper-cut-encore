// nn::g3d::MaterialObj: the material's shader parameters, converted into its uniform block.

#include <math.h>

#include "layout.h"

namespace nn {
namespace g3d {

using namespace layout;

namespace layout {

namespace {

/**
 * Two rows of the shaders' 2D transform: u' = m[0]u + m[2]v + m[4], v' = m[1]u + m[3]v + m[5]. The image's v runs
 * downwards, Maya's upwards, hence the last terms.
 */
void ConvertTexSrt(f32* out, const TexSrt& srt) {
    if (srt.mode != 0) {
        pce_missing("nn::g3d: a texture transform that is not Maya's");
    }
    const f32 sine = srt.rotate != 0.0f ? sinf(srt.rotate) : 0.0f;
    const f32 cosine = srt.rotate != 0.0f ? cosf(srt.rotate) : 1.0f;
    const f32 su = srt.scaleU, sv = srt.scaleV;
    const f32 m[8] = {
        su * cosine,
        -sv * sine,
        su * sine,
        sv * cosine,
        -0.5f * (su * cosine + su * sine - su) - su * srt.translateU,
        -0.5f * (sv * cosine - sv * sine + sv) + sv * srt.translateV + 1.0f,
        0.0f,
        0.0f,
    };
    memcpy(out, m, sizeof(m));
}

void ConvertParam(u8* block, size_t blockSize, const ShaderParamRes& param, const u8* source) {
    u8* out = block + param.offset;
    if (param.type < ParamType_Bool + 16) {
        // Up to four numbers of 4 bytes: they lie the same way in the block.
        if (static_cast<size_t>(param.offset) + param.srcSize <= blockSize) {
            memcpy(out, source, param.srcSize);
        }
    } else if (param.type == ParamType_TexSrt) {
        if (static_cast<size_t>(param.offset) + 32 <= blockSize) {
            ConvertTexSrt(reinterpret_cast<f32*>(out), *reinterpret_cast<const TexSrt*>(source));
        }
    } else {
        // Matrices and the 3D and extended transforms: no material of the game has one.
        pce_missing("nn::g3d: a shader parameter of a type the game does not use");
    }
}

}  // namespace

void MarkAllDirty(MaterialData& material) {
    for (u32 i = 0; i < material.dirtyWords * material.bufferCount; i++) {
        material.pending[i] = 0xffffffff;
    }
    material.pendingBuffers = static_cast<u8>((1 << material.bufferCount) - 1);
}

void CalculateMaterialBlock(MaterialData& material, int bufferIndex) {
    if (material.blocks == nullptr || (material.blockFlag & 1) == 0) {
        return;
    }
    // Each buffer still needs what was written since it was filled last.
    if ((material.flag & 1) != 0) {
        for (int i = 0; i < material.bufferCount; i++) {
            u32* pending = material.pending + i * material.dirtyWords;
            for (u32 word = 0; word < material.dirtyWords; word++) {
                pending[word] |= material.dirty[word];
            }
        }
        material.pendingBuffers = static_cast<u8>((1 << material.bufferCount) - 1);
        memset(material.dirty, 0, material.dirtyWords * sizeof(u32));
        material.flag &= ~1;
    }
    if ((material.pendingBuffers & (1 << bufferIndex)) == 0) {
        return;
    }
    material.pendingBuffers &= ~(1 << bufferIndex);
    const MaterialRes& res = *material.res;
    u32* pending = material.pending + bufferIndex * material.dirtyWords;
    nn::gfx::Buffer& buffer = material.blocks[bufferIndex];
    u8* block = static_cast<u8*>(buffer.Map());
    for (int i = 0; i < res.paramCount; i++) {
        const ShaderParamRes& param = res.params[i];
        if (IsBitOn(pending, i) && param.offset >= 0) {
            ConvertParam(block, material.blockSize, param, material.srcParam + param.srcOffset);
        }
    }
    memset(pending, 0, material.dirtyWords * sizeof(u32));
    buffer.FlushMappedRange(0, material.blockSize);
    buffer.Unmap();
}

}  // namespace layout

void MaterialObj::ClearDirtyFlag() {
    MaterialData& material = As<MaterialData>(*this);
    memset(material.dirty, 0, material.dirtyWords * sizeof(u32));
    material.flag &= ~1;
}

/** The game calls this after it has written the source parameters as a whole, so all of them are converted again. */
void MaterialObj::UpdateSrcParamPtr() { MarkAllDirty(As<MaterialData>(*this)); }

size_t MaterialObj::GetBlockBufferAlignment(nn::gfx::Device*) const { return BlockAlignment; }

}  // namespace g3d
}  // namespace nn
