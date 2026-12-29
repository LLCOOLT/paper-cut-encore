#pragma once
// What a command buffer of the game is made of: a list of small records, written by any thread and turned into Vulkan
// commands when it is submitted. State is kept by the renderer, not by the list, because on the console it lives in
// the GPU: it goes on from one command buffer to the next, into nested ones and out of them again.

#include <new>
#include <string.h>

#include <vector>

#include "ref.h"
#include "shader.h"
#include "texture.h"

namespace pce {
namespace vk {

struct DescriptorPool;

enum class Op : uint16_t {
    SetDescriptorPool,
    SetRenderTargets,
    ClearTarget,         // of the targets that are set
    ClearDepthStencil,   // the same
    ClearTexture,        // a texture that need not be a target
    BindBlend,
    BindColorState,
    BindChannelMask,
    BindDepthStencil,
    BindPolygon,
    SetBlendColor,
    SetStencil,
    SetViewport,
    SetScissor,
    SetLineWidth,
    SetDepthClamp,
    SetDepthBias,
    SetConservativeRaster,
    SetConservativeDilate,
    SetPatchSize,
    SetTessellationLevels,
    BindProgram,
    BindVertexLayout,
    BindVertexBuffer,
    BindUniformBuffer,
    BindStorageBuffer,
    BindTexture,
    BindImage,
    Draw,
    DrawIndexed,
    Dispatch,
    CopyTexture,
    CopyBufferToTexture,
    CopyTextureToBuffer,
    Barrier,
    Call,
    BeginQuery,
    EndQuery,
    Marker,
    Look,  // the pass of pce/look.h
};

struct Region {
    int32_t x, y, z;
    int32_t width, height, depth;
};

// The records. The state ones hold the NVN objects' bits as they are (state_bits.h).
struct CmdDescriptorPool { DescriptorPool* pool; };
struct CmdRenderTargets {
    uint32_t count;
    Texture* colors[8];
    ViewDescription colorViews[8];
    Texture* depth;
    ViewDescription depthView;
};
enum class ClearKind : uint32_t { Float, Int, Uint };
struct CmdClearTarget { uint32_t index; ClearKind kind; uint32_t mask; uint32_t value[4]; };
struct CmdClearDepthStencil { float depth; int32_t stencil; uint8_t clearsDepth; uint8_t stencilMask; };
struct CmdClearTexture {
    Texture* texture;
    ViewDescription view;
    float color[4];  // for depth-stencil textures: the depth, then the stencil value
};
struct CmdBlend { uint64_t bits; };  // the target's index is in the bits
struct CmdWord { uint32_t value; };
struct CmdDepthStencil { uint64_t bits; };
struct CmdFloats { float value[4]; };
struct CmdTessellationLevels { uint32_t first; uint32_t count; float levels[4]; };  // outer 0-3, inner 4-5
struct CmdStencil { uint8_t faces; uint8_t what; uint8_t value; };  // what: 0 read mask, 1 write mask, 2 reference
struct CmdViewport { float x, y, width, height, nearDepth, farDepth; };
struct CmdScissor { int32_t x, y, width, height; };
struct CmdProgram { uint32_t stages; ShaderProgram* program; };
struct VertexAttribute { uint32_t format; uint16_t offset; uint8_t buffer; uint8_t location; };
struct CmdVertexLayout {
    uint32_t attributeCount;
    uint32_t bufferCount;
    VertexAttribute attributes[16];
    uint32_t strides[16];
    uint32_t divisors[16];
};
struct CmdBuffer { uint8_t stage; uint8_t slot; uint64_t address; uint64_t size; };
struct CmdTexture { uint8_t stage; uint8_t slot; uint64_t handle; };
struct CmdDraw { uint8_t topology; int32_t first; int32_t count; int32_t instances; int32_t firstInstance; };
struct CmdDrawIndexed {
    uint8_t topology;
    uint8_t indexBytes;
    int32_t count;
    int32_t baseVertex;
    int32_t instances;
    int32_t firstInstance;
    uint64_t address;
};
struct CmdDispatch { int32_t x, y, z; };
struct CmdCopyTexture {
    Texture* from;
    Texture* to;
    ViewDescription fromView, toView;
    Region fromRegion, toRegion;
    uint32_t isLinear;
};
struct CmdCopyBuffer {
    Texture* texture;
    ViewDescription view;
    Region region;
    uint64_t address;
    uint32_t rowTexels;  // 0: as wide as the region
    uint32_t imageRows;
};
class CommandStream;
struct CmdCall { CommandStream* stream; };
struct CmdQuery { uint32_t target; uint64_t address; };
struct CmdMarker { char text[56]; };
/** What the look's shader reads, laid out for it (shaders/look.glsl). */
struct LookData {
    static const uint32_t GLASSES_LIMIT = 64;
    float inverse[4][4];
    float eye[4];      // and the target's distance
    float forward[4];
    float light[4];    // and the weight
    float shadow[4];   // and the saturation
    float lift[4];     // and the haze
    float glow[4];     // and its amount
    float sky[4];      // and its amount
    float misc[4];     // how much bright lamps keep their colour, the stars, the share of what is near
    int32_t size[4];   // width, height, the number of glasses, whether it is a forest
    float glasses[GLASSES_LIMIT][3][4];
    float onto[4][4];     // from the world to the screen
    float corners[4];     // the shade where things meet: strength, reach
    float rim[4];         // the edge light: strength, the way to the lamp on the screen, width
    float rimColor[4];    // and how far away it has faded out
    float blur[4];        // the largest blur, how far away it is sharp
    float grade[4];       // the area's colours: amount, saturation, contrast
    float darkTint[4], lightTint[4];
    float toLamp[4];      // the way to the main light in the world, and how strong its contact shadows are
    float soft[4];        // the soft light: shade, reach, bounce, how thick things are taken to be
    float softSteps[4];   // rays, steps of each, steps of the contact shadow and its length
};
struct CmdLook {
    Texture* target;
    Texture* depth;
    LookData data;
};

class CommandStream : public RefCounted {
public:
    struct Header {
        Op op;
        uint16_t words;  // of the record, without the header
    };

    template <class T>
    T& Push(Op op) {
        const size_t words = (sizeof(T) + 7) / 8;
        size_t at = m_Words.size();
        m_Words.resize(at + 1 + words);
        *reinterpret_cast<Header*>(&m_Words[at]) = Header{op, static_cast<uint16_t>(words)};
        return *new (&m_Words[at + 1]) T();
    }
    /** Keeps `object` alive as long as the commands. */
    void Keep(const RefCounted* object) {
        if (object != nullptr && (m_Kept.empty() || m_Kept.back().get() != object)) {
            m_Kept.emplace_back(const_cast<RefCounted*>(object));
        }
    }
    void Clear() {
        m_Words.clear();
        m_Kept.clear();
    }
    const uint64_t* Begin() const { return m_Words.data(); }
    const uint64_t* End() const { return m_Words.data() + m_Words.size(); }

private:
    std::vector<uint64_t> m_Words;
    std::vector<Ref<RefCounted>> m_Kept;
};

}  // namespace vk
}  // namespace pce
