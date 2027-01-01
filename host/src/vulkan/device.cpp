#include "../linux_start.h"
#include "device.h"
#include "format.h"

#include <new>
#include <mutex>
#include <map>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

#include <algorithm>
#include <string>
#include <utility>

#if !defined(_WIN32) && defined(PCE_USE_SDL3)
#include <SDL3/SDL_vulkan.h>
#endif

namespace pce {
namespace vk {

/** A large piece of device memory that allocations are cut from. Buffers and images never share one. */
struct Block {
    VkDeviceMemory memory;
    VkDeviceSize size;
    uint32_t type;
    bool forImages;
    uint8_t* mapped;
    std::map<VkDeviceSize, VkDeviceSize> free;  // offset -> size
};

static const VkDeviceSize BLOCK_SIZE = 64ull << 20;

#ifdef __ANDROID__
/** Whether this is Android Studio's emulator and not a real device. */
static bool IsEmulator() {
    char hardware[PROP_VALUE_MAX] = {};
    __system_property_get("ro.hardware", hardware);
    return strcmp(hardware, "ranchu") == 0 || strcmp(hardware, "goldfish") == 0;
}
#endif

static VKAPI_ATTR VkBool32 VKAPI_CALL OnMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data,
                                                void* user) {
    if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0) {
        static_cast<Device*>(user)->validationErrors++;
    }
    Log("validation: %s", data->pMessage);
    return VK_FALSE;
}

static bool HasExtension(const std::vector<VkExtensionProperties>& list, const char* name) {
    for (const VkExtensionProperties& e : list) {
        if (strcmp(e.extensionName, name) == 0) {
            return true;
        }
    }
    return false;
}

Device::Device() {}
Device::~Device() {}

static char s_CardText[900] = "";

