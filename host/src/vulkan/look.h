#pragma once
// The pass over the finished scene (pce/look.h): a compute shader that reads a copy of the picture and the scene's depth
// and writes the picture anew.

#include <memory>

#include "commands.h"
#include "renderer.h"

namespace pce {
namespace vk {

class Looker {
public:
    /** Runs among the game's commands. The renderer's lock is held. */
    void Draw(const CmdLook& look);
    void Destroy();

private:
    bool Prepare();

    bool m_HasFailed = false;
    std::unique_ptr<ShaderModule> m_Module;
    VkDescriptorSetLayout m_SetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_Layout = VK_NULL_HANDLE;
    VkPipeline m_Pipeline = VK_NULL_HANDLE;
    Buffer m_Data;
    Ref<Texture> m_Copy;
};

}  // namespace vk
}  // namespace pce
