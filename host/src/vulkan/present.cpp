#include "present.h"

#include <string.h>

#include <algorithm>
#include <thread>
#include <utility>

#include "finish.h"
#include "finish_spirv.h"
#include "../window.h"
#include "pce/window.h"
#include "renderer.h"
#include "theatre.h"

#if defined(_WIN32)
// From vulkan_win32.h, which needs windows.h; that does not go together with the console's vector types.
extern "C" __declspec(dllimport) void* __stdcall GetModuleHandleA(const char* name);
struct VkWin32SurfaceCreateInfoKHR {
    VkStructureType sType;
    const void* pNext;
    VkFlags flags;
    void* hinstance;
    void* hwnd;
};
typedef VkResult(VKAPI_PTR* PFN_vkCreateWin32SurfaceKHR)(VkInstance instance, const VkWin32SurfaceCreateInfoKHR* info,
                                                         const VkAllocationCallbacks* allocator, VkSurfaceKHR* surface);
#elif defined(PCE_USE_SDL3)
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_vulkan.h>
#endif

// From the same header: whether the driver may give the window the whole screen.
struct VkSurfaceFullScreenExclusiveInfoEXT {
    VkStructureType sType;
    void* pNext;
    int fullScreenExclusive;
};
const int FULL_SCREEN_ALLOWED = 1, FULL_SCREEN_DISALLOWED = 2;

