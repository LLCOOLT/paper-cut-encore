#pragma once
// Turns the game's command lists into Vulkan commands and submits them. One lock guards all of it: whoever submits,
// presents, or reads texels back holds it. Recording command lists needs no lock.

#include <array>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "commands.h"
#include "device.h"
#include "jobs.h"
#include "memory.h"
#include "pce/gfx.h"
#include "shader.h"
#include "texture.h"

namespace pce {
namespace vk {

/** What an NVNsampler holds. The enumerations are NVN's where the game passes them from one sampler to another. */
struct SamplerDescription {
    uint8_t minFilter = 0;  // 0 nearest, 1 linear, 2-5: with mip levels (+2 nearest level, +4 between levels)
    uint8_t magFilter = 0;
    uint8_t wrap[3] = {2, 2, 2};  // VkSamplerAddressMode
    uint8_t compares = 0;
    uint8_t compareFunction = 1;  // VkCompareOp
    uint8_t reduction = 0;        // VkSamplerReductionMode
    float minLod = -1000.0f;
    float maxLod = 1000.0f;
    float lodBias = 0.0f;
    float maxAnisotropy = 1.0f;
    float border[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(SamplerDescription) <= 0x40, "fits in an NVNsampler");

/** The game's descriptor pool: textures (and images) or samplers by index. */
struct DescriptorPool : RefCounted {
    struct TextureSlot {
        Ref<Texture> texture;
        ViewDescription view;
    };
    bool isSamplers = false;
    std::mutex mutex;
    std::vector<TextureSlot> textures;
    std::vector<VkSampler> samplers;
    std::atomic<uint32_t> version{1};  // goes up with every change
};

/** The pictures of a swap chain, and what of them is shown. */
struct ScanBuffers {
    std::vector<Ref<Texture>> textures;
    int next = 0;
    int acquired = 0;
    Region crop = {};
};

/** The sizes of the shaders' tables (Mapping in tools/shaders/tool/Translation.cs). */
static const uint32_t TEXTURE_TABLE_SIZE = 0x8100, SAMPLER_TABLE_SIZE = 0x200;

class Finisher;
class Looker;
class Presenter;
class Replayer;
struct TheatreFrame;

class Renderer {
public:
    static Renderer& Get();

    /** Makes the device if there is none; false when there is no usable graphics card. */
    bool Initialize();
    void Shutdown();
    /** Nothing is shown any more until there is another window, and the old one can go. */
    void LeaveWindow();

    /** Runs `action` when the GPU is done with everything that is recorded now. Any thread. */
    void Defer(std::function<void()> action);

    /** Runs the commands; the result is what Wait takes. */
    uint64_t Submit(const CommandStream& stream);
    /** False when `serial` is not done after `nanoseconds`. */
    bool Wait(uint64_t serial, uint64_t nanoseconds);
    void WaitIdle();
    /** Nothing runs again that names memory which is about to go. */
    void LetGo();

    void WriteTexels(Texture* texture, const ViewDescription& view, const Region& region, const void* data);
    void ReadTexels(Texture* texture, const ViewDescription& view, const Region& region, void* data);
    bool Capture(Texture* texture, int level, int layer, gfx::Picture* out);
    void Present(ScanBuffers& buffers, int interval);
    bool CapturePresented(gfx::Picture* out);

    VkSampler GetSampler(const SamplerDescription& description);

    /** pce/display.h's SetTextureSampling, for what is drawn from the next picture on. Any thread. */
    void SetSampling(float anisotropy, float lodBias, bool hasPixels);

    /** The game asked for a handle of the texture with this index: shaders may use it without a binding. Any thread. */
    void NoteTextureHandle(uint32_t texture);
    /** With small tables: the handle that stands for this texture and sampler there. */
    uint64_t MakeSmallHandle(uint32_t texture, uint32_t sampler);

    // For the texture and memory parts, which are called while the lock is held.
    void FillNewTexture(Texture* texture);
    void UploadBuffer(VkBuffer buffer, VkDeviceSize offset, const void* data, VkDeviceSize size);

