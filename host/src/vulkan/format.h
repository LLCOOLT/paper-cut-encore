#pragma once
// The image and vertex formats of nn::gfx (a channel format in the high byte, a type in the low byte) and Vulkan's.

#include "vk.h"

namespace pce {
namespace vk {

struct FormatInfo {
    VkFormat format = VK_FORMAT_UNDEFINED;
    // The same bits with and without the sRGB curve; both `format` when there is no pair.
    VkFormat linear = VK_FORMAT_UNDEFINED;
    VkFormat srgb = VK_FORMAT_UNDEFINED;
    // Native hardware ASTC formats when the GPU supports textureCompressionASTC_LDR.
    VkFormat astcLinear = VK_FORMAT_UNDEFINED;
    VkFormat astcSrgb = VK_FORMAT_UNDEFINED;
    uint8_t blockWidth = 1;
    uint8_t blockHeight = 1;
    uint8_t blockBytes = 0;  // in the game's memory
    bool isAstc = false;     // decoded to RGBA8 when hardware ASTC is unavailable
    uint8_t bc = 0;          // the number of a BC format that is unpacked to RGBA8 (UnpackBcFormats)
    VkImageAspectFlags aspects = VK_IMAGE_ASPECT_COLOR_BIT;

    bool IsCompressed() const { return blockWidth > 1; }
    bool IsDepth() const { return (aspects & VK_IMAGE_ASPECT_DEPTH_BIT) != 0; }
    bool UsesHardwareAstc(bool hasAstc) const { return isAstc && hasAstc && astcLinear != VK_FORMAT_UNDEFINED; }
    /** Whether the image holds RGBA8 that is unpacked from the blocks. */
    bool IsUnpacked(bool hasAstc) const { return bc != 0 || (isAstc && !hasAstc); }
    VkFormat ResolvedFormat(bool hasAstc, bool wantLinear = false) const {
        if (UsesHardwareAstc(hasAstc)) {
            return (wantLinear || format == linear) ? astcLinear : astcSrgb;
        }
        return wantLinear ? linear : format;
    }
    /** Bytes of a texel (or of a block that stays compressed) in the image. */
    int ImageBytes() const { return isAstc || bc != 0 ? 4 : blockBytes; }
    int ResolvedImageBytes(bool hasAstc) const { return UsesHardwareAstc(hasAstc) ? blockBytes : ImageBytes(); }
};

/** Null for a format that is not known. */
const FormatInfo* FindFormat(uint32_t imageFormat);
/** For a graphics chip without the BC formats: from now on they are unpacked (blocks.h). Before the first texture. */
void UnpackBcFormats();
VkFormat FindVertexFormat(uint32_t attributeFormat);
/** Whether shaders see integers in this image format. */
bool IsIntegerFormat(uint32_t imageFormat);
bool IsSignedFormat(uint32_t imageFormat);

}  // namespace vk
}  // namespace pce