namespace pce {
namespace vk {

bool Presenter::CreateSurface(void* window) {
    Device& device = Renderer::Get().device;
    if (!device.hasSwapchain) {
        return false;
    }
#if defined(_WIN32)
    VkWin32SurfaceCreateInfoKHR info = {VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
    info.hinstance = GetModuleHandleA(nullptr);
    info.hwnd = window;
    auto create = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(vkGetInstanceProcAddr(device.instance, "vkCreateWin32SurfaceKHR"));
    if (create == nullptr || create(device.instance, &info, nullptr, &m_Surface) != VK_SUCCESS) {
        return false;
    }
#elif defined(PCE_USE_SDL3)
    if (window == nullptr) {
        return false;
    }
    bool ok = false;
    std::string err;
    gfx::RunOnMainThread([&] {
        ok = SDL_Vulkan_CreateSurface(static_cast<SDL_Window*>(window), device.instance, nullptr, &m_Surface);
        if (!ok) {
            err = SDL_GetError();
        }
    });
    if (!ok) {
        Log("SDL_Vulkan_CreateSurface failed: %s", err.c_str());
        return false;
    }
#else
    return false;
#endif
    VkBool32 supported = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(device.physical, device.queueFamily, m_Surface, &supported);
    m_Window = window;
    return supported == VK_TRUE;
}

bool Presenter::CreateSwapchain() {
    Renderer& renderer = Renderer::Get();
    Device& device = renderer.device;
    VkSurfaceCapabilitiesKHR capabilities;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device.physical, m_Surface, &capabilities) != VK_SUCCESS) {
        return false;
    }
    m_Extent = capabilities.currentExtent;
#if !defined(_WIN32) && defined(PCE_USE_SDL3)
    if (m_Extent.width == ~0u || m_Extent.height == ~0u) {
        int pw = 0, ph = 0;
        if (!gfx::GetWindowPixelSize(&pw, &ph)) {
            gfx::RunOnMainThread([&] { SDL_GetWindowSizeInPixels(static_cast<SDL_Window*>(m_Window), &pw, &ph); });
        }
        m_Extent.width = std::clamp(static_cast<uint32_t>(pw), capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        m_Extent.height = std::clamp(static_cast<uint32_t>(ph), capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
    }
#endif
    if (m_Extent.width == 0 || m_Extent.height == 0 || m_Extent.width == ~0u) {
        return false;  // the window is minimized
    }
    uint32_t count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device.physical, m_Surface, &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(device.physical, m_Surface, &count, formats.data());
    if (formats.empty()) {
        return false;
    }
    // The picture has the sRGB curve in it already: a format without one, or it would be applied twice.
    VkSurfaceFormatKHR format = formats[0];
    for (const VkSurfaceFormatKHR& f : formats) {
        if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            format = f;
            break;
        }
    }
    Wanted& wanted = GetWanted();
    m_Hdr = HDR_NONE;
    for (const VkSurfaceFormatKHR& f : formats) {
        // The linear one before HDR10: it needs no numbers about the display.
        if (wanted.isHdr && f.format == VK_FORMAT_R16G16B16A16_SFLOAT && f.colorSpace == VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT) {
            format = f;
            m_Hdr = HDR_LINEAR;
            break;
        }
        if (wanted.isHdr && f.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 && f.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT) {
            format = f;
            m_Hdr = HDR_PQ;
        }
    }
    wanted.hdrState = !wanted.isHdr ? gfx::HDR_OFF : m_Hdr != HDR_NONE ? gfx::HDR_ON : gfx::HDR_UNAVAILABLE;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device.physical, m_Surface, &count, nullptr);
    std::vector<VkPresentModeKHR> modes(count);
    vkGetPhysicalDeviceSurfacePresentModesKHR(device.physical, m_Surface, &count, modes.data());
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    for (VkPresentModeKHR m : modes) {
        if (!renderer.options.verticalSync && m == VK_PRESENT_MODE_MAILBOX_KHR) {
            mode = m;
        }
    }
    if (wanted.isSynced) {
        mode = VK_PRESENT_MODE_FIFO_KHR;
    }
    if (wanted.isVariable && std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end()) {
        mode = VK_PRESENT_MODE_IMMEDIATE_KHR;
    }
    VkSwapchainCreateInfoKHR info = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = m_Surface;
    info.minImageCount = std::max(capabilities.minImageCount, 3u);
    if (capabilities.maxImageCount != 0) {
        info.minImageCount = std::min(info.minImageCount, capabilities.maxImageCount);
    }
    info.imageFormat = format.format;
    info.imageColorSpace = format.colorSpace;
    info.imageExtent = m_Extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    // A phone that lies down has a screen turned by 90 degrees. The pictures are drawn upright for the window as it is seen, so
    // the system turns them; the transform of the screen itself would say that they are turned already.
    info.preTransform = (capabilities.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) != 0 ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                                                                                                        : capabilities.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    info.presentMode = mode;
    info.clipped = VK_TRUE;
    info.oldSwapchain = m_Swapchain;
    // A window with a frame leaves it to the driver, as always.
    VkSurfaceFullScreenExclusiveInfoEXT fullScreen = {VK_STRUCTURE_TYPE_SURFACE_FULL_SCREEN_EXCLUSIVE_INFO_EXT};
    const gfx::WindowMode windowMode = gfx::GetWindowMode();
    if (device.hasFullScreenControl && windowMode != gfx::WINDOW_FRAMED) {
        fullScreen.fullScreenExclusive = windowMode == gfx::WINDOW_FULL_SCREEN ? FULL_SCREEN_ALLOWED : FULL_SCREEN_DISALLOWED;
        info.pNext = &fullScreen;
    }
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkResult result = vkCreateSwapchainKHR(device.device, &info, nullptr, &swapchain);
    DestroySwapchain();
    if (result != VK_SUCCESS) {
        Log("No swap chain: VkResult %d", static_cast<int>(result));
        return false;
    }
    m_Swapchain = swapchain;
    vkGetSwapchainImagesKHR(device.device, m_Swapchain, &count, nullptr);
    m_Images.resize(count);
    vkGetSwapchainImagesKHR(device.device, m_Swapchain, &count, m_Images.data());
    VkSemaphoreCreateInfo semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    m_Finished.resize(count);
    m_Acquired.resize(count + 1);
    m_AcquiredSerial.assign(count + 1, 0);
    for (std::vector<VkSemaphore>* list : {&m_Finished, &m_Acquired}) {
        for (VkSemaphore& s : *list) {
            Check(vkCreateSemaphore(device.device, &semaphore, nullptr, &s), "vkCreateSemaphore");
        }
    }
    m_Next = 0;
    return true;
}

void Presenter::DestroySwapchain() {
    Device& device = Renderer::Get().device;
    if (m_Swapchain == VK_NULL_HANDLE) {
        return;
    }
    // Rare: only when the window changes its size or goes away.
    vkQueueWaitIdle(device.queue);
    for (std::vector<VkSemaphore>* list : {&m_Finished, &m_Acquired}) {
        for (VkSemaphore s : *list) {
            vkDestroySemaphore(device.device, s, nullptr);
        }
        list->clear();
    }
    vkDestroySwapchainKHR(device.device, m_Swapchain, nullptr);
    m_Swapchain = VK_NULL_HANDLE;
    m_Images.clear();
}

void Presenter::Destroy() {
    DestroySwapchain();
    if (m_Surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(Renderer::Get().device.instance, m_Surface, nullptr);
        m_Surface = VK_NULL_HANDLE;
    }
    m_Window = nullptr;
    m_TestWindow = m_WindowPicture = Ref<Texture>();
}

Presenter::Wanted& Presenter::GetWanted() {
    static Wanted s_Wanted;
    return s_Wanted;
}

bool Presenter::PlacePicture(Texture* texture, const Region& crop, bool isHdr, Layout* layout) {
    Renderer& renderer = Renderer::Get();
    if (texture == nullptr || !texture->Prepare()) {
        return false;
    }
    Wanted& wanted = GetWanted();
    wanted.windowWidth = static_cast<int>(m_Extent.width);
    wanted.windowHeight = static_cast<int>(m_Extent.height);
    Region& from = layout->from;
    from = crop;
    if (isHdr) {
        texture = renderer.m_Finisher->ToHdr(texture, &from, m_Hdr == HDR_PQ, wanted.white, wanted.boost);
        if (texture == nullptr || !texture->Prepare()) {
            return false;
        }
    }
    Texture*& sides = layout->sides;
    sides = !isHdr ? renderer.m_Finisher->GetSides() : nullptr;
    const int32_t fullWidth = static_cast<int32_t>(texture->Width(0)), fullHeight = static_cast<int32_t>(texture->Height(0));
    if (from.width <= 0 || from.height <= 0 || from.x < 0 || from.y < 0 || from.x + from.width > fullWidth || from.y + from.height > fullHeight) {
        from = {0, 0, 0, fullWidth, fullHeight, 1};
    }
    int32_t &width = layout->width, &height = layout->height;
    width = static_cast<int32_t>(m_Extent.width);
    height = static_cast<int32_t>(m_Extent.height);
    // In a window held upright the on-screen controls have a part of it.
    float areaTop, areaPart;
    gfx::GetPictureArea(&areaTop, &areaPart);
    const int32_t areaFrom = static_cast<int32_t>(static_cast<float>(height) * areaTop + 0.5f);
    const int32_t areaHeight = height = std::max<int32_t>(static_cast<int32_t>(static_cast<float>(height) * areaPart + 0.5f), 1);
    // The shape the picture is to have, which is not that of its pixels when it is stretched.
    const int64_t shapeWidth = std::max<int64_t>(static_cast<int64_t>(from.width * wanted.stretchX + 0.5f), 1);
    const int64_t shapeHeight = std::max<int64_t>(static_cast<int64_t>(from.height * wanted.stretchY + 0.5f), 1);
    if (width * shapeHeight > height * shapeWidth) {
        width = std::max<int32_t>(height * shapeWidth / shapeHeight, 1);
    } else {
        height = std::max<int32_t>(width * shapeHeight / shapeWidth, 1);
    }
    const int32_t left = layout->left = (static_cast<int32_t>(m_Extent.width) - width) / 2, top = layout->top = areaFrom + (areaHeight - height) / 2;
    wanted.sideWidth = static_cast<float>(left) / static_cast<float>(m_Extent.height);
    Texture*& background = layout->background;
    if ((left != 0 || top != 0) && wanted.hasBlurredBars && !isHdr && !HasTheatreFrame()) {
        background = renderer.m_Finisher->Blur(texture, from, sides, m_Extent.width, m_Extent.height, left);
    }
    if (HasTheatreFrame() && sides != nullptr && left > 0) {
        if (Texture* const curtains = GetTheatreFrame(m_Extent, {left, top, 0, width, height, 1})) {
            background = renderer.m_Finisher->DrawSides(curtains, sides, m_Extent.width, m_Extent.height, left);
        }
    }
    if (background != nullptr) {
        sides = nullptr;  // they are in it
    }
    layout->texture = texture;
    return true;
}

/** From one of an image's uses to another. Nothing of what was in it is kept when it comes from VK_IMAGE_LAYOUT_UNDEFINED. */
static void ChangeUse(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to);

bool Presenter::MakeLayout(Texture* texture, const Region& crop, Layout* layout) {
    Renderer& renderer = Renderer::Get();
    Texture* const drawing = renderer.m_Finisher->GetWindowDrawing();
    const bool mayHaveBars = m_Hdr != HDR_NONE && (GetWanted().hasBlurredBars || HasTheatreFrame() || renderer.m_Finisher->GetSides() != nullptr);
    if (drawing == nullptr && !mayHaveBars) {
        return PlacePicture(texture, crop, m_Hdr != HDR_NONE, layout);
    }
    // The controls lie over the picture and over what is beside it, so all of the window is put together first. So it is with something
    // in the bars on a display with a high dynamic range: it becomes the display's colours together with the picture.
    if (!PlacePicture(texture, crop, false, layout)) {
        return false;
    }
    if (drawing == nullptr && layout->background == nullptr && (layout->sides == nullptr || layout->left <= 0)) {
        return PlacePicture(texture, crop, true, layout);
    }
    m_WindowPicture = Finisher::RemakeFor(m_WindowPicture, m_Extent.width, m_Extent.height);
    if (!m_WindowPicture || !m_WindowPicture->Prepare()) {
        return PlacePicture(texture, crop, m_Hdr != HDR_NONE, layout);
    }
    VkCommandBuffer commands = renderer.Begin().commands;
    ChangeUse(commands, m_WindowPicture->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    Draw(commands, m_WindowPicture->image, *layout);
    ChangeUse(commands, m_WindowPicture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    renderer.End();
    Texture* whole = drawing != nullptr ? renderer.m_Finisher->DrawOverWindow(m_WindowPicture.get(), drawing, m_Extent.width, m_Extent.height)
                                        : m_WindowPicture.get();
    if (whole == nullptr) {
        return PlacePicture(texture, crop, m_Hdr != HDR_NONE, layout);
    }
    if (m_Hdr != HDR_NONE) {
        Region all = {0, 0, 0, static_cast<int32_t>(m_Extent.width), static_cast<int32_t>(m_Extent.height), 1};
        whole = renderer.m_Finisher->ToHdr(whole, &all, m_Hdr == HDR_PQ, GetWanted().white, GetWanted().boost);
        if (whole == nullptr || !whole->Prepare()) {
            return false;
        }
    }
    layout->window = whole;
    return true;
}

void Presenter::Draw(VkCommandBuffer commands, VkImage window, const Layout& layout) {
    if (layout.window != nullptr) {
        VkImageBlit all = {};
        all.srcSubresource = all.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        all.srcOffsets[1] = all.dstOffsets[1] = {static_cast<int32_t>(m_Extent.width), static_cast<int32_t>(m_Extent.height), 1};
        vkCmdBlitImage(commands, layout.window->image, VK_IMAGE_LAYOUT_GENERAL, window, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &all, VK_FILTER_NEAREST);
        return;
    }
    const Region& from = layout.from;
    const int32_t left = layout.left, top = layout.top, width = layout.width, height = layout.height;
    const VkImageSubresourceRange whole = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (left != 0 || top != 0) {
        VkClearColorValue black = {{0.0f, 0.0f, 0.0f, 1.0f}};
        vkCmdClearColorImage(commands, window, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &whole);
        Renderer::MemoryBarrier(commands);
        if (HasTheatreFrame()) {
            DrawTheatreFrame(commands, window, m_Extent, {left, top, 0, width, height, 1});
            Renderer::MemoryBarrier(commands);
        }
    }
    VkImageBlit blit = {};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    if (layout.background != nullptr) {
        blit.srcOffsets[1] = blit.dstOffsets[1] = {static_cast<int32_t>(m_Extent.width), static_cast<int32_t>(m_Extent.height), 1};
        vkCmdBlitImage(commands, layout.background->image, VK_IMAGE_LAYOUT_GENERAL, window, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                       &blit, VK_FILTER_NEAREST);
        Renderer::MemoryBarrier(commands);
    }
    blit.srcOffsets[0] = {from.x, from.y, 0};
    blit.srcOffsets[1] = {from.x + from.width, from.y + from.height, 1};
    // The game's row 0 is the bottom one.
    blit.dstOffsets[0] = {left, top + height, 0};
    blit.dstOffsets[1] = {left + width, top, 1};
    vkCmdBlitImage(commands, layout.texture->image, VK_IMAGE_LAYOUT_GENERAL, window, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                   &blit, VK_FILTER_LINEAR);
    if (layout.sides != nullptr && left > 0) {
        const int32_t half = static_cast<int32_t>(layout.sides->Width(0)) / 2;
        for (int32_t i = 0; i < 2; i++) {
            blit.srcOffsets[0] = {half * i, 0, 0};
            blit.srcOffsets[1] = {half * (i + 1), static_cast<int32_t>(layout.sides->Height(0)), 1};
            blit.dstOffsets[0] = {i == 0 ? 0 : static_cast<int32_t>(m_Extent.width) - left, 0, 0};
            blit.dstOffsets[1] = {blit.dstOffsets[0].x + left, static_cast<int32_t>(m_Extent.height), 1};
            vkCmdBlitImage(commands, layout.sides->image, VK_IMAGE_LAYOUT_GENERAL, window, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &blit, VK_FILTER_LINEAR);
        }
    }
}

/** From one of an image's uses to another. Nothing of what was in it is kept when it comes from VK_IMAGE_LAYOUT_UNDEFINED. */
static void ChangeUse(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask = barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    barrier.srcAccessMask = from != VK_IMAGE_LAYOUT_UNDEFINED ? VK_ACCESS_2_MEMORY_WRITE_BIT : 0;
    barrier.dstAccessMask = to != VK_IMAGE_LAYOUT_PRESENT_SRC_KHR ? VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT : 0;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

void Presenter::Present(Texture* texture, const Region& crop, bool waits) {
    Renderer& renderer = Renderer::Get();
    Device& device = renderer.device;
    void* window = renderer.window;
#ifdef __ANDROID__
    const int returns = host::GetReturnCount();
    if (m_Returns != returns) {
        // The surface from before the app was left belongs to nothing any more: pictures for it are never seen.
        m_Returns = returns;
        Destroy();
    }
#endif
    if (host::IsWindowUnseen()) {
        return;  // (the game goes on without waiting for a picture that nobody sees: others may play with it)
    }
    if (m_Window != window) {
        Destroy();
        if (!CreateSurface(window)) {
            LogOnce(0xb000000001, "The window cannot show pictures");
            return;
        }
    }
    if (renderer.windowResized || m_Swapchain == VK_NULL_HANDLE) {
        renderer.windowResized = false;
        if (!CreateSwapchain()) {
            return;
        }
    }
    Layout layout;
    if (!MakeLayout(texture, crop, &layout)) {
        return;
    }
    // A semaphore can be used again once the submission that waited for it is done.
    const size_t last = m_Next;
    m_Next = (m_Next + 1) % m_Acquired.size();
    uint64_t done = 0;
    vkGetSemaphoreCounterValue(device.device, renderer.m_Timeline, &done);
    if (m_AcquiredSerial[m_Next] > done) {
        if (!waits) {
            m_Next = last;
            return;
        }
        VkSemaphoreWaitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
        wait.semaphoreCount = 1;
        wait.pSemaphores = &renderer.m_Timeline;
        wait.pValues = &m_AcquiredSerial[m_Next];
        const DriverCall call;
        const Renderer::WaitTime time(&renderer);
        Check(vkWaitSemaphores(device.device, &wait, ~0ull), "Waiting for the last picture");
    }
    uint32_t index = 0;
    VkResult result = VK_SUCCESS;
    {
        std::lock_guard<std::mutex> submitLock(renderer.submitMutex);
        if (host::IsAppBackgrounded()) {
            return;
        }
        result = vkAcquireNextImageKHR(device.device, m_Swapchain, waits ? 1000000000ull : 0ull, m_Acquired[m_Next], VK_NULL_HANDLE, &index);
    }
    if (!waits && (result == VK_NOT_READY || result == VK_TIMEOUT)) {
        m_Next = last;
        return;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        renderer.windowResized = true;
        if (result == VK_ERROR_SURFACE_LOST_KHR) {
            Destroy();  // the next picture makes both anew
        }
        return;
    }

    Renderer::Context& context = renderer.Begin();
    VkCommandBuffer commands = context.commands;
    ChangeUse(commands, m_Images[index], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    Draw(commands, m_Images[index], layout);
    ChangeUse(commands, m_Images[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    m_AcquiredSerial[m_Next] = renderer.End(m_Acquired[m_Next], m_Finished[index]);
    VkPresentInfoKHR present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &m_Finished[index];
    present.swapchainCount = 1;
    present.pSwapchains = &m_Swapchain;
    present.pImageIndices = &index;
    {
        std::lock_guard<std::mutex> submitLock(renderer.submitMutex);
        if (host::IsAppBackgrounded()) {
            return;
        }
        const DriverCall call;
        result = vkQueuePresentKHR(device.queue, &present);
    }
    if (result == VK_ERROR_DEVICE_LOST) {
        Check(result, "vkQueuePresentKHR");
    }
#ifdef __ANDROID__
    if (result == VK_SUBOPTIMAL_KHR) {
        // Android says this of every picture while the phone lies down, since the system turns them (preTransform above). A new
        // swap chain each time would cost more than the picture: only when the size is another one.
        VkSurfaceCapabilitiesKHR now;
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device.physical, m_Surface, &now) == VK_SUCCESS &&
            now.currentExtent.width == m_Extent.width && now.currentExtent.height == m_Extent.height) {
            return;
        }
    }
#endif
    if (result != VK_SUCCESS) {
        renderer.windowResized = true;
    }
}

Texture* Presenter::PresentForTest(Texture* texture, const Region& crop) {
    const Wanted& wanted = GetWanted();
    const int width = wanted.testWidth, height = wanted.testHeight;
    if (width <= 0 || height <= 0) {
        return nullptr;
    }
    m_Extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
    Layout layout;
    if (!MakeLayout(texture, crop, &layout)) {
        return nullptr;
    }
    m_TestWindow = Renderer::Get().m_Finisher->RemakeFor(m_TestWindow, m_Extent.width, m_Extent.height);
    if (!m_TestWindow || !m_TestWindow->Prepare()) {
        return nullptr;
    }
    VkCommandBuffer commands = Renderer::Get().Begin().commands;
    ChangeUse(commands, m_TestWindow->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    Draw(commands, m_TestWindow->image, layout);
    ChangeUse(commands, m_TestWindow->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    Renderer::Get().End();
    return m_TestWindow.get();
}

std::chrono::steady_clock::time_point Presenter::GetDue(int interval) const {
    return m_Shown + std::chrono::nanoseconds(16666667ll * std::max(interval, 0));
}

void Presenter::Pace(int interval) {
    using Clock = std::chrono::steady_clock;
    const Clock::time_point due = m_Shown + std::chrono::nanoseconds(16666667ll * std::max(interval, 0));
    const Clock::time_point now = Clock::now();
    GetWanted().wait = due > now ? std::chrono::duration<float, std::milli>(due - now).count() : 0.0f;
    if (due > now && due - now < std::chrono::seconds(1)) {
        // Sleep most of it; the system may wake us late, so the last bit is spent waiting.
        if (due - now > std::chrono::milliseconds(3)) {
            std::this_thread::sleep_for(due - now - std::chrono::milliseconds(2));
        }
        while (Clock::now() < due) {
            std::this_thread::yield();
        }
        m_Shown = due;  // not "now": small delays do not add up
    } else {
        m_Shown = now;
    }
}

// --- The last step before that (finish.h) ---

namespace {

const uint32_t FORMAT_RGBA8 = 0x0b01;     // nn::gfx::ImageFormat_R8_G8_B8_A8_Unorm
const uint32_t FORMAT_RGBA16F = 0x1505;  // nn::gfx::ImageFormat_R16_G16_B16_A16_Float
const uint32_t GROUP_SIZE = 8;         // the shader's

struct WantedFinish {
    std::mutex mutex;
    gfx::Picture drawing;
    bool isNewDrawing = false;
    gfx::Picture sides;
    bool isNewSides = false;
    /** What lies over the whole window, and the parts of it that the renderer hasn't got yet. */
    gfx::Picture window;
    std::vector<Region> windowParts;
    bool hasMatrix = false;
    float matrix[9] = {};
    gfx::Filter filter = gfx::FILTER_NONE;
    float strength = 1.0f;
    gfx::PhotoLook photo;
    bool hasSmoothEdges = false;
    std::atomic<int> stereo{gfx::STEREO_OFF}, eye{0};
    /** The newest one for player 2's window. */
    gfx::Picture other;
    bool hasOther = false;
    bool keepsPicture = false;
    gfx::Page page = gfx::PAGE_NONE;
    float progress = 0.0f;
};
WantedFinish& GetWantedFinish() {
    static WantedFinish s_Wanted;
    return s_Wanted;
}

const uint32_t CONSTANT_BYTES = 128;  // room for either shader's

struct Constants {
    float rows[3][4];
    int32_t crop[4];
    int32_t pageCrop[4];
    float stretch[2];
    int32_t hasDrawing;
    int32_t filter;
    float strength;
    float time;
    int32_t page;
    float progress;
    float focus[2];
    int32_t photo;
};
struct HdrConstants {
    int32_t crop[4];
    float white;
    float boost;
    int32_t isPq;
};
struct BarsConstants {
    int32_t crop[4];
    int32_t size[2];
    int32_t step;
    int32_t side;
};
struct StereoConstants {
    int32_t left[4], right[4];
    int32_t size[2];
    int32_t kind;
};
static_assert(sizeof(Constants) <= CONSTANT_BYTES && sizeof(HdrConstants) <= CONSTANT_BYTES, "they fit");

/** A texture of the renderer's own: it has no memory of the game's behind it. */
Ref<Texture> MakeTexture(uint32_t width, uint32_t height, const char* name, uint32_t format = FORMAT_RGBA8) {
    TextureDescription description;
    description.format = format;
    description.width = width;
    description.height = height;
    Texture* texture = new Texture(description, nullptr, false);
    texture->name = name;
    Ref<Texture> result(texture);
    texture->Release();  // `result` keeps it
    return result;
}

bool HasSize(const Ref<Texture>& texture, uint32_t width, uint32_t height) {
    return texture && texture->Width(0) == width && texture->Height(0) == height;
}

}  // namespace

Ref<Texture> Finisher::RemakeFor(const Ref<Texture>& texture, uint32_t width, uint32_t height) {
    return HasSize(texture, width, height) ? texture : MakeTexture(width, height, "window of a test");
}

void Finisher::SetDrawing(gfx::Picture drawing) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    wanted.drawing = std::move(drawing);
    wanted.isNewDrawing = true;
}

void Finisher::SetSideDrawing(gfx::Picture drawing) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    wanted.sides = std::move(drawing);
    wanted.isNewSides = true;
}

void Finisher::SetWindowDrawing(int width, int height, std::vector<gfx::WindowPart> parts) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    gfx::Picture& all = wanted.window;
    if (all.width != width || all.height != height) {
        all.width = width;
        all.height = height;
        all.pixels.assign(static_cast<size_t>(4) * width * height, 0);
        wanted.windowParts.clear();
        if (width > 0 && height > 0) {
            wanted.windowParts.push_back({0, 0, 0, width, height, 1});
        }
    }
    for (const gfx::WindowPart& part : parts) {
        const gfx::Picture& picture = part.picture;
        if (part.x < 0 || part.y < 0 || picture.width <= 0 || picture.height <= 0 || part.x + picture.width > width || part.y + picture.height > height) {
            continue;
        }
        for (int y = 0; y < picture.height; y++) {
            memcpy(&all.pixels[(static_cast<size_t>(part.y + y) * width + part.x) * 4], &picture.pixels[static_cast<size_t>(y) * picture.width * 4],
                   static_cast<size_t>(4) * picture.width);
        }
        wanted.windowParts.push_back({part.x, part.y, 0, picture.width, picture.height, 1});
    }
    if (wanted.windowParts.size() > 32) {  // (no picture has been shown for a while)
        wanted.windowParts.assign(1, {0, 0, 0, width, height, 1});
    }
}

void Finisher::SetEye(gfx::Stereo stereo, int eye) {
    GetWantedFinish().stereo = stereo;
    GetWantedFinish().eye = eye;
}

void Finisher::SetMatrix(const float* matrix) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    wanted.hasMatrix = matrix != nullptr;
    if (matrix != nullptr) {
        memcpy(wanted.matrix, matrix, sizeof(wanted.matrix));
    }
}

void Finisher::SetFilter(gfx::Filter filter, float strength) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    wanted.filter = filter;
    wanted.strength = strength;
}

void Finisher::SetPhotoLook(const gfx::PhotoLook* look) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    wanted.photo = look != nullptr ? *look : gfx::PhotoLook();
}

void Finisher::SetSmoothEdges(bool isOn) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    wanted.hasSmoothEdges = isOn;
}