bool Device::Create(bool validation) {
    if (!LoadVulkan()) {
        Log("No Vulkan driver was found");
        return false;
    }
    // The instance.
    uint32_t count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> available(count);
    vkEnumerateInstanceExtensionProperties(nullptr, &count, available.data());
    std::vector<const char*> extensions;
    const char* const wanted[] = {"VK_KHR_surface",        "VK_KHR_win32_surface",       "VK_KHR_xlib_surface",
                                  "VK_KHR_wayland_surface", "VK_KHR_android_surface",     "VK_EXT_metal_surface",
                                  "VK_EXT_debug_utils",    "VK_KHR_portability_enumeration", "VK_EXT_swapchain_colorspace",
                                  "VK_KHR_get_surface_capabilities2"};
    for (const char* name : wanted) {
        if (HasExtension(available, name)) {
            extensions.push_back(name);
        }
    }
#if !defined(_WIN32) && defined(PCE_USE_SDL3)
    {
        Uint32 sdlCount = 0;
        const char* const* sdlExts = SDL_Vulkan_GetInstanceExtensions(&sdlCount);
        for (Uint32 i = 0; sdlExts != nullptr && i < sdlCount; i++) {
            const char* ext = sdlExts[i];
            if (HasExtension(available, ext) &&
                std::find_if(extensions.begin(), extensions.end(),
                             [ext](const char* e) { return strcmp(e, ext) == 0; }) == extensions.end()) {
                extensions.push_back(ext);
            }
        }
    }
#endif
    hasDebugLabels = HasExtension(available, "VK_EXT_debug_utils");
    const bool hasSurfaceQueries = HasExtension(available, "VK_KHR_get_surface_capabilities2");
    std::vector<const char*> layers;
    if (validation) {
        vkEnumerateInstanceLayerProperties(&count, nullptr);
        std::vector<VkLayerProperties> properties(count);
        vkEnumerateInstanceLayerProperties(&count, properties.data());
        for (const VkLayerProperties& layer : properties) {
            if (strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
                layers.push_back("VK_LAYER_KHRONOS_validation");
            }
        }
        if (layers.empty()) {
            Log("The validation layer was asked for but is not installed");
            validationErrors++;
        }
    }
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Paper Cut Encore";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    info.enabledLayerCount = static_cast<uint32_t>(layers.size());
    info.ppEnabledLayerNames = layers.data();
    if (HasExtension(available, "VK_KHR_portability_enumeration")) {
        info.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
    VkValidationFeatureEnableEXT enables[] = {VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT};
    VkValidationFeaturesEXT validationFeatures = {VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT};
    validationFeatures.enabledValidationFeatureCount = 1;
    validationFeatures.pEnabledValidationFeatures = enables;
    if (!layers.empty() && getenv("PCE_VK_SYNC_VALIDATION") != nullptr) {
        info.pNext = &validationFeatures;
    }
    VkResult result = vkCreateInstance(&info, nullptr, &instance);
    if (result != VK_SUCCESS || !LoadInstanceFunctions(instance)) {
        Log("No Vulkan instance: %d", static_cast<int>(result));
        return false;
    }
    if (!layers.empty() && vkCreateDebugUtilsMessengerEXT != nullptr) {
        VkDebugUtilsMessengerCreateInfoEXT messenger = {VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        messenger.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
        messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
        messenger.pfnUserCallback = OnMessage;
        messenger.pUserData = this;
        vkCreateDebugUtilsMessengerEXT(instance, &messenger, nullptr, &m_Messenger);
    }

    // The graphics card: a separate one before one built into the processor; at least Vulkan 1.3.
    vkEnumeratePhysicalDevices(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> cards(count);
    vkEnumeratePhysicalDevices(instance, &count, cards.data());
    int best = -1;
    const auto describe = [this](const VkPhysicalDeviceProperties& card) {
        problem.name = card.deviceName;
        problem.vendor = card.vendorID;
        problem.device = card.deviceID;
        problem.version = card.apiVersion;
        problem.isStandIn = card.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    };
    // PCE_VULKAN_NEEDED=1.9: a test of what is said when no card is good enough.
    const char* const needed = getenv("PCE_VULKAN_NEEDED");
    const uint32_t neededVersion = needed != nullptr && strncmp(needed, "1.", 2) == 0 ? VK_MAKE_API_VERSION(0, 1, atoi(needed + 2), 0) : VK_API_VERSION_1_3;
    for (VkPhysicalDevice card : cards) {
        VkPhysicalDeviceProperties2 p = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        vkGetPhysicalDeviceProperties2(card, &p);
        // For the message, should none be good enough: a real card before a program in its place, then the newest Vulkan.
        const bool isStandIn = p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
        if (problem.name.empty() || (problem.isStandIn && !isStandIn) || (problem.isStandIn == isStandIn && p.properties.apiVersion > problem.version)) {
            describe(p.properties);
        }
        if (p.properties.apiVersion < neededVersion) {
            continue;
        }
        int score = p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 3
                    : p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                                                                                        : 1;
        if (score > best) {
            best = score;
            physical = card;
            properties = p.properties;
        }
    }
    if (physical == VK_NULL_HANDLE) {
        Log("No graphics card with Vulkan 1.3");
        return false;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
    queueFamily = ~0u;
    for (uint32_t i = 0; i < count; i++) {
        const VkQueueFlags needed = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        if ((families[i].queueFlags & needed) == needed) {
            queueFamily = i;
            break;
        }
    }
    if (queueFamily == ~0u) {
        describe(properties);
        problem.missing = "graphics and compute in one queue";
        return false;
    }

    // The device's extensions, and all of its features.
    vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr);
    available.resize(count);
    vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, available.data());
    extensions.clear();
    auto enable = [&](const char* name) {
        bool has = HasExtension(available, name);
        if (has) {
            extensions.push_back(name);
        }
        return has;
    };
    hasSwapchain = enable("VK_KHR_swapchain");
    hasFullScreenControl = hasSwapchain && hasSurfaceQueries && enable("VK_EXT_full_screen_exclusive");
    // PCE_PLAIN_VULKAN=1: a test of what a phone's driver does without the ones that are not needed.
    const bool isPlain = getenv("PCE_PLAIN_VULKAN") != nullptr;
    bool hasHostImport = !isPlain && enable("VK_EXT_external_memory_host");
    bool hasRobustness2 = !isPlain && enable("VK_EXT_robustness2");
    hasConservativeRaster = !isPlain && enable("VK_EXT_conservative_rasterization");
    hasCustomBorderColor = !isPlain && enable("VK_EXT_custom_border_color");
    hasPortabilitySubset = enable("VK_KHR_portability_subset");
#if defined(TARGET_OS_SIMULATOR) && TARGET_OS_SIMULATOR
    hasDrawOffsets = false;
#endif

    VkPhysicalDeviceVulkan13Features v13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan12Features v12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &v13};
    VkPhysicalDeviceVulkan11Features v11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &v12};
    VkPhysicalDeviceFeatures2 all = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &v11};
    VkPhysicalDeviceRobustness2FeaturesEXT robustness = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
    VkPhysicalDeviceCustomBorderColorFeaturesEXT border = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CUSTOM_BORDER_COLOR_FEATURES_EXT};
    // Minimal layout matching VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR (from vulkan_beta.h).
    struct PortabilitySubsetFeatures {
        VkStructureType sType;
        void* pNext;
        VkBool32 flags[15];
    } portability = {static_cast<VkStructureType>(1000163000)};
    void** tail = &v13.pNext;
    if (hasRobustness2) {
        *tail = &robustness;
        tail = &robustness.pNext;
    }
    if (hasCustomBorderColor) {
        *tail = &border;
        tail = &border.pNext;
    }
    if (hasPortabilitySubset) {
        *tail = &portability;
        tail = &portability.pNext;
    }
    vkGetPhysicalDeviceFeatures2(physical, &all);
    if (!v13.dynamicRendering || !v13.synchronization2 || !v12.timelineSemaphore || !v12.hostQueryReset) {
        Log("The graphics card lacks a feature of Vulkan 1.3 that is needed");
        describe(properties);
        const std::pair<const char*, VkBool32> parts[] = {{"dynamicRendering", v13.dynamicRendering}, {"synchronization2", v13.synchronization2},
                                                          {"timelineSemaphore", v12.timelineSemaphore}, {"hostQueryReset", v12.hostQueryReset}};
        for (const auto& part : parts) {
            problem.missing += part.second ? "" : (problem.missing.empty() ? "" : ", ") + std::string(part.first);
        }
        return false;
    }
    hasNullDescriptor = hasRobustness2 && robustness.nullDescriptor;
    if (hasPortabilitySubset) {
        // MoltenVK / Metal compute shaders can fault reading address 0 for null descriptors.
        // Force real zero-filled dummy buffers/images instead of VK_NULL_HANDLE.
        hasNullDescriptor = false;
        robustness.nullDescriptor = VK_FALSE;
    }
    hasTables = v12.descriptorBindingSampledImageUpdateAfterBind && v12.descriptorBindingPartiallyBound &&
                v12.shaderSampledImageArrayNonUniformIndexing;
    hasCustomBorderColor = hasCustomBorderColor && border.customBorderColors && border.customBorderColorWithoutFormat;
    v11.protectedMemory = VK_FALSE;
    v12.bufferDeviceAddressCaptureReplay = VK_FALSE;
    v12.bufferDeviceAddressMultiDevice = VK_FALSE;
    features = all.features;
    hasAstc = features.textureCompressionASTC_LDR != VK_FALSE;
    const bool unpacksBc = isPlain || !features.textureCompressionBC;
    if (unpacksBc) {
        UnpackBcFormats();
    }
