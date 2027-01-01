#include "graphics_problem.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi.h>
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "launch.h"
#include "linux_start.h"

extern "C" const char* portTr(const char* english);  // extern/paper_cut/include/port/tr.h
#if defined(__ANDROID__) && defined(__aarch64__)
extern "C" void pce_GetDriverAdvice(char* out, size_t size);  // android_driver.c
extern "C" void portGpuDriverQuit(void);
#endif

namespace pce {
namespace host {
namespace {

enum { AMD = 0x1002, NVIDIA = 0x10de, INTEL = 0x8086 };

bool IsIn(uint32_t device, uint32_t first, uint32_t last) { return device >= first && device <= last; }

/** `text` with `first` in the place of its first %s and `second` in that of the next. */
std::string Fill(std::string text, const std::string& first, const std::string& second = "") {
    const size_t at = text.find("%s");
    if (at == std::string::npos) {
        return text;
    }
    const size_t next = text.find("%s", at + 2);
    if (next != std::string::npos) {
        text.replace(next, 2, second);
    }
    return text.replace(at, 2, first);
}

std::string GetVersionText(uint32_t version) { return std::to_string(version >> 22 & 0x7f) + "." + std::to_string(version >> 12 & 0x3ff); }

}  // namespace

// By the numbers of the chips. Only what is sure is said: anything else is GRAPHICS_UNKNOWN.
GraphicsVerdict JudgeCard(const gfx::Card& card) {
    const uint32_t device = card.device;
    if (card.isStandIn || !card.missing.empty()) {
        return GRAPHICS_OLD_DRIVER;  // (the card's own driver isn't there, or says that it has more than it does)
    }
    if (card.vendor == NVIDIA) {
        // From Maxwell on (GeForce 750 and 900) there are drivers with 1.3; Kepler's end with 1.2, and Fermi has none.
        return device < 0x1340 ? GRAPHICS_TOO_OLD : GRAPHICS_OLD_DRIVER;
    }
    if (card.vendor == INTEL) {
        // Before Skylake: Sandy and Ivy Bridge, Haswell, Broadwell, and the small processors of that time.
        for (const uint32_t family : {0x01u, 0x04u, 0x0au, 0x0cu, 0x0du, 0x0fu, 0x16u, 0x22u}) {
            if (device >> 8 == family) {
                return GRAPHICS_TOO_OLD;
            }
        }
        return device < 0x1900 || IsIn(device, 0x2900, 0x2fff) ? GRAPHICS_UNKNOWN : GRAPHICS_OLD_DRIVER;
    }
    if (card.vendor == AMD) {
        // Radeon HD 2000 to 6000 and the processors of that time have no Vulkan at all.
        if (IsIn(device, 0x6700, 0x677f) || IsIn(device, 0x6840, 0x685f) || IsIn(device, 0x6880, 0x68ff) || IsIn(device, 0x9400, 0x97ff) ||
            IsIn(device, 0x9900, 0x99ff)) {
            return GRAPHICS_TOO_OLD;
        }
        // Polaris, Vega, Navi: Radeon RX 400 and newer.
        if (IsIn(device, 0x67c0, 0x67ff) || IsIn(device, 0x6980, 0x699f) || IsIn(device, 0x6860, 0x687f) || IsIn(device, 0x66a0, 0x66af) ||
            IsIn(device, 0x7310, 0x75ff)) {
            return GRAPHICS_OLD_DRIVER;
        }
    }
    return GRAPHICS_UNKNOWN;
}

/** What a driver of the player's own has to do with it: Android on arm64. */
static std::string GetDriverAdvice() {
#if defined(__ANDROID__) && defined(__aarch64__)
    char advice[1024];
    pce_GetDriverAdvice(advice, sizeof(advice));
    return advice;
#else
    return "";
#endif
}

std::string DescribeProblem(const gfx::Card& card) {
    const std::string advice = GetDriverAdvice();
    if (!card.refused.empty()) {
        return Fill(portTr("The graphics couldn't be started this time (%s). Close other apps and programs, then try again. If this comes "
                           "back, restart your device."),
                    card.refused) +
               (advice.empty() ? "" : "\n\n" + advice);
    }
    std::string text = portTr("Paper Cut Encore needs a graphics card with Vulkan 1.3.");
    const auto add = [&text](const std::string& more) { text += "\n\n" + more; };
    if (card.name.empty()) {
        add(portTr("No graphics card with Vulkan was found."));
    } else if (card.version == 0) {
        add(Fill(portTr("Found: %s, without Vulkan."), card.name));
    } else {
        add(Fill(portTr("Found: %s, with Vulkan %s."), card.name, GetVersionText(card.version)));
    }
    if (!card.missing.empty()) {
        add(Fill(portTr("Its driver lacks: %s."), card.missing));
    }
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    add(!advice.empty() ? advice
                        : portTr("On a phone or tablet only an update of the system can bring a newer driver, and many older ones never get it."));
#else
    switch (JudgeCard(card)) {
    case GRAPHICS_TOO_OLD: add(portTr("This card is too old: no driver for it has Vulkan 1.3. The game needs a newer card or another computer.")); break;
    case GRAPHICS_OLD_DRIVER:
        add(portTr("The card is new enough, but its driver is too old or isn't installed. Get the newest driver from the maker of the card, then try again."));
        break;
    case GRAPHICS_UNKNOWN: add(portTr("Update the driver of your graphics card and try again. If this message comes back, the card is too old.")); break;
    }
#endif
    return text;
}

#if defined(_WIN32)
gfx::Card GetSystemCard() {
    gfx::Card card;
    // (a part of Windows, which is loaded only for this)
    const HMODULE library = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    typedef HRESULT(WINAPI * Create)(REFIID, void**);
    const auto create = library != nullptr ? reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(library, "CreateDXGIFactory1"))) : nullptr;
    IDXGIFactory1* factory = nullptr;
    if (create == nullptr || FAILED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)))) {
        return card;
    }
    IDXGIAdapter1* adapter = nullptr;
    size_t best = 0;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; i++) {
        DXGI_ADAPTER_DESC1 about = {};
        if (SUCCEEDED(adapter->GetDesc1(&about))) {
            const bool isStandIn = (about.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0 || about.VendorId == 0x1414;  // (Microsoft's, without a driver)
            // The one with the most memory of its own: a separate card before one built into the processor.
            const size_t memory = isStandIn ? 1 : about.DedicatedVideoMemory + 2;
            if (memory > best) {
                best = memory;
                char name[sizeof(about.Description) / sizeof(wchar_t) * 3 + 1] = "";
                WideCharToMultiByte(CP_UTF8, 0, about.Description, -1, name, sizeof(name) - 1, nullptr, nullptr);
                card.name = name;
                card.vendor = about.VendorId;
                card.device = about.DeviceId;
                card.isStandIn = isStandIn;
            }
        }
        adapter->Release();
    }
    factory->Release();
    return card;
}
#else
gfx::Card GetSystemCard() { return {}; }
#endif

void StopWithoutGraphics(const gfx::Card& found) {
    gfx::Card card = found;
    if (card.name.empty() || card.isStandIn) {
        const gfx::Card own = GetSystemCard();
        card = own.name.empty() ? card : own;
    }
    fprintf(stderr, "No graphics card can draw the game: \"%s\" %04x:%04x, Vulkan %s, lacks \"%s\", refused \"%s\"\n", card.name.c_str(), card.vendor, card.device,
            GetVersionText(card.version).c_str(), card.missing.c_str(), card.refused.c_str());
    pce_LinuxStartSay("stopped: no graphics card with Vulkan 1.3");
#if defined(__ANDROID__) && defined(__aarch64__)
    if (!card.refused.empty()) {
        portGpuDriverQuit();  // (it may well work the next time)
    }
#endif
    TellProblem(DescribeProblem(card));
    // (at once: the game has begun, and none of it could go on or end in its own way)
    fflush(nullptr);
    _Exit(EXIT_CODE_GRAPHICS);
}

}  // namespace host
}  // namespace pce
