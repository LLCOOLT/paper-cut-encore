#pragma once
// The Vulkan device: made once, with every feature the graphics card has, and the memory for buffers and images.

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "pce/gfx.h"
#include "vk.h"

namespace pce {
namespace vk {

struct Block;

/** A piece of device memory. */
struct Allocation {
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    VkDeviceSize size = 0;
    uint8_t* mapped = nullptr;  // null when the CPU cannot see it
    Block* block = nullptr;     // null: memory of its own
};

/** A buffer with its memory. */
struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    Allocation allocation;
    uint64_t number = 0;  // its own: Vulkan gives the handle of one that is gone to a new one
};

class Device {
public:
    Device();
    ~Device();
    /** Opens the loader, the instance and the first graphics card that can do what is needed (a real one first). */
    bool Create(bool validation);
    /** After Create has failed: the best card there is, and what it lacks. Without a name when Vulkan knows none. */
    gfx::Card problem;
    void Destroy();

    /** `hostVisible`: memory the CPU writes through a pointer and the GPU reads. */
    Buffer CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible);
    /** While it lives, memory this thread can't have is a std::bad_alloc. Otherwise it ends the program: the game can't go on without. */
    struct MemoryMayFail {
        MemoryMayFail();
        ~MemoryMayFail();
    };
    void DestroyBuffer(Buffer& buffer);
    /** Whether `buffer` is one of CreateBuffer's that is still there. If not, says so in the log, with `what` for. */
    bool IsAlive(VkBuffer buffer, const char* what);
    /** Whether it is still there and nobody else's. */
    bool IsOwn(const Buffer& buffer);
    /** Memory for an image, bound to it. */
    Allocation AllocateForImage(VkImage image);
    void Free(Allocation& allocation);
    /** The first memory type of `typeBits` with all of `wanted`; -1 when there is none. */
    int FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags wanted) const;
    void Name(VkObjectType type, uint64_t handle, const char* name) const;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkPhysicalDeviceProperties properties = {};
    VkPhysicalDeviceFeatures features = {};
    VkPhysicalDeviceMemoryProperties memoryProperties = {};
    VkDeviceSize hostImportAlignment = 0;  // 0: host memory cannot be imported
    bool hasNullDescriptor = false;
    bool hasTables = false;  // textures by handle can be done, in one of two ways
    // The second way: small tables of what the game has handles for, in place of the game's whole pools (tables.cpp).
    bool hasSmallTables = false;
    uint32_t smallTextures = 0, smallSamplers = 0;  // their lengths
    bool hasNonUniformTextures = false;  // the index into a table may differ from pixel to pixel
    bool hasConservativeRaster = false;
    float maxOverestimation = 0.0f;
    bool hasCustomBorderColor = false;
    bool hasSwapchain = false;
    bool hasFullScreenControl = false;  // the program may say whether a window can have the screen for itself
    bool hasDebugLabels = false;
    bool hasD24S8 = false;
    bool hasAstc = false;
    // Off once the driver refuses it: iPhones before iOS 17 and the simulator. The strides are then a part of the pipeline.
    bool hasDynamicStride = true;
    bool hasPortabilitySubset = false;
    // Off in the iPhone simulator, whose driver ends the whole picture at a draw that starts at another vertex or instance than 0.
    bool hasDrawOffsets = true;
    std::atomic<uint64_t> validationErrors{0};
    std::atomic<uint64_t> imageBytes{0};

private:
    Allocation Allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags wanted, bool forImage);

    VkDebugUtilsMessengerEXT m_Messenger = VK_NULL_HANDLE;
    std::mutex m_Mutex;
    std::vector<std::unique_ptr<Block>> m_Blocks;
};

}  // namespace vk
}  // namespace pce
