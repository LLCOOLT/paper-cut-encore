#pragma once
// The game's memory pools and the addresses in them. A GPU address is the CPU address of the same byte, so the game's
// writes need no copying: the pages of a pool are given to Vulkan as they are (VK_EXT_external_memory_host), the first
// time a buffer in it is used. Pools the CPU does not see get memory on the graphics card for each buffer instead.
// Where Vulkan cannot take the program's pages, what the game keeps writing to lies in the driver's memory from the
// start (TakeShared), and every other pool, a file's vertices, is copied once at its first use.

#include <atomic>
#include <map>
#include <mutex>

#include "device.h"

namespace pce {
namespace vk {

/** nn::gfx::MemoryPoolProperty bits that matter here. */
enum { POOL_CPU_INVISIBLE = 1 << 0, POOL_COMPRESSIBLE = 1 << 7 };

struct MemoryPool {
    uint8_t* memory = nullptr;
    uint64_t size = 0;
    uint32_t properties = 0;
    // The pages imported into Vulkan, from `importBase` on.
    uint64_t importBase = 0;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory imported = VK_NULL_HANDLE;
    bool triedImport = false;
    Buffer own;  // where the pages cannot be imported: the driver's memory that the pool is in, or its copy
    /** A buffer object in a pool that the CPU does not see. */
    struct Region {
        uint64_t size;
        Buffer buffer;  // made at its first use, with the pool's bytes in it
    };
    std::map<uint64_t, Region> regions;
};

/** A place in a Vulkan buffer. */
struct BufferPlace {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    VkDeviceSize available = 0;  // bytes from `offset` to the end
};

class Renderer;

class Memory {
public:
    /** Memory of the driver's for a pool, or null when the program's own can be imported. */
    void* TakeShared(size_t size, size_t alignment);
    bool IsShared(const void* memory);
    MemoryPool* CreatePool(void* memory, uint64_t size, uint32_t properties);
    /** Takes the pool away at once; Vulkan's side of it goes when the GPU is done with what was submitted. */
    void DestroyPool(MemoryPool* pool);
    /** Tells of a buffer object, and that it is gone. */
    void AddBuffer(MemoryPool* pool, uint64_t address, uint64_t size);
    void RemoveBuffer(MemoryPool* pool, uint64_t address);

    /** Where the bytes at `address` are for the GPU; an empty place when they are in no pool. */
    BufferPlace Resolve(uint64_t address);
    /** Whether a pool that the CPU sees has these bytes. */
    bool Contains(uint64_t address, uint64_t size);
    void DestroyAll();

private:
    MemoryPool* Find(uint64_t address);
    bool Import(MemoryPool& pool);

    std::mutex m_Mutex;
    std::atomic<uint64_t> m_Generation{1};
    std::map<uint64_t, MemoryPool*> m_Pools;  // by their first address
    std::map<uint64_t, Buffer> m_Shared;      // what TakeShared gave, by its address
};

}  // namespace vk
}  // namespace pce