#ifdef __ANDROID__
    // The emulator says that it has ASTC but unpacks it itself, and then walls and ground stay dark. Ours is right there.
    hasAstc = hasAstc && !IsEmulator();
#endif

    float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex = queueFamily;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;
    VkDeviceCreateInfo deviceInfo = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &all};
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    deviceInfo.ppEnabledExtensionNames = extensions.data();
    result = vkCreateDevice(physical, &deviceInfo, nullptr, &device);
    if (result != VK_SUCCESS || !LoadDeviceFunctions(device)) {
        Log("No Vulkan device: %d", static_cast<int>(result));
        describe(properties);
        // (one that says no isn't too old: it may be short of memory, or hold on to what a program before it had)
        (result != VK_SUCCESS ? problem.refused : problem.missing) = "vkCreateDevice " + std::to_string(static_cast<int>(result));
        return false;
    }
    vkGetDeviceQueue(device, queueFamily, 0, &queue);
    vkGetPhysicalDeviceMemoryProperties(physical, &memoryProperties);

    VkPhysicalDeviceProperties2 p = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    VkPhysicalDeviceExternalMemoryHostPropertiesEXT host = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
    VkPhysicalDeviceConservativeRasterizationPropertiesEXT conservative = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CONSERVATIVE_RASTERIZATION_PROPERTIES_EXT};
    if (hasHostImport) {
        host.pNext = p.pNext;
        p.pNext = &host;
    }
    if (hasConservativeRaster) {
        conservative.pNext = p.pNext;
        p.pNext = &conservative;
    }
    VkPhysicalDeviceVulkan12Properties p12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES, p.pNext};
    p.pNext = &p12;
    vkGetPhysicalDeviceProperties2(physical, &p);
    // Five kinds of textures, all with the indices of the game's pool, and what else a stage binds.
    hasTables = hasTables && p12.maxPerStageDescriptorUpdateAfterBindSampledImages >= 5 * 0x8100 + 64 &&
                p12.maxPerStageDescriptorUpdateAfterBindSamplers >= 0x200 + 64 && p12.maxPerStageUpdateAfterBindResources >= 5 * 0x8100 + 0x400;
    hasTables = hasTables && p.properties.limits.maxBoundDescriptorSets >= 6;
