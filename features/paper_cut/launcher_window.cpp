// The window that Paper Cut's launcher is drawn in, before the game has one: SDL's own drawing with Dear ImGui on it. It
// answers what Paper Cut's launcher asks of its window layer (stand_in/aurora) and gives it the window's events.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include "imgui_layer.h"
#include "launcher.h"

#include <SDL3/SDL.h>
#include <aurora/aurora.h>
#include <aurora/imgui.h>
#include <aurora/picture.h>
#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cstdio>
#include <thread>
#include <unordered_map>
#include <vector>

#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "file_browser.h"
#include "launcher_game.h"
#include "launcher_style.h"
#include "port/tr.h"
#include "port/aurora_pc.h"
#include "port/link_wait.h"
#include "port/menu_buttons.h"
#include "port/pad_keyboard.h"
#include "port/settings.h"
#include "settings_ui.h"
#include "touch_mouse.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

extern "C" void portUiFontsFrame(void);  // launcher_style.cpp

void pce_SetHandheldUp();  // device_start.cpp
extern "C" void portSettingsEvent(const void* sdlEvent);  // settings_ui.cpp (aurora_pc.h asks for more than there is here)

extern const unsigned char portIcon64[];  // the program's picture, 64 x 64, red to alpha (cmake/paper_cut.cmake)

