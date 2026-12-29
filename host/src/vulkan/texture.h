#pragma once
// A texture of the game: its description, where it is in a memory pool, and the Vulkan image made for it at its first
// use. The image is the truth from then on; the pool only gives the first contents.

#include <string>
#include <unordered_map>
#include <vector>

#include "device.h"
#include "format.h"
#include "ref.h"
#include "tiling.h"

namespace pce {
namespace vk {

struct DescriptorPool;

/** nn::gfx::GpuAccess bits that matter here. */
enum { ACCESS_TEXTURE = 1 << 5, ACCESS_COLOR = 1 << 7, ACCESS_DEPTH = 1 << 8 };

/** The dimensions of a view (nn::gfx::ImageDimension). */
enum Dimension : uint8_t {
    DIMENSION_1D = 0,
    DIMENSION_2D = 1,
    DIMENSION_3D = 2,
    DIMENSION_CUBE = 3,
    DIMENSION_1D_ARRAY = 4,
    DIMENSION_2D_ARRAY = 5,
    DIMENSION_2D_MULTISAMPLE = 6,
    DIMENSION_2D_MULTISAMPLE_ARRAY = 7,
    DIMENSION_CUBE_ARRAY = 8,
    DIMENSION_OF_TEXTURE = 0xff,
};

/** Which part of a texture is seen, and how. It fits in an NVNtextureView, which the game keeps on its stack. */
struct ViewDescription {
    uint16_t format = 0;  // 0: the texture's
    uint8_t dimension = DIMENSION_OF_TEXTURE;
    uint8_t readsStencil = 0;
    uint8_t level = 0;
    uint8_t levelCount = 0;  // 0: all from `level` on
    uint16_t layer = 0;
    uint16_t layerCount = 0;  // 0: all from `layer` on
    // nn::gfx::ChannelMapping: 0 zero, 1 one, 2 red ... 5 alpha.
    uint8_t swizzle[4] = {2, 3, 4, 5};

    bool operator==(const ViewDescription& other) const { return __builtin_memcmp(this, &other, sizeof(*this)) == 0; }
};
static_assert(sizeof(ViewDescription) == 14, "ViewDescription has no holes");

struct TextureDescription {
    uint32_t format = 0;     // nn::gfx::ImageFormat
    uint32_t gpuAccess = 0;  // ACCESS bits
    uint8_t storageDimension = 2;
    uint32_t width = 1;
    uint32_t height = 1;
    uint32_t depth = 1;
    uint32_t layers = 1;
    uint32_t levels = 1;
    uint32_t samples = 1;
    int gobHeightLog2 = -1;
    int gobDepthLog2 = -1;
};

TileLayout LayoutOf(const TextureDescription& description);

class Texture : public RefCounted {
public:
    enum Use { USE_SAMPLED, USE_STORAGE, USE_TARGET };

    /** `memory`: the texture's bytes in its pool. `hasContents`: they are a picture, not the leftovers of a target. */
    Texture(const TextureDescription& description, uint8_t* memory, bool hasContents);

    /** Makes the image when there is none yet, and asks the renderer to fill or clear it. False: not possible. */
    bool Prepare();
    /**
     * A view for `use`. `wantedType` is the view type the shader declares (VK_IMAGE_VIEW_TYPE_MAX_ENUM: the view's
     * own). Null when the texture cannot be seen that way.
     */
    VkImageView GetView(const ViewDescription& view, Use use, VkImageViewType wantedType = VK_IMAGE_VIEW_TYPE_MAX_ENUM);

    /** The view type that `view` has by itself. */
    VkImageViewType TypeOfView(const ViewDescription& view) const;

    /** Frees the images of all textures that are left, at the end of the program. */
    static void ReleaseAllImages();

    uint32_t Width(uint32_t level) const { return level < 32 && description.width >> level != 0 ? description.width >> level : 1; }
    uint32_t Height(uint32_t level) const { return level < 32 && description.height >> level != 0 ? description.height >> level : 1; }
    uint32_t Depth(uint32_t level) const { return level < 32 && description.depth >> level != 0 ? description.depth >> level : 1; }

    const uint64_t id;  // different for each texture, also from those that are gone
    TextureDescription description;
    const FormatInfo* format;
    VkFormat imageFormat = VK_FORMAT_UNDEFINED;  // the device's stand-in when it lacks the wanted one
    uint8_t* memory;
    bool hasContents;
    VkImage image = VK_NULL_HANDLE;
    VkImageUsageFlags usage = 0;
    std::string name;
    Texture* between = nullptr;  // what stands for it while a frame is recorded a second time (replay.h)
    uint64_t GetBytes() const { return m_Allocation.size; }
    /** The descriptor slots the game put it in; they are emptied when it goes away. */
    std::vector<std::pair<DescriptorPool*, uint32_t>> slots;

protected:
    ~Texture() override;

private:
    void ReleaseImage();

    struct ViewKey {
        ViewDescription view;
        uint8_t use;
        uint8_t type;
        bool operator==(const ViewKey& other) const {
            return view == other.view && use == other.use && type == other.type;
        }
    };
    struct ViewKeyHash {
        size_t operator()(const ViewKey& key) const;
    };
    Allocation m_Allocation;
    std::unordered_map<ViewKey, VkImageView, ViewKeyHash> m_Views;
};

}  // namespace vk
}  // namespace pce