    Device device;
    Memory memory;
    std::mutex submitMutex;  // guards vkQueueSubmit2 / acquire / present against background drain (never hold across RunOnMainThread)
    ShaderLibrary shaders;
    gfx::ShaderSource shaderSource;
    gfx::Options options;
    gfx::Statistics GetStatistics();

    /** Counts the time of its life as waiting for the card. */
    class WaitTime {
    public:
        explicit WaitTime(Renderer* renderer) : m_Renderer(renderer), m_Start(std::chrono::steady_clock::now()) {}
        ~WaitTime() {
            m_Renderer->waitedMicroseconds += static_cast<uint32_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - m_Start).count());
        }

    private:
        Renderer* m_Renderer;
        std::chrono::steady_clock::time_point m_Start;
    };
    std::atomic<uint32_t> waitedMicroseconds{0};  // in this frame, by any thread
    // Set by the window's thread, without the lock: it must not wait for a thread that waits for the window.
    std::atomic<void*> window{nullptr};
    std::atomic<bool> windowResized{false};

private:
    friend class Finisher;
    friend class Looker;
    friend class Presenter;
    friend class Replayer;
    friend struct TheatreFrame;

    /** A piece of memory the CPU fills and a copy command reads (or the other way round). */
    struct Staging {
        VkBuffer buffer;
        VkDeviceSize offset;
        uint8_t* mapped;
    };
    struct Upload {
        enum Kind { FILL, CLEAR, TEXELS, BUFFER } kind;
        Ref<Texture> texture;
        Staging staging;
        std::vector<VkBufferImageCopy> copies;
        VkBuffer buffer;
        VkDeviceSize offset, size;
    };
    struct QueryResult {
        uint64_t address;
        uint32_t first, count;
    };
    /** The descriptor sets for textures by handle, and what they hold (tables.cpp). */
    struct Tables {
        struct Entry {
            uint64_t texture = 0;  // Texture::id
            ViewDescription view;
        };
        VkDescriptorPool pool = VK_NULL_HANDLE;
        VkDescriptorSet sets[2] = {};  // textures, samplers
        std::vector<Entry> entries;
        Ref<DescriptorPool> textures, samplers;  // as they were with these versions
        uint32_t textureVersion = 0, samplerVersion = 0, handled = 0;
        bool hasSamplers = false;
        // The small ones, one set of the context's own pools for both; null when it has to be made.
        VkDescriptorSet small = VK_NULL_HANDLE;
        std::vector<VkDescriptorImageInfo> written;
        uint32_t smallChanges = 0;  // of the numbers, as they were then
    };
    /** What one submission uses until the GPU is done with it. */
    struct Context {
        uint64_t serial = 0;
        VkCommandPool commandPool = VK_NULL_HANDLE;
        VkCommandBuffer uploadCommands = VK_NULL_HANDLE;
        VkCommandBuffer commands = VK_NULL_HANDLE;
        std::vector<VkDescriptorPool> descriptorPools;
        size_t usedPools = 0;
        std::vector<Buffer> staging;
        std::unordered_map<uint64_t, VkDescriptorSet> sets;
        Tables tables;
        VkQueryPool queries = VK_NULL_HANDLE;
        uint32_t usedQueries = 0;
        std::vector<QueryResult> results;
    };

