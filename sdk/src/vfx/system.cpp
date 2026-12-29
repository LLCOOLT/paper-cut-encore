// The system: its pools, resources and frame.

#include <new>

#include "draw.h"
#include "emitter.h"

namespace nn {
namespace vfx {
namespace detail {

namespace {

const s32 GroupCount = 64;

/** The library's own part of a System begins in the padding behind what the game reads. */
SystemWork** GetWorkSlot(const System* system) {
    return const_cast<SystemWork**>(reinterpret_cast<SystemWork* const*>(system->pad_18));
}

}  // namespace

SystemWork* GetWork(const System* system) { return *GetWorkSlot(system); }

bool SystemWork::Initialize(System* system, const Config& config) {
    m_System = system;
    m_Device = config.m_pGfxDevice;
    m_SystemHeap = config.m_pSystemHeap;
    m_DynamicHeap = config.m_pDynamicHeap != nullptr ? config.m_pDynamicHeap : config.m_pSystemHeap;
    m_GpuBufferSize = config.m_GpuBufferSize;
    m_NextCreateId = 1;

    const s32 resources = std::max(config.m_ResourceCount, 1), sets = std::max(config.m_EmitterSetCount, 0);
    const s32 emitters = std::max(config.m_EmitterCount, 0), blocks = std::max(config.m_ProcessingCount, 1);
    m_ResourceFiles = Allocate<ResourceFile>(m_SystemHeap, resources);
    m_ResourceTable = Allocate<Resource*>(m_SystemHeap, resources);
    m_Resources = Allocate<ResourceFile*>(m_SystemHeap, resources);
    m_Sets = Allocate<EmitterSetWork>(m_SystemHeap, sets);
    m_Emitters = Allocate<EmitterWork>(m_SystemHeap, emitters);
    m_Flags = Allocate<ProcessingFlags>(m_SystemHeap, blocks);
    const bool isComplete = m_ResourceFiles && m_ResourceTable && m_Resources && m_Sets && m_Emitters && m_Flags;
    if (!isComplete) {
        return false;
    }
    m_ResourceCount = resources;
    m_SetCount = sets;
    m_EmitterCount = emitters;
    for (s32 i = 0; i < resources; i++) {
        m_Resources[i] = new (&m_ResourceFiles[i]) ResourceFile(m_Device);
        m_ResourceTable[i] = m_Resources[i];
    }
    for (s32 i = emitters - 1; i >= 0; i--) {
        m_Emitters[i].m_NextFree = m_FreeEmitters;
        m_FreeEmitters = &m_Emitters[i];
    }
    for (s32 i = 0; i < blocks; i++) {
        m_Flags[i].m_CustomShaderUserParam = -1;
        m_Flags[i].m_CustomActionUserParam = -1;
    }
    system->m_ProcessingCount = blocks;
    system->m_pProcessingFlags = m_Flags;
    system->m_pResources = m_ResourceTable;
    m_Graphics = CreateSystemGraphics(this);
    return true;
}

void SystemWork::Finalize() {
    for (s32 i = 0; i < m_SetCount; i++) {
        if (m_Sets[i].m_IsUsed) {
            m_Sets[i].Finalize();
        }
    }
    for (s32 i = 0; i < m_ResourceCount; i++) {
        if (m_Resources[i]->m_IsSetup) {
            m_Resources[i]->Clear(m_SystemHeap);
        }
    }
    if (m_Graphics != nullptr) {
        DestroySystemGraphics(this, m_Graphics);
    }
    void* blocks[] = {m_Flags, m_Emitters, m_Sets, m_Resources, m_ResourceTable, m_ResourceFiles};
    for (void* block : blocks) {
        if (block != nullptr) {
            m_SystemHeap->Free(block);
        }
    }
}

EmitterWork* SystemWork::AllocateEmitter() {
    EmitterWork* emitter = m_FreeEmitters;
    if (emitter != nullptr) {
        m_FreeEmitters = emitter->m_NextFree;
        m_UsedEmitters++;
    }
    return emitter;
}

void SystemWork::FreeEmitter(EmitterWork* emitter) {
    memset(static_cast<void*>(emitter), 0, sizeof(*emitter));
    emitter->m_NextFree = m_FreeEmitters;
    m_FreeEmitters = emitter;
    m_UsedEmitters--;
}

EmitterSetWork* SystemWork::CreateSet(const EmitterSetFile* file, s32 resourceId, s32 group) {
    for (s32 i = 0; i < m_SetCount; i++) {
        EmitterSetWork* set = &m_Sets[i];
        if (set->m_IsUsed) {
            continue;
        }
        set->m_CreateId = m_NextCreateId;
        m_NextCreateId = m_NextCreateId < 0x7fffffff ? m_NextCreateId + 1 : 1;
        if (!set->Initialize(this, file, resourceId, group)) {
            set->Finalize();
            return nullptr;
        }
        return set;
    }
    return nullptr;
}

void SystemWork::FreeSet(EmitterSetWork* set) { set->Finalize(); }

void SystemWork::UpdateFlags(s32 group) {
    if (group < 0 || group >= GroupCount || m_Flags == nullptr) {
        return;
    }
    DrawPathFlag drawn = 0, usesColor = 0, usesDepth = 0;
    for (s32 i = 0; i < m_SetCount; i++) {
        const EmitterSetWork& set = m_Sets[i];
        if (!set.m_IsUsed || set.GetGroup() != group || !set.m_IsDraw) {
            continue;
        }
        ForEachDrawn(set, [&](const EmitterWork& emitter) {
            const u32 path = static_cast<u32>(emitter.m_DrawViewFlag);
            const DrawPathFlag flag = path < 32 ? 1u << path : 0;
            drawn |= flag;
            usesColor |= UsesSceneColor(emitter.GetFile()) ? flag : 0;
            usesDepth |= UsesSceneDepth(emitter.GetFile()) ? flag : 0;
        });
    }
    for (s32 i = 0; i < m_System->m_ProcessingCount; i++) {
        m_Flags[i].m_RenderingFlags[group] = drawn;
        m_Flags[i].m_CustomShaderFlags[group] = usesColor;
        m_Flags[i].m_CustomActionFlags[group] = usesDepth;
    }
}

}  // namespace detail

using detail::GetWork;
using detail::SystemWork;

bool CallbackReturnsTrue(void* arg) { return true; }

System::System(const Config& config) {
    // Everything the game or the library reads is set here; the padding too, so that nothing depends on old memory.
    void* start = &m_ProcessingCount;
    memset(start, 0, reinterpret_cast<u8*>(this) + sizeof(*this) - static_cast<u8*>(start));
    SystemWork* work = detail::Allocate<SystemWork>(config.m_pSystemHeap, 1);
    *detail::GetWorkSlot(this) = work;
    static Resource* const NoResources[1] = {};
    static ProcessingFlags noFlags;
    m_pResources = const_cast<Resource**>(NoResources);
    m_pProcessingFlags = &noFlags;
    if (work != nullptr && !work->Initialize(this, config)) {
        work->Finalize();
        config.m_pSystemHeap->Free(work);
        *detail::GetWorkSlot(this) = nullptr;
        m_ProcessingCount = 0;
    }
}

System::~System() {
    if (SystemWork* work = GetWork(this)) {
        Heap* heap = work->m_SystemHeap;
        work->Finalize();
        heap->Free(work);
        *detail::GetWorkSlot(this) = nullptr;
    }
}

bool System::EntryResource(Heap* heap, void* binary, s32 resourceId, bool delayCompile, Resource* residentResource) {
    SystemWork* work = GetWork(this);
    detail::ResourceFile* resource = work != nullptr ? work->GetResource(resourceId) : nullptr;
    if (resource == nullptr || heap == nullptr) {
        return false;
    }
    if (resource->m_IsSetup) {
        ClearResource(heap, resourceId);
    }
    const bool isComplete = resource->Setup(heap, binary);
    detail::PrepareSamplers(work, *resource);
    return isComplete;
}

void System::ClearResource(Heap* heap, s32 resourceId) {
    SystemWork* work = GetWork(this);
    detail::ResourceFile* resource = work != nullptr ? work->GetResource(resourceId) : nullptr;
    if (resource == nullptr || !resource->m_IsSetup) {
        return;
    }
    // Sets made from it would go on reading it.
    for (s32 i = 0; i < work->GetSetCount(); i++) {
        detail::EmitterSetWork* set = work->GetSet(i);
        if (set->m_IsUsed && set->m_ResourceId == resourceId) {
            work->FreeSet(set);
        }
    }
    resource->Clear(heap);
}

s32 System::SearchEmitterSetId(const char* name, s32 resourceId) const {
    const SystemWork* work = GetWork(this);
    const detail::ResourceFile* resource = work != nullptr ? work->GetResource(resourceId) : nullptr;
    return resource != nullptr ? resource->FindSet(name) : -1;
}

bool System::CreateEmitterSetId(Handle* handle, s32 emitterSetId, s32 resourceId, s32 groupId, void*, bool) {
    SystemWork* work = GetWork(this);
    const detail::ResourceFile* resource = work != nullptr ? work->GetResource(resourceId) : nullptr;
    const detail::EmitterSetFile* file = resource != nullptr ? resource->GetSet(emitterSetId) : nullptr;
    if (handle == nullptr || file == nullptr || groupId < 0 || groupId >= detail::GroupCount) {
        return false;
    }
    detail::EmitterSetWork* set = work->CreateSet(file, resourceId, groupId);
    if (set == nullptr) {
        return false;
    }
    handle->m_pEmitterSet = set;
    handle->m_EmitterSetCreateId = set->m_CreateId;
    return true;
}

void System::BeginFrame() {
    if (SystemWork* work = GetWork(this)) {
        detail::BeginGraphicsFrame(work);
    }
}

void System::Calculate(s32 groupId, f32 frameRate, BufferSwapMode mode) {
    SystemWork* work = GetWork(this);
    if (work == nullptr) {
        return;
    }
    for (s32 i = 0; i < work->GetSetCount(); i++) {
        detail::EmitterSetWork* set = work->GetSet(i);
        if (!set->m_IsUsed || (groupId >= 0 && set->GetGroup() != groupId)) {
            continue;
        }
        if (set->m_IsCalc) {
            set->Calculate(frameRate);
        }
        if (set->IsKilled() || set->m_EmitterCount <= 0) {
            work->FreeSet(set);
        }
    }
    for (s32 group = groupId >= 0 ? groupId : 0; group < (groupId >= 0 ? groupId + 1 : detail::GroupCount); group++) {
        work->UpdateFlags(group);
    }
    // The particles of all emitters are moved here, so nothing is left for a compute pass.
    m_HasStreamOutEmitter = false;
}

void System::Calculate(s32 groupId, f32 frameRate, bool swapBuffer) {
    Calculate(groupId, frameRate, static_cast<BufferSwapMode>(swapBuffer));
}

void System::DispatchStreamOutEmitters(nn::gfx::CommandBuffer* pCommandBuffer, void* pUserParam, DrawPathFlag flag) {}

}  // namespace vfx
}  // namespace nn
