// The defaults of nn::gfx's descriptions. The game's headers give the places of the fields it sets; the others are
// reserved here and zero.

#include <string.h>

#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_Initialize.h"
#include "nn/gfx/gfx_Sampler.h"
#include "nn/gfx/gfx_State.h"
#include "nn/gfx/gfx_Texture.h"

namespace nn {
namespace gfx {

template <class T>
static uint8_t* Clear(T* info) {
    memset(static_cast<void*>(info), 0, sizeof(T));
    return reinterpret_cast<uint8_t*>(info);
}
template <class T>
static void Put(uint8_t* info, size_t offset, T value) {
    memcpy(info + offset, &value, sizeof(value));
}

void Initialize() {}

void DeviceInfo::SetDefault() { Clear(this); }
void FenceInfo::SetDefault() { Clear(this); }
void SemaphoreInfo::SetDefault() { Clear(this); }

void SwapChainInfo::SetDefault() {
    Clear(this);
    SetBufferCount(2);
    SetFormat(ImageFormat_R8_G8_B8_A8_Unorm);
    SetWidth(1280);
    SetHeight(720);
}

void DescriptorPoolInfo::SetDefault() { Clear(this); }

void MemoryPoolInfo::SetDefault() {
    Clear(this);
    SetMemoryPoolProperty(MemoryPoolProperty_CpuCached | MemoryPoolProperty_GpuCached);
}

void CommandBufferInfo::SetDefault() {
    Clear(this);
    SetCommandBufferType(CommandBufferType_Direct);
    SetQueueCapability(QueueCapability_Graphics | QueueCapability_Compute | QueueCapability_Copy);
}

void BufferInfo::SetDefault() { Clear(this); }

void SamplerInfo::SetDefault() {
    Clear(this);
    SetAddressU(TextureAddressMode_ClampToEdge);
    SetAddressV(TextureAddressMode_ClampToEdge);
    SetAddressW(TextureAddressMode_ClampToEdge);
    SetComparisonFunction(ComparisonFunction_Never);
    SetBorderColorType(TextureBorderColorType_White);
    SetMaxAnisotropy(1);
    SetFilterMode(FilterMode_MinLinear_MagLinear_MipLinear);
    m_MinLod = -1000.0f;
    m_MaxLod = 1000.0f;
}

// --- Textures ---

void TextureInfo::SetDefault() {
    Clear(this);
    SetImageStorageDimension(ImageStorageDimension_2d);
    SetWidth(1);
    SetHeight(1);
    SetDepth(1);
    SetMipCount(1);
    m_MultisampleCount = 1;
}

void TextureViewInfo::SetDefault() {
    Clear(this);
    SetImageDimension(ImageDimension_2d);
    SetChannelMapping(static_cast<ChannelMapping>(2), static_cast<ChannelMapping>(3), static_cast<ChannelMapping>(4),
                      static_cast<ChannelMapping>(5));
    EditSubresourceRange().EditMipRange().SetMipCount(1);
    EditSubresourceRange().EditArrayRange().SetArrayLength(1);
}

static void SetTargetViewDefault(TargetViewInfo* info) {
    Clear(info);
    info->SetImageDimension(ImageDimension_2d);
    info->SetArrayRange(0, 1);
}
void ColorTargetViewInfo::SetDefault() { SetTargetViewDefault(this); }
void DepthStencilViewInfo::SetDefault() { SetTargetViewDefault(this); }

void TextureSubresource::SetDefault() { Clear(this); }

void TextureCopyRegion::SetDefault() {
    Clear(this);
    SetWidth(1);
    SetHeight(1);
    SetDepth(1);
    SetArrayLength(1);
}

void BufferTextureCopyRegion::SetDefault() {
    Clear(this);
    m_TextureCopyRegion.SetDefault();
}

// --- States ---

void VertexAttributeStateInfo::SetDefault() {
    Clear(this);
    SetShaderSlot(-1);
}
void VertexBufferStateInfo::SetDefault() { Clear(this); }
void VertexStateInfo::SetDefault() { Clear(this); }

void BlendTargetStateInfo::SetDefault() {
    Clear(this);
    SetSourceColorBlendFactor(BlendFactor_One);
    SetSourceAlphaBlendFactor(BlendFactor_One);
    SetChannelMask(ChannelMask_All);
}
void BlendStateInfo::SetDefault() {
    Clear(this);
    SetLogicOperation(5);  // "no operation"
}

void RasterizerStateInfo::SetDefault() {
    Clear(this);
    SetFillMode(FillMode_Solid);
    SetFrontFace(static_cast<FrontFace>(0));  // counter-clockwise
    SetCullMode(CullMode_Back);
    SetPrimitiveTopologyType(PrimitiveTopologyType_Triangle);
    SetDepthClipEnabled(true);
}

void StencilStateInfo::SetDefault() {
    Clear(this);
    SetComparisonFunction(ComparisonFunction_Always);
}
void DepthStencilStateInfo::SetDefault() {
    Clear(this);
    SetDepthComparisonFunction(ComparisonFunction_Less);
    SetDepthWriteEnabled(true);
    SetStencilReadMask(0xff);
    SetStencilWriteMask(0xff);
    EditFrontStencilStateInfo().SetDefault();
    EditBackStencilStateInfo().SetDefault();
}

void ViewportStateInfo::SetDefault() {
    uint8_t* info = Clear(this);
    Put(info, 0x10, 0.0f);  // the depth range
    Put(info, 0x14, 1.0f);
}
void ScissorStateInfo::SetDefault() { Clear(this); }
void ViewportScissorStateInfo::SetDefault() { Clear(this); }

}  // namespace gfx
}  // namespace nn
