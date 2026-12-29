#include "pcc/launcher/launcher.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include "launcher_brand.h"
#include "launcher_look.h"
#include "launcher_pcc_glue.h"
#include "launcher_stage.h"
#include "launcher_style.h"
#include "pcc/tr.h"

namespace pcc {
namespace launcher {
namespace {

enum TabId { TAB_PLAY, TAB_SETTINGS, TAB_MODS, TAB_ABOUT };

#if defined(__APPLE__) && TARGET_OS_IPHONE
constexpr bool kHomeQuit = false;
#else
constexpr bool kHomeQuit = true;
#endif

std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool ContainsCaseInsensitive(const std::string& haystack, const std::string& needle) {
    return needle.empty() || Lower(haystack).find(Lower(needle)) != std::string::npos;
}

// Text shortened with "..." to fit width (UTF-8 kept whole), matching Paper Cut 0.7.1.
std::string FitText(const std::string& text, float width) {
    if (width <= 0.f || ImGui::CalcTextSize(text.c_str()).x <= width) {
        return text;
    }
    std::string s = text;
    while (!s.empty() && ImGui::CalcTextSize((s + "...").c_str()).x > width) {
        while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) {
            s.pop_back();
        }
        if (!s.empty()) {
            s.pop_back();
        }
    }
    return s.empty() ? std::string("...") : (s + "...");
}

// A page's torn-paper sheet filling `size` (0: remaining space), matching Paper Cut 0.7.1's beginCard.
void BeginCard(const char* id, ImVec2 size, float scale, float padY = 16.f, ImGuiWindowFlags flags = 0, float shadow = 8.f) {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (size.x <= 0.f) size.x = avail.x;
    if (size.y <= 0.f) size.y = std::max(10.f, avail.y - shadow * scale);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    launcherPanel(ImGui::GetWindowDrawList(), at, ImVec2(at.x + size.x, at.y + size.y), scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.f * scale, padY * scale));
    ImGui::BeginChild(id, size, ImGuiChildFlags_AlwaysUseWindowPadding, flags);
    ImGui::PopStyleVar();
}

// A transparent section inside a paper sheet, matching Paper Cut 0.7.1's beginPart.
void BeginPart(const char* id, ImVec2 size, float scale, float padX, float padY, ImGuiWindowFlags flags = 0) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padX * scale, padY * scale));
    ImGui::BeginChild(id, size, ImGuiChildFlags_AlwaysUseWindowPadding, flags | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
}

// A dotted ink rule on the paper sheet between two sections, matching Paper Cut 0.7.1's pageRule.
void PageRule(ImDrawList* dl, ImVec2 a, ImVec2 b, float scale) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    const float step = 9.f * scale;
    const float dot = 4.5f * scale;
    const ImVec2 d(len > 0.f ? dx / len : 0.f, len > 0.f ? dy / len : 0.f);
    for (float t = 0.f; t < len; t += step) {
        const float e = std::min(t + dot, len);
        dl->AddLine(ImVec2(a.x + d.x * t, a.y + d.y * t), ImVec2(a.x + d.x * e, a.y + d.y * e),
                    IM_COL32(86, 66, 52, 110), std::max(1.f, 1.6f * scale));
    }
}

struct Translator {
    pcc::tr::Table table;
    std::string loadedLang;

    void LoadIfNeeded(const std::string& assetsFolder, const std::string& lang) {
        if (lang == loadedLang) return;
        loadedLang = lang;
        table.Clear();
        if (assetsFolder.empty() || lang.empty() || lang == "en") return;
        const std::filesystem::path dir = std::filesystem::u8path(assetsFolder) / "lang" / lang;
        table.LoadDirectory(dir.generic_u8string());
    }

    std::string Get(const Host& host, const char* key) const {
        if (host.text) {
            const std::string got = host.text(key);
            if (!got.empty() && got != key) return got;
        }
        return table.GetString(key);
    }
};

void SaveScreenshot(SDL_Renderer* renderer, const std::string& path) {
    if (renderer == nullptr || path.empty()) return;
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
    if (surface != nullptr) {
        std::filesystem::create_directories(std::filesystem::u8path(path).parent_path());
        if (path.size() > 4 && Lower(path.substr(path.size() - 4)) == ".bmp") {
            SDL_SaveBMP(surface, path.c_str());
        } else {
            SDL_SavePNG(surface, path.c_str());
        }
        SDL_DestroySurface(surface);
    }
}

}  // namespace

LaunchRequest Run(const Host& host, Program& program) {
    LaunchRequest result;
    result.action = LaunchRequest::ACTION_QUIT;

    const bool isHeadlessShot = !program.screenshotPath.empty();
#if defined(_WIN32)
    if (isHeadlessShot) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "windows");
    }
#endif
#if defined(__APPLE__) && TARGET_OS_IPHONE
    // Match Paper Cut 0.7.1: allow landscape & portrait on iOS.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight Portrait");