    struct BoundBuffer {
        uint64_t address = 0;
        uint64_t size = 0;
        uint64_t serial = 0;  // of the submission in which the game last bound it
    };
    /** The state of the console's GPU, as far as the commands set it. */
    struct State {
        Ref<DescriptorPool> textures, samplers;
        uint32_t targetCount = 0;
        Ref<Texture> colors[8];
        ViewDescription colorViews[8];
        Ref<Texture> depth;
        ViewDescription depthView;
        uint64_t blend[8];
        uint32_t colorState = 0;
        uint32_t channelMask = ~0u;
        uint64_t depthStencil;
        uint32_t polygon;
        float blendColor[4] = {};
        uint8_t stencil[3][2] = {{0xff, 0xff}, {0xff, 0xff}, {0, 0}};  // read mask, write mask, reference; front, back
        CmdViewport viewport = {0, 0, 1, 1, 0, 1};
        CmdScissor scissor = {0, 0, 0x7fffffff, 0x7fffffff};
        float lineWidth = 1.0f;
        bool depthClamp = false;
        float depthBias[3] = {};  // constant, clamp, slope
        bool conservative = false;
        float dilate = 0.0f;
        uint32_t patchSize = 3;
        Ref<ShaderProgram> programs[STAGE_COUNT];
        CmdVertexLayout layout = {};
        BoundBuffer vertexBuffers[16];
        BoundBuffer uniforms[STAGE_COUNT][16];
        BoundBuffer storage[STAGE_COUNT][16];
        uint64_t textureHandles[STAGE_COUNT][32];
        uint64_t imageHandles[STAGE_COUNT][8];
        State();
    };

    /** The descriptor set layouts and pipeline layout for a combination of modules. */
    struct Program {
        std::array<const ShaderModule*, STAGE_COUNT> modules;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        struct Set {
            VkDescriptorSetLayout layout = VK_NULL_HANDLE;
            std::vector<ShaderBinding> bindings;
        };
        Set sets[6];
        int setCount = 0;
        bool usesTables = false;  // sets 4 and 5, or the small ones in set 3; their layouts belong to the renderer
        VkPipeline compute = VK_NULL_HANDLE;
    };
    struct PipelineKey {
        uint64_t modules[5];
        uint64_t blend[8];
        VkFormat colors[8];
        VkFormat depth;
        uint32_t colorCount;
        uint32_t channelMask;
        uint32_t colorState;
        uint32_t topologyClass;
        uint32_t polygonMode;
        uint32_t depthClamp;
        uint32_t conservative;
        float dilate;
        uint32_t patchSize;
        uint32_t attributeCount;
        uint32_t samples;
        uint32_t divisors;  // a bit for each buffer that steps by instance
        uint32_t padding;
        uint32_t strides[16];  // zeros where the stride is set with the buffer (Device::hasDynamicStride)
        VertexAttribute attributes[16];
    };
    struct BytesHash {
        size_t operator()(const PipelineKey& key) const;
        size_t operator()(const std::array<const ShaderModule*, STAGE_COUNT>& key) const;
        size_t operator()(const SamplerDescription& key) const;
    };
    struct BytesEqual {
        template <class T>
        bool operator()(const T& a, const T& b) const {
            return __builtin_memcmp(&a, &b, sizeof(T)) == 0;
        }
    };

    enum Dirty {
        DIRTY_VIEWPORT = 1 << 0,
        DIRTY_RASTER = 1 << 1,
        DIRTY_DEPTH_STENCIL = 1 << 2,
        DIRTY_STENCIL_VALUES = 1 << 3,
        DIRTY_BLEND_COLOR = 1 << 4,
        DIRTY_VERTEX_BUFFERS = 1 << 5,
        DIRTY_PIPELINE = 1 << 6,
        DIRTY_PROGRAM = 1 << 7,
        DIRTY_ALL = 0xff,
    };

    /** `isKept`: the commands will be submitted more than once, by the Replayer. */
    Context& Begin(bool isKept = false);
    uint64_t End(VkSemaphore wait = VK_NULL_HANDLE, VkSemaphore signal = VK_NULL_HANDLE, const VkCommandBuffer* more = nullptr,
                 uint32_t moreCount = 0);
    /** Where a command finds the bytes at `address`, and the texture it gets for `texture`: others while the Replayer records. */
    BufferPlace Locate(uint64_t address, uint64_t size, bool isWritten = false);
    Texture* Seen(Texture* texture, bool isWritten = false);
    void Collect();
    Staging AllocateStaging(VkDeviceSize size, VkDeviceSize alignment = 16);
    void RecordUploads(VkCommandBuffer commands);
    void Execute(const CommandStream& stream, int depth);

