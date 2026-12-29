#pragma once
// Vulkan without its import library: the functions are looked up in the system's loader when the device is made.

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan_core.h>

namespace pce {
namespace vk {

// Functions known before an instance exists, those of the instance, and those of the device.
#define PCE_VK_GLOBAL(F) F(vkCreateInstance) F(vkEnumerateInstanceLayerProperties) F(vkEnumerateInstanceExtensionProperties)
#define PCE_VK_INSTANCE(F)                                                                                          \
    F(vkDestroyInstance) F(vkEnumeratePhysicalDevices) F(vkGetPhysicalDeviceProperties2)                            \
    F(vkGetPhysicalDeviceFeatures2) F(vkGetPhysicalDeviceMemoryProperties) F(vkGetPhysicalDeviceFormatProperties)   \
    F(vkGetPhysicalDeviceQueueFamilyProperties) F(vkEnumerateDeviceExtensionProperties) F(vkCreateDevice)           \
    F(vkGetDeviceProcAddr)
#define PCE_VK_INSTANCE_OPTIONAL(F)                                                                                 \
    F(vkCreateDebugUtilsMessengerEXT) F(vkDestroyDebugUtilsMessengerEXT) F(vkDestroySurfaceKHR)                     \
    F(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) F(vkGetPhysicalDeviceSurfaceFormatsKHR)                            \
    F(vkGetPhysicalDeviceSurfacePresentModesKHR) F(vkGetPhysicalDeviceSurfaceSupportKHR)
#define PCE_VK_DEVICE(F)                                                                                            \
    F(vkDestroyDevice) F(vkGetDeviceQueue) F(vkDeviceWaitIdle) F(vkQueueSubmit2) F(vkQueueWaitIdle)                 \
    F(vkAllocateMemory) F(vkFreeMemory) F(vkMapMemory) F(vkUnmapMemory) F(vkCreateBuffer) F(vkDestroyBuffer)        \
    F(vkGetBufferMemoryRequirements) F(vkBindBufferMemory) F(vkCreateImage) F(vkDestroyImage)                       \
    F(vkGetImageMemoryRequirements) F(vkBindImageMemory) F(vkCreateImageView) F(vkDestroyImageView)                 \
    F(vkCreateSampler) F(vkDestroySampler) F(vkCreateShaderModule) F(vkDestroyShaderModule)                         \
    F(vkCreatePipelineCache) F(vkDestroyPipelineCache) F(vkGetPipelineCacheData) F(vkCreateGraphicsPipelines)       \
    F(vkCreateComputePipelines) F(vkDestroyPipeline) F(vkCreatePipelineLayout) F(vkDestroyPipelineLayout)           \
    F(vkCreateDescriptorSetLayout) F(vkDestroyDescriptorSetLayout) F(vkCreateDescriptorPool)                        \
    F(vkDestroyDescriptorPool) F(vkResetDescriptorPool) F(vkAllocateDescriptorSets) F(vkUpdateDescriptorSets)       \
    F(vkCreateCommandPool) F(vkDestroyCommandPool) F(vkResetCommandPool) F(vkAllocateCommandBuffers)                \
    F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCreateSemaphore) F(vkDestroySemaphore) F(vkWaitSemaphores)    \
    F(vkGetSemaphoreCounterValue) F(vkCreateQueryPool) F(vkDestroyQueryPool) F(vkResetQueryPool)                    \
    F(vkGetQueryPoolResults) F(vkCreateFence) F(vkDestroyFence) F(vkWaitForFences) F(vkResetFences)                 \
    F(vkCmdPipelineBarrier2) F(vkCmdBeginRendering) F(vkCmdEndRendering) F(vkCmdBindPipeline)                       \
    F(vkCmdBindDescriptorSets) F(vkCmdBindVertexBuffers2) F(vkCmdBindIndexBuffer) F(vkCmdDraw) F(vkCmdDrawIndexed)  \
    F(vkCmdDispatch) F(vkCmdCopyBuffer) F(vkCmdCopyImage) F(vkCmdBlitImage) F(vkCmdCopyBufferToImage)               \
    F(vkCmdCopyImageToBuffer) F(vkCmdClearColorImage) F(vkCmdClearDepthStencilImage) F(vkCmdClearAttachments)       \
    F(vkCmdFillBuffer) F(vkCmdUpdateBuffer) F(vkCmdPushConstants) F(vkCmdBeginQuery) F(vkCmdEndQuery) F(vkCmdSetViewportWithCount)       \
    F(vkCmdSetScissorWithCount) F(vkCmdSetLineWidth) F(vkCmdSetDepthBias) F(vkCmdSetBlendConstants)                 \
    F(vkCmdSetStencilCompareMask) F(vkCmdSetStencilWriteMask) F(vkCmdSetStencilReference) F(vkCmdSetCullMode)       \
    F(vkCmdSetFrontFace) F(vkCmdSetPrimitiveTopology) F(vkCmdSetDepthTestEnable) F(vkCmdSetDepthWriteEnable)        \
    F(vkCmdSetDepthCompareOp) F(vkCmdSetStencilTestEnable) F(vkCmdSetStencilOp) F(vkCmdSetDepthBiasEnable)          \
    F(vkCmdSetPrimitiveRestartEnable) F(vkCmdWriteTimestamp2)
#define PCE_VK_DEVICE_OPTIONAL(F)                                                                                   \
    F(vkGetMemoryHostPointerPropertiesEXT) F(vkCreateSwapchainKHR) F(vkDestroySwapchainKHR)                         \
    F(vkGetSwapchainImagesKHR) F(vkAcquireNextImageKHR) F(vkQueuePresentKHR) F(vkCmdBeginDebugUtilsLabelEXT)        \
    F(vkCmdEndDebugUtilsLabelEXT) F(vkCmdInsertDebugUtilsLabelEXT) F(vkSetDebugUtilsObjectNameEXT)

#define PCE_VK_DECLARE(name) extern PFN_##name name;
PCE_VK_GLOBAL(PCE_VK_DECLARE)
PCE_VK_INSTANCE(PCE_VK_DECLARE)
PCE_VK_INSTANCE_OPTIONAL(PCE_VK_DECLARE)
PCE_VK_DEVICE(PCE_VK_DECLARE)
PCE_VK_DEVICE_OPTIONAL(PCE_VK_DECLARE)
#undef PCE_VK_DECLARE
extern PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;

/** Opens the system's Vulkan loader; false when there is none. */
bool LoadVulkan();
/** False when a function that is not optional is missing. */
bool LoadInstanceFunctions(VkInstance instance);
bool LoadDeviceFunctions(VkDevice device);

/** Stops the program with `what` when a call that must not fail has failed; before that the listener is told if the card is gone (pce/lost.h). */
void Check(VkResult result, const char* what);

/** Lives as long as a call that may wait for the driver: pce::gfx::GetLongestDriverCall knows of it. */
class DriverCall {
public:
    DriverCall();
    ~DriverCall();
    DriverCall(const DriverCall&) = delete;
    DriverCall& operator=(const DriverCall&) = delete;

private:
    int m_Slot;
};
/** Writes a line to the log (stderr). */
__attribute__((format(printf, 1, 2))) void Log(const char* format, ...);
/** Logs a line once for each `key`; returns whether it did. For a fault that would repeat with every draw. */
__attribute__((format(printf, 2, 3))) bool LogOnce(uint64_t key, const char* format, ...);

}  // namespace vk
}  // namespace pce