namespace pce {
namespace paper_cut {
namespace {

const int WIDTH = 1280, HEIGHT = 800;  // the size Paper Cut's pages are laid out for at their smallest scale
const Uint8 BEHIND[3] = {16, 16, 52};  // the top of the stage's sky, seen until the first page is drawn

const LauncherHost* s_Host = nullptr;
SDL_Window* s_Window = nullptr;
SDL_Renderer* s_Renderer = nullptr;
std::unordered_map<ImTextureID, SDL_Texture*> s_Textures;  // what has been drawn of the pictures that AddTexture keeps
ImGuiContext* s_GamesContext = nullptr;
bool s_AreLettersFit = false;
bool s_IsClosed = false;
bool s_HasFrame = false;
bool s_IsAway = false;  // a phone shows another program
AuroraPictureCallback s_Capture = nullptr;
void* s_CaptureUser = nullptr;

/**
 * The letters' sheet is made high and narrow. Where the graphics driver takes none so high (8192 on older phones and in the
 * simulator), every letter would be a plain block: there it is made wider, and with that lower.
 */
void FitLetters() {
    ImFontAtlas* const fonts = ImGui::GetIO().Fonts;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    BuildLetters();
    fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    const Sint64 most = SDL_GetNumberProperty(SDL_GetRendererProperties(s_Renderer), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0);
    if (most > 0 && height > most && width < most) {
        fonts->TexDesiredWidth = static_cast<int>(most);
        fonts->Build();
        fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    }
    fprintf(stderr, "[launcher] letters on a sheet of %d x %d, the most here is %d\n", width, height, static_cast<int>(most));
}

/**
 * Paper Cut's pages keep the numbers of their pictures for good, and the launcher can come more than once and has the game after it.
 * So the pictures are kept in one place for all of them (AddTexture), and this window makes its own of those that it draws.
 */
void FindTextures(ImDrawData* data) {
    for (ImDrawList* const list : data->CmdLists) {
        for (ImDrawCmd& command : list->CmdBuffer) {
            const ImTextureID id = command.TextureId;
            auto found = s_Textures.find(id);
            if (found == s_Textures.end()) {
                int width = 0, height = 0;
                std::vector<unsigned char> pixels;
                if (!ReadTexture(id, &width, &height, &pixels)) {
                    continue;  // (the letters, which the drawing has made itself)
                }
                SDL_Texture* const texture = SDL_CreateTexture(s_Renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, width, height);
                if (texture == nullptr) {
                    fprintf(stderr, "[launcher] no picture of %d x %d: %s\n", width, height, SDL_GetError());
                } else {
                    SDL_UpdateTexture(texture, nullptr, pixels.data(), width * 4);
                    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
                    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
                }
                found = s_Textures.emplace(id, texture).first;
            }
            command.TextureId = reinterpret_cast<ImTextureID>(found->second);
        }
    }
}

bool Open() {
    s_HasFrame = s_IsAway = s_AreLettersFit = false;
    s_GamesContext = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(nullptr);  // (the new one is the current one only where there is none)
    // Fingers come to the pages through touch_mouse.cpp, which tells a tap from a scroll.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    // (a phone always lies down, as in the game: features/mobile_display)
    SDL_SetHint(SDL_HINT_ORIENTATIONS, SDL_IsTablet() ? "LandscapeLeft LandscapeRight Portrait" : "LandscapeLeft LandscapeRight");
#endif
#if defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "[launcher] no video: %s\n", SDL_GetError());
        return false;
    }
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "[launcher] no controllers: %s\n", SDL_GetError());  // the rest works without
    }
    int width = WIDTH, height = HEIGHT;
    // $TTYD_LAUNCHER_SIZE="874x402" (tests): the size of another screen, as a phone's
    if (const char* const size = SDL_getenv("TTYD_LAUNCHER_SIZE"); size == nullptr || SDL_sscanf(size, "%dx%d", &width, &height) != 2) {
        width = WIDTH, height = HEIGHT;
    }
    s_Window = SDL_CreateWindow("Paper Cut Encore", width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    s_Renderer = s_Window != nullptr ? SDL_CreateRenderer(s_Window, nullptr) : nullptr;
    if (s_Renderer == nullptr) {
        fprintf(stderr, "[launcher] no window: %s\n", SDL_GetError());
        return false;
    }
#if !defined(_WIN32) && !defined(__ANDROID__) && !defined(__APPLE__)
    if (SDL_Surface* icon = SDL_CreateSurfaceFrom(64, 64, SDL_PIXELFORMAT_RGBA32, const_cast<unsigned char*>(portIcon64), 64 * 4)) {
        SDL_SetWindowIcon(s_Window, icon);
        SDL_DestroySurface(icon);
    }
#endif
    SDL_SetRenderVSync(s_Renderer, 1);
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    ImGui_ImplSDL3_InitForSDLRenderer(s_Window, s_Renderer);
    ImGui_ImplSDLRenderer3_Init(s_Renderer);
    portUiInit();
    return true;
}

/** Leaves nothing behind: the game opens a window and a Dear ImGui of its own. */
void Close() {
    portSettingsSaveIfChanged();
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }
    ImGui::SetCurrentContext(s_GamesContext);
    gLauncherFonts = LauncherFonts{};
    for (const auto& texture : s_Textures) {
        SDL_DestroyTexture(texture.second);
    }
    s_Textures.clear();
    if (s_Renderer != nullptr) {
        SDL_DestroyRenderer(s_Renderer);
    }
    if (s_Window != nullptr) {
        SDL_DestroyWindow(s_Window);
    }
    s_Renderer = nullptr;
    s_Window = nullptr;
#if defined(__APPLE__) && TARGET_OS_IPHONE
    // The system still sends events of the window that is gone; the game would take them for its own.
    for (SDL_Event event; SDL_PollEvent(&event);) {
    }
#endif
    if (s_Host->isInGame) {
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);  // (as often as Open asked for them: the game has its own)
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    } else {
        SDL_Quit();
    }
}