#ifdef __ANDROID__
    const bool wantsSmall = true;  // (Qualcomm's driver says that it can do the large ones, but a player's phone showed no characters with them)
#else
    const bool wantsSmall = !hasTables || getenv("PCE_SMALL_TABLES") != nullptr;
#endif
    if (wantsSmall && features.shaderSampledImageArrayDynamicIndexing) {
        // Two kinds of textures, beside the 32 slots of each stage.
        const VkPhysicalDeviceLimits& limits = p.properties.limits;
        const uint32_t textures = std::min({limits.maxPerStageDescriptorSampledImages, limits.maxDescriptorSetSampledImages / 3, limits.maxPerStageResources / 2});
        const uint32_t samplers = std::min(limits.maxPerStageDescriptorSamplers, limits.maxDescriptorSetSamplers / 3);
        smallTextures = textures > 48 ? std::min((textures - 48) / 2, 512u) : 0;
        smallSamplers = samplers > 40 ? std::min(samplers - 40, 64u) : 0;
        hasSmallTables = smallTextures >= 32 && smallSamplers >= 8;
        hasTables = hasTables || hasSmallTables;
    }
    hasNonUniformTextures = v12.shaderSampledImageArrayNonUniformIndexing != VK_FALSE;
    if (getenv("PCE_NO_TABLES") != nullptr) {  // (for tests: as on a chip that can do neither)
        hasTables = hasSmallTables = false;
    }
    if (!hasTables) {
        Log("This chip can't do the textures by handle that the game needs (it allows %u, needed are %u and three features): characters and many "
            "objects will be missing",
            p12.maxPerStageDescriptorUpdateAfterBindSampledImages, 5 * 0x8100 + 64);
    } else if (hasSmallTables) {
        Log("Textures by handle: small tables, %u textures and %u samplers", smallTextures, smallSamplers);
    }
    hostImportAlignment = hasHostImport ? host.minImportedHostPointerAlignment : 0;
    maxOverestimation = conservative.maxExtraPrimitiveOverestimationSize;

    VkFormatProperties format;
    vkGetPhysicalDeviceFormatProperties(physical, VK_FORMAT_D24_UNORM_S8_UINT, &format);
    hasD24S8 = !isPlain && (format.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0;
    VkPhysicalDeviceVulkan12Properties driver = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
    VkPhysicalDeviceProperties2 withDriver = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
    vkGetPhysicalDeviceProperties2(physical, &withDriver);
    snprintf(s_CardText, sizeof(s_CardText), "%s, Vulkan %u.%u.%u, driver %s %s", properties.deviceName, VK_API_VERSION_MAJOR(properties.apiVersion),
             VK_API_VERSION_MINOR(properties.apiVersion), VK_API_VERSION_PATCH(properties.apiVersion), driver.driverName, driver.driverInfo);
    Log("%s%s%s%s%s", s_CardText, hasAstc ? ", native ASTC" : "", unpacksBc ? ", BC pictures unpacked here" : "",
        hostImportAlignment != 0 ? "" : ", no host memory import", layers.empty() ? "" : ", validated");
    pce_LinuxStartSay(std::string("graphics card taken: ") + properties.deviceName);
    return true;
}