    static void MemoryBarrier(VkCommandBuffer commands, bool toHost = false);
    /** Makes what follows see everything written before it. Ends the render pass. */
    void Synchronize();
    void FlushPendingClears();
    void SavePipelineCache();
    void WritePipelineCacheBytes(std::vector<uint8_t> data) const;
    bool BeginPass();
    void EndPass();
    void BeginQuerySegment();
    void EndQuerySegment();

    void ClearTarget(const CmdClearTarget& clear);
    void ClearDepthStencil(const CmdClearDepthStencil& clear);
    void ClearTexture(const CmdClearTexture& clear);
    void CopyTexture(const CmdCopyTexture& copy);
    void CopyBuffer(const CmdCopyBuffer& copy, bool toTexture);
    void Draw(const CmdDraw& draw);
    void DrawIndexed(const CmdDrawIndexed& draw);
    void ShiftVertexBuffers(int32_t vertices, int32_t instances);
    void Dispatch(const CmdDispatch& dispatch);
    bool PrepareDraw(VkPrimitiveTopology topology);
    void ApplyDynamicState(VkPrimitiveTopology topology);
    Program* FindProgram(bool compute);
    Program* MakeProgram(const std::array<const ShaderModule*, STAGE_COUNT>& modules);
    VkPipeline FindPipeline(Program& program, VkPrimitiveTopology topology);
    VkPipeline BuildPipeline(const PipelineKey& key, Program& program);
    bool BindDescriptors(Program& program, bool compute);
    VkDescriptorSetLayout TableLayout(int which);
    /** Brings the tables of the submission that is recorded up to date with the game's pools. */
    void UpdateTables();
    void CreateDummyImages();
    void DestroyDummyImages();
    VkImageView GetDummyView(VkImageViewType type) const;
    VkDescriptorSet AllocateSet(VkDescriptorSetLayout layout);
    void Skip(uint64_t key, const char* why);
    /** What is bound for a sampler of the game: itself, or its like with the player's sampling. */
    VkSampler Tune(VkSampler sampler);
    void UpdateSampling();

    std::mutex m_Mutex;
    bool m_IsReady = false;
    VkSemaphore m_Timeline = VK_NULL_HANDLE;
    std::atomic<uint64_t> m_NextSerial{1};  // of the submission that is being recorded or comes next
    uint64_t m_DoneSerial = 0;

    std::mutex m_DeferMutex;
    std::vector<std::pair<uint64_t, std::function<void()>>> m_Deferred;

    std::vector<std::unique_ptr<Context>> m_Contexts;
    Context* m_Context = nullptr;  // being recorded
    std::vector<Buffer> m_PendingStaging;
    std::vector<Buffer> m_FreeStaging;
    VkDeviceSize m_StagingUsed = 0;
    std::vector<Upload> m_Uploads;
    Jobs m_Jobs;

    State m_State;
    static const uint32_t QUERY_LIMIT = 256;  // in a submission
    uint32_t m_Dirty = DIRTY_ALL;
    bool m_InPass = false;
    VkExtent2D m_PassExtent = {};
    bool m_NeedsBarrier = false;
    bool m_HasQuery = false;
    bool m_QueryRuns = false;
    QueryResult m_Query = {};
    uint8_t m_PendingClearColors = 0;
    VkClearColorValue m_PendingColorValues[8] = {};
    bool m_PendingClearDepth = false;
    bool m_PendingClearStencil = false;
    VkClearDepthStencilValue m_PendingDepthValue = {};

