// Shows a few pictures in the host's window through nn::gfx's swap chain, with a change of its size in between, and
// closes it the way a player does.
#include <atomic>
#include <chrono>
#include <thread>

#include "common.h"

extern "C" {
__declspec(dllimport) void* __stdcall FindWindowA(const char*, const char*);
__declspec(dllimport) int __stdcall SetWindowPos(void*, void*, int, int, int, int, unsigned);
__declspec(dllimport) int __stdcall PostMessageA(void*, unsigned, uintptr_t, intptr_t);
}

// The game's side of ending (sdk/src/system/oe.cpp): this one never says that it is done.
static std::atomic<int> s_ExitRequests{0};
namespace pce {
void RequestExit() { s_ExitRequests++; }
bool WaitForExitRequestHandled(int) { return false; }
}  // namespace pce

int main() {
    CHECK(pce::gfx::OpenWindow("Paper Cut Encore: gfx test", 480, 270), "no window");
    void* window = FindWindowA("PaperCutEncore", "Paper Cut Encore: gfx test");
    CHECK(window != nullptr, "the window is not found");
    CHECK(!pce::gfx::SaveScreenshot("screen.png"), "a screenshot before the first picture");
    Screen* s = new Screen;
    SwapChainInfo info;
    info.SetDefault();
    info.SetWidth(1920);
    info.SetHeight(1080);
    SwapChain chain;
    const size_t size = SwapChain::CalculateScanBufferSize(&s->device, info);
    const ptrdiff_t offset = s->invisible->Allocate(size, SwapChain::CalculateScanBufferAlignment(&s->device, info));
    chain.Initialize(&s->device, info, &s->invisible->pool, offset, size);
    ColorTargetView* views[2];
    chain.GetScanBufferViews(views, 2);
    nvnWindowSetCrop(chain.GetNvnWindow(), 0, 0, 1600, 900);
    Semaphore semaphore;
    for (int frame = 0; frame < 90; frame++) {
        if (frame == 40) {
            SetWindowPos(window, nullptr, 40, 40, 300, 400, 0x14);
        }
        int index;
        chain.AcquireNextScanBufferIndex(&index, &semaphore, nullptr);
        s->Begin();
        s->commands.ClearColor(views[index], frame / 90.0f, 0.3f, 0.6f, 1, nullptr);
        // The lowest rows of the picture in another colour, to see which way up it is.
        const ColorTargetView* view = views[index];
        const float red[4] = {1, 0, 0, 1};
        s->commands.SetRenderTargets(1, &view, nullptr);
        s->SetViewport(0, 0, 1920, 200);
        nvnCommandBufferClearColor(s->commands.GetNvnCommandBuffer(), 0, red, 15);
        s->commands.End();
        s->queue.ExecuteCommand(&s->commands, &s->fence);
        s->queue.Present(&chain, 1);
        s->fence.Sync(nn::TimeSpan::FromMilliSeconds(1000));
    }
    CHECK(pce::gfx::GetStatistics().frames == 90, "frames");
    CHECK(pce::gfx::SaveScreenshot("screen.png"), "no screenshot");
    PostMessageA(window, 0x10 /* WM_CLOSE */, 0, 0);
    for (int i = 0; i < 100 && s_ExitRequests == 0; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(s_ExitRequests == 1, "%d requests to end", s_ExitRequests.load());
    int result = Finish();
    pce::gfx::CloseWindow();
    CHECK(FindWindowA("PaperCutEncore", nullptr) == nullptr, "the window is still there");
    return result | (g_Failures != 0);
}
