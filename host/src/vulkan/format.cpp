#include "format.h"

#include <array>

namespace pce {
namespace vk {

// The types (low byte).
enum { UNORM = 1, SNORM = 2, UINT = 3, SINT = 4, FLOAT = 5, SRGB = 6, DEPTH = 7, USCALED = 8, SSCALED = 9, UFLOAT = 10 };

static std::array<std::array<FormatInfo, 16>, 64> MakeTable() {
    std::array<std::array<FormatInfo, 16>, 64> table = {};
    auto at = [&](int channels, int type) -> FormatInfo& { return table[channels][type]; };
    auto color = [&](int channels, int type, int bytes, VkFormat format) {
        FormatInfo& f = at(channels, type);
        f.format = f.linear = f.srgb = format;
        f.blockBytes = static_cast<uint8_t>(bytes);
    };
    auto pair = [&](int channels, int width, int height, int bytes, VkFormat linear, VkFormat srgb, bool astc = false,
                    VkFormat astcLin = VK_FORMAT_UNDEFINED, VkFormat astcSr = VK_FORMAT_UNDEFINED) {
        for (int type : {UNORM, SRGB}) {
            FormatInfo& f = at(channels, type);
            f.format = type == SRGB ? srgb : linear;
            f.linear = linear;
            f.srgb = srgb;
            f.astcLinear = astcLin;
            f.astcSrgb = astcSr;
            f.blockWidth = static_cast<uint8_t>(width);
            f.blockHeight = static_cast<uint8_t>(height);
            f.blockBytes = static_cast<uint8_t>(bytes);
            f.isAstc = astc;
        }
    };
    auto block = [&](int channels, int type, int bytes, VkFormat format) {
        color(channels, type, bytes, format);
        at(channels, type).blockWidth = at(channels, type).blockHeight = 4;
    };
    auto depth = [&](int channels, int type, int bytes, VkFormat format, bool stencil) {
        color(channels, type, bytes, format);
        at(channels, type).aspects =
            VK_IMAGE_ASPECT_DEPTH_BIT | (stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : VkImageAspectFlagBits(0));
    };
    color(0x02, UNORM, 1, VK_FORMAT_R8_UNORM);
    color(0x02, SNORM, 1, VK_FORMAT_R8_SNORM);
    color(0x02, UINT, 1, VK_FORMAT_R8_UINT);
    color(0x02, SINT, 1, VK_FORMAT_R8_SINT);
    // The packed formats name their channels from the lowest bits up; Vulkan does so from the highest down.
    color(0x03, UNORM, 2, VK_FORMAT_A4B4G4R4_UNORM_PACK16);
    color(0x05, UNORM, 2, VK_FORMAT_A1R5G5B5_UNORM_PACK16);
    color(0x07, UNORM, 2, VK_FORMAT_B5G6R5_UNORM_PACK16);
    color(0x08, UNORM, 2, VK_FORMAT_R5G6B5_UNORM_PACK16);
    color(0x09, UNORM, 2, VK_FORMAT_R8G8_UNORM);
    color(0x09, SNORM, 2, VK_FORMAT_R8G8_SNORM);
    color(0x09, UINT, 2, VK_FORMAT_R8G8_UINT);
    color(0x09, SINT, 2, VK_FORMAT_R8G8_SINT);
    color(0x0a, UNORM, 2, VK_FORMAT_R16_UNORM);
    color(0x0a, SNORM, 2, VK_FORMAT_R16_SNORM);
    color(0x0a, UINT, 2, VK_FORMAT_R16_UINT);
    color(0x0a, SINT, 2, VK_FORMAT_R16_SINT);
    color(0x0a, FLOAT, 2, VK_FORMAT_R16_SFLOAT);
    depth(0x0a, DEPTH, 2, VK_FORMAT_D16_UNORM, false);
    pair(0x0b, 1, 1, 4, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SRGB);
    color(0x0b, SNORM, 4, VK_FORMAT_R8G8B8A8_SNORM);
    color(0x0b, UINT, 4, VK_FORMAT_R8G8B8A8_UINT);
    color(0x0b, SINT, 4, VK_FORMAT_R8G8B8A8_SINT);
    pair(0x0c, 1, 1, 4, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB);
    color(0x0d, FLOAT, 4, VK_FORMAT_E5B9G9R9_UFLOAT_PACK32);
    color(0x0e, UNORM, 4, VK_FORMAT_A2B10G10R10_UNORM_PACK32);
    color(0x0e, UINT, 4, VK_FORMAT_A2B10G10R10_UINT_PACK32);
    color(0x0f, FLOAT, 4, VK_FORMAT_B10G11R11_UFLOAT_PACK32);
    color(0x12, UNORM, 4, VK_FORMAT_R16G16_UNORM);
    color(0x12, SNORM, 4, VK_FORMAT_R16G16_SNORM);
    color(0x12, UINT, 4, VK_FORMAT_R16G16_UINT);
    color(0x12, SINT, 4, VK_FORMAT_R16G16_SINT);
    color(0x12, FLOAT, 4, VK_FORMAT_R16G16_SFLOAT);
    depth(0x13, DEPTH, 4, VK_FORMAT_D24_UNORM_S8_UINT, true);
    color(0x14, UINT, 4, VK_FORMAT_R32_UINT);
    color(0x14, SINT, 4, VK_FORMAT_R32_SINT);
    color(0x14, FLOAT, 4, VK_FORMAT_R32_SFLOAT);
    depth(0x14, DEPTH, 4, VK_FORMAT_D32_SFLOAT, false);
    color(0x15, UNORM, 8, VK_FORMAT_R16G16B16A16_UNORM);
    color(0x15, SNORM, 8, VK_FORMAT_R16G16B16A16_SNORM);
    color(0x15, UINT, 8, VK_FORMAT_R16G16B16A16_UINT);
    color(0x15, SINT, 8, VK_FORMAT_R16G16B16A16_SINT);
    color(0x15, FLOAT, 8, VK_FORMAT_R16G16B16A16_SFLOAT);
    depth(0x16, DEPTH, 8, VK_FORMAT_D32_SFLOAT_S8_UINT, true);
    color(0x17, UINT, 8, VK_FORMAT_R32G32_UINT);
    color(0x17, SINT, 8, VK_FORMAT_R32G32_SINT);
    color(0x17, FLOAT, 8, VK_FORMAT_R32G32_SFLOAT);
    color(0x18, UINT, 12, VK_FORMAT_R32G32B32_UINT);
    color(0x18, SINT, 12, VK_FORMAT_R32G32B32_SINT);
    color(0x18, FLOAT, 12, VK_FORMAT_R32G32B32_SFLOAT);
    color(0x19, UINT, 16, VK_FORMAT_R32G32B32A32_UINT);
    color(0x19, SINT, 16, VK_FORMAT_R32G32B32A32_SINT);
    color(0x19, FLOAT, 16, VK_FORMAT_R32G32B32A32_SFLOAT);
    pair(0x1a, 4, 4, 8, VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_BC1_RGBA_SRGB_BLOCK);
    pair(0x1b, 4, 4, 16, VK_FORMAT_BC2_UNORM_BLOCK, VK_FORMAT_BC2_SRGB_BLOCK);
    pair(0x1c, 4, 4, 16, VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_BC3_SRGB_BLOCK);
    block(0x1d, UNORM, 8, VK_FORMAT_BC4_UNORM_BLOCK);
    block(0x1d, SNORM, 8, VK_FORMAT_BC4_SNORM_BLOCK);
    block(0x1e, UNORM, 16, VK_FORMAT_BC5_UNORM_BLOCK);
    block(0x1e, SNORM, 16, VK_FORMAT_BC5_SNORM_BLOCK);
    block(0x1f, FLOAT, 16, VK_FORMAT_BC6H_SFLOAT_BLOCK);
    block(0x1f, UFLOAT, 16, VK_FORMAT_BC6H_UFLOAT_BLOCK);
    pair(0x20, 4, 4, 16, VK_FORMAT_BC7_UNORM_BLOCK, VK_FORMAT_BC7_SRGB_BLOCK);
    const struct {
        uint8_t w, h;
        VkFormat linear, srgb;
    } astc[14] = {
        {4, 4, VK_FORMAT_ASTC_4x4_UNORM_BLOCK, VK_FORMAT_ASTC_4x4_SRGB_BLOCK},
        {5, 4, VK_FORMAT_ASTC_5x4_UNORM_BLOCK, VK_FORMAT_ASTC_5x4_SRGB_BLOCK},
        {5, 5, VK_FORMAT_ASTC_5x5_UNORM_BLOCK, VK_FORMAT_ASTC_5x5_SRGB_BLOCK},
        {6, 5, VK_FORMAT_ASTC_6x5_UNORM_BLOCK, VK_FORMAT_ASTC_6x5_SRGB_BLOCK},
        {6, 6, VK_FORMAT_ASTC_6x6_UNORM_BLOCK, VK_FORMAT_ASTC_6x6_SRGB_BLOCK},
        {8, 5, VK_FORMAT_ASTC_8x5_UNORM_BLOCK, VK_FORMAT_ASTC_8x5_SRGB_BLOCK},
        {8, 6, VK_FORMAT_ASTC_8x6_UNORM_BLOCK, VK_FORMAT_ASTC_8x6_SRGB_BLOCK},
        {8, 8, VK_FORMAT_ASTC_8x8_UNORM_BLOCK, VK_FORMAT_ASTC_8x8_SRGB_BLOCK},
        {10, 5, VK_FORMAT_ASTC_10x5_UNORM_BLOCK, VK_FORMAT_ASTC_10x5_SRGB_BLOCK},
        {10, 6, VK_FORMAT_ASTC_10x6_UNORM_BLOCK, VK_FORMAT_ASTC_10x6_SRGB_BLOCK},
        {10, 8, VK_FORMAT_ASTC_10x8_UNORM_BLOCK, VK_FORMAT_ASTC_10x8_SRGB_BLOCK},
        {10, 10, VK_FORMAT_ASTC_10x10_UNORM_BLOCK, VK_FORMAT_ASTC_10x10_SRGB_BLOCK},
        {12, 10, VK_FORMAT_ASTC_12x10_UNORM_BLOCK, VK_FORMAT_ASTC_12x10_SRGB_BLOCK},
        {12, 12, VK_FORMAT_ASTC_12x12_UNORM_BLOCK, VK_FORMAT_ASTC_12x12_SRGB_BLOCK},
    };
    for (int i = 0; i < 14; i++) {
        pair(0x2d + i, astc[i].w, astc[i].h, 16, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SRGB, true,
             astc[i].linear, astc[i].srgb);
    }
    return table;
}

static std::array<std::array<FormatInfo, 16>, 64>& GetTable() {
    static auto s_Table = MakeTable();
    return s_Table;
}

void UnpackBcFormats() {
    for (int channels = 0x1a; channels <= 0x20; channels++) {
        const int kind = channels - 0x1a + 1;
        for (int type = 0; type < 16; type++) {
            FormatInfo& f = GetTable()[channels][type];
            if (f.format == VK_FORMAT_UNDEFINED || kind == 6) {  // (BC6H, more than 8 bits: such an image is not made)
                continue;
            }
            const bool isSrgb = f.format == f.srgb && f.srgb != f.linear;
            f.linear = type == SNORM ? VK_FORMAT_R8G8B8A8_SNORM : VK_FORMAT_R8G8B8A8_UNORM;
            f.srgb = f.srgb != VK_FORMAT_UNDEFINED && kind != 4 && kind != 5 ? VK_FORMAT_R8G8B8A8_SRGB : f.linear;
            f.format = isSrgb ? f.srgb : f.linear;
            f.bc = static_cast<uint8_t>(kind);
        }
    }
}

const FormatInfo* FindFormat(uint32_t imageFormat) {
    const auto& s_Table = GetTable();
    const uint32_t hi = imageFormat >> 8;
    const uint32_t lo = imageFormat & 0xff;
    if (hi >= s_Table.size() || lo >= s_Table[0].size()) {
        return nullptr;
    }
    const FormatInfo& info = s_Table[hi][lo];
    return info.format != VK_FORMAT_UNDEFINED ? &info : nullptr;
}

bool IsIntegerFormat(uint32_t imageFormat) {
    int type = imageFormat & 0xff;
    return type == UINT || type == SINT;
}

bool IsSignedFormat(uint32_t imageFormat) { return (imageFormat & 0xff) == SINT; }

VkFormat FindVertexFormat(uint32_t attributeFormat) {
    int channels = attributeFormat >> 8;
    int type = attributeFormat & 0xff;
    // Integers that the shader reads as floats of the same value.
    if (type == USCALED || type == SSCALED) {
        bool isSigned = type == SSCALED;
        switch (channels) {
        case 0x02: return isSigned ? VK_FORMAT_R8_SSCALED : VK_FORMAT_R8_USCALED;
        case 0x09: return isSigned ? VK_FORMAT_R8G8_SSCALED : VK_FORMAT_R8G8_USCALED;
        case 0x0b: return isSigned ? VK_FORMAT_R8G8B8A8_SSCALED : VK_FORMAT_R8G8B8A8_USCALED;
        case 0x0a: return isSigned ? VK_FORMAT_R16_SSCALED : VK_FORMAT_R16_USCALED;
        case 0x12: return isSigned ? VK_FORMAT_R16G16_SSCALED : VK_FORMAT_R16G16_USCALED;
        case 0x15: return isSigned ? VK_FORMAT_R16G16B16A16_SSCALED : VK_FORMAT_R16G16B16A16_USCALED;
        }
        return VK_FORMAT_UNDEFINED;
    }
    if (channels == 0x0e && type == SNORM) {
        return VK_FORMAT_A2B10G10R10_SNORM_PACK32;
    }
    const FormatInfo* info = FindFormat(attributeFormat);
    return info != nullptr && !info->IsCompressed() && !info->IsDepth() ? info->format : VK_FORMAT_UNDEFINED;
}

}  // namespace vk
}  // namespace pce