bool Finisher::Prepare(Pass* pass, const uint32_t* first, const uint32_t* last) {
    if (pass->pipeline != VK_NULL_HANDLE || pass->hasFailed) {
        return !pass->hasFailed;
    }
    Renderer& renderer = Renderer::Get();
    VkDevice device = renderer.device.device;
    pass->hasFailed = true;
    pass->module = renderer.shaders.Make(STAGE_COMPUTE, std::vector<uint32_t>(first, last));
    if (pass->module == nullptr) {
        return false;
    }
    if (m_Layout == VK_NULL_HANDLE) {
        VkDescriptorSetLayoutBinding bindings[4] = {};
        for (uint32_t i = 0; i < 4; i++) {
            bindings[i].binding = i;
            bindings[i].descriptorType = i != 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo set = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        set.bindingCount = 4;
        set.pBindings = bindings;
        Check(vkCreateDescriptorSetLayout(device, &set, nullptr, &m_SetLayout), "vkCreateDescriptorSetLayout");
        const VkPushConstantRange constants = {VK_SHADER_STAGE_COMPUTE_BIT, 0, CONSTANT_BYTES};
        VkPipelineLayoutCreateInfo layout = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.setLayoutCount = 1;
        layout.pSetLayouts = &m_SetLayout;
        layout.pushConstantRangeCount = 1;
        layout.pPushConstantRanges = &constants;
        Check(vkCreatePipelineLayout(device, &layout, nullptr, &m_Layout), "vkCreatePipelineLayout");
    }
    VkComputePipelineCreateInfo info = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = pass->module->module;
    info.stage.pName = "main";
    info.layout = m_Layout;
    if (vkCreateComputePipelines(device, renderer.m_PipelineCache, 1, &info, nullptr, &pass->pipeline) != VK_SUCCESS) {
        Log("No pipeline for the last step of the pictures");
        return false;
    }
    pass->hasFailed = false;
    return true;
}

void Finisher::KeepPicture() {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    wanted.keepsPicture = true;
}

void Finisher::SetPage(gfx::Page page, float progress) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    wanted.page = page;
    wanted.progress = progress;
}