/** In the order in which Paper Cut's own window passes them on: whoever has the controls keeps an event for itself. */
void PassOn(const SDL_Event& event) {
    ImGui_ImplSDL3_ProcessEvent(&event);
    if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        s_IsClosed = true;
        return;
    }
    if (event.type == SDL_EVENT_WILL_ENTER_BACKGROUND || event.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        s_IsAway = event.type == SDL_EVENT_WILL_ENTER_BACKGROUND;
        portSettingsSaveIfChanged();  // the system may end the program while nobody sees it
    }
    portTouchMouseEvent(&event);
    portMenuUiEvent(&event);
    if (portPadKeyboardEvent(&event) || portFileBrowserKeeps(&event) || launcherDropEvent(&event)) {
        return;
    }
    if (event.type >= SDL_EVENT_DROP_FILE && event.type <= SDL_EVENT_DROP_POSITION) {
        portSettingsEvent(&event);  // no game: for the Mods page (device_mods_install.cpp)
        return;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        (event.key.key == SDLK_F11 || ((event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) && (event.key.mod & SDL_KMOD_ALT) != 0))) {
        // Window or full screen, as in the game, which begins in the same way.
        static int s_Full = 1;  // the kind chosen last
        int& mode = portSettings()->fullscreen;
        s_Full = mode != 0 ? mode : s_Full;
        mode = mode != 0 ? 0 : s_Full;
        portSettingsSave();
        SDL_SetWindowFullscreen(s_Window, mode != 0);
        return;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.key == SDLK_AC_BACK) {
        // Android's back button is the pages' way back.
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    }
}

struct Preparation {
    const LauncherHost* host;
    files::RomSource game;
    std::string reason;
    bool isDone = false;
};

void Prepare(void* user) {
    Preparation& job = *static_cast<Preparation*>(user);
    portLinkSetLook("%d%%", "Only the first time: the game's shaders are made for your graphics card. That takes a few minutes and 1 GB of room.", 0);
    portLinkProgress(0, 100);
    // Progress may be minutes apart, and Cancel has to work at once.
    std::atomic<bool> isOver{false};
    std::thread canceller([&] {
        while (!isOver && !portLinkCancelled()) {
            SDL_Delay(50);
        }
        if (!isOver) {
            job.host->cancelPrepare();
        }
    });
    job.isDone = job.host->prepare(job.game, [](double progress) {
        portLinkProgress(static_cast<int>(std::clamp(progress, 0.0, 1.0) * 100.0), 100);
    }, &job.reason);
    isOver = true;
    canceller.join();
}

/** The stage with how far it is, over the window that the launcher has just left. */
bool PrepareGame(const LauncherHost& host, const files::RomSource& game) {
    Preparation job{&host, game};
    portAuroraBeginFrame();
    const bool isFinished = portLinkRun("Preparing graphics", Prepare, &job, 1) != 0;
    aurora_end_frame();
    if (isFinished && !job.isDone && !s_IsClosed) {
        host.tellProblem(job.reason);
    }
    return isFinished && job.isDone;
}

}  // namespace

const LauncherHost* GetLauncherHost() { return s_Host; }

bool RunLauncher(const LauncherHost& host, files::RomSource* game) {
    s_Host = &host;
    s_IsClosed = false;
    bool isChosen = false;
    if (host.isInGame) {
        PutLettersAway();
    }
    if (Open()) {
        if (!host.isInGame) {
            portSettingsFileFound();  // reads the settings, which the pages show from the first frame on
            pce_SetHandheldUp();
        }
        if (!host.chosen.empty()) {
            portLauncherPreselect(host.chosen.c_str());
        }
        if (!host.isInGame) {
            host.askForFilesIn("");
        }
        while (!isChosen && !s_IsClosed) {
            char folder[4096];
            if (portLauncherRun(portSettingsUserPath(), nullptr, folder, sizeof(folder)) == 0) {
                break;
            }
            std::string reason;
            if (!host.findGame(folder, game, &reason) && !(host.askForFilesIn(folder) && host.findGame(folder, game, &reason))) {
                host.tellProblem(portTr(reason.c_str()));
            } else {
                isChosen = host.isPrepared() || PrepareGame(host, *game);
            }
        }
    } else {
        host.tellProblem("The launcher's window can't be opened.");
    }
    Close();
    if (host.isInGame) {
        MakeLettersAgain();
    }
    s_Host = nullptr;
    return isChosen;
}

}  // namespace paper_cut
}  // namespace pce

using namespace pce::paper_cut;

bool launcherClosed() { return s_IsClosed; }

