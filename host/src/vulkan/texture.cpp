#include "texture.h"

#include <mutex>
#include <unordered_set>

#include <string.h>

#include <algorithm>

#include "renderer.h"

namespace pce {
namespace vk {

TileLayout LayoutOf(const TextureDescription& d) {
    TextureShape shape;
    shape.width = d.width;
    shape.height = d.height;
    shape.depth = d.storageDimension == 3 ? d.depth : 1;
    shape.levels = std::max(d.levels, 1u);
    shape.layers = std::max(d.layers, 1u);
    if (const FormatInfo* format = FindFormat(d.format)) {
        shape.blockWidth = format->blockWidth;
        shape.blockHeight = format->blockHeight;
        shape.blockBytes = format->blockBytes;
    } else {
        shape.blockBytes = 16;
        LogOnce(0x7e00000000 | d.format, "Image format 0x%x is not known", d.format);
    }
    shape.gobHeightLog2 = d.gobHeightLog2;
    shape.gobDepthLog2 = d.gobDepthLog2;
    return ComputeTileLayout(shape);
}

static std::atomic<uint64_t> s_NextId{1};

Texture::Texture(const TextureDescription& d, uint8_t* memory_, bool hasContents_)
    : id(s_NextId++), description(d), format(FindFormat(d.format)), memory(memory_), hasContents(hasContents_) {
    description.levels = std::max(d.levels, 1u);
    description.layers = std::max(d.layers, 1u);
    if (d.storageDimension != 3) {
        description.depth = 1;
    }
}

// The textures that have an image, for the end of the program.
static std::mutex s_ImagesMutex;
static std::unordered_set<Texture*> s_Images;

Texture::~Texture() { ReleaseImage(); }

void Texture::ReleaseAllImages() {
    while (!s_Images.empty()) {
        (*s_Images.begin())->ReleaseImage();
    }
}

void Texture::ReleaseImage() {
    if (image == VK_NULL_HANDLE) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(s_ImagesMutex);
        s_Images.erase(this);
    }
    VkImage oldImage = image;
    image = VK_NULL_HANDLE;
    Allocation allocation = m_Allocation;
    std::vector<VkImageView> views;
    for (const auto& view : m_Views) {
        views.push_back(view.second);
    }
    m_Views.clear();
    Renderer::Get().Defer([oldImage, allocation, views]() mutable {
        Device& device = Renderer::Get().device;
        for (VkImageView view : views) {
            vkDestroyImageView(device.device, view, nullptr);
        }
        vkDestroyImage(device.device, oldImage, nullptr);
        device.imageBytes -= allocation.size;
        device.Free(allocation);
    });
}

bool Texture::Prepare() {
    if (image != VK_NULL_HANDLE) {
        return true;
    }
    if (format == nullptr) {
        return false;
    }
    Device& device = Renderer::Get().device;
    imageFormat = format->ResolvedFormat(device.hasAstc);
    if (imageFormat == VK_FORMAT_D24_UNORM_S8_UINT && !device.hasD24S8) {
        imageFormat = VK_FORMAT_D32_SFLOAT_S8_UINT;
    }
    VkFormatProperties own, linear;
    vkGetPhysicalDeviceFormatProperties(device.physical, imageFormat, &own);
    vkGetPhysicalDeviceFormatProperties(device.physical,
                                        format->IsDepth() ? imageFormat : format->ResolvedFormat(device.hasAstc, true),
                                        &linear);
    VkFormatFeatureFlags features = own.optimalTilingFeatures | linear.optimalTilingFeatures;
    if (features == 0) {  // Apple's graphics end the program when they are asked for such an image
        Log("This graphics chip has no format 0x%x: a texture of %u x %u stays away", description.format, description.width, description.height);
        format = nullptr;
        return false;
    }
    usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if ((features & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) != 0 && description.storageDimension != 1) {
        usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }
    if ((features & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
        usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    }
    if ((features & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) != 0) {
        usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    }

    VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.format = imageFormat;
    info.extent = {description.width, description.height, description.depth};
    info.mipLevels = description.levels;
    info.arrayLayers = description.layers;
    info.samples = static_cast<VkSampleCountFlagBits>(std::max(description.samples, 1u));
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    const bool swAstc = format->IsUnpacked(device.hasAstc);
    if (!format->IsDepth() && !(format->IsCompressed() && !swAstc && format->linear == format->srgb)) {
        // Views with and without the sRGB curve, or of another format of the same size.
        info.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
    }
    if (description.storageDimension == 1) {
        info.imageType = VK_IMAGE_TYPE_1D;
        info.extent.height = 1;
    } else if (description.storageDimension == 3) {
        info.imageType = VK_IMAGE_TYPE_3D;
        info.arrayLayers = 1;
        if ((usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0) {
            info.flags |= VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT;
        }
    } else {
        info.imageType = VK_IMAGE_TYPE_2D;
        if (description.layers >= 6 && description.width == description.height && description.samples <= 1) {
            info.flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
        }
    }
    VkResult result = vkCreateImage(device.device, &info, nullptr, &image);
    if (result != VK_SUCCESS) {
        Log("No image of format 0x%x, %u x %u x %u: VkResult %d", description.format, description.width,
            description.height, description.depth, static_cast<int>(result));
        image = VK_NULL_HANDLE;
        format = nullptr;  // not tried again
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(s_ImagesMutex);
        s_Images.insert(this);
    }
    m_Allocation = device.AllocateForImage(image);
    device.imageBytes += m_Allocation.size;
    if (!name.empty()) {
        device.Name(VK_OBJECT_TYPE_IMAGE, reinterpret_cast<uint64_t>(image), name.c_str());
    }
    Renderer::Get().FillNewTexture(this);
    return true;
}

size_t Texture::ViewKeyHash::operator()(const ViewKey& key) const {
    uint64_t words[2] = {};
    memcpy(words, &key, sizeof(key));
    uint64_t h = words[0] * 0x9e3779b97f4a7c15ull ^ words[1];
    h ^= h >> 32;
    return static_cast<size_t>(h * 0xd6e8feb86659fd93ull);
}

static VkImageViewType TypeOf(uint8_t dimension) {
    switch (dimension) {
    case DIMENSION_1D: return VK_IMAGE_VIEW_TYPE_1D;
    case DIMENSION_3D: return VK_IMAGE_VIEW_TYPE_3D;
    case DIMENSION_CUBE: return VK_IMAGE_VIEW_TYPE_CUBE;
    case DIMENSION_1D_ARRAY: return VK_IMAGE_VIEW_TYPE_1D_ARRAY;
    case DIMENSION_2D_ARRAY:
    case DIMENSION_2D_MULTISAMPLE_ARRAY: return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    case DIMENSION_CUBE_ARRAY: return VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
    default: return VK_IMAGE_VIEW_TYPE_2D;
    }
}

VkImageViewType Texture::TypeOfView(const ViewDescription& view) const {
    if (view.dimension != DIMENSION_OF_TEXTURE) {
        return TypeOf(view.dimension);
    }
    const bool isArray = description.layers > 1;
    switch (description.storageDimension) {
    case 1: return isArray ? VK_IMAGE_VIEW_TYPE_1D_ARRAY : VK_IMAGE_VIEW_TYPE_1D;
    case 3: return VK_IMAGE_VIEW_TYPE_3D;
    default: return isArray ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    }
}

VkImageView Texture::GetView(const ViewDescription& view, Use use, VkImageViewType wantedType) {
    if (!Prepare()) {
        return VK_NULL_HANDLE;
    }
    ViewKey key;
    memset(&key, 0, sizeof(key));
    key.view = view;
    key.use = static_cast<uint8_t>(use);
    key.type = static_cast<uint8_t>(std::min<uint32_t>(wantedType, 0xff));
    auto it = m_Views.find(key);
    if (it != m_Views.end()) {
        return it->second;
    }
    VkImageView result = VK_NULL_HANDLE;

    const bool is3d = description.storageDimension == 3;
    VkImageViewCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    info.image = image;
    info.viewType = wantedType != VK_IMAGE_VIEW_TYPE_MAX_ENUM ? wantedType : TypeOfView(view);
    VkImageSubresourceRange& range = info.subresourceRange;
    range.baseMipLevel = std::min<uint32_t>(view.level, description.levels - 1);
    range.levelCount = view.levelCount != 0
                           ? std::min<uint32_t>(view.levelCount, description.levels - range.baseMipLevel)
                           : description.levels - range.baseMipLevel;
    range.baseArrayLayer = view.layer;
    uint32_t layers = is3d ? (use == USE_TARGET ? Depth(view.level) : 1) : description.layers;
    if (use != USE_TARGET && is3d) {
        range.baseArrayLayer = 0;
    }
    range.baseArrayLayer = std::min(range.baseArrayLayer, layers - 1);
    range.layerCount = view.layerCount != 0 ? std::min<uint32_t>(view.layerCount, layers - range.baseArrayLayer)
                                            : layers - range.baseArrayLayer;

    // The format: another one only when the bits are the same.
    Device& device = Renderer::Get().device;
    const FormatInfo* seen = view.format != 0 ? FindFormat(view.format) : format;
    const bool compatibleAstc = !format->UsesHardwareAstc(device.hasAstc) ||
                                (seen != nullptr && seen->blockWidth == format->blockWidth &&
                                 seen->blockHeight == format->blockHeight);
    if (seen == nullptr || seen->isAstc != format->isAstc || seen->blockBytes != format->blockBytes || !compatibleAstc) {
        LogOnce(0x7f00000000 | view.format, "A texture of format 0x%x cannot be seen as 0x%x", description.format,
                view.format);
        seen = format;
    }
    info.format = format->IsDepth() ? imageFormat : seen->ResolvedFormat(device.hasAstc, use == USE_STORAGE);

    VkImageViewUsageCreateInfo viewUsage = {VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO};
    bool possible = true;
    if (use == USE_TARGET) {
        viewUsage.usage = format->IsDepth() ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        possible = (usage & viewUsage.usage) != 0;
        range.levelCount = 1;
        range.aspectMask = format->aspects;
        info.viewType = range.layerCount > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    } else {
        if (use == USE_STORAGE) {
            viewUsage.usage = VK_IMAGE_USAGE_STORAGE_BIT;
            possible = (usage & VK_IMAGE_USAGE_STORAGE_BIT) != 0;
            range.levelCount = 1;
        } else {
            viewUsage.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
            // The numbers are Vulkan's.
            const VkComponentSwizzle swizzles[] = {VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE,
                                                   VK_COMPONENT_SWIZZLE_R,    VK_COMPONENT_SWIZZLE_G,
                                                   VK_COMPONENT_SWIZZLE_B,    VK_COMPONENT_SWIZZLE_A};
            info.components = {swizzles[std::min<int>(view.swizzle[0], 5)], swizzles[std::min<int>(view.swizzle[1], 5)],
                               swizzles[std::min<int>(view.swizzle[2], 5)], swizzles[std::min<int>(view.swizzle[3], 5)]};
        }
        range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        if (format->IsDepth()) {
            bool stencil = view.readsStencil != 0 && (format->aspects & VK_IMAGE_ASPECT_STENCIL_BIT) != 0;
            range.aspectMask = stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;
        }
        // The console reads an array as a single picture and the other way round; Vulkan wants the declared type.
        switch (info.viewType) {
        case VK_IMAGE_VIEW_TYPE_1D:
        case VK_IMAGE_VIEW_TYPE_1D_ARRAY: possible &= description.storageDimension == 1; break;
        case VK_IMAGE_VIEW_TYPE_3D: possible &= is3d; break;
        default: possible &= description.storageDimension == 2; break;
        }
        if (info.viewType == VK_IMAGE_VIEW_TYPE_2D || info.viewType == VK_IMAGE_VIEW_TYPE_1D) {
            range.layerCount = 1;
        } else if (info.viewType == VK_IMAGE_VIEW_TYPE_CUBE || info.viewType == VK_IMAGE_VIEW_TYPE_CUBE_ARRAY) {
            uint32_t available = layers - range.baseArrayLayer;
            possible &= available >= 6 && description.width == description.height;
            range.layerCount = info.viewType == VK_IMAGE_VIEW_TYPE_CUBE ? 6 : available / 6 * 6;
        }
    }
    info.pNext = &viewUsage;
    if (possible) {
        Check(vkCreateImageView(Renderer::Get().device.device, &info, nullptr, &result), "vkCreateImageView");
    } else {
        LogOnce(0x8000000000ull | static_cast<uint64_t>(info.viewType) << 16 | description.format,
                "A texture (%s, format 0x%x, %u x %u x %u, %u layers) cannot be used as %s of view type %d",
                name.empty() ? "no name" : name.c_str(), description.format, description.width, description.height,
                description.depth, description.layers, use == USE_TARGET ? "a target" : use == USE_STORAGE ? "an image" : "a texture",
                static_cast<int>(info.viewType));
    }
    m_Views[key] = result;
    return result;
}

}  // namespace vk
}  // namespace pce
