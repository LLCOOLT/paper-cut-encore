// Textures that a shader reaches by a handle from its own data (bindless): two large descriptor sets with the same
// indices as the game's descriptor pools. Each submission context has its own pair, so that nothing a running
// submission reads is changed; what differs from the game's pool is written when a draw needs the tables.
//
// The second way, for drivers that can't do that or don't do it right (Device::hasSmallTables): the handles are numbers of
// our own, counted from 0, so that a table is only as long as the game has handles. The shaders are changed for it when they
// are loaded (UseSmallTables in shader.cpp). Both tables lie in one ordinary set, which is made anew when something in it
// changes. That needs four sets and nothing beyond Vulkan 1.0 but the marks for indices that differ between pixels.

#include <algorithm>

#include "renderer.h"

namespace pce {
namespace vk {

// The bindings of the texture set, as in CreateExtraSet of tools/shaders/tool/Translation.cs.
static const VkImageViewType TABLE_TYPES[] = {VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_VIEW_TYPE_CUBE, VK_IMAGE_VIEW_TYPE_2D_ARRAY,
                                              VK_IMAGE_VIEW_TYPE_3D, VK_IMAGE_VIEW_TYPE_CUBE_ARRAY};
static const uint32_t TYPE_COUNT = sizeof(TABLE_TYPES) / sizeof(TABLE_TYPES[0]);

void Renderer::NoteTextureHandle(uint32_t texture) {
    if (texture >= TEXTURE_TABLE_SIZE) {
        LogOnce(0x9800000001, "A texture's handle is outside the table");
        return;
    }
    const uint64_t bit = 1ull << (texture & 63);
    if ((m_HandledTextures[texture / 64].fetch_or(bit) & bit) == 0) {
        m_HandledCount++;
    }
}

uint32_t Renderer::SmallNumbers::Get(uint32_t item, uint32_t length) {
    std::lock_guard<std::mutex> lock(mutex);
    if (items.empty()) {
        // No handle is 0, as in the game: what a shader reads where none was written stands for nothing.
        items.push_back(~0u);
        asked.push_back(~0ull);
    }
    const auto known = numbers.find(item);
    uint32_t number = known != numbers.end() ? known->second : static_cast<uint32_t>(items.size());
    if (known == numbers.end()) {
        if (number < length) {
            items.push_back(item);
            asked.push_back(0);
        } else {
            // The one that the game hasn't asked for the longest.
            number = static_cast<uint32_t>(std::min_element(asked.begin(), asked.end()) - asked.begin());
            LogOnce(0x9800000002, "More handles than a small table has places (%u): the oldest go", length);
            numbers.erase(items[number]);
            items[number] = item;
        }
        numbers[item] = number;
        changes++;
    }
    asked[number] = ++clock;
    return number;
}

uint64_t Renderer::MakeSmallHandle(uint32_t texture, uint32_t sampler) {
    return m_SmallTextures.Get(texture, device.smallTextures) | static_cast<uint64_t>(m_SmallSamplers.Get(sampler, device.smallSamplers)) << 20;
}

/** Brings the context's small tables up to date: another set when anything in them is different. */
void Renderer::UpdateSmallTables() {
    Tables& tables = m_Context->tables;
    DescriptorPool* textures = m_State.textures.get();
    DescriptorPool* samplers = m_State.samplers.get();
    const uint32_t textureVersion = textures != nullptr ? textures->version.load() : 0;
    const uint32_t samplerVersion = samplers != nullptr ? samplers->version.load() : 0;
    const uint32_t changes = m_SmallTextures.changes.load() + m_SmallSamplers.changes.load();
    // (What stands for a texture can be another one each time.)
    if (tables.small != VK_NULL_HANDLE && m_Recording == nullptr && textures == tables.textures.get() && samplers == tables.samplers.get() &&
        textureVersion == tables.textureVersion && samplerVersion == tables.samplerVersion && changes == tables.smallChanges) {
        return;
    }
    tables.textures = m_State.textures;
    tables.samplers = m_State.samplers;
    tables.textureVersion = m_Recording == nullptr ? textureVersion : ~0u;
    tables.samplerVersion = samplerVersion;
    tables.smallChanges = changes;
    const uint32_t textureCount = device.smallTextures, samplerCount = device.smallSamplers;
    std::vector<VkDescriptorImageInfo> infos(2 * textureCount + samplerCount);
    for (uint32_t i = 0; i < textureCount; i++) {
        infos[i] = {VK_NULL_HANDLE, GetDummyView(TABLE_TYPES[0]), VK_IMAGE_LAYOUT_GENERAL};
        infos[textureCount + i] = {VK_NULL_HANDLE, GetDummyView(TABLE_TYPES[1]), VK_IMAGE_LAYOUT_GENERAL};
    }
    for (uint32_t i = 0; i < samplerCount; i++) {
        infos[2 * textureCount + i] = {m_DefaultSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    }
    if (textures != nullptr) {
        std::lock_guard<std::mutex> lock(textures->mutex);
        std::lock_guard<std::mutex> numbers(m_SmallTextures.mutex);
        for (uint32_t i = 0; i < m_SmallTextures.items.size(); i++) {
            const uint32_t index = m_SmallTextures.items[i];
            Texture* texture = index < textures->textures.size() ? Seen(textures->textures[index].texture.get()) : nullptr;
            if (texture == nullptr) {
                continue;
            }
            const ViewDescription& description = textures->textures[index].view;
            for (uint32_t type = 0; type < 2; type++) {
                const VkImageView view = texture->TypeOfView(description) == TABLE_TYPES[type] ? texture->GetView(description, Texture::USE_SAMPLED)
                                                                                             : VK_NULL_HANDLE;
                if (view != VK_NULL_HANDLE) {
                    infos[type * textureCount + i].imageView = view;
                }
            }
        }
    }
    if (samplers != nullptr) {
        std::lock_guard<std::mutex> lock(samplers->mutex);
        std::lock_guard<std::mutex> numbers(m_SmallSamplers.mutex);
        for (uint32_t i = 0; i < m_SmallSamplers.items.size(); i++) {
            const uint32_t index = m_SmallSamplers.items[i];
            if (index < samplers->samplers.size() && samplers->samplers[index] != VK_NULL_HANDLE) {
                infos[2 * textureCount + i].sampler = Tune(samplers->samplers[index]);
            }
        }
    }
    auto isSame = [](const VkDescriptorImageInfo& a, const VkDescriptorImageInfo& b) { return a.sampler == b.sampler && a.imageView == b.imageView; };
    if (tables.small != VK_NULL_HANDLE && std::equal(infos.begin(), infos.end(), tables.written.begin(), tables.written.end(), isSame)) {
        return;
    }
    tables.small = AllocateSet(TableLayout(2));
    VkWriteDescriptorSet writes[3];
    for (uint32_t i = 0; i < 3; i++) {
        writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[i].dstSet = tables.small;
        writes[i].dstBinding = SMALL_TEXTURES_BINDING + i;
        writes[i].descriptorCount = i < 2 ? textureCount : samplerCount;
        writes[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLER;
        writes[i].pImageInfo = &infos[i * textureCount];
    }
    vkUpdateDescriptorSets(device.device, 3, writes, 0, nullptr);
    tables.written.swap(infos);
}

VkDescriptorSetLayout Renderer::TableLayout(int which) {
    VkDescriptorSetLayout& layout = m_TableLayouts[which];
    if (layout != VK_NULL_HANDLE) {
        return layout;
    }
    if (which == 2) {
        const VkDescriptorSetLayoutBinding small[3] = {
            {SMALL_TEXTURES_BINDING, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, device.smallTextures, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {SMALL_TEXTURES_BINDING + 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, device.smallTextures, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {SMALL_SAMPLERS_BINDING, VK_DESCRIPTOR_TYPE_SAMPLER, device.smallSamplers, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount = 3;
        info.pBindings = small;
        Check(vkCreateDescriptorSetLayout(device.device, &info, nullptr, &layout), "vkCreateDescriptorSetLayout");
        return layout;
    }
    VkDescriptorSetLayoutBinding bindings[TYPE_COUNT];
    VkDescriptorBindingFlags flags[TYPE_COUNT];
    const uint32_t count = which == 0 ? TYPE_COUNT : 1;
    for (uint32_t i = 0; i < count; i++) {
        bindings[i] = {i, which == 0 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLER,
                       which == 0 ? TEXTURE_TABLE_SIZE : SAMPLER_TABLE_SIZE, VK_SHADER_STAGE_ALL, nullptr};
        // The set can change after a draw in the same submission was recorded; most of it stays empty.
        flags[i] = VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
    }
    VkDescriptorSetLayoutBindingFlagsCreateInfo flagInfo = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
    flagInfo.bindingCount = count;
    flagInfo.pBindingFlags = flags;
    VkDescriptorSetLayoutCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, &flagInfo};
    info.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    info.bindingCount = count;
    info.pBindings = bindings;
    Check(vkCreateDescriptorSetLayout(device.device, &info, nullptr, &layout), "vkCreateDescriptorSetLayout");
    return layout;
}

void Renderer::UpdateTables() {
    Tables& tables = m_Context->tables;
    if (tables.pool == VK_NULL_HANDLE) {
        const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, TYPE_COUNT * TEXTURE_TABLE_SIZE},
                                              {VK_DESCRIPTOR_TYPE_SAMPLER, SAMPLER_TABLE_SIZE}};
        VkDescriptorPoolCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        info.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
        info.maxSets = 2;
        info.poolSizeCount = 2;
        info.pPoolSizes = sizes;
        Check(vkCreateDescriptorPool(device.device, &info, nullptr, &tables.pool), "vkCreateDescriptorPool");
        const VkDescriptorSetLayout layouts[2] = {TableLayout(0), TableLayout(1)};
        VkDescriptorSetAllocateInfo allocate = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocate.descriptorPool = tables.pool;
        allocate.descriptorSetCount = 2;
        allocate.pSetLayouts = layouts;
        Check(vkAllocateDescriptorSets(device.device, &allocate, tables.sets), "vkAllocateDescriptorSets");
        tables.entries.assign(TEXTURE_TABLE_SIZE, Tables::Entry());
        // Always fill every slot with a valid zeroed dummy view so unbound handles never read address 0.
        for (uint32_t i = 0; i < TYPE_COUNT; i++) {
            const std::vector<VkDescriptorImageInfo> dummy(TEXTURE_TABLE_SIZE,
                                                           {VK_NULL_HANDLE, GetDummyView(TABLE_TYPES[i]), VK_IMAGE_LAYOUT_GENERAL});
            VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet = tables.sets[0];
            write.dstBinding = i;
            write.descriptorCount = TEXTURE_TABLE_SIZE;
            write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            write.pImageInfo = dummy.data();
            vkUpdateDescriptorSets(device.device, 1, &write, 0, nullptr);
        }
    }

    DescriptorPool* samplers = m_State.samplers.get();
    const uint32_t samplerVersion = samplers != nullptr ? samplers->version.load() : 0;
    if (!tables.hasSamplers || samplers != tables.samplers.get() || samplerVersion != tables.samplerVersion) {
        std::vector<VkDescriptorImageInfo> infos(SAMPLER_TABLE_SIZE, {m_DefaultSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED});
        if (samplers != nullptr) {
            std::lock_guard<std::mutex> lock(samplers->mutex);
            for (size_t i = 0; i < std::min<size_t>(samplers->samplers.size(), SAMPLER_TABLE_SIZE); i++) {
                if (samplers->samplers[i] != VK_NULL_HANDLE) {
                    infos[i].sampler = Tune(samplers->samplers[i]);
                }
            }
        }
        VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = tables.sets[1];
        write.descriptorCount = SAMPLER_TABLE_SIZE;
        write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        write.pImageInfo = infos.data();
        vkUpdateDescriptorSets(device.device, 1, &write, 0, nullptr);
        tables.hasSamplers = true;
        tables.samplers = m_State.samplers;
        tables.samplerVersion = samplerVersion;
    }

    DescriptorPool* textures = m_State.textures.get();
    const uint32_t textureVersion = textures != nullptr ? textures->version.load() : 0;
    const uint32_t handled = m_HandledCount.load();
    // (What stands for a texture can be another one each time.)
    if (m_Recording == nullptr && textures == tables.textures.get() && textureVersion == tables.textureVersion && handled == tables.handled) {
        return;
    }
    tables.textures = m_State.textures;
    tables.textureVersion = m_Recording == nullptr ? textureVersion : ~0u;
    tables.handled = handled;
    struct Change {
        uint32_t index;
        DescriptorPool::TextureSlot slot;
    };
    std::vector<Change> changes;
    if (textures != nullptr) {
        // Only what the game made a handle for: its pool has thousands of textures that no table needs.
        std::lock_guard<std::mutex> lock(textures->mutex);
        for (uint32_t word = 0; word < TEXTURE_TABLE_SIZE / 64; word++) {
            for (uint64_t bits = m_HandledTextures[word].load(); bits != 0; bits &= bits - 1) {
                const uint32_t index = word * 64 + static_cast<uint32_t>(__builtin_ctzll(bits));
                if (index >= textures->textures.size()) {
                    break;
                }
                const DescriptorPool::TextureSlot& slot = textures->textures[index];
                Tables::Entry& entry = tables.entries[index];
                const Texture* seen = Seen(slot.texture.get());
                const uint64_t id = seen != nullptr ? seen->id : 0;
                if (entry.texture != id || !(entry.view == slot.view)) {
                    entry.texture = id;
                    entry.view = slot.view;
                    changes.push_back({index, slot});
                }
            }
        }
    }
    std::vector<VkDescriptorImageInfo> infos(changes.size() * TYPE_COUNT);
    std::vector<VkWriteDescriptorSet> writes;
    for (size_t i = 0; i < changes.size(); i++) {
        Texture* texture = Seen(changes[i].slot.texture.get());
        for (uint32_t type = 0; type < TYPE_COUNT; type++) {
            VkDescriptorImageInfo& info = infos[i * TYPE_COUNT + type];
            info = {VK_NULL_HANDLE, GetDummyView(TABLE_TYPES[type]), VK_IMAGE_LAYOUT_GENERAL};
            if (texture != nullptr && texture->TypeOfView(changes[i].slot.view) == TABLE_TYPES[type]) {
                const VkImageView view = texture->GetView(changes[i].slot.view, Texture::USE_SAMPLED);
                if (view != VK_NULL_HANDLE) {
                    info.imageView = view;
                }
            }
            if (info.imageView == VK_NULL_HANDLE) {
                continue;
            }
            VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet = tables.sets[0];
            write.dstBinding = type;
            write.dstArrayElement = changes[i].index;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            write.pImageInfo = &info;
            writes.push_back(write);
        }
    }
    if (!writes.empty()) {
        vkUpdateDescriptorSets(device.device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

}  // namespace vk
}  // namespace pce