void Finisher::Keep() {
    if (!m_Last || !m_Last->Prepare()) {
        return;
    }
    const uint32_t width = m_Last->Width(0), height = m_Last->Height(0), format = m_Last->description.format;
    if (!HasSize(m_Page, width, height) || m_Page->description.format != format) {
        m_Page = MakeTexture(width, height, "kept picture", format);
    }
    if (!m_Page->Prepare()) {
        m_Page = Ref<Texture>();
        return;
    }
    Renderer& renderer = Renderer::Get();
    VkImageCopy copy = {};
    copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.extent = {width, height, 1};
    vkCmdCopyImage(renderer.Begin().commands, m_Last->image, VK_IMAGE_LAYOUT_GENERAL, m_Page->image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
    renderer.End();
    m_PageCrop = m_LastCrop;
}

bool Finisher::Run(const Pass& pass, Texture* from, Texture* over, Texture* page, Texture* to, const Region& size, const void* constants, uint32_t bytes) {
    if (from == nullptr || to == nullptr || pass.pipeline == VK_NULL_HANDLE || m_Layout == VK_NULL_HANDLE ||
        m_SetLayout == VK_NULL_HANDLE || size.width <= 0 || size.height <= 0) {
        return false;
    }
    // Without a drawing or a page its place in the set still needs something: the picture.
    page = page != nullptr ? page : from;
    over = over != nullptr ? over : from;
    if (!from->Prepare() || !over->Prepare() || !page->Prepare() || !to->Prepare()) {
        return false;
    }
    if (from->image == VK_NULL_HANDLE || over->image == VK_NULL_HANDLE || page->image == VK_NULL_HANDLE ||
        to->image == VK_NULL_HANDLE || (to->usage & VK_IMAGE_USAGE_STORAGE_BIT) == 0) {
        return false;
    }
    Renderer& renderer = Renderer::Get();
    SamplerDescription linear;
    linear.minFilter = linear.magFilter = 1;
    const ViewDescription whole;
    VkDescriptorImageInfo images[4] = {
        {renderer.GetSampler(SamplerDescription()), from->GetView(whole, Texture::USE_SAMPLED, VK_IMAGE_VIEW_TYPE_2D), VK_IMAGE_LAYOUT_GENERAL},
        {renderer.GetSampler(linear), over->GetView(whole, Texture::USE_SAMPLED, VK_IMAGE_VIEW_TYPE_2D), VK_IMAGE_LAYOUT_GENERAL},
        {VK_NULL_HANDLE, to->GetView(whole, Texture::USE_STORAGE, VK_IMAGE_VIEW_TYPE_2D), VK_IMAGE_LAYOUT_GENERAL},
        {renderer.GetSampler(linear), page->GetView(whole, Texture::USE_SAMPLED, VK_IMAGE_VIEW_TYPE_2D), VK_IMAGE_LAYOUT_GENERAL},
    };
    for (const VkDescriptorImageInfo& image : images) {
        if (image.imageView == VK_NULL_HANDLE) {
            return false;
        }
    }
    VkCommandBuffer commands = renderer.Begin().commands;
    VkDescriptorSet set = renderer.AllocateSet(m_SetLayout);
    VkWriteDescriptorSet writes[4];
    for (uint32_t i = 0; i < 4; i++) {
        writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = i != 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(renderer.device.device, 4, writes, 0, nullptr);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pass.pipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, m_Layout, 0, 1, &set, 0, nullptr);
    vkCmdPushConstants(commands, m_Layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, bytes, constants);
    vkCmdDispatch(commands, (size.width + GROUP_SIZE - 1) / GROUP_SIZE, (size.height + GROUP_SIZE - 1) / GROUP_SIZE, 1);
    renderer.End();
    return true;
}

/** `crop`, or the whole texture when it is not a part of it. */
static Region GetPart(const Texture* texture, const Region& crop) {
    const int32_t width = static_cast<int32_t>(texture->Width(0)), height = static_cast<int32_t>(texture->Height(0));
    const bool isPart = crop.width > 0 && crop.height > 0 && crop.x >= 0 && crop.y >= 0 && crop.x + crop.width <= width && crop.y + crop.height <= height;
    return isPart ? crop : Region{0, 0, 0, width, height, 1};
}

void Finisher::Upload(Ref<Texture>* texture, const gfx::Picture& drawing, const char* name) {
    Renderer& renderer = Renderer::Get();
    if (!HasSize(*texture, drawing.width, drawing.height)) {
        *texture = MakeTexture(drawing.width, drawing.height, name);
    }
    // Its bytes go with the uploads that come before the commands below.
    if ((*texture)->Prepare()) {
        const VkDeviceSize size = VkDeviceSize(4) * drawing.width * drawing.height;
        Renderer::Staging staging = renderer.AllocateStaging(size);
        memcpy(staging.mapped, drawing.pixels.data(), size);
        renderer.m_Uploads.emplace_back();
        Renderer::Upload& upload = renderer.m_Uploads.back();
        upload.kind = Renderer::Upload::TEXELS;
        upload.texture = *texture;
        upload.staging = staging;
        VkBufferImageCopy copy = {};
        copy.bufferOffset = staging.offset;
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {(*texture)->Width(0), (*texture)->Height(0), 1};
        upload.copies.push_back(copy);
    }
}

Texture* Finisher::GetSides() {
    gfx::Picture drawing;
    {
        WantedFinish& wanted = GetWantedFinish();
        std::lock_guard<std::mutex> lock(wanted.mutex);
        if (std::exchange(wanted.isNewSides, false)) {
            drawing = std::move(wanted.sides);
            wanted.sides = gfx::Picture();
            m_HasSides = drawing.width > 1 && drawing.height > 0;
        }
    }
    if (m_HasSides && !drawing.pixels.empty()) {
        Upload(&m_Sides, drawing, "side bars");
    }
    return m_HasSides ? m_Sides.get() : nullptr;
}

Texture* Finisher::GetWindowDrawing() {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    const gfx::Picture& all = wanted.window;
    if (all.width <= 1 || all.height <= 0) {
        m_WindowDrawing = Ref<Texture>();
        return nullptr;
    }
    if (!HasSize(m_WindowDrawing, all.width, all.height)) {
        m_WindowDrawing = MakeTexture(all.width, all.height, "drawing over the window");
        wanted.windowParts.assign(1, {0, 0, 0, all.width, all.height, 1});
    }
    if (!m_WindowDrawing->Prepare()) {
        return nullptr;
    }
    if (!wanted.windowParts.empty()) {
        VkDeviceSize size = 0;
        for (const Region& part : wanted.windowParts) {
            size += VkDeviceSize(4) * part.width * part.height;
        }
        Renderer& renderer = Renderer::Get();
        Renderer::Staging staging = renderer.AllocateStaging(size);
        renderer.m_Uploads.emplace_back();
        Renderer::Upload& upload = renderer.m_Uploads.back();
        upload.kind = Renderer::Upload::TEXELS;
        upload.texture = m_WindowDrawing;
        upload.staging = staging;
        VkDeviceSize at = 0;
        for (const Region& part : wanted.windowParts) {
            const size_t row = static_cast<size_t>(4) * part.width;
            VkBufferImageCopy copy = {};
            copy.bufferOffset = staging.offset + at;
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            copy.imageOffset = {part.x, part.y, 0};
            copy.imageExtent = {static_cast<uint32_t>(part.width), static_cast<uint32_t>(part.height), 1};
            upload.copies.push_back(copy);
            for (int32_t y = 0; y < part.height; y++, at += row) {
                memcpy(static_cast<uint8_t*>(static_cast<void*>(staging.mapped)) + at, &all.pixels[(static_cast<size_t>(part.y + y) * all.width + part.x) * 4], row);
            }
        }
        wanted.windowParts.clear();
    }
    return m_WindowDrawing.get();
}

Texture* Finisher::Finish(Texture* texture, Region* crop) {
    Constants constants = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
    bool hasMatrix, keepsPicture;
    gfx::Picture drawing;
    bool isNewDrawing;
    {
        WantedFinish& wanted = GetWantedFinish();
        std::lock_guard<std::mutex> lock(wanted.mutex);
        hasMatrix = wanted.hasMatrix;
        constants.filter = wanted.filter;
        constants.strength = wanted.strength;
        for (int i = 0; hasMatrix && i < 9; i++) {
            constants.rows[i / 3][i % 3] = wanted.matrix[i];
        }
        isNewDrawing = std::exchange(wanted.isNewDrawing, false);
        if (isNewDrawing) {
            drawing = std::move(wanted.drawing);
            wanted.drawing = gfx::Picture();
        }
        keepsPicture = std::exchange(wanted.keepsPicture, false);
        constants.page = wanted.page;
        constants.progress = wanted.progress;
        const gfx::PhotoLook& photo = wanted.photo;
        if (photo.filter != gfx::FILTER_NONE) {
            constants.filter = photo.filter;
            constants.strength = 1.0f;
        }
        constants.photo = photo.look | photo.frame << 8 | photo.blur << 16 | (wanted.hasSmoothEdges ? 1 << 30 : 0);
        constants.focus[0] = photo.focusX;
        constants.focus[1] = photo.focusY;
    }
    if (keepsPicture) {
        Keep();
    }
    // The game's picture stays as it is until the next one is shown: that is when it may be kept.
    m_Last = Ref<Texture>(texture);
    m_LastCrop = *crop;
    if (!m_Page) {
        constants.page = gfx::PAGE_NONE;
    }
    if (isNewDrawing) {
        m_HasDrawing = drawing.width > 0 && drawing.height > 0;
    }
    const int eye = GetEye();
    Kept& kept = m_Kept[eye][m_NewKept[eye] ^= 1];
    kept.isUsed = false;
    if ((!hasMatrix && !m_HasDrawing && constants.filter == gfx::FILTER_NONE && constants.photo == 0 && constants.page == gfx::PAGE_NONE) || texture == nullptr || !texture->Prepare() ||
        !Prepare(&m_Finish, std::begin(FINISH_COMPUTE), std::end(FINISH_COMPUTE))) {
        return texture;
    }
    if (isNewDrawing && m_HasDrawing) {
        Upload(&m_Drawing, drawing, "drawing");
    }

    const Region from = GetPart(texture, *crop);
    Ref<Texture>& result = m_Results[eye];
    if (!HasSize(result, from.width, from.height)) {
        result = MakeTexture(from.width, from.height, "finished picture");
    }
    // (player 2's window has the world alone: the drawing is player 1's display)
    // (and a menu on the second screen has the drawing with it)
    const int stereo = GetWantedFinish().stereo;
    const bool isOther = (stereo == gfx::SECOND_WINDOW && eye == 0) || (stereo == gfx::SECOND_SCREEN && eye == 1);
    const bool hasDrawing = m_HasDrawing && m_Drawing && !isOther;
    constants.crop[0] = from.x;
    constants.crop[1] = from.y;
    constants.crop[2] = from.width;
    constants.crop[3] = from.height;
    constants.stretch[0] = Presenter::GetWanted().stretchX;
    constants.stretch[1] = Presenter::GetWanted().stretchY;
    constants.hasDrawing = hasDrawing;
    const bool hasPage = constants.page != gfx::PAGE_NONE;
    if (hasPage) {
        const Region page = GetPart(m_Page.get(), m_PageCrop);
        constants.pageCrop[0] = page.x;
        constants.pageCrop[1] = page.y;
        constants.pageCrop[2] = page.width;
        constants.pageCrop[3] = page.height;
    }
    static const auto s_Start = std::chrono::steady_clock::now();
    constants.time = std::chrono::duration<float>(std::chrono::steady_clock::now() - s_Start).count();
    if (!Run(m_Finish, texture, hasDrawing ? m_Drawing.get() : nullptr, hasPage ? m_Page.get() : nullptr, result.get(), from, &constants, sizeof(constants))) {
        return texture;
    }
    static_assert(sizeof(constants) <= sizeof(kept.constants), "it fits");
    memcpy(kept.constants, &constants, sizeof(constants));
    kept.isUsed = true;
    *crop = {0, 0, 0, from.width, from.height, 1};
    return result.get();
}

Texture* Finisher::PutTogether(Texture* texture, Region* crop) {
    const int stereo = GetWantedFinish().stereo;
    if (stereo == gfx::STEREO_OFF || texture == nullptr) {
        m_Left = Ref<Texture>();
        return texture;
    }
    const Region from = GetPart(texture, *crop);
    if (GetWantedFinish().eye == 0) {
        if (stereo == gfx::SECOND_WINDOW || stereo == gfx::SECOND_SCREEN) {
            KeepOther(texture, from);
        }
        m_Left = Ref<Texture>(texture);
        m_LeftCrop = from;
        return nullptr;
    }
    return Join(m_Left.get(), m_LeftCrop, texture, from, &m_Both, crop);
}

Texture* Finisher::Join(Texture* left, const Region& leftCrop, Texture* right, const Region& from, Ref<Texture>* both, Region* crop) {
    const int stereo = GetWantedFinish().stereo;
    if (stereo == gfx::SECOND_WINDOW || stereo == gfx::SECOND_SCREEN) {
        return right;
    }
    const uint32_t width = from.width * (stereo == gfx::STEREO_SIDES ? 2 : 1), height = from.height * (stereo == gfx::STEREO_STACKED ? 2 : 1);
    if (left == nullptr || !left->Prepare() || !right->Prepare() || !Prepare(&m_Stereo, std::begin(STEREO_COMPUTE), std::end(STEREO_COMPUTE))) {
        return right;
    }
    if (!HasSize(*both, width, height)) {
        *both = MakeTexture(width, height, "both eyes");
    }
    const Region size = {0, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1};
    const StereoConstants constants = {{leftCrop.x, leftCrop.y, leftCrop.width, leftCrop.height},
                                       {from.x, from.y, from.width, from.height},
                                       {size.width, size.height},
                                       stereo};
    if (!Run(m_Stereo, left, right, nullptr, both->get(), size, &constants, sizeof(constants))) {
        return right;
    }
    *crop = size;
    return both->get();
}

void Finisher::KeepOther(Texture* texture, const Region& crop) {
    Renderer& renderer = Renderer::Get();
    uint64_t done = 0;
    vkGetSemaphoreCounterValue(renderer.device.device, renderer.m_Timeline, &done);
    OtherRead *newest = nullptr, *free = nullptr;
    for (OtherRead& read : m_OtherReads) {
        if (read.serial != 0 && read.serial <= done && (newest == nullptr || read.serial > newest->serial)) {
            newest = &read;
        }
    }
    if (newest != nullptr) {
        WantedFinish& wanted = GetWantedFinish();
        std::lock_guard<std::mutex> lock(wanted.mutex);
        wanted.other.width = newest->width;
        wanted.other.height = newest->height;
        const uint8_t* const pixels = newest->buffer.allocation.mapped;
        wanted.other.pixels.assign(pixels, pixels + size_t(4) * newest->width * newest->height);
        wanted.hasOther = true;
    }
    for (OtherRead& read : m_OtherReads) {
        if (read.serial <= done) {
            read.serial = 0;
            free = &read;
        }
    }
    int width = crop.width / 2, height = crop.height / 2;
    if (GetWantedFinish().stereo == gfx::SECOND_SCREEN) {
        width = std::min(crop.width, 1280);
        height = crop.width > 0 ? crop.height * width / crop.width : 0;
    }
    if (free == nullptr || width <= 0 || height <= 0 || !texture->Prepare() || !Prepare(&m_Stereo, std::begin(STEREO_COMPUTE), std::end(STEREO_COMPUTE))) {
        return;  // (the graphics card is behind: this one is left out)
    }
    if (!HasSize(m_Other, width, height)) {
        m_Other = MakeTexture(width, height, "picture for the other window");
    }
    const Region size = {0, 0, 0, width, height, 1};
    const StereoConstants constants = {{crop.x, crop.y, crop.width, crop.height}, {crop.x, crop.y, crop.width, crop.height}, {width, height}, 10};
    if (!Run(m_Stereo, texture, nullptr, nullptr, m_Other.get(), size, &constants, sizeof(constants))) {
        return;
    }
    const VkDeviceSize bytes = VkDeviceSize(4) * width * height;
    if (free->buffer.size < bytes) {
        if (free->buffer.buffer != VK_NULL_HANDLE) {
            renderer.device.DestroyBuffer(free->buffer);
        }
        free->buffer = renderer.device.CreateBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    VkBufferImageCopy copy = {};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    vkCmdCopyImageToBuffer(renderer.Begin().commands, m_Other->image, VK_IMAGE_LAYOUT_GENERAL, free->buffer.buffer, 1, &copy);
    free->serial = renderer.End();
    free->width = width;
    free->height = height;
}

bool Finisher::TakeOther(gfx::Picture* out) {
    WantedFinish& wanted = GetWantedFinish();
    std::lock_guard<std::mutex> lock(wanted.mutex);
    if (!std::exchange(wanted.hasOther, false)) {
        return false;
    }
    *out = std::move(wanted.other);
    wanted.other = gfx::Picture();
    return true;
}

Texture* Finisher::ToHdr(Texture* texture, Region* crop, bool isPq, float white, float boost) {
    if (!Prepare(&m_ToHdr, std::begin(HDR_COMPUTE), std::end(HDR_COMPUTE))) {
        return texture;
    }
    const Region from = GetPart(texture, *crop);
    if (!HasSize(m_HdrResult, from.width, from.height)) {
        m_HdrResult = MakeTexture(from.width, from.height, "bright picture", FORMAT_RGBA16F);
    }
    const HdrConstants constants = {{from.x, from.y, from.width, from.height}, white, boost, isPq};
    if (!Run(m_ToHdr, texture, nullptr, nullptr, m_HdrResult.get(), from, &constants, sizeof(constants))) {
        return texture;
    }
    *crop = {0, 0, 0, from.width, from.height, 1};
    return m_HdrResult.get();
}

// --- Behind the picture ---

Texture* Finisher::Blur(Texture* texture, const Region& crop, Texture* sides, uint32_t width, uint32_t height, int32_t sideWidth) {
    if (!Prepare(&m_Bars, std::begin(BARS_COMPUTE), std::end(BARS_COMPUTE))) {
        return nullptr;
    }
    const uint32_t SMALL_WIDTH = 96, SMALL_HEIGHT = 54;
    for (Ref<Texture>& small : m_Blurred) {
        if (!HasSize(small, SMALL_WIDTH, SMALL_HEIGHT)) {
            small = MakeTexture(SMALL_WIDTH, SMALL_HEIGHT, "blurred picture");
        }
    }
    if (!HasSize(m_Background, width, height)) {
        m_Background = MakeTexture(width, height, "background");
    }
    const Region small = {0, 0, 0, static_cast<int32_t>(SMALL_WIDTH), static_cast<int32_t>(SMALL_HEIGHT), 1};
    const Region whole = {0, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1};
    const Region from = GetPart(texture, crop);
    BarsConstants constants = {{from.x, from.y, from.width, from.height}, {small.width, small.height}, 0, 0};
    if (!Run(m_Bars, texture, nullptr, texture, m_Blurred[0].get(), small, &constants, sizeof(constants))) {
        return nullptr;
    }
    constants.step = 1;
    if (!Run(m_Bars, m_Blurred[0].get(), nullptr, nullptr, m_Blurred[1].get(), small, &constants, sizeof(constants))) {
        return nullptr;
    }
    constants = {{0, 0, small.width, small.height}, {whole.width, whole.height}, 2, sides != nullptr ? sideWidth : 0};
    Texture* blurred = m_Blurred[1].get();
    return Run(m_Bars, blurred, sides, blurred, m_Background.get(), whole, &constants, sizeof(constants)) ? m_Background.get() : nullptr;
}

Texture* Finisher::DrawSides(Texture* behind, Texture* sides, uint32_t width, uint32_t height, int32_t sideWidth) {
    if (!Prepare(&m_Bars, std::begin(BARS_COMPUTE), std::end(BARS_COMPUTE))) {
        return nullptr;
    }
    if (!HasSize(m_Background, width, height)) {
        m_Background = MakeTexture(width, height, "background");
    }
    const Region whole = {0, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1};
    const BarsConstants constants = {{0, 0, whole.width, whole.height}, {whole.width, whole.height}, 3, sideWidth};
    return Run(m_Bars, behind, sides, behind, m_Background.get(), whole, &constants, sizeof(constants)) ? m_Background.get() : nullptr;
}

Texture* Finisher::DrawOverWindow(Texture* window, Texture* drawing, uint32_t width, uint32_t height) {
    if (!Prepare(&m_Bars, std::begin(BARS_COMPUTE), std::end(BARS_COMPUTE))) {
        return nullptr;
    }
    if (!HasSize(m_WindowResult, width, height)) {
        m_WindowResult = MakeTexture(width, height, "window with a drawing");
    }
    // As the drawing for the sides, which are then so wide that they meet in the middle.
    const Region whole = {0, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1};
    const BarsConstants constants = {{0, 0, whole.width, whole.height}, {whole.width, whole.height}, 3, whole.width / 2};
    return Run(m_Bars, window, drawing, window, m_WindowResult.get(), whole, &constants, sizeof(constants)) ? m_WindowResult.get() : nullptr;
}

// --- Pictures between the game's ---

int Finisher::GetEye() { return GetWantedFinish().stereo != gfx::STEREO_OFF ? GetWantedFinish().eye & 1 : 0; }

bool Finisher::HasTwoViews() { return GetWantedFinish().stereo != gfx::STEREO_OFF; }

Texture* Finisher::FinishBetween(Texture* texture, Region* crop, int eye, float time) {
    const Kept &before = m_Kept[eye][m_NewKept[eye] ^ 1], &now = m_Kept[eye][m_NewKept[eye]];
    if (now.isUsed && texture != nullptr && texture->Prepare()) {
        Constants constants, old;
        memcpy(&constants, now.constants, sizeof(constants));
        memcpy(&old, before.constants, sizeof(old));
        if (before.isUsed && old.page == constants.page && old.filter == constants.filter) {
            const auto mix = [time](float from, float to) { return from + (to - from) * time; };
            for (int i = 0; i < 12; i++) {
                constants.rows[i / 4][i % 4] = mix(old.rows[i / 4][i % 4], constants.rows[i / 4][i % 4]);
            }
            constants.strength = mix(old.strength, constants.strength);
            constants.progress = constants.progress >= old.progress ? mix(old.progress, constants.progress) : constants.progress;
            constants.time = mix(old.time, constants.time);
        }
        const Region from = GetPart(texture, *crop);
        constants.crop[0] = from.x;
        constants.crop[1] = from.y;
        constants.crop[2] = from.width;
        constants.crop[3] = from.height;
        Ref<Texture>& result = m_BetweenResults[eye];
        if (!HasSize(result, from.width, from.height)) {
            result = MakeTexture(from.width, from.height, "finished picture between");
        }
        if (Run(m_Finish, texture, constants.hasDrawing != 0 && m_Drawing ? m_Drawing.get() : nullptr,
                constants.page != gfx::PAGE_NONE && m_Page ? m_Page.get() : nullptr, result.get(), from, &constants, sizeof(constants))) {
            *crop = {0, 0, 0, from.width, from.height, 1};
            texture = result.get();
        }
    }
    const int stereo = GetWantedFinish().stereo;
    if (stereo == gfx::STEREO_OFF || texture == nullptr) {
        return texture;
    }
    const Region from = GetPart(texture, *crop);
    if (eye == 0) {
        m_BetweenLeft = Ref<Texture>(texture);
        m_BetweenLeftCrop = from;
        return nullptr;
    }
    return Join(m_BetweenLeft.get(), m_BetweenLeftCrop, texture, from, &m_BetweenBoth, crop);
}

void Finisher::Destroy() {
    VkDevice device = Renderer::Get().device.device;
    m_Background = m_BetweenResults[0] = m_BetweenResults[1] = m_BetweenLeft = m_BetweenBoth = Ref<Texture>();
    for (int i = 0; i < 2; i++) {
        m_Blurred[i] = Ref<Texture>();
    }
    m_Results[0] = m_Results[1] = m_Left = m_Both = Ref<Texture>();
    m_Drawing = Ref<Texture>();
    m_Sides = m_WindowDrawing = m_WindowResult = Ref<Texture>();
    m_HdrResult = Ref<Texture>();
    m_Other = Ref<Texture>();
    for (OtherRead& read : m_OtherReads) {
        if (read.buffer.buffer != VK_NULL_HANDLE) {
            Renderer::Get().device.DestroyBuffer(read.buffer);
        }
        read = OtherRead();
    }
    for (Pass* pass : {&m_Finish, &m_ToHdr, &m_Stereo, &m_Bars}) {
        vkDestroyPipeline(device, pass->pipeline, nullptr);
        if (pass->module != nullptr) {
            vkDestroyShaderModule(device, pass->module->module, nullptr);
        }
        *pass = Pass();
    }
    m_Last = Ref<Texture>();
    m_Page = Ref<Texture>();
    vkDestroyPipelineLayout(device, m_Layout, nullptr);
    vkDestroyDescriptorSetLayout(device, m_SetLayout, nullptr);
    m_Layout = VK_NULL_HANDLE;
    m_SetLayout = VK_NULL_HANDLE;
}

}  // namespace vk

namespace gfx {

void SetDrawing(Picture drawing) { vk::Finisher::SetDrawing(std::move(drawing)); }
void SetWindowDrawing(int width, int height, std::vector<WindowPart> parts) { vk::Finisher::SetWindowDrawing(width, height, std::move(parts)); }
void SetSideDrawing(Picture drawing) { vk::Finisher::SetSideDrawing(std::move(drawing)); }
void SetEye(Stereo stereo, int eye) { vk::Finisher::SetEye(stereo, eye); }
bool TakeOtherPicture(Picture* out) { return vk::Finisher::TakeOther(out); }
void SetColorMatrix(const float* matrix) { vk::Finisher::SetMatrix(matrix); }
void KeepPicture() { vk::Finisher::KeepPicture(); }
void SetPage(Page page, float progress) { vk::Finisher::SetPage(page, progress); }
void SetTheatreFrame(bool isOn) { vk::SetTheatreFrame(isOn); }
void SetFilter(Filter filter, float strength) { vk::Finisher::SetFilter(filter, strength); }
void SetPhotoLook(const PhotoLook* look) { vk::Finisher::SetPhotoLook(look); }
void SetSmoothEdges(bool isOn) { vk::Finisher::SetSmoothEdges(isOn); }

// --- pce/display.h ---

void SetTextureSampling(float anisotropy, float lodBias, bool hasPixels) { vk::Renderer::Get().SetSampling(anisotropy, lodBias, hasPixels); }

/** Changes a value that the swap chain is made with. */
static void Set(std::atomic<bool>& value, bool isOn) {
    if (value.exchange(isOn) != isOn) {
        vk::Renderer::Get().windowResized = true;
    }
}
void SetVariableRefresh(bool isOn) { Set(vk::Presenter::GetWanted().isVariable, isOn); }
void SetVerticalSync(bool isOn) { Set(vk::Presenter::GetWanted().isSynced, isOn); }
void SetBlurredBars(bool isOn) { vk::Presenter::GetWanted().hasBlurredBars = isOn; }
void SetEvenPacing(bool isOn) { vk::Presenter::GetWanted().isEven = isOn; }
void SetHdr(bool isOn, float whiteNits, float boost) {
    vk::Presenter::GetWanted().white = whiteNits;
    vk::Presenter::GetWanted().boost = boost;
    Set(vk::Presenter::GetWanted().isHdr, isOn);
}
HdrState GetHdrState() { return static_cast<HdrState>(vk::Presenter::GetWanted().hdrState.load()); }
void SetStretch(float x, float y) {
    vk::Presenter::GetWanted().stretchX = x;
    vk::Presenter::GetWanted().stretchY = y;
}
bool GetWindowSize(int* width, int* height) {
    *width = vk::Presenter::GetWanted().windowWidth;
    *height = vk::Presenter::GetWanted().windowHeight;
    return *width > 0 && *height > 0;
}
void SetTestWindow(int width, int height) {
    vk::Presenter::GetWanted().testWidth = width;
    vk::Presenter::GetWanted().testHeight = height;
}
float GetSideWidth() { return vk::Presenter::GetWanted().sideWidth; }
float GetPaceWait() { return vk::Presenter::GetWanted().wait; }

}  // namespace gfx
}  // namespace pce
