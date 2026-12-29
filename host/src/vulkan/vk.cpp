#include "vk.h"

#include "pce/lost.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include <atomic>
#include <mutex>
#include <unordered_set>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#include <string>
#include <unistd.h>
#if defined(PCE_USE_SDL3)
#include <SDL3/SDL_vulkan.h>
#endif
#endif

namespace pce {
namespace vk {

#define PCE_VK_DEFINE(name) PFN_##name name;
PCE_VK_GLOBAL(PCE_VK_DEFINE)
PCE_VK_INSTANCE(PCE_VK_DEFINE)
PCE_VK_INSTANCE_OPTIONAL(PCE_VK_DEFINE)
PCE_VK_DEVICE(PCE_VK_DEFINE)
PCE_VK_DEVICE_OPTIONAL(PCE_VK_DEFINE)
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;

#if defined(__ANDROID__)
namespace {
bool s_UsingCustomDriver = false;
void* s_CustomDriverHandle = nullptr;
std::string s_CustomSentinelPath;

bool HasRequiredGlobals(PFN_vkGetInstanceProcAddr proc) {
    if (proc == nullptr) {
        return false;
    }
    return proc(nullptr, "vkCreateInstance") != nullptr &&
           proc(nullptr, "vkEnumerateInstanceLayerProperties") != nullptr &&
           proc(nullptr, "vkEnumerateInstanceExtensionProperties") != nullptr;
}

bool TryLoadAndroidCustomDriver() {
    const char* customPath = getenv("PCE_CUSTOM_VK_DRIVER");
    if (customPath == nullptr || customPath[0] != '/') {
        return false;
    }
    const char* sentinel = getenv("PCE_CUSTOM_VK_DRIVER_SENTINEL");
    s_CustomSentinelPath = (sentinel != nullptr && sentinel[0] == '/') ? sentinel : "";
    Log("Trying custom Vulkan driver: %s", customPath);

    PFN_vkGetInstanceProcAddr proc = nullptr;
#if defined(PCE_USE_SDL3)
    if (SDL_Vulkan_LoadLibrary(customPath)) {
        proc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
        if (HasRequiredGlobals(proc)) {
            vkGetInstanceProcAddr = proc;
            s_UsingCustomDriver = true;
            Log("Loaded custom Vulkan driver via SDL3: %s", customPath);
            return true;
        }
        Log("Custom Vulkan driver missing required globals via SDL3; reverting to system driver");
        SDL_Vulkan_UnloadLibrary();
    } else {
        Log("SDL_Vulkan_LoadLibrary failed for custom driver: %s", SDL_GetError());
    }
#endif
    void* handle = dlopen(customPath, RTLD_NOW | RTLD_LOCAL);
    if (handle != nullptr) {
        proc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(handle, "vkGetInstanceProcAddr"));
        if (HasRequiredGlobals(proc)) {
            s_CustomDriverHandle = handle;
            vkGetInstanceProcAddr = proc;
            s_UsingCustomDriver = true;
            Log("Loaded custom Vulkan driver via dlopen: %s", customPath);
            return true;
        }
        dlclose(handle);
    } else {
        const char* err = dlerror();
        Log("dlopen failed for custom driver %s: %s", customPath, err != nullptr ? err : "unknown");
    }
    Log("Custom Vulkan driver failed to load; falling back to system libvulkan.so");
    return false;
}
}  // namespace
#endif

bool LoadVulkan() {
#if defined(__APPLE__)
    if (getenv("MVK_CONFIG_LOG_LEVEL") == nullptr) {
        setenv("MVK_CONFIG_LOG_LEVEL", "1", 0);
    }
#endif
#if defined(_WIN32)
    HMODULE library = LoadLibraryA("vulkan-1.dll");
    if (library != nullptr) {
        vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
            reinterpret_cast<void*>(GetProcAddress(library, "vkGetInstanceProcAddr")));
    }
#else
#if defined(__ANDROID__)
    TryLoadAndroidCustomDriver();
#endif
#if defined(PCE_USE_SDL3)
    if (vkGetInstanceProcAddr == nullptr && SDL_Vulkan_LoadLibrary(nullptr)) {
        vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    }
#endif
    if (vkGetInstanceProcAddr == nullptr) {
        vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(RTLD_DEFAULT, "vkGetInstanceProcAddr"));
    }
    if (vkGetInstanceProcAddr == nullptr) {
        const char* const names[] = {"libvulkan.so.1", "libvulkan.so", "libvulkan.1.dylib", "libMoltenVK.dylib"};
        for (const char* name : names) {
            if (void* library = dlopen(name, RTLD_NOW | RTLD_LOCAL)) {
                vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr"));
                if (vkGetInstanceProcAddr != nullptr) {
                    break;
                }
            }
        }
    }
