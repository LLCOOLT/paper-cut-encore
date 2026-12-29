#include "memory.h"

#include <string.h>

#include "renderer.h"

namespace pce {
namespace vk {

static const VkBufferUsageFlags BUFFER_USAGE =
    VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;

void* Memory::TakeShared(size_t size, size_t alignment) {
    Device& device = Renderer::Get().device;
    if (device.device == VK_NULL_HANDLE || device.hostImportAlignment != 0 || size == 0) {
        return nullptr;
    }
    Buffer buffer = device.CreateBuffer(size + alignment, BUFFER_USAGE, true);
    if (buffer.allocation.mapped == nullptr) {
        device.DestroyBuffer(buffer);
        return nullptr;
    }
    const uint64_t start = (reinterpret_cast<uint64_t>(buffer.allocation.mapped) + alignment - 1) & ~(uint64_t(alignment) - 1);
    memset(reinterpret_cast<void*>(start), 0, size);
    std::lock_guard<std::mutex> lock(m_Mutex);
    m_Shared[start] = buffer;
    return reinterpret_cast<void*>(start);
}

bool Memory::IsShared(const void* memory) {
    std::lock_guard<std::mutex> lock(m_Mutex);
    return m_Shared.count(reinterpret_cast<uint64_t>(memory)) != 0;
}

MemoryPool* Memory::CreatePool(void* memory, uint64_t size, uint32_t properties) {
    MemoryPool* pool = new MemoryPool;
    pool->memory = static_cast<uint8_t*>(memory);
    pool->size = size;
    pool->properties = properties;
    std::lock_guard<std::mutex> lock(m_Mutex);
    const auto shared = m_Shared.find(reinterpret_cast<uint64_t>(memory));
    if (shared != m_Shared.end()) {
        pool->own = shared->second;
        pool->buffer = pool->own.buffer;
        pool->importBase = reinterpret_cast<uint64_t>(pool->own.allocation.mapped);
        pool->triedImport = true;
    }
    m_Pools[reinterpret_cast<uint64_t>(memory)] = pool;
    m_Generation.fetch_add(1, std::memory_order_release);
    return pool;
}

void Memory::DestroyPool(MemoryPool* pool) {
    if (pool == nullptr) {
        return;
    }
    bool hadImported = false;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        hadImported = pool->buffer != VK_NULL_HANDLE && pool->own.buffer == VK_NULL_HANDLE;
        m_Shared.erase(reinterpret_cast<uint64_t>(pool->memory));
        auto it = m_Pools.find(reinterpret_cast<uint64_t>(pool->memory));
        if (it != m_Pools.end() && it->second == pool) {
            m_Pools.erase(it);
            m_Generation.fetch_add(1, std::memory_order_release);
        }
    }
    if (hadImported) {
        // Ensure no in-flight GPU submission reads host-imported memory after the caller frees it.
        Renderer::Get().LetGo();
        Renderer::Get().WaitIdle();
    }
    Renderer::Get().Defer([pool] {
        Device& device = Renderer::Get().device;
        if (pool->own.buffer != VK_NULL_HANDLE) {
            device.DestroyBuffer(pool->own);
        } else {
            vkDestroyBuffer(device.device, pool->buffer, nullptr);
            vkFreeMemory(device.device, pool->imported, nullptr);
        }
        for (auto& region : pool->regions) {
            device.DestroyBuffer(region.second.buffer);
        }
        delete pool;
    });
}

void Memory::DestroyAll() {
    while (!m_Pools.empty()) {
        DestroyPool(m_Pools.begin()->second);
    }
}

void Memory::AddBuffer(MemoryPool* pool, uint64_t address, uint64_t size) {
    if (pool == nullptr || (pool->properties & POOL_CPU_INVISIBLE) == 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(m_Mutex);
    pool->regions[address] = MemoryPool::Region{size, Buffer()};
    m_Generation.fetch_add(1, std::memory_order_release);
}

void Memory::RemoveBuffer(MemoryPool* pool, uint64_t address) {
    if (pool == nullptr || (pool->properties & POOL_CPU_INVISIBLE) == 0) {
        return;
    }
    Buffer buffer;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        auto it = pool->regions.find(address);
        if (it == pool->regions.end()) {
            return;
        }
        buffer = it->second.buffer;
        pool->regions.erase(it);
        m_Generation.fetch_add(1, std::memory_order_release);
    }
    if (buffer.buffer != VK_NULL_HANDLE) {
        Renderer::Get().Defer([buffer]() mutable { Renderer::Get().device.DestroyBuffer(buffer); });
    }
}

MemoryPool* Memory::Find(uint64_t address) {
    auto it = m_Pools.upper_bound(address);
    while (it != m_Pools.begin()) {
        --it;
        if (address < it->first + it->second->size) {
            return it->second;
        }
    }
    return nullptr;
}

bool Memory::Contains(uint64_t address, uint64_t size) {
    std::lock_guard<std::mutex> lock(m_Mutex);
    MemoryPool* pool = Find(address);
    return pool != nullptr && address + size <= reinterpret_cast<uint64_t>(pool->memory) + pool->size;
}

bool Memory::Import(MemoryPool& pool) {
    if (pool.triedImport) {
        return pool.buffer != VK_NULL_HANDLE;
    }
    pool.triedImport = true;
    Device& device = Renderer::Get().device;
    uint64_t alignment = device.hostImportAlignment;
    if (alignment == 0) {
        // A copy. It keeps the place of the pool's first byte, which shaders' buffers have to be aligned to.
        const uint64_t before = reinterpret_cast<uint64_t>(pool.memory) & 0xff;
        pool.own = device.CreateBuffer(before + pool.size, BUFFER_USAGE, true);
        if (pool.own.allocation.mapped == nullptr) {
            device.DestroyBuffer(pool.own);
            pool.own = Buffer();
            return false;
        }
        memcpy(pool.own.allocation.mapped + before, pool.memory, pool.size);
        pool.buffer = pool.own.buffer;
        pool.importBase = reinterpret_cast<uint64_t>(pool.memory) - before;
        return true;
    }
    // Whole pages: the ends of a pool inside a file are not on page boundaries.
    uint64_t base = reinterpret_cast<uint64_t>(pool.memory) & ~(alignment - 1);
    uint64_t end = (reinterpret_cast<uint64_t>(pool.memory) + pool.size + alignment - 1) & ~(alignment - 1);
    VkExternalMemoryBufferCreateInfo external = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    external.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, &external};
    info.size = end - base;
    info.usage = BUFFER_USAGE;
    Check(vkCreateBuffer(device.device, &info, nullptr, &pool.buffer), "vkCreateBuffer");
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device.device, pool.buffer, &requirements);
    VkMemoryHostPointerPropertiesEXT host = {VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
    vkGetMemoryHostPointerPropertiesEXT(device.device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT,
                                        reinterpret_cast<void*>(base), &host);
    uint32_t types = requirements.memoryTypeBits & host.memoryTypeBits;
    int type = device.FindMemoryType(types, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    if (type < 0) {
        type = device.FindMemoryType(types, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    VkImportMemoryHostPointerInfoEXT import = {VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
    import.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    import.pHostPointer = reinterpret_cast<void*>(base);
    VkMemoryAllocateInfo allocate = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &import};
    allocate.allocationSize = end - base;
    allocate.memoryTypeIndex = static_cast<uint32_t>(type);
    VkResult result = type < 0 ? VK_ERROR_INVALID_EXTERNAL_HANDLE
                               : vkAllocateMemory(device.device, &allocate, nullptr, &pool.imported);
    if (result != VK_SUCCESS) {
        Log("A memory pool of %llu bytes could not be given to the GPU: VkResult %d",
            static_cast<unsigned long long>(pool.size), static_cast<int>(result));
        vkDestroyBuffer(device.device, pool.buffer, nullptr);
        pool.buffer = VK_NULL_HANDLE;
        return false;
    }
    Check(vkBindBufferMemory(device.device, pool.buffer, pool.imported, 0), "vkBindBufferMemory");
    pool.importBase = base;
    return true;
}

BufferPlace Memory::Resolve(uint64_t address) {
    struct CacheEntry {
        uint64_t gen = 0;
        uint64_t start = 0;
        uint64_t end = 0;
        uint64_t importBase = 0;
        VkBuffer buffer = VK_NULL_HANDLE;
    };
    thread_local CacheEntry t_Cache[4];
    thread_local uint32_t t_Next = 0;
    const uint64_t gen = m_Generation.load(std::memory_order_acquire);
    for (int i = 0; i < 4; i++) {
        const CacheEntry& e = t_Cache[i];
        if (e.gen == gen && address >= e.start && address < e.end) {
            return {e.buffer, address - e.importBase, e.end - address};
        }
    }
    std::lock_guard<std::mutex> lock(m_Mutex);
    MemoryPool* pool = Find(address);
    if (pool == nullptr) {
        return BufferPlace();
    }
    if (!pool->regions.empty()) {
        auto it = pool->regions.upper_bound(address);
        if (it != pool->regions.begin()) {
            --it;
            MemoryPool::Region& region = it->second;
            if (address < it->first + region.size) {
                if (region.buffer.buffer == VK_NULL_HANDLE) {
                    Renderer& renderer = Renderer::Get();
                    region.buffer = renderer.device.CreateBuffer(region.size, BUFFER_USAGE, false);
                    // The pool may have come with contents (a file); what is not wanted does no harm.
                    renderer.UploadBuffer(region.buffer.buffer, 0, reinterpret_cast<const void*>(it->first), region.size);
                }
                VkDeviceSize offset = address - it->first;
                return {region.buffer.buffer, offset, region.size - offset};
            }
        }
    }
    if (!Import(*pool)) {
        return BufferPlace();
    }
    const uint64_t start = reinterpret_cast<uint64_t>(pool->memory);
    const uint64_t end = start + pool->size;
    if (pool->regions.empty() && pool->buffer != VK_NULL_HANDLE) {
        t_Cache[t_Next & 3] = {m_Generation.load(std::memory_order_relaxed), start, end, pool->importBase, pool->buffer};
        t_Next++;
    }
    return {pool->buffer, address - pool->importBase, end - address};
}

}  // namespace vk
}  // namespace pce
