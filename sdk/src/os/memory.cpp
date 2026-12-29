#include "nn/os/os_Cache.h"
#include "nn/os/os_MemoryInfo.h"

#include <atomic>

namespace pce {
namespace os {

int ThreadCount();

}  // namespace os
}  // namespace pce

// The game only reports these when an allocation fails.
void nn::os::QueryMemoryInfo(MemoryInfo* info) {
    *info = MemoryInfo();
    info->totalAvailableMemorySize = INT64_C(0x100000000);
    info->threadCount = pce::os::ThreadCount();
}

// The CPU caches are coherent for everything the game shares through them here.
void nn::os::FlushDataCache(const void* /*address*/, size_t /*size*/) {
    std::atomic_thread_fence(std::memory_order_seq_cst);
}