    std::unordered_map<std::array<const ShaderModule*, STAGE_COUNT>, std::unique_ptr<Program>, BytesHash, BytesEqual> m_Programs;
    std::unordered_map<PipelineKey, VkPipeline, BytesHash, BytesEqual> m_Pipelines;
    std::unordered_map<SamplerDescription, VkSampler, BytesHash, BytesEqual> m_Samplers;
    std::mutex m_SamplerMutex;
    std::atomic<float> m_WantedAnisotropy{0.0f}, m_WantedLodBias{0.0f};
    std::atomic<bool> m_WantsPixels{false};
    float m_Anisotropy = 0.0f, m_LodBias = 0.0f;  // in use
    bool m_HasPixels = false;
    std::unordered_map<VkSampler, VkSampler> m_TunedSamplers;
    uint32_t m_CustomBorders = 0;
    VkPipelineCache m_PipelineCache = VK_NULL_HANDLE;
    uint32_t m_PipelinesBuiltSinceSave = 0;
    std::chrono::steady_clock::time_point m_LastCacheSave;
    VkSampler m_DefaultSampler = VK_NULL_HANDLE;
    void UpdateSmallTables();
    VkDescriptorSetLayout m_TableLayouts[3] = {};  // textures, samplers; both of the small ones
    /** What the numbers in the small tables stand for. */
    struct SmallNumbers {
        std::mutex mutex;
        std::vector<uint32_t> items;                     // by number: the index in the game's pool
        std::vector<uint64_t> asked;                     // by number: when the game last asked for it
        std::unordered_map<uint32_t, uint32_t> numbers;  // by index
        uint64_t clock = 0;
        std::atomic<uint32_t> changes{0};
        uint32_t Get(uint32_t item, uint32_t length);
    };
    SmallNumbers m_SmallTextures, m_SmallSamplers;
    std::atomic<uint64_t> m_HandledTextures[TEXTURE_TABLE_SIZE / 64] = {};  // a bit for each index
    std::atomic<uint32_t> m_HandledCount{0};
    Buffer m_ZeroBuffer;  // for what is not bound
    struct DummyImage {
        VkImage image = VK_NULL_HANDLE;
        Allocation allocation;
    };
    DummyImage m_DummyImage1D, m_DummyImage2D, m_DummyImage3D;
    VkImageView m_DummyViews[7] = {};  // indexed by VkImageViewType (1D, 2D, 3D, Cube, 1DArray, 2DArray, CubeArray)
    std::unique_ptr<ShaderModule> m_ClearModules[4];  // the vertex shader, then one pixel shader for each ClearKind
    Program* m_DrawProgram = nullptr;
    Program* m_ComputeProgram = nullptr;
    VkPipeline m_BoundPipeline = VK_NULL_HANDLE;
    uint32_t m_BoundClass = ~0u;
    VkPrimitiveTopology m_BoundTopology = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    VkDescriptorSet m_BoundGraphicsSets[6] = {};
    VkDescriptorSet m_BoundComputeSets[6] = {};
    VkBuffer m_BoundIndexBuffer = VK_NULL_HANDLE;
    VkDeviceSize m_BoundIndexOffset = 0;
    VkIndexType m_BoundIndexType = VK_INDEX_TYPE_UINT16;
    uint32_t m_DirtyVertexSlots = 0xffffu;
    VkBuffer m_VertexBuffers[17] = {};
    VkDeviceSize m_VertexOffsets[17] = {};
    VkDeviceSize m_VertexSizes[17] = {};
    VkDeviceSize m_VertexStrides[17] = {};
    // Descriptor sets that are out of date, a bit for each number, and the pools' versions they were made with.
    uint32_t m_GraphicsSets = ~0u, m_ComputeSets = ~0u;
    uint32_t m_GraphicsVersions = 0, m_ComputeVersions = 0;
    bool m_ComputeDirty = true;

    gfx::Statistics m_Current = {};
    gfx::Statistics m_Last = {};
    std::unique_ptr<Presenter> m_Presenter;
    std::unique_ptr<Finisher> m_Finisher;
    std::unique_ptr<Looker> m_Looker;
    std::unique_ptr<Replayer> m_Replayer;
    Replayer* m_Recording = nullptr;  // while a frame is recorded a second time
    Ref<Texture> m_Presented;
    Ref<Texture> m_TestWindow;
    Region m_PresentedCrop = {};
};

}  // namespace vk
}  // namespace pce
