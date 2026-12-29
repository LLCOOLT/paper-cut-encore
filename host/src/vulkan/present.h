#pragma once
// Showing the finished pictures in a window, and the game's pace.

#include <atomic>
#include <chrono>
#include <vector>

#include "commands.h"
#include "pce/display.h"
#include "vk.h"

namespace pce {
namespace vk {

class Presenter {
public:
    /** Copies `crop` of `texture` to the window, as large as fits with its shape kept. The renderer's lock is held. Without `waits` it is left out
        when the display has no room for it yet. */
    void Present(Texture* texture, const Region& crop, bool waits = true);
    /** The same into a picture of SetTestWindow's size, as a window would show it; null without one. Its row 0 is the top. */
    Texture* PresentForTest(Texture* texture, const Region& crop);
    /** For pce/display.h: what is wanted, and what came of it. */
    struct Wanted {
        std::atomic<bool> isVariable{false}, isEven{false}, isHdr{false}, isSynced{false}, hasBlurredBars{false};
        std::atomic<float> white{200.0f}, boost{0.0f};
        std::atomic<float> stretchX{1.0f}, stretchY{1.0f};
        std::atomic<int> hdrState{gfx::HDR_OFF};
        std::atomic<int> windowWidth{0}, windowHeight{0};
        std::atomic<int> testWidth{0}, testHeight{0};
        std::atomic<float> sideWidth{0.0f};
        std::atomic<float> wait{0.0f};
    };
    static Wanted& GetWanted();

    /** Waits until `interval` 60ths of a second after the picture before. */
    void Pace(int interval);
    /** When Pace will let the next picture go. */
    std::chrono::steady_clock::time_point GetDue(int interval) const;
    void Destroy();

private:
    /** Where a picture goes in the window, and what is around it. */
    struct Layout {
        Texture* texture = nullptr;
        Region from = {};
        Texture *sides = nullptr, *background = nullptr;
        int32_t left = 0, top = 0, width = 0, height = 0;
        Texture* window = nullptr;  // all of it in one, as large as the window: the rest doesn't count then
    };
    bool MakeLayout(Texture* texture, const Region& crop, Layout* layout);
    bool PlacePicture(Texture* texture, const Region& crop, bool isHdr, Layout* layout);
    void Draw(VkCommandBuffer commands, VkImage window, const Layout& layout);

    bool CreateSurface(void* window);
    bool CreateSwapchain();
    void DestroySwapchain();

    void* m_Window = nullptr;
    int m_Returns = 0;  // host::GetReturnCount() when the surface was made
    VkSurfaceKHR m_Surface = VK_NULL_HANDLE;
    VkSwapchainKHR m_Swapchain = VK_NULL_HANDLE;
    VkExtent2D m_Extent = {};
    enum { HDR_NONE, HDR_LINEAR, HDR_PQ } m_Hdr = HDR_NONE;  // what the window takes
    std::vector<VkImage> m_Images;
    std::vector<VkSemaphore> m_Finished;  // for each image
    std::vector<VkSemaphore> m_Acquired;  // in turn, one more than there are images
    std::vector<uint64_t> m_AcquiredSerial;
    size_t m_Next = 0;
    Ref<Texture> m_TestWindow, m_WindowPicture;
    std::chrono::steady_clock::time_point m_Shown = {};
};

}  // namespace vk
}  // namespace pce
