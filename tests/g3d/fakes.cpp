// Just enough of nn::gfx and pce::gfx for the model code: pools and buffers are plain memory.

#include "fakes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_State.h"
#include "pce/gfx.h"

extern "C" [[noreturn]] void pce_missing(const char* what) {
    printf("FAIL: not written: %s\n", what);
    fflush(stdout);
    exit(3);
}

namespace fakes {
Counts g_Counts;
Draw g_Draw;
int g_ShadersMade = 0;
}  // namespace fakes
using fakes::g_Counts;

namespace {
struct PoolData {
    uint8_t* memory;
    size_t size;
};
struct BufferData {
    uint8_t state;
    uint8_t* memory;
    size_t size;
};
}  // namespace

namespace nn {
namespace gfx {

void BufferInfo::SetDefault() { memset(static_cast<void*>(this), 0, sizeof(*this)); }

template <>
TMemoryPool<DefaultApi>::TMemoryPool() {
    memset(m_Storage, 0, sizeof(m_Storage));
}
template <>
TMemoryPool<DefaultApi>::~TMemoryPool() {}
template <>
void TMemoryPool<DefaultApi>::Initialize(TDevice<DefaultApi>*, const MemoryPoolInfo& info) {
    struct Info {
        int32_t property;
        uint32_t size;
        void* memory;
    };
    const Info& data = reinterpret_cast<const Info&>(info);
    PoolData* pool = reinterpret_cast<PoolData*>(this);
    g_Counts.errors += pool->memory != nullptr || data.memory == nullptr;
    pool->memory = static_cast<uint8_t*>(data.memory);
    pool->size = data.size;
    g_Counts.pools++;
}
template <>
void TMemoryPool<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    g_Counts.pools--;
}

template <>
TBuffer<DefaultApi>::TBuffer() {
    memset(static_cast<void*>(this), 0, sizeof(*this));
}
template <>
TBuffer<DefaultApi>::~TBuffer() {}
template <>
void TBuffer<DefaultApi>::Initialize(TDevice<DefaultApi>*, const BufferInfo& info, TMemoryPool<DefaultApi>* memoryPool,
                                     ptrdiff_t memoryPoolOffset, size_t memoryPoolSize) {
    BufferData* buffer = reinterpret_cast<BufferData*>(this);
    const PoolData* pool = reinterpret_cast<const PoolData*>(memoryPool);
    const bool isBad = buffer->state != 0 || memoryPoolOffset < 0 || memoryPoolSize < info.GetSize() ||
                       static_cast<size_t>(memoryPoolOffset) + memoryPoolSize > pool->size;
    if (isBad) {
        g_Counts.errors++;
        return;
    }
    buffer->state = 1;
    buffer->memory = pool->memory + memoryPoolOffset;
    buffer->size = info.GetSize();
    g_Counts.buffers++;
}
template <>
void TBuffer<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    memset(static_cast<void*>(this), 0, sizeof(*this));
    g_Counts.buffers--;
}
template <>
void* TBuffer<DefaultApi>::Map() {
    return reinterpret_cast<BufferData*>(this)->memory;
}
template <>
void TBuffer<DefaultApi>::Unmap() {}
template <>
void TBuffer<DefaultApi>::FlushMappedRange(ptrdiff_t offset, size_t size) {
    g_Counts.errors += offset + size > reinterpret_cast<BufferData*>(this)->size;
}
template <>
void TBuffer<DefaultApi>::GetGpuAddress(GpuAddress* address) const {
    address->ToData()->value = reinterpret_cast<uint64_t>(reinterpret_cast<const BufferData*>(this)->memory);
}

template <>
void TSampler<DefaultApi>::Initialize(TDevice<DefaultApi>*, const SamplerInfo&) {
    g_Counts.errors += m_Storage[0] != 0;
    m_Storage[0] = 1;
    g_Counts.samplers++;
}
template <>
void TSampler<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    m_Storage[0] = 0;
    g_Counts.samplers--;
}

template <>
void TCommandBuffer<DefaultApi>::SetShader(const TShader<DefaultApi>* shader, int stageBits) {
    fakes::g_Draw.shader = shader;
    fakes::g_Draw.stageBits = stageBits;
}
namespace detail {
template <>
void CommandBufferImpl<DefaultApi>::DrawIndexed(PrimitiveTopology, IndexFormat, const GpuAddress& indexBuffer,
                                                int indexCount, int baseVertex, int instanceCount, int baseInstance) {
    fakes::g_Draw.address = indexBuffer.ToData()->value;
    fakes::g_Draw.indexCount = indexCount;
    fakes::g_Draw.baseVertex = baseVertex;
    fakes::g_Draw.instanceCount = instanceCount;
    fakes::g_Draw.baseInstance = baseInstance;
}
}  // namespace detail

}  // namespace gfx
}  // namespace nn

namespace pce {
namespace gfx {

void* CreateShaderFromVariation(const void* variation) {
    fakes::g_ShadersMade++;
    return const_cast<void*>(variation);
}

}  // namespace gfx
}  // namespace pce
