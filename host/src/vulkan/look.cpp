#include "look.h"

#include <iterator>

#include "look_spirv.h"

namespace pce {
namespace vk {

namespace {
const uint32_t GROUP_SIZE = 8;  // the shader's
const uint32_t BINDINGS = 4;
const VkDescriptorType TYPES[BINDINGS] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                          VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER};
static_assert(sizeof(LookData) % 16 == 0 && sizeof(LookData) <= 65536, "fits in a uniform buffer and in one update");
}  // namespace

bool Looker::Prepare() {
    if (m_Pipeline != VK_NULL_HANDLE || m_HasFailed) {
        return !m_HasFailed;
    }
    Renderer& renderer = Renderer::Get();
    VkDevice device = renderer.device.device;
    m_HasFailed = true;
    m_Module = renderer.shaders.Make(STAGE_COMPUTE, std::vector<uint32_t>(std::begin(LOOK_COMPUTE), std::end(LOOK_COMPUTE)));
    if (m_Module == nullptr) {
        return false;
    }
    VkDescriptorSetLayoutBinding bindings[BINDINGS] = {};
    for (uint32_t i = 0; i < BINDINGS; i++) {
        bindings[i].binding = i;
        bindings[i].descriptorType = TYPES[i];
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo set = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.bindingCount = BINDINGS;
    set.pBindings = bindings;
    Check(vkCreateDescriptorSetLayout(device, &set, nullptr, &m_SetLayout), "vkCreateDescriptorSetLayout");
    VkPipelineLayoutCreateInfo layout = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &m_SetLayout;
    Check(vkCreatePipelineLayout(device, &layout, nullptr, &m_Layout), "vkCreatePipelineLayout");
    VkComputePipelineCreateInfo info = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = m_Module->module;
    info.stage.pName = "main";
    info.layout = m_Layout;
    if (vkCreateComputePipelines(device, renderer.m_PipelineCache, 1, &info, nullptr, &m_Pipeline) != VK_SUCCESS) {
        Log("No pipeline for the look of the scenes");
        return false;
    }
    m_Data = renderer.device.CreateBuffer(sizeof(LookData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
    m_HasFailed = false;
    return true;
}

void Looker::Draw(const CmdLook& look) {
    Renderer& renderer = Renderer::Get();
    Texture* target = renderer.Seen(look.target);
    Texture* depth = renderer.Seen(look.depth);
    if (target == nullptr || depth == nullptr || !target->Prepare() || !depth->Prepare() || !Prepare()) {
        return;
    }
    if (target->imageFormat != VK_FORMAT_A2B10G10R10_UNORM_PACK32 || target->description.samples > 1 ||
        depth->description.samples > 1) {
        LogOnce(0xb100000001, "The scene's picture has a format that its look cannot be drawn to");
        return;
    }
    const uint32_t width = target->Width(0), height = target->Height(0);
    if (!m_Copy || m_Copy->Width(0) != width || m_Copy->Height(0) != height) {
        TextureDescription description;
        description.format = target->description.format;
        description.width = width;
        description.height = height;
        Texture* copy = new Texture(description, nullptr, false);
        copy->name = "scene before its look";
        m_Copy = Ref<Texture>(copy);
        copy->Release();
    }
    if (!m_Copy->Prepare() || m_Data.buffer == VK_NULL_HANDLE ||
        (target->usage & VK_IMAGE_USAGE_STORAGE_BIT) == 0 ||
        (m_Copy->usage & VK_IMAGE_USAGE_SAMPLED_BIT) == 0) {
        return;
    }
    SamplerDescription nearest;
    const ViewDescription whole;
    const VkSampler sampler = renderer.GetSampler(nearest);
    const VkDescriptorImageInfo images[3] = {
        {sampler, m_Copy->GetView(whole, Texture::USE_SAMPLED, VK_IMAGE_VIEW_TYPE_2D), VK_IMAGE_LAYOUT_GENERAL},
        {sampler, depth->GetView(whole, Texture::USE_SAMPLED, VK_IMAGE_VIEW_TYPE_2D), VK_IMAGE_LAYOUT_GENERAL},
        {VK_NULL_HANDLE, target->GetView(whole, Texture::USE_STORAGE, VK_IMAGE_VIEW_TYPE_2D), VK_IMAGE_LAYOUT_GENERAL},
    };
    for (const VkDescriptorImageInfo& image : images) {
        if (image.imageView == VK_NULL_HANDLE) {
            return;
        }
    }

    renderer.Synchronize();  // also ends the render pass
    VkCommandBuffer commands = renderer.m_Context->commands;
    VkImageCopy copy = {};
    copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.extent = {width, height, 1};
    vkCmdCopyImage(commands, target->image, VK_IMAGE_LAYOUT_GENERAL, m_Copy->image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
    VkDescriptorBufferInfo buffer = {m_Data.buffer, 0, sizeof(LookData)};
    if (renderer.m_Recording != nullptr) {
        const BufferPlace place = renderer.Locate(reinterpret_cast<uint64_t>(&look.data), sizeof(LookData));
        buffer.buffer = place.buffer;
        buffer.offset = place.offset;
    } else {
        vkCmdUpdateBuffer(commands, m_Data.buffer, 0, sizeof(LookData), &look.data);
    }
    Renderer::MemoryBarrier(commands);

    const VkDescriptorSet set = renderer.AllocateSet(m_SetLayout);
    VkWriteDescriptorSet writes[BINDINGS];
    for (uint32_t i = 0; i < BINDINGS; i++) {
        writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = TYPES[i];
        if (i < 3) {
            writes[i].pImageInfo = &images[i];
        } else {
            writes[i].pBufferInfo = &buffer;
        }
    }
    vkUpdateDescriptorSets(renderer.device.device, BINDINGS, writes, 0, nullptr);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, m_Pipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, m_Layout, 0, 1, &set, 0, nullptr);
    vkCmdDispatch(commands, (width + GROUP_SIZE - 1) / GROUP_SIZE, (height + GROUP_SIZE - 1) / GROUP_SIZE, 1);
    renderer.m_NeedsBarrier = true;
    // The game's own compute shaders bind everything again.
    renderer.m_ComputeDirty = true;
    renderer.m_ComputeSets = ~0u;
}

void Looker::Destroy() {
    Device& device = Renderer::Get().device;
    m_Copy = Ref<Texture>();
    device.DestroyBuffer(m_Data);
    vkDestroyPipeline(device.device, m_Pipeline, nullptr);
    vkDestroyPipelineLayout(device.device, m_Layout, nullptr);
    vkDestroyDescriptorSetLayout(device.device, m_SetLayout, nullptr);
    if (m_Module != nullptr) {
        vkDestroyShaderModule(device.device, m_Module->module, nullptr);
        m_Module.reset();
    }
    m_Pipeline = VK_NULL_HANDLE;
    m_Layout = VK_NULL_HANDLE;
    m_SetLayout = VK_NULL_HANDLE;
}

}  // namespace vk
}  // namespace pce