#endif
    if (vkGetInstanceProcAddr == nullptr) {
        return false;
    }
    bool complete = true;
#define PCE_VK_LOAD(name) \
    complete &= (name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(nullptr, #name))) != nullptr;
    PCE_VK_GLOBAL(PCE_VK_LOAD)
#undef PCE_VK_LOAD
    return complete;
}

bool LoadInstanceFunctions(VkInstance instance) {
    bool complete = true;
#define PCE_VK_LOAD(name)                                                                      \
    if ((name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name))) == nullptr) { \
        Log("Vulkan has no %s", #name);                                                        \
        complete = false;                                                                      \
    }
    PCE_VK_INSTANCE(PCE_VK_LOAD)
#undef PCE_VK_LOAD
#define PCE_VK_LOAD(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name));
    PCE_VK_INSTANCE_OPTIONAL(PCE_VK_LOAD)
#undef PCE_VK_LOAD
    return complete;
}

bool LoadDeviceFunctions(VkDevice device) {
    bool complete = true;
#define PCE_VK_LOAD(name)                                                                    \
    if ((name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name))) == nullptr) { \
        Log("The Vulkan device has no %s", #name);                                           \
        complete = false;                                                                    \
    }
    PCE_VK_DEVICE(PCE_VK_LOAD)
#undef PCE_VK_LOAD
#define PCE_VK_LOAD(name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name));
    PCE_VK_DEVICE_OPTIONAL(PCE_VK_LOAD)
#undef PCE_VK_LOAD
#if defined(__ANDROID__)
    // Clear the boot-crash sentinel only after custom driver initialization succeeded through VkDevice creation.
    if (complete && s_UsingCustomDriver && !s_CustomSentinelPath.empty()) {
        if (unlink(s_CustomSentinelPath.c_str()) == 0) {
            Log("Custom Vulkan driver initialized cleanly; cleared boot sentinel");
        }
        s_CustomSentinelPath.clear();
    }
#endif
    return complete;
}

static std::atomic<void (*)(const char*)> s_LostListener{nullptr};
static std::atomic<unsigned long long> s_Calls[16];  // the number of each call that runs now, 0: a free place

DriverCall::DriverCall() : m_Slot(-1) {
    static std::atomic<unsigned long long> s_Count{0};
    const unsigned long long number = ++s_Count;
    for (int i = 0; i < 16 && m_Slot < 0; i++) {
        unsigned long long none = 0;
        if (s_Calls[i].compare_exchange_strong(none, number)) {
            m_Slot = i;
        }
    }
}

DriverCall::~DriverCall() {
    if (m_Slot >= 0) {
        s_Calls[m_Slot] = 0;
    }
}

void Check(VkResult result, const char* what) {
    if (result < 0) {
        Log("%s failed: VkResult %d", what, static_cast<int>(result));
        if (result == VK_ERROR_DEVICE_LOST) {
            if (void (*const listener)(const char*) = s_LostListener.exchange(nullptr)) {
                listener(what);
            }
        }
        abort();
    }
}

static void Write(const char* format, va_list args) {
    char text[1024];
    vsnprintf(text, sizeof(text), format, args);
    fprintf(stderr, "[gfx] %s\n", text);
    fflush(stderr);
}

void Log(const char* format, ...) {
    va_list args;
    va_start(args, format);
    Write(format, args);
    va_end(args);
}

bool LogOnce(uint64_t key, const char* format, ...) {
    static std::mutex s_Mutex;
    static std::unordered_set<uint64_t> s_Seen;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (!s_Seen.insert(key).second) {
            return false;
        }
    }
    va_list args;
    va_start(args, format);
    Write(format, args);
    va_end(args);
    return true;
}

}  // namespace vk

void gfx::SetLostListener(void (*listener)(const char* what)) { vk::s_LostListener = listener; }

unsigned long long gfx::GetLongestDriverCall() {
    unsigned long long first = 0;
    for (const std::atomic<unsigned long long>& call : vk::s_Calls) {
        const unsigned long long number = call;
        first = number != 0 && (first == 0 || number < first) ? number : first;
    }
    return first;
}

}  // namespace pce