void Device::Destroy() {
    for (std::unique_ptr<Block>& block : m_Blocks) {
        vkFreeMemory(device, block->memory, nullptr);
    }
    m_Blocks.clear();
    if (device != VK_NULL_HANDLE) {
        vkDestroyDevice(device, nullptr);
        device = VK_NULL_HANDLE;
    }
    if (m_Messenger != VK_NULL_HANDLE) {
        vkDestroyDebugUtilsMessengerEXT(instance, m_Messenger, nullptr);
        m_Messenger = VK_NULL_HANDLE;
    }
    if (instance != VK_NULL_HANDLE) {
        vkDestroyInstance(instance, nullptr);
        instance = VK_NULL_HANDLE;
    }
}

int Device::FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags wanted) const {
    for (uint32_t i = 0; i < memoryProperties.memoryTypeCount; i++) {
        if ((typeBits & (1u << i)) != 0 && (memoryProperties.memoryTypes[i].propertyFlags & wanted) == wanted) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

static thread_local bool s_MemoryMayFail = false;
Device::MemoryMayFail::MemoryMayFail() { s_MemoryMayFail = true; }
Device::MemoryMayFail::~MemoryMayFail() { s_MemoryMayFail = false; }

static void CheckMemory(VkResult result, const char* what) {
    if (s_MemoryMayFail && (result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY || result == VK_ERROR_MEMORY_MAP_FAILED)) {
        throw std::bad_alloc();
    }
    Check(result, what);
}

Allocation Device::Allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags wanted, bool forImage) {
    int type = FindMemoryType(requirements.memoryTypeBits, wanted);
    if (type < 0) {
        type = FindMemoryType(requirements.memoryTypeBits, wanted & ~VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    }
    if (type < 0) {
        type = FindMemoryType(requirements.memoryTypeBits, 0);
    }
    bool visible = (wanted & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
    Allocation result;
    result.size = requirements.size;
    VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    info.memoryTypeIndex = static_cast<uint32_t>(type);
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (requirements.size > BLOCK_SIZE / 2) {
        info.allocationSize = requirements.size;
        CheckMemory(vkAllocateMemory(device, &info, nullptr, &result.memory), "Allocating GPU memory");
        if (visible) {
            void* mapped;
            const VkResult isMapped = vkMapMemory(device, result.memory, 0, VK_WHOLE_SIZE, 0, &mapped);
            if (isMapped != VK_SUCCESS) {
                vkFreeMemory(device, result.memory, nullptr);
            }
            CheckMemory(isMapped, "vkMapMemory");
            result.mapped = static_cast<uint8_t*>(mapped);
        }
        return result;
    }
    for (int pass = 0; pass < 2; pass++) {
        for (std::unique_ptr<Block>& block : m_Blocks) {
            if (block->type != info.memoryTypeIndex || block->forImages != forImage) {
                continue;
            }
            for (auto it = block->free.begin(); it != block->free.end(); ++it) {
                VkDeviceSize start = (it->first + requirements.alignment - 1) & ~(requirements.alignment - 1);
                VkDeviceSize end = it->first + it->second;
                if (start + requirements.size > end) {
                    continue;
                }
                VkDeviceSize first = it->first;
                block->free.erase(it);
                if (start > first) {
                    block->free[first] = start - first;
                }
                if (start + requirements.size < end) {
                    block->free[start + requirements.size] = end - start - requirements.size;
                }
                result.memory = block->memory;
                result.offset = start;
                result.mapped = block->mapped != nullptr ? block->mapped + start : nullptr;
                result.block = block.get();
                return result;
            }
        }
        std::unique_ptr<Block> block(new Block{VK_NULL_HANDLE, BLOCK_SIZE, info.memoryTypeIndex, forImage, nullptr, {}});
        info.allocationSize = BLOCK_SIZE;
        CheckMemory(vkAllocateMemory(device, &info, nullptr, &block->memory), "Allocating GPU memory");
        if (visible) {
            void* mapped;
            const VkResult isMapped = vkMapMemory(device, block->memory, 0, VK_WHOLE_SIZE, 0, &mapped);
            if (isMapped != VK_SUCCESS) {
                vkFreeMemory(device, block->memory, nullptr);
            }
            CheckMemory(isMapped, "vkMapMemory");
            block->mapped = static_cast<uint8_t*>(mapped);
        }
        block->free[0] = BLOCK_SIZE;
        m_Blocks.push_back(std::move(block));
    }
    abort();
}

void Device::Free(Allocation& allocation) {
    if (allocation.memory == VK_NULL_HANDLE) {
        return;
    }
    if (allocation.block == nullptr) {
        vkFreeMemory(device, allocation.memory, nullptr);
        allocation = Allocation();
        return;
    }
    std::lock_guard<std::mutex> lock(m_Mutex);
    std::map<VkDeviceSize, VkDeviceSize>& free = allocation.block->free;
    auto it = free.emplace(allocation.offset, allocation.size).first;
    auto next = std::next(it);
    if (next != free.end() && it->first + it->second == next->first) {
        it->second += next->second;
        free.erase(next);
    }
    if (it != free.begin()) {
        auto previous = std::prev(it);
        if (previous->first + previous->second == it->first) {
            previous->second += it->second;
            free.erase(it);
        }
    }
    allocation = Allocation();
}

// The buffers there are. A copy to one that is gone ends the program on some systems, far from the reason.
static std::mutex s_AliveMutex;
static std::map<VkBuffer, uint64_t> s_Alive;  // to its number
static uint64_t s_LastNumber = 0;

bool Device::IsAlive(VkBuffer buffer, const char* what) {
    std::lock_guard<std::mutex> lock(s_AliveMutex);
    if (s_Alive.count(buffer) != 0) {
        return true;
    }
    Log("A copy to a buffer that is gone was left out: %s", what);
    return false;
}

bool Device::IsOwn(const Buffer& buffer) {
    std::lock_guard<std::mutex> lock(s_AliveMutex);
    const auto it = s_Alive.find(buffer.buffer);
    return it != s_Alive.end() && it->second == buffer.number;
}

Buffer Device::CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible) {
    Buffer result;
    result.size = size;
    VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    Check(vkCreateBuffer(device, &info, nullptr, &result.buffer), "vkCreateBuffer");
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device, result.buffer, &requirements);
    VkMemoryPropertyFlags wanted = hostVisible ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                                     VK_MEMORY_PROPERTY_HOST_CACHED_BIT
                                               : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    try {
        result.allocation = Allocate(requirements, wanted, false);
    } catch (const std::bad_alloc&) {
        vkDestroyBuffer(device, result.buffer, nullptr);
        throw;
    }
    Check(vkBindBufferMemory(device, result.buffer, result.allocation.memory, result.allocation.offset),
          "vkBindBufferMemory");
    std::lock_guard<std::mutex> lock(s_AliveMutex);
    result.number = ++s_LastNumber;
    s_Alive[result.buffer] = result.number;
    return result;
}

void Device::DestroyBuffer(Buffer& buffer) {
    if (buffer.buffer != VK_NULL_HANDLE) {
        {
            std::lock_guard<std::mutex> lock(s_AliveMutex);
            const auto it = s_Alive.find(buffer.buffer);
            if (it == s_Alive.end() || it->second != buffer.number) {
                // Its handle may be somebody else's by now, and its memory too.
                Log("A buffer was to go twice: number %llu, %llu bytes%s", static_cast<unsigned long long>(buffer.number),
                    static_cast<unsigned long long>(buffer.size), buffer.allocation.mapped != nullptr ? ", for the CPU" : "");
                buffer = Buffer();
                return;
            }
            s_Alive.erase(it);
        }
        vkDestroyBuffer(device, buffer.buffer, nullptr);
        Free(buffer.allocation);
    }
    buffer = Buffer();
}

Allocation Device::AllocateForImage(VkImage image) {
    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(device, image, &requirements);
    Allocation result = Allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
    Check(vkBindImageMemory(device, image, result.memory, result.offset), "vkBindImageMemory");
    return result;
}

void Device::Name(VkObjectType type, uint64_t handle, const char* name) const {
    if (vkSetDebugUtilsObjectNameEXT == nullptr || m_Messenger == VK_NULL_HANDLE) {
        return;
    }
    VkDebugUtilsObjectNameInfoEXT info = {VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT};
    info.objectType = type;
    info.objectHandle = handle;
    info.pObjectName = name;
    vkSetDebugUtilsObjectNameEXT(device, &info);
}

}  // namespace vk

const char* gfx::GetCardText() { return vk::s_CardText; }

}  // namespace pce