extern "C" {

SDL_Window* aurora_get_window(void) { return s_Window; }

void portAuroraBeginFrame(void) {
    for (;;) {
        for (SDL_Event event; SDL_PollEvent(&event);) {
            PassOn(event);
        }
        // As Paper Cut's own window: no frame while nobody can see one. A minimized window has no size to lay a page out in,
        // and a phone doesn't let a program draw in the background.
        if (s_IsClosed || (!s_IsAway && (SDL_GetWindowFlags(s_Window) & SDL_WINDOW_MINIMIZED) == 0)) {
            break;
        }
        SDL_WaitEventTimeout(nullptr, 100);
    }
    portSettingsAutoSaveTick();  // what the pages change is written once a second
    PortLinkState link;
    if (s_IsClosed && portLinkState(&link) != 0 && link.cancellable) {
        portLinkCancel();
    }
    if (s_HasFrame) {
        return;
    }
    portUiFontsFrame();
    if (!s_AreLettersFit) {
        s_AreLettersFit = true;
        FitLetters();
    }
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    s_HasFrame = true;
    // Work that a page has asked for runs here, between frames, with a stage that shows how far it is.
    portLinkUiFrame();
}

void portAuroraEndFrame(void) { aurora_end_frame(); }

void aurora_end_frame(void) {
    if (!s_HasFrame) {
        return;
    }
    s_HasFrame = false;
    ImGui::Render();
    // Dear ImGui counts in the window's points, SDL in pixels: on a sharp screen they are not the same.
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    SDL_SetRenderScale(s_Renderer, scale.x > 0.0f ? scale.x : 1.0f, scale.y > 0.0f ? scale.y : 1.0f);
    SDL_SetRenderDrawColor(s_Renderer, BEHIND[0], BEHIND[1], BEHIND[2], 255);
    SDL_RenderClear(s_Renderer);
    // (a test's captures are drawn from the same lists by launcher_shot.cpp; without a graphics card SDL takes seconds a picture)
    static const bool s_IsTest = SDL_getenv("TTYD_LAUNCHER_SHOT") != nullptr;
    if (!s_IsTest) {
        FindTextures(ImGui::GetDrawData());
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), s_Renderer);
    }
    SDL_RenderPresent(s_Renderer);
    if (s_Capture != nullptr) {
        int width = 0, height = 0;
        SDL_GetWindowSizeInPixels(s_Window, &width, &height);
        std::vector<unsigned char> pixels(static_cast<size_t>(std::max(width, 1)) * std::max(height, 1) * 4, 255);
        for (size_t i = 0; i < pixels.size(); i += 4) {
            std::copy(BEHIND, BEHIND + 3, &pixels[i]);
        }
        const AuroraPictureCallback capture = s_Capture;
        s_Capture = nullptr;
        capture(s_CaptureUser, pixels.data(), std::max(width, 1), std::max(height, 1));
    }
}

ImTextureID aurora_imgui_add_texture(uint32_t width, uint32_t height, const void* rgba8) {
    return AddTexture(static_cast<int>(width), static_cast<int>(height), rgba8);
}

void aurora_imgui_fonts_changed(void) {
    if (s_Renderer == nullptr) {
        RemakeFontTexture();
        return;
    }
    ImGui_ImplSDLRenderer3_DestroyFontsTexture();
    FitLetters();
    ImGui_ImplSDLRenderer3_CreateFontsTexture();
}

int aurora_capture_picture(AuroraPictureCallback callback, void* user) {
    if (s_Capture != nullptr) {
        return 0;
    }
    s_Capture = callback;
    s_CaptureUser = user;
    return 1;
}

// Whether the launcher is skipped has been decided before its window opens (host/src/main.cpp): here it always shows, also
// again after a game that couldn't be got ready.
int portLauncherBackForced(void) { return 1; }

// The controller that the button names are taken from until one is pressed: any, as there are no players yet.
void* portMenuFirstPad(void) {
    int count = 0;
    SDL_JoystickID* const pads = SDL_GetGamepads(&count);
    SDL_Gamepad* const pad = count > 0 ? SDL_GetGamepadFromID(pads[0]) : nullptr;
    SDL_free(pads);
    return pad;
}

}  // extern "C"