#endif
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    // Handle touch directly so scrolling and taps do not fight synthetic mouse events.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "[launcher] SDL_Init failed: %s\n", SDL_GetError());
        return result;
    }

    SDL_WindowFlags winFlags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (isHeadlessShot) {
        winFlags |= SDL_WINDOW_HIDDEN;
    }
    SDL_Window* window = SDL_CreateWindow(program.appName.c_str(), program.initialWidth, program.initialHeight, winFlags);
    if (window == nullptr) {
        fprintf(stderr, "[launcher] SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return result;
    }
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr) {
        fprintf(stderr, "[launcher] SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return result;
    }
    SDL_SetRenderVSync(renderer, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;

    pccLauncherSetContext(window, renderer, program.assetsFolder, program.subtitle);
    pccLauncherSetTheme(program.wordmarkSecondLine, program.tealCurtains, program.stageConfetti);
    pccLauncherSetSoundCallback(host.playSound);
    pccLauncherResetFonts();
    portUiInit();

    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    Translator tr;
    tr.LoadIfNeeded(program.assetsFolder, program.currentLanguage);
    const auto T = [&](const char* key) { return tr.Get(host, key); };

    struct TabDef {
        TabId id;
        const char* key;
        LauncherTabColour colour;
    };
    // Match Paper Cut 0.7.1's 4-tab bar: Linked Games ("Your games") and Language live on the Play/Home page.
    std::vector<TabDef> tabDefs;
    tabDefs.push_back({TAB_PLAY, "Play", LauncherTabColour::Red});
    if (!program.settingGroups.empty()) tabDefs.push_back({TAB_SETTINGS, "Settings", LauncherTabColour::Orange});
    if (!program.mods.empty()) tabDefs.push_back({TAB_MODS, "Mods", LauncherTabColour::Green});
    tabDefs.push_back({TAB_ABOUT, "About", LauncherTabColour::Blue});

    int tabIdx = std::clamp(program.initialTab, 0, static_cast<int>(tabDefs.size()) - 1);
    int selectedGame = program.games.empty() ? -1 : 0;
    for (int i = 0; i < static_cast<int>(program.games.size()); i++) {
        if (program.games[i].ready && program.games[i].fault.empty()) {
            selectedGame = i;
            break;
        }
    }
    int selectedGroup = program.settingGroups.empty() ? -1 : 0;
    int openLinkedIdx = -1;  // Expanded inline detail drawer under "Your games" grid
    char searchBuf[128] = "";
    float playBarH = 0.f;
    float langRowH = 0.f;
    float gamesAfterH = 0.f;
    bool askQuit = false;
    bool skipIntro = isHeadlessShot;
    bool running = true;
    int frameCount = 0;
    const Uint64 startTicks = SDL_GetTicks();

    const std::string emptyCopy = !program.emptyGameText.empty() ? program.emptyGameText
                                                                 : T("No game added yet. Choose your game folder below.");
    const std::string readyCopy = !program.readyGameText.empty() ? program.readyGameText
                                                                 : T("All shaders are ready.");
    const std::string prepCopy = !program.needsPrepareText.empty()
                                     ? program.needsPrepareText
                                     : T("First launch translates shaders once for your GPU.");

    struct TouchState {
        bool down = false;
        bool scrolling = false;
        bool suppressedTap = false;
        bool scrollTargetPending = false;
        SDL_FingerID fingerId = 0;
        ImVec2 start{0.f, 0.f};
        ImVec2 last{0.f, 0.f};
        Uint64 lastMoveTicks = 0;
        ImGuiID scrollWindowId = 0;
        float pendingScrollDeltaY = 0.f;
        float scrollVelocity = 0.f;  // logical pts/sec (positive = finger moved down, Scroll.y decreases)

        static ImGuiWindow* findScrollWindow(const ImVec2& pos) {
            ImGuiContext* ctx = ImGui::GetCurrentContext();
            if (ctx == nullptr) {
                return nullptr;
            }
            ImGuiWindow* hit = nullptr;
            ImGui::FindHoveredWindowEx(pos, true, &hit, nullptr);
            if (ImGuiWindow* modal = ImGui::GetTopMostPopupModal()) {
                if (hit == nullptr || !ImGui::IsWindowWithinBeginStackOf(hit->RootWindow, modal)) {
                    return nullptr;
                }
            }
            for (ImGuiWindow* w = hit; w != nullptr;
                 w = (w->Flags & ImGuiWindowFlags_ChildWindow) ? w->ParentWindow : nullptr) {
                if ((w->Active || w->WasActive) && !w->Hidden &&
                    (w->Flags & ImGuiWindowFlags_NoScrollWithMouse) == 0 && w->ScrollMax.y > 0.f) {
                    return w;
                }
                if ((w->Flags & ImGuiWindowFlags_Modal) != 0) {
                    break;
                }
            }
            return nullptr;
        }

        void stopScroll() {
            scrollTargetPending = false;
            scrollWindowId = 0;
            pendingScrollDeltaY = 0.f;
            scrollVelocity = 0.f;
        }

        void forget(ImGuiIO& targetIo) {
            if (down) {
                targetIo.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
                targetIo.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            }
            down = false;
            scrolling = false;
            suppressedTap = false;
            stopScroll();
        }

        void applyScroll(ImGuiIO& targetIo) {
            if (scrollTargetPending) {
                scrollTargetPending = false;
                ImGuiWindow* w = findScrollWindow(start);
                scrollWindowId = (w != nullptr) ? w->ID : 0;
            }
            ImGuiWindow* target = (scrollWindowId != 0) ? ImGui::FindWindowByID(scrollWindowId) : nullptr;
            if (target == nullptr || !(target->Active || target->WasActive) || target->Hidden || target->ScrollMax.y <= 0.f) {
                pendingScrollDeltaY = 0.f;
                scrollVelocity = 0.f;
                scrollWindowId = 0;
                return;
            }
            if (pendingScrollDeltaY != 0.f) {
                const float nextY = std::clamp(target->Scroll.y - pendingScrollDeltaY, 0.f, target->ScrollMax.y);
                ImGui::SetScrollY(target, nextY);
                pendingScrollDeltaY = 0.f;
            } else if (!down && std::fabs(scrollVelocity) > 12.f) {
                const float dt = std::clamp(targetIo.DeltaTime, 0.f, 0.05f);
                const float nextY = std::clamp(target->Scroll.y - scrollVelocity * dt, 0.f, target->ScrollMax.y);
                ImGui::SetScrollY(target, nextY);
                if (nextY <= 0.f || nextY >= target->ScrollMax.y) {
                    scrollVelocity = 0.f;
                } else {
                    scrollVelocity *= std::exp(-5.0f * dt);
                }
            } else if (!down) {
                scrollVelocity = 0.f;
            }
        }

        void onFinger(const SDL_Event& event, ImGuiIO& targetIo) {
            if (targetIo.DisplaySize.x <= 0.f || targetIo.DisplaySize.y <= 0.f) {
                return;
            }
            const ImVec2 p(std::clamp(event.tfinger.x, 0.f, 1.f) * targetIo.DisplaySize.x,
                           std::clamp(event.tfinger.y, 0.f, 1.f) * targetIo.DisplaySize.y);
            const Uint64 nowTicks = SDL_GetTicks();
            if (event.type == SDL_EVENT_FINGER_DOWN) {
                if (down && event.tfinger.fingerID != fingerId) {
                    return;
                }
                // Defer mouse press until FINGER_UP so scrolling never flashes or clicks controls.
                suppressedTap = std::fabs(scrollVelocity) > 150.f;
                stopScroll();
                down = true;
                scrolling = false;
                fingerId = event.tfinger.fingerID;
                start = p;
                last = p;
                lastMoveTicks = nowTicks;
                return;
            }
            if (!down || event.tfinger.fingerID != fingerId) {
                return;
            }
            if (event.type == SDL_EVENT_FINGER_MOTION) {
                const float dx = p.x - start.x;
                const float dy = p.y - start.y;
                const float stepY = p.y - last.y;
                if (!scrolling) {
                    if (std::fabs(dy) > 6.f && std::fabs(dy) >= 0.85f * std::fabs(dx)) {
                        scrolling = true;
                        suppressedTap = true;
                        scrollTargetPending = true;
                        pendingScrollDeltaY += dy;
                    } else if (dx * dx + dy * dy > 16.f * 16.f) {
                        suppressedTap = true;
                    }
                } else {
                    pendingScrollDeltaY += stepY;
                }
                if (scrolling && nowTicks > lastMoveTicks) {
                    const float dtSec = static_cast<float>(nowTicks - lastMoveTicks) * 0.001f;
                    if (dtSec > 0.001f && dtSec < 0.25f) {
                        const float instVel = std::clamp(stepY / dtSec, -3500.f, 3500.f);
                        scrollVelocity = scrollVelocity * 0.35f + instVel * 0.65f;
                    }
                }
                last = p;
                lastMoveTicks = nowTicks;
                return;
            }
            if (event.type == SDL_EVENT_FINGER_CANCELED) {
                down = false;
                scrolling = false;
                suppressedTap = false;
                stopScroll();
                return;
            }
            // SDL_EVENT_FINGER_UP
            if (scrolling) {
                if (nowTicks > lastMoveTicks + 90) {
                    scrollVelocity = 0.f;  // Finger paused before lifting: no fling inertia.
                }
            } else if (!suppressedTap) {
                // ImGui trickles Pos -> Down -> Up -> Offscreen across frames for clean touch tap & no sticky hover.
                targetIo.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
                targetIo.AddMousePosEvent(start.x, start.y);
                targetIo.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
                targetIo.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
                targetIo.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            }
            down = false;
            scrolling = false;
            suppressedTap = false;
        }
    } touchState;

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_MOTION ||
                ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED) {
                touchState.onFinger(ev, io);
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST || ev.type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
                       ev.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
                touchState.forget(io);
                ImGui_ImplSDL3_ProcessEvent(&ev);
            } else {
                ImGui_ImplSDL3_ProcessEvent(&ev);
            }
            if (ev.type == SDL_EVENT_QUIT) {
                const ProgressState prog = program.getProgress ? program.getProgress() : ProgressState{};
                if (prog.active) {
                    askQuit = true;
                } else {
                    running = false;
                }
            }
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) {
                if (kHomeQuit) askQuit = !askQuit;
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_KEY_DOWN) {
                skipIntro = true;
            }
        }

        const float time = float(SDL_GetTicks() - startTicks) * 0.001f;
        pccLauncherSetCalmOverride(static_cast<bool>(host.calmMotion), host.calmMotion ? host.calmMotion() : false);
        pccLauncherSetLargeText(host.largeText && host.largeText());
        tr.LoadIfNeeded(program.assetsFolder, program.currentLanguage);

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        touchState.applyScroll(io);

        const float winW = io.DisplaySize.x;
        const float winH = io.DisplaySize.y;

        // Exact Paper Cut 0.7.1 mobile/phone scaling.
        const bool touch = launcherFontsScale() > 1.f;
        const bool sideways = winW > winH * 1.6f;
        float baseScale = launcherUiScale(!touch ? 1.f : sideways ? 1.3f : 1.6f);
        if (sideways && winH < 540.f) {
            baseScale = std::min(baseScale, std::max(0.68f, winH / 540.f));
        }

        launcherStyleInit(baseScale);
        if (touch) {
            ImGui::GetStyle().ScrollbarSize = std::max(6.f, 8.f * baseScale);
        }

        ImVec2 stageMin, stageMax;
        launcherBackdrop(time, baseScale, &stageMin, &stageMax);
        const float stageW = std::max(100.0f, stageMax.x - stageMin.x);
        const float stageH = std::max(100.0f, stageMax.y - stageMin.y);
        const bool shortStage = stageH < 560.f * baseScale || launcherStageShort();
        const bool compact = shortStage;
        const float narrowAt = sideways ? 600.f : 820.f;
        const bool stacked = stageW < narrowAt * baseScale || stageH > stageW * 1.4f;

        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const float stageCX = (stageMin.x + stageMax.x) * 0.5f;
        float indent = 0.0f;
        const float titleRoom = stageH * (shortStage ? 0.62f : 1.f);
        float titleBottom = stageMin.y;
        if (program.drawWordmark) {
            program.drawWordmark(bg, stageCX, stageMin.y, stageW, baseScale, time);
            titleBottom = stageMin.y + (shortStage ? 44.0f : 78.0f) * baseScale;
        } else {
            titleBottom = launcherBrandTitle(bg, stageCX, stageMin.x, stageMin.y, stageW, titleRoom, baseScale,
                                             launcherStageStill() ? 0.f : time, compact, &indent);
        }

        const float tabRow = gLauncherFonts.heading->FontSize * io.FontGlobalScale + 24.f * baseScale;
        const float bodyY = compact ? std::max(stageMin.y, titleBottom - tabRow) : titleBottom;
        const float bodyH = std::max(120.0f, stageMax.y - bodyY);

        ImGui::SetNextWindowPos(ImVec2(stageMin.x, bodyY), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(stageW, bodyH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                            ImVec2(ImGui::GetStyle().WindowPadding.x, compact ? 3.f * baseScale : ImGui::GetStyle().WindowPadding.y));
        ImGui::Begin("##launcher_root", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground);
        ImGui::PopStyleVar();
        ImGui::PushFont(gLauncherFonts.body);

        // Tabs row (+ Quit button on desktop only, matching Paper Cut 0.7.1 kHomeQuit)
        std::vector<std::string> tabLabels;
        tabLabels.reserve(tabDefs.size());
        for (const auto& td : tabDefs) tabLabels.push_back(T(td.key));
        std::vector<LauncherTab> tabItems;
        tabItems.reserve(tabDefs.size());
        for (size_t i = 0; i < tabDefs.size(); i++) tabItems.push_back({tabLabels[i].c_str(), tabDefs[i].colour});

        const std::string quitText = T("Quit");
        const float quitW = kHomeQuit ? (ImGui::CalcTextSize(quitText.c_str()).x + 44.f * baseScale) : 0.f;
        const float quitReserve = kHomeQuit ? (quitW + 12.f * baseScale) : 0.f;
        const float rowRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        if (compact && indent > 0.f) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::min(indent, stageW * 0.46f));
        }
        const int prevTabIdx = tabIdx;
        tabIdx = launcherTabs(tabItems.data(), static_cast<int>(tabItems.size()), tabIdx, baseScale, quitReserve);
        if (tabIdx != prevTabIdx) {
            touchState.stopScroll();
        }
        const float tabsBottom = ImGui::GetItemRectMax().y;
        if (kHomeQuit) {
            const ImVec2 tabMin = ImGui::GetItemRectMin();
            const ImVec2 tabMax = ImGui::GetItemRectMax();
            const float btnH = ImGui::GetTextLineHeight() + 16.f * baseScale;
            ImGui::SameLine(0, 0);
            ImGui::SetCursorScreenPos(
                ImVec2(rowRight - quitW - 4.f * baseScale, tabMin.y + std::max(0.f, (tabMax.y - tabMin.y - btnH) * 0.5f)));
            if (launcherButton(quitText.c_str(), ImVec2(quitW, btnH), baseScale, LauncherButton::Normal)) {
                askQuit = true;
            }
        }
        if (compact) {
            ImGui::SetCursorScreenPos(
                ImVec2(ImGui::GetWindowPos().x + ImGui::GetStyle().WindowPadding.x, tabsBottom + 4.f * baseScale));
        } else {
            ImGui::Dummy(ImVec2(0, 2.f * baseScale));
        }

        const ImVec2 pageMin = ImGui::GetCursorScreenPos();
        const ImVec2 pageMax(pageMin.x + ImGui::GetContentRegionAvail().x, pageMin.y + ImGui::GetContentRegionAvail().y - 8.f * baseScale);

        // Optional onboarding banner
        if (program.showOnboarding) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.99f, 0.94f, 0.76f, 0.95f));
            ImGui::BeginChild("##onboard", ImVec2(0, 60.0f * baseScale), true);
            ImGui::TextWrapped("%s", T("Welcome! Add your own legally dumped copy of the game to get started.").c_str());
            if (program.finishOnboarding) {
                ImGui::SameLine();
                if (launcherButton(T("Got it").c_str(), ImVec2(0, 32.0f * baseScale), baseScale, LauncherButton::Normal)) {
                    program.finishOnboarding();
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }

        const TabId activeTab = tabDefs[tabIdx].id;
        const ProgressState progress = program.getProgress ? program.getProgress() : ProgressState{};
        const bool haveGame = selectedGame >= 0 && selectedGame < static_cast<int>(program.games.size());

        auto drawPlayBarContents = [&](float barW, bool narrowBar) {
            const float bigH = shortStage ? ImGui::GetFrameHeight() * 1.1f
                                          : std::max(ImGui::GetFrameHeight() * 1.45f,
                                                     gLauncherFonts.heading->FontSize * io.FontGlobalScale * 1.5f);
            const float bigW = narrowBar ? std::max(120.f * baseScale, barW - 12.f * baseScale)
                                         : std::min(barW * 0.30f, 300.f * baseScale);
            const bool canPlay = haveGame && program.games[selectedGame].ready && program.games[selectedGame].fault.empty();
            const bool needsPrep = haveGame && program.games[selectedGame].needsPrepare && program.prepareGame;
            const std::string skipLabel = T("Skip next time");
            const float skipW = program.setSkipNextTime
                                    ? (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x +
                                       ImGui::CalcTextSize(skipLabel.c_str()).x + 12.f * baseScale)
                                    : 0.f;

            if (progress.active) {
                const bool showCancel = progress.canCancel && static_cast<bool>(program.cancelPrepare);
                const float cancelW = 130.f * baseScale;
                const float barWidth = (!narrowBar && showCancel) ? std::max(120.f, barW - cancelW - 22.f * baseScale)
                                                                   : std::max(120.f, barW - 12.f * baseScale);
                ImGui::ProgressBar(std::clamp(progress.fraction, 0.0f, 1.0f),
                                   ImVec2(barWidth, std::max(28.f * baseScale, ImGui::GetFrameHeight())),
                                   progress.message.c_str());
                if (showCancel) {
                    if (!narrowBar) {
                        ImGui::SameLine(0, 10.f * baseScale);
                    }
                    if (launcherButton(T("Cancel").c_str(), ImVec2(narrowBar ? barWidth : cancelW, 0), baseScale,
                                       LauncherButton::Normal)) {
                        program.cancelPrepare();
                    }
                }
                return;
            }

            const float y0 = ImGui::GetCursorPosY();
            ImGui::BeginDisabled(!canPlay);
            const std::string actionLabel = needsPrep ? T("Prepare & Play") : T("Play");
            ImGui::PushFont(gLauncherFonts.heading);
            const bool pressedPlay = launcherButton(actionLabel.c_str(), ImVec2(bigW, bigH), baseScale, LauncherButton::Primary);
            ImGui::PopFont();
            if (pressedPlay) {
                if (needsPrep) {
                    program.prepareGame(selectedGame);
                } else if (haveGame) {
                    result.action = LaunchRequest::ACTION_PLAY;
                    result.gameIndex = selectedGame;
                    running = false;
                }
            }
            ImGui::EndDisabled();

            if (!narrowBar) {
                const float statusAvail = std::max(80.f, barW - bigW - skipW - 44.f * baseScale);
                ImGui::SameLine(0, 16.f * baseScale);
                ImGui::BeginGroup();
                ImGui::SetCursorPosY(y0 + std::max(0.f, (bigH - ImGui::GetTextLineHeightWithSpacing() * 1.4f) * 0.5f));
                if (!progress.error.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.14f, 0.14f, 1.0f));
                    ImGui::TextUnformatted(FitText(progress.error, statusAvail).c_str());
                    ImGui::PopStyleColor();
                } else if (haveGame) {
                    const GameEntry& g = program.games[selectedGame];
                    if (!g.fault.empty()) {
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.14f, 0.14f, 1.0f));
                        ImGui::TextUnformatted(FitText(g.fault, statusAvail).c_str());
                        ImGui::PopStyleColor();
                    } else {
                        ImGui::TextDisabled("%s", FitText(g.needsPrepare ? prepCopy : readyCopy, statusAvail).c_str());
                    }
                } else {
                    ImGui::TextDisabled("%s", FitText(T("Add your game folder to play."), statusAvail).c_str());
                }
                ImGui::EndGroup();
                if (program.setSkipNextTime) {
                    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 12.f * baseScale,
                                             barW - skipW + ImGui::GetStyle().WindowPadding.x));
                    ImGui::SetCursorPosY(y0 + std::max(0.f, (bigH - ImGui::GetFrameHeight()) * 0.5f));
                    bool skip = program.skipNextTime;
                    if (ImGui::Checkbox((skipLabel + "##skip_next").c_str(), &skip)) {
                        program.skipNextTime = skip;
                        program.setSkipNextTime(skip);
                    }
                }
            } else if (program.setSkipNextTime) {
                ImGui::Spacing();
                bool skip = program.skipNextTime;
                if (ImGui::Checkbox((skipLabel + "##skip_next").c_str(), &skip)) {
                    program.skipNextTime = skip;
                    program.setSkipNextTime(skip);
                }
            }
        };

        auto drawStateMark = [&](ImDrawList* dl, ImVec2 center, float r, bool linked, bool missing) {
            if (linked) {
                dl->AddCircleFilled(center, r, IM_COL32(62, 148, 72, 255));
                const ImVec2 a(center.x - r * 0.42f, center.y + r * 0.02f);
                const ImVec2 b(center.x - r * 0.10f, center.y + r * 0.36f);
                const ImVec2 c(center.x + r * 0.46f, center.y - r * 0.34f);
                dl->AddLine(a, b, IM_COL32(255, 255, 255, 255), std::max(1.5f, r * 0.28f));
                dl->AddLine(b, c, IM_COL32(255, 255, 255, 255), std::max(1.5f, r * 0.28f));
            } else if (missing) {
                dl->AddCircleFilled(center, r, IM_COL32(196, 62, 48, 255));
                dl->AddLine(ImVec2(center.x, center.y - r * 0.45f), ImVec2(center.x, center.y + r * 0.12f),
                            IM_COL32(255, 255, 255, 255), std::max(1.5f, r * 0.26f));
                dl->AddCircleFilled(ImVec2(center.x, center.y + r * 0.42f), std::max(1.0f, r * 0.15f),
                                    IM_COL32(255, 255, 255, 255));
            } else {
                dl->AddCircle(center, r * 0.9f, IM_COL32(130, 108, 86, 200), 0, std::max(1.4f, 1.8f * baseScale));
            }
        };

        auto calcStageNoteH = [&](const std::string& text, float noteW) -> float {
            if (text.empty()) return 0.f;
            const float pad = (shortStage ? 6.f : 10.f) * baseScale;
            const float inner = std::max(40.f, noteW - pad * 2.f);
            const ImVec2 ts = ImGui::CalcTextSize(text.c_str(), nullptr, false, inner);
            return ts.y + pad * 1.3f + 6.f * baseScale;
        };

        auto drawStageNote = [&](const std::string& text, float noteW, bool good) {
            if (text.empty()) return;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float pad = (shortStage ? 6.f : 10.f) * baseScale;
            const float availW = std::min(noteW, ImGui::GetContentRegionAvail().x);
            const float inner = std::max(40.f, availW - pad * 2.f);
            const ImVec2 ts = ImGui::CalcTextSize(text.c_str(), nullptr, false, inner);
            const float boxW = std::min(availW, ts.x + pad * 2.f);
            const float x = ImGui::GetCursorScreenPos().x + (ImGui::GetContentRegionAvail().x - boxW) * 0.5f;
            const ImVec2 a(x, ImGui::GetCursorScreenPos().y);
            const ImVec2 b(x + boxW, a.y + ts.y + pad * 1.3f);
            launcherStrip(dl, a, b, baseScale, good ? IM_COL32(214, 240, 206, 255) : IM_COL32(255, 232, 196, 255));
            ImGui::SetCursorScreenPos(ImVec2(a.x + pad, a.y + pad * 0.65f));
            ImGui::PushTextWrapPos(a.x + pad + inner - ImGui::GetWindowPos().x);
            ImGui::PushStyleColor(ImGuiCol_Text, good ? ImVec4(0.14f, 0.34f, 0.16f, 1.f) : ImVec4(0.62f, 0.16f, 0.12f, 1.f));
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopStyleColor();
            ImGui::PopTextWrapPos();
            ImGui::SetCursorScreenPos(ImVec2(ImGui::GetWindowPos().x + ImGui::GetStyle().WindowPadding.x, b.y + 6.f * baseScale));
        };

        auto drawGamesList = [&](float listHeightHint) {
            const std::string wingTitle = !program.discWingTitle.empty() ? program.discWingTitle : T("Your discs");
            if (shortStage) {
                ImGui::SetWindowFontScale(0.86f);
            }
            launcherHeading(wingTitle.c_str(), baseScale);
            if (shortStage) {
                ImGui::SetWindowFontScale(1.f);
            } else {
                ImGui::Spacing();
            }
            const float btnRowH = ImGui::GetFrameHeight() + (shortStage ? 6.f : 12.f) * baseScale;
            const float headUsed = ImGui::GetCursorPosY();
            const float listAvailW = ImGui::GetContentRegionAvail().x;
            const float listAreaH = listHeightHint > 0.f ? std::max(38.f * baseScale, listHeightHint - headUsed - btnRowH - 6.f * baseScale) : 0.f;
            const bool useScrollChild = listAreaH > 0.f && !program.games.empty();
            if (useScrollChild) {
                ImGui::BeginChild("##disc_rows", ImVec2(0, listAreaH), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
            }
            if (program.games.empty()) {
                ImGui::TextDisabled("%s", T("No game added yet.").c_str());
            } else {
                for (int i = 0; i < static_cast<int>(program.games.size()); i++) {
                    const GameEntry& g = program.games[i];
                    const bool sel = (i == selectedGame);
                    ImGui::PushID(i);
                    const float rowH = (shortStage ? 36.0f : 50.0f) * baseScale;
                    if (launcherRow("##game_row", sel, rowH, baseScale)) {
                        selectedGame = i;
                    }
                    const ImVec2 contentPos = ImGui::GetCursorScreenPos();
                    const float textW = std::max(40.f, listAvailW - 44.f * baseScale);
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    float tx = contentPos.x;
                    const float ty = contentPos.y + (shortStage ? 2.f : 5.f) * baseScale;
                    if (!g.region.empty()) {
                        tx += launcherRegionTag(dl, ImVec2(tx, ty + 1.0f * baseScale), g.region.c_str(), (shortStage ? 16.0f : 18.0f) * baseScale) +
                              6.0f * baseScale;
                    }
                    const float headFs = gLauncherFonts.heading->FontSize * io.FontGlobalScale * (shortStage ? 0.78f : 0.86f);
                    const float bodyFs = gLauncherFonts.body->FontSize * io.FontGlobalScale * 0.76f;
                    const std::string title = FitText(g.title, std::max(20.f, contentPos.x + textW - tx));
                    dl->AddText(gLauncherFonts.heading, headFs, ImVec2(tx, ty), kInk, title.c_str());
                    if (!shortStage) {
                        const std::string rawSub = !g.fault.empty() ? g.fault : (g.ready ? (g.needsPrepare ? T("Needs setup") : T("Ready")) : g.path);
                        const std::string sub = FitText(rawSub, textW);
                        dl->AddText(gLauncherFonts.body, bodyFs, ImVec2(contentPos.x, ty + 21.0f * baseScale),
                                    g.fault.empty() ? IM_COL32(96, 68, 48, 220) : IM_COL32(180, 32, 32, 255), sub.c_str());
                    }
                    ImGui::Dummy(ImVec2(1.0f, rowH));
                    ImGui::PopID();
                }
            }
            if (useScrollChild) {
                ImGui::EndChild();
            }
            ImGui::Spacing();
            const float btnRowRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
            bool drewAdd = false;
            if (program.addGame && host.browsePath) {
                drewAdd = true;
                if (launcherButton(T("Add a game...").c_str(), ImVec2(0, 0), baseScale,
                                   program.games.empty() ? LauncherButton::Primary : LauncherButton::Normal)) {
                    const std::string picked = host.browsePath("", true);
                    if (!picked.empty() && program.addGame(picked)) {
                        selectedGame = static_cast<int>(program.games.size()) - 1;
                    }
                }
            }
            if (haveGame && program.removeGame) {
                const float removeW = ImGui::CalcTextSize(T("Remove").c_str()).x + 44.f * baseScale;
                if (drewAdd && ImGui::GetItemRectMax().x + 8.f * baseScale + removeW <= btnRowRight) {
                    ImGui::SameLine(0, 8.f * baseScale);
                }
                if (launcherButton(T("Remove").c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                    program.removeGame(selectedGame);
                    selectedGame = program.games.empty() ? -1 : std::min(selectedGame, static_cast<int>(program.games.size()) - 1);
                }
            }
        };

        auto drawGamesWing = [&](float wingW, float wingH) {
            if (shortStage) {
                ImGui::SetWindowFontScale(0.86f);
            }
            launcherHeading(T("Your games").c_str(), baseScale);
            if (shortStage) {
                ImGui::SetWindowFontScale(1.f);
            } else {
                ImGui::Dummy(ImVec2(0, 2.f * baseScale));
            }
            if (program.linkedGames.empty()) {
                return;
            }
            const float headUsed = ImGui::GetCursorPosY();
            const float bodyRoom = wingH > 0.f ? std::max(48.f * baseScale, wingH - headUsed - 2.f * baseScale) : 0.f;
            const bool scrollWing = wingH > 0.f;
            if (scrollWing) {
                ImGui::BeginChild("##yg_body", ImVec2(0, bodyRoom), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
            }
            const float availW = std::max(100.f, ImGui::GetContentRegionAvail().x - (scrollWing ? 4.f : 2.f) * baseScale);
            const int n = static_cast<int>(program.linkedGames.size());
            const float baseGap = (shortStage ? 4.f : 6.f) * baseScale;
            const int cols = (n >= 2 && (availW - baseGap) * 0.5f >= 120.f * baseScale) ? 2 : 1;
            const int rows = (n + cols - 1) / cols;
            const bool tightCards = shortStage || (bodyRoom > 0.f && rows >= 2 && bodyRoom < 230.f * baseScale);
            const float gap = (tightCards ? 4.f : 6.f) * baseScale;
            const float pad = (tightCards ? 4.f : 7.f) * baseScale;
            const float cardW = (availW - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
            const float lineH = ImGui::GetTextLineHeight() * (tightCards ? 0.80f : 0.94f);
            const float btnH = std::max(22.f * baseScale, ImGui::GetFrameHeight() * (tightCards ? 0.72f : 0.88f));
            const float cardH = pad * 2.f + lineH * (tightCards ? 1.75f : 2.15f) + (tightCards ? 3.f : 6.f) * baseScale + btnH;
            const float gridH = cardH * static_cast<float>(rows) + gap * static_cast<float>(rows - 1);
            const ImVec2 gridOrigin = ImGui::GetCursorScreenPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();

            for (int i = 0; i < n; i++) {
                LinkedGame& lg = program.linkedGames[i];
                const int col = i % cols;
                const int row = i / cols;
                const ImVec2 a(gridOrigin.x + col * (cardW + gap), gridOrigin.y + row * (cardH + gap));
                const ImVec2 b(a.x + cardW, a.y + cardH);
                const bool isOpen = (openLinkedIdx == i);

                ImGui::PushID(lg.id.c_str());
                launcherStrip(dl, a, b, baseScale,
                              lg.linked ? IM_COL32(214, 240, 206, 255) : IM_COL32(255, 250, 238, 255));
                dl->AddRect(a, b,
                            isOpen ? IM_COL32(190, 140, 40, 240)
                                   : (lg.missing ? IM_COL32(180, 56, 48, 170) : IM_COL32(86, 66, 52, 110)),
                            4.f * baseScale, 0, isOpen ? std::max(1.5f, 2.2f * baseScale) : std::max(1.f, 1.2f * baseScale));

                const float markR = std::max(4.5f, lineH * 0.34f);
                drawStateMark(dl, ImVec2(a.x + pad + markR, a.y + pad + lineH * 0.50f), markR, lg.linked, lg.missing);

                const float textX = a.x + pad + markR * 2.f + 5.f * baseScale;
                const float textW = std::max(30.f, b.x - pad - textX);
                const float nameFs = gLauncherFonts.heading->FontSize * io.FontGlobalScale * (tightCards ? 0.68f : 0.76f);
                const float stFs = gLauncherFonts.body->FontSize * io.FontGlobalScale * (tightCards ? 0.68f : 0.74f);
                dl->AddText(gLauncherFonts.heading, nameFs, ImVec2(textX, a.y + pad), kInk,
                            FitText(lg.title, textW).c_str());
                const std::string shortState = lg.linked ? T("Linked") : (lg.missing ? T("Missing") : T("Not linked"));
                dl->AddText(gLauncherFonts.body, stFs, ImVec2(textX, a.y + pad + lineH * (tightCards ? 0.90f : 1.00f)),
                            lg.linked ? IM_COL32(34, 112, 52, 255)
                                      : (lg.missing ? IM_COL32(180, 32, 32, 255) : IM_COL32(96, 78, 62, 210)),
                            FitText(shortState, textW).c_str());

                const float footY = b.y - pad - btnH;
                const float infoW = std::max(btnH * 1.05f, 24.f * baseScale);
                ImGui::SetCursorScreenPos(ImVec2(a.x + pad, footY));
                if (tightCards) {
                    ImGui::SetWindowFontScale(0.84f);
                }
                if (launcherButton("i##info", ImVec2(infoW, btnH), baseScale,
                                   isOpen ? LauncherButton::Primary : LauncherButton::Normal)) {
                    openLinkedIdx = isOpen ? -1 : i;
                }
                const float mainW = std::max(48.f * baseScale, cardW - pad * 2.f - infoW - 5.f * baseScale);
                const std::string mainLabel = lg.linked ? T("Change")
                                                        : (lg.missing ? T("Pick again") : T("Link..."));
                ImGui::SetCursorScreenPos(ImVec2(a.x + pad + infoW + 5.f * baseScale, footY));
                if (launcherButton(mainLabel.c_str(), ImVec2(mainW, btnH), baseScale,
                                   lg.linked ? LauncherButton::Normal : LauncherButton::Primary)) {
                    if (lg.acceptsFile && !lg.acceptsFolder && host.browsePath && program.linkGame) {
                        const std::string picked = host.browsePath(lg.fileFilter, false);
                        if (!picked.empty()) {
                            program.linkGame(lg.id, picked);
                        }
                    } else if (!lg.acceptsFile && lg.acceptsFolder && host.browsePath && program.linkGame) {
                        const std::string picked = host.browsePath("", true);
                        if (!picked.empty()) {
                            program.linkGame(lg.id, picked);
                        }
                    } else {
                        openLinkedIdx = (openLinkedIdx == i) ? -1 : i;
                    }
                }
                if (tightCards) {
                    ImGui::SetWindowFontScale(1.f);
                }
                ImGui::PopID();
            }

            ImGui::SetCursorScreenPos(ImVec2(gridOrigin.x, gridOrigin.y + gridH + gap));
            ImGui::Dummy(ImVec2(0, 0));

            // Inline drawer under the card grid (matching Paper Cut 0.7.1's yg_after)
            if (openLinkedIdx >= 0 && openLinkedIdx < static_cast<int>(program.linkedGames.size())) {
                LinkedGame& lg = program.linkedGames[openLinkedIdx];
                const float afterTop = ImGui::GetCursorScreenPos().y;
                ImGui::PushID(lg.id.c_str());
                const ImVec2 da = ImGui::GetCursorScreenPos();
                const float drawerW = ImGui::GetContentRegionAvail().x;
                PageRule(ImGui::GetWindowDrawList(), da, ImVec2(da.x + drawerW, da.y), baseScale);
                ImGui::Dummy(ImVec2(0, 5.f * baseScale));
                if (!lg.about.empty()) {
                    ImGui::TextWrapped("%s", lg.about.c_str());
                }
                if (!lg.path.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                    ImGui::TextWrapped("%s", lg.path.c_str());
                    ImGui::PopStyleColor();
                }
                if (!lg.error.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.14f, 0.14f, 1.0f));
                    ImGui::TextWrapped("%s", lg.error.c_str());
                    ImGui::PopStyleColor();
                }
                ImGui::Spacing();
                const float rowEnd = ImGui::GetCursorScreenPos().x + drawerW;
                bool placed = false;
                auto placeBtn = [&](const std::string& label) {
                    const float bw = ImGui::CalcTextSize(label.c_str()).x + 42.f * baseScale;
                    if (placed && ImGui::GetItemRectMax().x + 6.f * baseScale + bw <= rowEnd) {
                        ImGui::SameLine(0, 6.f * baseScale);
                    }
                    placed = true;
                };
                if (lg.acceptsFile && host.browsePath && program.linkGame) {
                    const std::string lbl = T("Choose file...");
                    placeBtn(lbl);
                    if (launcherButton(lbl.c_str(), ImVec2(0, 0), baseScale, LauncherButton::Primary)) {
                        const std::string picked = host.browsePath(lg.fileFilter, false);
                        if (!picked.empty()) program.linkGame(lg.id, picked);
                    }
                }
                if (lg.acceptsFolder && host.browsePath && program.linkGame) {
                    const std::string lbl = T("Choose folder...");
                    placeBtn(lbl);
                    if (launcherButton(lbl.c_str(), ImVec2(0, 0), baseScale,
                                       lg.acceptsFile ? LauncherButton::Normal : LauncherButton::Primary)) {
                        const std::string picked = host.browsePath("", true);
                        if (!picked.empty()) program.linkGame(lg.id, picked);
                    }
                }
                if ((lg.linked || !lg.path.empty()) && program.unlinkGame) {
                    const std::string lbl = T("Unlink");
                    placeBtn(lbl);
                    if (launcherButton(lbl.c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                        program.unlinkGame(lg.id);
                    }
                }
                {
                    const std::string lbl = T("Close");
                    placeBtn(lbl);
                    if (launcherButton(lbl.c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                        openLinkedIdx = -1;
                    }
                }
                if (!lg.candidates.empty() && !lg.linked && program.linkGame) {
                    ImGui::Spacing();
                    ImGui::TextDisabled("%s", T("Found on this device:").c_str());
                    const size_t limit = std::min<size_t>(lg.candidates.size(), 3);
                    for (size_t ci = 0; ci < limit; ci++) {
                        std::string fname = std::filesystem::u8path(lg.candidates[ci]).filename().u8string();
                        if (fname.empty()) fname = lg.candidates[ci];
                        ImGui::PushID(static_cast<int>(ci));
                        if (launcherButton((T("Link") + " " + fname).c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                            program.linkGame(lg.id, lg.candidates[ci]);
                        }
                        ImGui::PopID();
                    }
                }
                gamesAfterH = std::max(60.f * baseScale, ImGui::GetCursorScreenPos().y - afterTop + 8.f * baseScale);
                ImGui::PopID();
            } else {
                gamesAfterH = 0.f;
            }
            if (scrollWing) {
                ImGui::EndChild();
            }
            (void)wingW;
        };

        auto drawSpotlightContents = [&](float spotW, float spotH) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float noteW = spotW * 0.94f;
            std::string mainNote;
            bool mainNoteGood = false;
            if (haveGame) {
                const GameEntry& g = program.games[selectedGame];
                if (!g.fault.empty()) {
                    mainNote = g.fault;
                } else {
                    mainNote = g.needsPrepare ? prepCopy : readyCopy;
                    mainNoteGood = true;
                }
            } else {
                mainNote = emptyCopy;
            }
            const std::string errNote = (haveGame && !progress.error.empty() && !progress.active) ? progress.error : std::string();
            const float hs = gLauncherFonts.heading->FontSize * io.FontGlobalScale * (shortStage ? 0.80f : 0.96f);
            const float titleH = hs * 1.18f;
            const float notesH = calcStageNoteH(mainNote, noteW) + calcStageNoteH(errNote, noteW);
            const float rest = titleH + notesH + (shortStage ? 14.f : 22.f) * baseScale;
            const float maxPicH = spotH > 0.f ? std::max(46.f * baseScale, spotH - rest) : 120.f * baseScale;
            const float picW = std::clamp(std::min(spotW * 0.92f, maxPicH * 3.0f), 110.f * baseScale, spotW * 0.94f);
            const float picH = spotH > 0.f ? std::min(picW / 3.0f, maxPicH) : picW / 3.0f;
            const float picX = at.x + (spotW - picW) * 0.5f;
            const float totalGroupH = picH + rest - (shortStage ? 6.f : 10.f) * baseScale;
            const float topPad = (!stacked && spotH > totalGroupH) ? (spotH - totalGroupH) * 0.38f : 4.f * baseScale;
            const float picY = at.y + topPad;

            // Warm gold stage spotlight glow behind banner (matches Paper Cut 0.7.1 spotlight())
            const ImVec2 glowC(at.x + spotW * 0.5f, picY + picH * 0.85f);
            for (int i = 0; i < 8; i++) {
                const float k = 1.f - static_cast<float>(i) / 8.f;
                dl->AddEllipseFilled(glowC, ImVec2(std::min(spotW * 0.56f, picW * 0.78f) * k, picH * 0.72f * k),
                                     IM_COL32(246, 196, 69, 11));
            }

            if (haveGame) {
                const GameEntry& g = program.games[selectedGame];
                const ImVec2 ba(picX, picY), bb(picX + picW, picY + picH);
                launcherStrip(dl, ba, bb, baseScale, IM_COL32(246, 232, 198, 255));
                dl->AddRect(ba, bb, IM_COL32(102, 72, 46, 180), 6.f * baseScale, 0, std::max(1.5f, 2.2f * baseScale));
                const float tagH = (shortStage ? 16.f : 20.f) * baseScale;
                const float tagPad = g.region.empty() ? 0.f : (tagH * 1.9f + 10.f * baseScale);
                const std::string artTitle = program.wordmarkSecondLine.empty()
                                                 ? program.appName
                                                 : (program.appName + " " + program.wordmarkSecondLine);
                float artFs = gLauncherFonts.heading->FontSize * io.FontGlobalScale * (shortStage ? 0.84f : 1.08f);
                const float maxArtW = std::max(40.f, picW - 22.f * baseScale - tagPad * 0.55f);
                const float rawArtW = gLauncherFonts.heading->CalcTextSizeA(artFs, FLT_MAX, 0.f, artTitle.c_str()).x;
                if (rawArtW > maxArtW && rawArtW > 0.f) {
                    artFs *= std::max(0.55f, maxArtW / rawArtW);
                }
                const float maxArtH = picH * 0.62f;
                if (artFs > maxArtH && maxArtH > 8.f) {
                    artFs = maxArtH;
                }
                const float artW = gLauncherFonts.heading->CalcTextSizeA(artFs, FLT_MAX, 0.f, artTitle.c_str()).x;
                const float artShiftX = g.region.empty() ? 0.f : -tagPad * 0.22f;
                dl->AddText(gLauncherFonts.heading, artFs,
                            ImVec2(ba.x + (picW - artW) * 0.5f + artShiftX, ba.y + (picH - artFs) * 0.5f),
                            IM_COL32(72, 42, 28, 255), artTitle.c_str());
                if (!g.region.empty()) {
                    const float tagW = tagH * 1.55f;
                    launcherRegionTag(dl, ImVec2(bb.x - tagW - 6.f * baseScale, bb.y - tagH - 5.f * baseScale), g.region.c_str(), tagH);
                }

                ImGui::SetCursorScreenPos(ImVec2(at.x, bb.y + (shortStage ? 6.f : 9.f) * baseScale));
                const std::string fitTitle = FitText(g.title, spotW - 18.f * baseScale);
                float titleFs = hs;
                const float rawTitleW = gLauncherFonts.heading->CalcTextSizeA(titleFs, FLT_MAX, 0.f, fitTitle.c_str()).x;
                if (rawTitleW > spotW - 16.f * baseScale && rawTitleW > 0.f) {
                    titleFs *= std::max(0.7f, (spotW - 16.f * baseScale) / rawTitleW);
                }
                const float hw = gLauncherFonts.heading->CalcTextSizeA(titleFs, FLT_MAX, 0.f, fitTitle.c_str()).x;
                dl->AddText(gLauncherFonts.heading, titleFs, ImVec2(at.x + (spotW - hw) * 0.5f, ImGui::GetCursorScreenPos().y),
                            kInk, fitTitle.c_str());
                ImGui::Dummy(ImVec2(spotW, titleH));
                drawStageNote(mainNote, noteW, mainNoteGood);
                if (!errNote.empty()) {
                    drawStageNote(errNote, noteW, false);
                }
            } else {
                const float line = std::max(1.5f, 2.f * baseScale);
                dl->AddRectFilled(ImVec2(picX, picY), ImVec2(picX + picW, picY + picH), IM_COL32(236, 222, 196, 90), 6.f * baseScale);
                for (float x = picX; x < picX + picW; x += 18.f * baseScale) {
                    dl->AddLine(ImVec2(x, picY), ImVec2(std::min(x + 9.f * baseScale, picX + picW), picY),
                                IM_COL32(138, 108, 76, 170), line);
                    dl->AddLine(ImVec2(x, picY + picH), ImVec2(std::min(x + 9.f * baseScale, picX + picW), picY + picH),
                                IM_COL32(138, 108, 76, 170), line);
                }
                ImGui::SetCursorScreenPos(ImVec2(at.x, picY + picH + (shortStage ? 6.f : 10.f) * baseScale));
                const std::string welcome = T("Welcome!");
                const float hw = gLauncherFonts.heading->CalcTextSizeA(hs, FLT_MAX, 0.f, welcome.c_str()).x;
                dl->AddText(gLauncherFonts.heading, hs, ImVec2(at.x + (spotW - hw) * 0.5f, ImGui::GetCursorScreenPos().y),
                            kInk, welcome.c_str());
                ImGui::Dummy(ImVec2(spotW, titleH));
                drawStageNote(mainNote, noteW, false);
            }
        };

        auto drawLanguageAndSetupRow = [&]() {
            const float topY = ImGui::GetCursorScreenPos().y;
            const float rightEdge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
            if (!program.languages.empty()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(T("Language").c_str());
                ImGui::SameLine(0, 8.f * baseScale);
                std::string curName = program.currentLanguage;
                for (const LanguageOption& lang : program.languages) {
                    if (lang.code == program.currentLanguage) {
                        curName = lang.name;
                        break;
                    }
                }
                const float comboW = std::clamp(ImGui::GetContentRegionAvail().x * 0.25f, 130.f * baseScale, 220.f * baseScale);
                ImGui::SetNextItemWidth(comboW);
                if (ImGui::BeginCombo("##lang_combo", curName.c_str())) {
                    for (const LanguageOption& lang : program.languages) {
                        const bool sel = (lang.code == program.currentLanguage);
                        if (ImGui::Selectable(lang.name.c_str(), sel) && program.setLanguage) {
                            program.currentLanguage = lang.code;
                            program.setLanguage(lang.code);
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            if (!program.presetSummary.empty() && !program.settingGroups.empty()) {
                const std::string setupText = T("Setup") + ": " + program.presetSummary;
                const std::string changeText = T("Change");
                const float changeW = ImGui::CalcTextSize(changeText.c_str()).x + 42.f * baseScale;
                const float setupW = ImGui::CalcTextSize(setupText.c_str()).x + 12.f * baseScale + changeW;
                if (!program.languages.empty() && ImGui::GetItemRectMax().x + 20.f * baseScale + setupW <= rightEdge) {
                    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 14.f * baseScale,
                                             rightEdge - ImGui::GetWindowPos().x - setupW));
                }
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", setupText.c_str());
                ImGui::SameLine(0, 10.f * baseScale);
                if (launcherButton(changeText.c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                    for (size_t i = 0; i < tabDefs.size(); i++) {
                        if (tabDefs[i].id == TAB_SETTINGS) {
                            tabIdx = static_cast<int>(i);
                            touchState.stopScroll();
                            break;
                        }
                    }
                }
            }
            langRowH = std::max(ImGui::GetFrameHeight(),
                                std::max(ImGui::GetItemRectMax().y, ImGui::GetCursorScreenPos().y) - topY);
        };

        if (activeTab == TAB_PLAY) {
            const bool hasLinked = !program.linkedGames.empty();
            if (stacked) {
                // Paper Cut 0.7.1 Upright / Portrait layout: Spotlight -> Play Bar -> Your game -> Your games -> Language/Setup.
                BeginCard("play_page", ImVec2(0, 0), baseScale, 12.f);
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const float w = ImGui::GetContentRegionAvail().x;
                const float gap = 14.f * baseScale;
                auto drawRule = [&]() {
                    const float ry = ImGui::GetCursorScreenPos().y + gap * 0.45f;
                    PageRule(dl, ImVec2(ImGui::GetCursorScreenPos().x, ry), ImVec2(ImGui::GetCursorScreenPos().x + w, ry), baseScale);
                    ImGui::Dummy(ImVec2(0, gap));
                };
                drawSpotlightContents(w, 0.f);
                ImGui::Spacing();
                drawPlayBarContents(w, true);
                drawRule();
                drawGamesList(0.f);
                if (hasLinked) {
                    drawRule();
                    drawGamesWing(w, 0.f);
                }
                if (!program.languages.empty() || !program.presetSummary.empty()) {
                    drawRule();
                    drawLanguageAndSetupRow();
                }
                ImGui::Dummy(ImVec2(0, 6.f * baseScale));
                ImGui::EndChild();
            } else {
                // Paper Cut 0.7.1 Wide Footlights layout: Your game | Spotlight | Your games, Language/Setup row, Play Bar.
                BeginCard("play_page", ImVec2(0, 0), baseScale, shortStage ? 7.f : 14.f);
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec2 avail = ImGui::GetContentRegionAvail();
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                const float gap = (shortStage ? 8.f : 16.f) * baseScale;
                const float barH = std::max(playBarH, (shortStage ? ImGui::GetFrameHeight() * 1.15f
                                                                  : std::max(ImGui::GetFrameHeight() * 1.50f,
                                                                             gLauncherFonts.heading->FontSize * io.FontGlobalScale * 1.55f)) +
                                                          8.f * baseScale);
                const float langH = (!program.languages.empty() || !program.presetSummary.empty())
                                        ? std::max(langRowH, ImGui::GetFrameHeight()) + (shortStage ? 6.f : 10.f) * baseScale
                                        : 0.f;
                const float stageH = std::max(80.f, avail.y - barH - langH - gap * (langH > 0.f ? 2.f : 1.f));
                float leftW = std::clamp(avail.x * (shortStage ? 0.22f : 0.25f),
                                         (shortStage ? 160.f : 210.f) * baseScale, 340.f * baseScale);
                float rightW = hasLinked
                                   ? std::clamp(avail.x * (shortStage ? 0.42f : 0.36f),
                                                (shortStage ? 240.f : 270.f) * baseScale, 480.f * baseScale)
                                   : 0.f;
                float midW = avail.x - leftW - rightW - gap * (hasLinked ? 2.f : 1.f);
                const float midMin = (shortStage ? 200.f : 250.f) * baseScale;
                if (midW < midMin && rightW > 0.f) {
                    const float takeR = std::min(midMin - midW, rightW - (shortStage ? 220.f : 250.f) * baseScale);
                    rightW -= std::max(0.f, takeR);
                    midW += std::max(0.f, takeR);
                }
                if (midW < midMin) {
                    const float takeL = std::min(midMin - midW, leftW - (shortStage ? 150.f : 190.f) * baseScale);
                    leftW -= std::max(0.f, takeL);
                    midW += std::max(0.f, takeL);
                }

                BeginPart("disc_wing", ImVec2(leftW, stageH), baseScale, 4.f, 4.f);
                drawGamesList(stageH);
                ImGui::EndChild();

                ImGui::SetCursorScreenPos(ImVec2(origin.x + leftW + gap, origin.y));
                BeginPart("spotlight", ImVec2(midW, stageH), baseScale, 6.f, 4.f);
                drawSpotlightContents(midW - 12.f * baseScale, stageH - 8.f * baseScale);
                ImGui::EndChild();

                if (hasLinked) {
                    ImGui::SetCursorScreenPos(ImVec2(origin.x + leftW + gap + midW + gap, origin.y));
                    BeginPart("games_wing", ImVec2(rightW, stageH), baseScale, 4.f, 4.f);
                    drawGamesWing(rightW - 8.f * baseScale, stageH - 8.f * baseScale);
                    ImGui::EndChild();
                }

                float nextY = origin.y + stageH + gap;
                const float x1 = origin.x + leftW + gap * 0.5f;
                PageRule(dl, ImVec2(x1, origin.y + 4.f * baseScale), ImVec2(x1, origin.y + stageH - 4.f * baseScale), baseScale);
                if (hasLinked) {
                    const float x2 = origin.x + leftW + gap + midW + gap * 0.5f;
                    PageRule(dl, ImVec2(x2, origin.y + 4.f * baseScale), ImVec2(x2, origin.y + stageH - 4.f * baseScale), baseScale);
                }
                const float y1 = origin.y + stageH + gap * 0.5f;
                PageRule(dl, ImVec2(origin.x, y1), ImVec2(origin.x + avail.x, y1), baseScale);

                if (langH > 0.f) {
                    ImGui::SetCursorScreenPos(ImVec2(origin.x, nextY));
                    BeginPart("language_row", ImVec2(avail.x, langH), baseScale, 4.f, 2.f, ImGuiWindowFlags_NoScrollbar);
                    drawLanguageAndSetupRow();
                    ImGui::EndChild();
                    const float y2 = nextY + langH + gap * 0.5f;
                    PageRule(dl, ImVec2(origin.x, y2), ImVec2(origin.x + avail.x, y2), baseScale);
                    nextY += langH + gap;
                }

                ImGui::SetCursorScreenPos(ImVec2(origin.x, nextY));
                BeginPart("play_bar", ImVec2(avail.x, barH), baseScale, 4.f, 2.f, ImGuiWindowFlags_NoScrollbar);
                const float pStart = ImGui::GetCursorScreenPos().y;
                drawPlayBarContents(avail.x - 8.f * baseScale, false);
                playBarH = std::max(barH, ImGui::GetItemRectMax().y - pStart + 6.f * baseScale);
                ImGui::EndChild();

                ImGui::EndChild();
            }
        } else if (activeTab == TAB_SETTINGS) {
            auto drawOneSetting = [&](SettingItem& s, const char* groupPrefix) {
                ImGui::PushID(s.key.c_str());
                if (groupPrefix != nullptr && groupPrefix[0] != '\0') {
                    ImGui::TextDisabled("[%s]", groupPrefix);
                }
                ImGui::PushFont(gLauncherFonts.heading);
                ImGui::TextWrapped("%s", s.name.c_str());
                ImGui::PopFont();
                if (s.values.size() >= 2 && s.values.size() <= 3) {
                    // Touch-friendly inline pill choices for 2-3 options, wrapping cleanly on narrow screens.
                    const float rowEndX = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
                    for (int v = 0; v < static_cast<int>(s.values.size()); v++) {
                        const bool active = (v == s.chosen);
                        if (active) ImGui::PushFont(gLauncherFonts.heading);
                        const float btnW = ImGui::CalcTextSize(s.values[v].c_str()).x + 44.f * baseScale;
                        if (active) ImGui::PopFont();
                        if (v > 0 && ImGui::GetItemRectMax().x + 8.f * baseScale + btnW <= rowEndX) {
                            ImGui::SameLine(0, 8.f * baseScale);
                        }
                        if (launcherButton(s.values[v].c_str(), ImVec2(0, 0), baseScale,
                                           active ? LauncherButton::Primary : LauncherButton::Normal)) {
                            if (!active) {
                                s.chosen = v;
                                if (program.chooseSetting) program.chooseSetting(s.key, v);
                            }
                        }
                    }
                } else if (s.values.size() > 3) {
                    const char* preview = (s.chosen >= 0 && s.chosen < static_cast<int>(s.values.size()))
                                              ? s.values[s.chosen].c_str()
                                              : "";
                    ImGui::SetNextItemWidth(std::min(280.f * baseScale, ImGui::GetContentRegionAvail().x));
                    if (ImGui::BeginCombo("##combo", preview)) {
                        for (int v = 0; v < static_cast<int>(s.values.size()); v++) {
                            const bool sel = (v == s.chosen);
                            if (ImGui::Selectable(s.values[v].c_str(), sel) && v != s.chosen) {
                                s.chosen = v;
                                if (program.chooseSetting) program.chooseSetting(s.key, v);
                            }
                        }
                        ImGui::EndCombo();
                    }
                } else if (s.isAction) {
                    if (launcherButton(s.name.c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                        if (program.chooseSetting) program.chooseSetting(s.key, 1);
                    }
                }
                if (!s.about.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                    ImGui::TextWrapped("%s", s.about.c_str());
                    ImGui::PopStyleColor();
                }
                ImGui::Spacing();
                const float ry = ImGui::GetCursorScreenPos().y;
                PageRule(ImGui::GetWindowDrawList(), ImVec2(ImGui::GetCursorScreenPos().x, ry),
                         ImVec2(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x, ry), baseScale);
                ImGui::Spacing();
                ImGui::PopID();
            };
            auto drawSettingItems = [&]() {
                if (!program.settingsNoteText.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                    ImGui::TextWrapped("%s", program.settingsNoteText.c_str());
                    ImGui::PopStyleColor();
                    ImGui::Spacing();
                }
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##search", T("Search settings...").c_str(), searchBuf, sizeof(searchBuf));
                ImGui::Spacing();
                if (searchBuf[0] != '\0') {
                    int matches = 0;
                    for (SettingGroup& grp : program.settingGroups) {
                        for (SettingItem& s : grp.settings) {
                            if (ContainsCaseInsensitive(s.name, searchBuf) ||
                                ContainsCaseInsensitive(s.about, searchBuf) ||
                                ContainsCaseInsensitive(grp.name, searchBuf)) {
                                drawOneSetting(s, grp.name.c_str());
                                matches++;
                            }
                        }
                    }
                    if (matches == 0) {
                        ImGui::TextDisabled("%s", T("No matching settings.").c_str());
                    }
                } else if (selectedGroup >= 0 && selectedGroup < static_cast<int>(program.settingGroups.size())) {
                    SettingGroup& grp = program.settingGroups[selectedGroup];
                    launcherHeading(grp.name.c_str(), baseScale);
                    if (program.resetGroup) {
                        if (!stacked) {
                            ImGui::SameLine(0, 10.f * baseScale);
                        }
                        if (launcherButton(T("Reset group").c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                            program.resetGroup(grp.id);
                        }
                    }
                    if (program.resetAllSettings) {
                        const float resetAllW = ImGui::CalcTextSize(T("Reset all").c_str()).x + 44.f * baseScale;
                        if (program.resetGroup &&
                            ImGui::GetItemRectMax().x + 8.f * baseScale + resetAllW <=
                                ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x) {
                            ImGui::SameLine(0, 8.f * baseScale);
                        }
                        if (launcherButton(T("Reset all").c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                            program.resetAllSettings();
                        }
                    }
                    ImGui::Spacing();
                    for (SettingItem& s : grp.settings) {
                        drawOneSetting(s, nullptr);
                    }
                }
            };

            BeginCard("settings", ImVec2(0, 0), baseScale, compact ? 10.f : 18.f);
            if (stacked) {
                // Upright / portrait phone: wrapped group pills above full-width settings in one scrollable sheet.
                const float w = ImGui::GetContentRegionAvail().x;
                const float rowEndX = ImGui::GetCursorScreenPos().x + w;
                ImGui::PushID("grp_pills");
                for (int i = 0; i < static_cast<int>(program.settingGroups.size()); i++) {
                    const bool sel = (i == selectedGroup);
                    ImGui::PushID(i);
                    if (sel) ImGui::PushFont(gLauncherFonts.heading);
                    const float btnW = ImGui::CalcTextSize(program.settingGroups[i].name.c_str()).x + 44.f * baseScale;
                    if (sel) ImGui::PopFont();
                    if (i > 0 && ImGui::GetItemRectMax().x + 8.f * baseScale + btnW <= rowEndX) {
                        ImGui::SameLine(0, 8.f * baseScale);
                    }
                    if (launcherButton(program.settingGroups[i].name.c_str(), ImVec2(0, 0), baseScale,
                                       sel ? LauncherButton::Primary : LauncherButton::Normal)) {
                        selectedGroup = i;
                    }
                    ImGui::PopID();
                }
                ImGui::PopID();
                ImGui::Spacing();
                const float ry = ImGui::GetCursorScreenPos().y + 4.f * baseScale;
                PageRule(ImGui::GetWindowDrawList(), ImVec2(ImGui::GetCursorScreenPos().x, ry),
                         ImVec2(ImGui::GetCursorScreenPos().x + w, ry), baseScale);
                ImGui::Dummy(ImVec2(0, 10.f * baseScale));
                drawSettingItems();
                if (program.resetAllSettings) {
                    ImGui::Spacing();
                    if (launcherButton(T("Reset all").c_str(), ImVec2(std::max(100.f, ImGui::GetContentRegionAvail().x), 0),
                                       baseScale, LauncherButton::Normal)) {
                        program.resetAllSettings();
                    }
                }
            } else {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec2 avail = ImGui::GetContentRegionAvail();
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                const float gap = 16.f * baseScale;
                const float groupW = std::clamp(avail.x * 0.28f, 150.f * baseScale, 250.f * baseScale);
                const float listW = std::max(140.f, avail.x - groupW - gap);

                BeginPart("groups", ImVec2(groupW, avail.y), baseScale, 2.f, 2.f);
                for (int i = 0; i < static_cast<int>(program.settingGroups.size()); i++) {
                    const bool sel = (i == selectedGroup);
                    ImGui::PushID(i);
                    const float rowH = 38.f * baseScale;
                    if (launcherRow("##grp", sel, rowH, baseScale)) {
                        selectedGroup = i;
                    }
                    const ImVec2 p = ImGui::GetCursorScreenPos();
                    ImGui::GetWindowDrawList()->AddText(
                        gLauncherFonts.heading, gLauncherFonts.heading->FontSize * io.FontGlobalScale * 0.85f,
                        ImVec2(p.x, p.y + (rowH - gLauncherFonts.heading->FontSize * io.FontGlobalScale * 0.85f) * 0.5f),
                        kInk, FitText(program.settingGroups[i].name, groupW - 44.f * baseScale).c_str());
                    ImGui::Dummy(ImVec2(1.f, rowH));
                    ImGui::PopID();
                }
                if (program.resetAllSettings) {
                    ImGui::Spacing();
                    if (launcherButton(T("Reset all").c_str(), ImVec2(std::max(100.f, ImGui::GetContentRegionAvail().x), 36.f * baseScale),
                                       baseScale, LauncherButton::Normal)) {
                        program.resetAllSettings();
                    }
                }
                ImGui::EndChild();

                ImGui::SetCursorScreenPos(ImVec2(origin.x + groupW + gap, origin.y));
                BeginPart("settings_list", ImVec2(listW, avail.y), baseScale, 6.f, 2.f);
                drawSettingItems();
                ImGui::EndChild();

                const float rx = origin.x + groupW + gap * 0.5f;
                PageRule(dl, ImVec2(rx, origin.y + 4.f * baseScale), ImVec2(rx, origin.y + avail.y - 4.f * baseScale), baseScale);
            }
            ImGui::EndChild();
        } else if (activeTab == TAB_MODS) {
            BeginCard("mods", ImVec2(0, 0), baseScale, compact ? 10.f : 18.f);
            launcherHeading(T("Mods").c_str(), baseScale);
            ImGui::Spacing();
            for (ModEntry& mod : program.mods) {
                ImGui::PushID(mod.id.c_str());
                if (ImGui::Checkbox(mod.name.c_str(), &mod.enabled) && program.toggleMod) {
                    program.toggleMod(mod.id, mod.enabled);
                }
                if (!mod.version.empty() || !mod.author.empty()) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s %s", mod.version.c_str(), mod.author.c_str());
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
        } else if (activeTab == TAB_ABOUT) {
            BeginCard("about", ImVec2(0, 0), baseScale, compact ? 10.f : 18.f);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 iconPos = ImGui::GetCursorScreenPos();
            const float iconSize = 64.f * baseScale;
            launcherBrandIcon(dl, iconPos, iconSize, launcherStageStill() ? 0.f : time);
            ImGui::SetCursorScreenPos(ImVec2(iconPos.x + iconSize + 16.f * baseScale, iconPos.y + 4.f * baseScale));
            ImGui::BeginGroup();
            const std::string fullTitle = program.wordmarkSecondLine.empty()
                                              ? program.appName
                                              : (program.appName + " " + program.wordmarkSecondLine);
            ImGui::PushFont(gLauncherFonts.heading);
            ImGui::TextWrapped("%s", fullTitle.c_str());
            ImGui::PopFont();
            if (!program.version.empty()) {
                ImGui::TextDisabled("Version %s", program.version.c_str());
            }
            ImGui::EndGroup();
            const float aboutHeaderBottom = std::max(iconPos.y + iconSize, ImGui::GetItemRectMax().y);
            ImGui::SetCursorScreenPos(ImVec2(iconPos.x, aboutHeaderBottom + 12.f * baseScale));

            if (!program.aboutText.empty()) {
                ImGui::TextWrapped("%s", program.aboutText.c_str());
                ImGui::Spacing();
            }
            if (!program.newsText.empty()) {
                const float ry = ImGui::GetCursorScreenPos().y + 4.f * baseScale;
                PageRule(dl, ImVec2(ImGui::GetCursorScreenPos().x, ry),
                         ImVec2(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x, ry), baseScale);
                ImGui::Dummy(ImVec2(0, 12.f * baseScale));
                launcherHeading(T("What's new").c_str(), baseScale);
                ImGui::Spacing();
                ImGui::TextWrapped("%s", program.newsText.c_str());
                ImGui::Spacing();
            }
            if (!program.dataFolder.empty()) {
                const float ry = ImGui::GetCursorScreenPos().y + 4.f * baseScale;
                PageRule(dl, ImVec2(ImGui::GetCursorScreenPos().x, ry),
                         ImVec2(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x, ry), baseScale);
                ImGui::Dummy(ImVec2(0, 12.f * baseScale));
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                ImGui::TextWrapped("%s: %s", T("Open data folder").c_str(), program.dataFolder.c_str());
                ImGui::PopStyleColor();
#if !(defined(__APPLE__) && TARGET_OS_IPHONE) && !defined(__ANDROID__)
                if (host.openFolder &&
                    launcherButton(T("Open data folder").c_str(), ImVec2(0, 0), baseScale, LauncherButton::Normal)) {
                    host.openFolder(program.dataFolder);
                }
#endif
            }
            ImGui::EndChild();
        }

        launcherPageTurn(static_cast<int>(activeTab), pageMin, pageMax, baseScale, time);
        launcherCursorFrame(time, baseScale);

        if (program.drawCast) {
            program.drawCast(ImGui::GetForegroundDrawList(), winW, winH, baseScale, time);
        }

        // Paper Cut 0.7.1 pop-up curtain opening (0 -> 1 over 0.75s, cubic ease-out).
        if (!skipIntro && !launcherStageStill() && time < 0.75f) {
            const float u = std::clamp(time / 0.75f, 0.f, 1.f);
            const float open = 1.f - (1.f - u) * (1.f - u) * (1.f - u);
            launcherStageFront(open, time, baseScale);
        }

        ImGui::PopFont();
        ImGui::End();

        if (askQuit) {
            ImGui::OpenPopup("##quit_confirm");
        }
        if (ImGui::BeginPopupModal("##quit_confirm", &askQuit, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
            ImGui::PushFont(gLauncherFonts.heading);
            ImGui::Text("%s", T("Quit Paper Cut?").c_str());
            ImGui::PopFont();
            ImGui::Spacing();
            if (launcherButton(T("Quit").c_str(), ImVec2(120 * baseScale, 40 * baseScale), baseScale, LauncherButton::Primary)) {
                if (program.cancelPrepare) program.cancelPrepare();
                running = false;
                askQuit = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (launcherButton(T("Stay").c_str(), ImVec2(120 * baseScale, 40 * baseScale), baseScale, LauncherButton::Normal)) {
                askQuit = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        launcherStyleEnd();

        ImGui::Render();

        // HiDPI Retina fix: match SDL_Renderer scale to physical-pixels / logical-points
        // so ImGui_ImplSDLRenderer3 clip rects and vertices fill the entire screen on 2x/3x displays.
        int wLog = 0, hLog = 0, wPix = 0, hPix = 0;
        SDL_GetWindowSize(window, &wLog, &hLog);
        SDL_GetWindowSizeInPixels(window, &wPix, &hPix);
        const float rsx = (wLog > 0 && wPix > 0) ? (static_cast<float>(wPix) / static_cast<float>(wLog)) : io.DisplayFramebufferScale.x;
        const float rsy = (hLog > 0 && hPix > 0) ? (static_cast<float>(hPix) / static_cast<float>(hLog)) : io.DisplayFramebufferScale.y;
        SDL_SetRenderScale(renderer, rsx > 0.f ? rsx : 1.f, rsy > 0.f ? rsy : 1.f);

        SDL_SetRenderDrawColor(renderer, 16, 16, 52, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);

        frameCount++;
        static const bool testTouchScroll = isHeadlessShot && std::getenv("PCE_TEST_TOUCH_SCROLL") != nullptr;
        if (testTouchScroll) {
            SDL_Event syn = {};
            syn.tfinger.fingerID = 1;
            if (frameCount == 2) {
                syn.type = SDL_EVENT_FINGER_DOWN;
                syn.tfinger.x = 0.70f;
                syn.tfinger.y = 0.72f;
                touchState.onFinger(syn, io);
            } else if (frameCount >= 3 && frameCount <= 6) {
                syn.type = SDL_EVENT_FINGER_MOTION;
                syn.tfinger.x = 0.70f;
                syn.tfinger.y = 0.72f - static_cast<float>(frameCount - 2) * 0.11f;
                touchState.onFinger(syn, io);
            } else if (frameCount == 7) {
                syn.type = SDL_EVENT_FINGER_UP;
                syn.tfinger.x = 0.70f;
                syn.tfinger.y = 0.28f;
                touchState.onFinger(syn, io);
            } else if (frameCount == 9) {
                float maxScrollY = 0.f;
                ImGuiContext* ctx = ImGui::GetCurrentContext();
                if (ctx != nullptr) {
                    for (int i = 0; i < ctx->Windows.Size; i++) {
                        maxScrollY = std::max(maxScrollY, ctx->Windows[i]->Scroll.y);
                    }
                }
                fprintf(stderr, "[launcher] touch_scroll_y=%.1f\n", maxScrollY);
                fflush(stderr);
                if (maxScrollY > 20.f) {
                    SaveScreenshot(renderer, program.screenshotPath);
                }
                running = false;
            }
        } else if (isHeadlessShot && frameCount >= program.screenshotFrames) {
            SaveScreenshot(renderer, program.screenshotPath);
            running = false;
        }
    }

    launcherSoundEnd();
    pccLauncherShutdownTextures();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    pccLauncherResetFonts();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
#if defined(__APPLE__) && TARGET_OS_IPHONE
    {
        SDL_Event drain;
        while (SDL_PollEvent(&drain)) {
        }
    }
#endif
    SDL_Quit();
    return result;
}

}  // namespace launcher
}  // namespace pcc
