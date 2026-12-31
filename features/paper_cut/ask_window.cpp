#include "ask_window.h"

#if !defined(_WIN32) && defined(PCE_USE_SDL3) && !defined(__ANDROID__)
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if !(defined(__APPLE__) && TARGET_OS_IPHONE)

#include <SDL3/SDL.h>
#include <stdio.h>

#include <algorithm>
#include <vector>

#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "imgui.h"
#include "port/tr.h"

extern "C" {
extern const unsigned char portFontMedium[];
extern const unsigned int portFontMedium_size;
extern const unsigned char portFontNoto[];
extern const unsigned int portFontNoto_size;
}

namespace pce {
namespace host {
namespace {

const float WIDTH = 760.0f;

int CountLetters(const std::string& text) {
    return static_cast<int>(std::count_if(text.begin(), text.end(), [](char c) { return (c & 0xc0) != 0x80; }));
}

void EraseLast(std::string* text) {
    while (!text->empty()) {
        const char c = text->back();
        text->pop_back();
        if ((c & 0xc0) != 0x80) {
            break;  // that was the letter's first byte
        }
    }
}

/** What the window looks like: Paper Cut's dark blue with white letters and yellow for what is chosen. */
void SetLook(float scale) {
    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    style.WindowRounding = 0.0f;
    style.WindowBorderSize = 0.0f;
    style.FrameRounding = 8.0f;
    style.FramePadding = ImVec2(10, 8);
    style.ItemSpacing = ImVec2(6, 6);
    style.WindowPadding = ImVec2(20, 18);
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.09f, 0.11f, 0.17f, 1.0f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.19f, 0.29f, 1.0f);
    style.Colors[ImGuiCol_Button] = ImVec4(0.20f, 0.25f, 0.38f, 1.0f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.30f, 0.37f, 0.55f, 1.0f);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.38f, 0.47f, 0.70f, 1.0f);
    style.Colors[ImGuiCol_NavCursor] = ImVec4(1.0f, 0.83f, 0.25f, 1.0f);
    style.ScaleAllSizes(scale);
}

/** The letters for who has no keyboard at hand. */
void DrawLetters(std::string* text, int maxLength, bool* isUpper, float scale) {
    static const char* const ROWS[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm.'!"};
    const ImVec2 size(65.0f * scale, 42.0f * scale);
    for (const char* row : ROWS) {
        for (const char* at = row; *at != '\0'; at++) {
            const char letter = *isUpper && *at >= 'a' && *at <= 'z' ? static_cast<char>(*at - 'a' + 'A') : *at;
            const char label[] = {letter, '\0'};
            if (at != row) {
                ImGui::SameLine();
            }
            ImGui::PushID(at);
            if (ImGui::Button(label, size) && CountLetters(*text) < maxLength) {
                *text += letter;
                *isUpper = false;
            }
            ImGui::PopID();
        }
    }
    const float wide = 3.0f * size.x + 2.0f * ImGui::GetStyle().ItemSpacing.x;
    if (ImGui::Button("ABC / abc", ImVec2(wide, size.y))) {
        *isUpper = !*isUpper;
    }
    ImGui::SameLine();
    if (ImGui::Button(portTrLabel("Space"), ImVec2(wide + size.x + ImGui::GetStyle().ItemSpacing.x, size.y)) && CountLetters(*text) < maxLength) {
        *text += ' ';
    }
    ImGui::SameLine();
    if (ImGui::Button(portTrLabel("Erase"), ImVec2(wide, size.y))) {
        EraseLast(text);
    }
}

}  // namespace

bool ShowAskWindow(SDL_Window* parent, const std::string& question, int maxLength, std::string* text) {
    const bool hasText = text != nullptr;
    const float scale = std::max(1.0f, parent != nullptr ? SDL_GetWindowDisplayScale(parent) / std::max(0.5f, SDL_GetWindowPixelDensity(parent)) : 1.0f);
    const float height = hasText ? 390.0f : 190.0f;
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
    SDL_Window* window = SDL_CreateWindow("Paper Cut Encore", static_cast<int>(WIDTH * scale), static_cast<int>(height * scale), flags);
    SDL_Renderer* renderer = window != nullptr ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (renderer == nullptr) {
        fprintf(stderr, "[window] can't ask \"%s\": %s\n", question.c_str(), SDL_GetError());
        SDL_DestroyWindow(window);
        return false;
    }
    SDL_SetRenderVSync(renderer, 1);
    if (parent != nullptr) {
        // It stays over the game's window, which may fill the screen.
        SDL_SetWindowParent(window, parent);
        int x = 0, y = 0, w = 0, h = 0;
        SDL_GetWindowPosition(parent, &x, &y);
        SDL_GetWindowSize(parent, &w, &h);
        SDL_SetWindowPosition(window, x + (w - static_cast<int>(WIDTH * scale)) / 2, y + (h - static_cast<int>(height * scale)) / 2);
    }

    // The game's pages have a context of their own; their thread waits for the answer meanwhile.
    ImGuiContext* const before = ImGui::GetCurrentContext();
    ImGuiContext* const own = ImGui::CreateContext();
    ImGui::SetCurrentContext(own);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    const float density = std::max(1.0f, SDL_GetWindowPixelDensity(window));
    ImFontConfig font;
    font.FontDataOwnedByAtlas = false;
    font.RasterizerDensity = density;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(portFontMedium), static_cast<int>(portFontMedium_size), 22.0f * scale, &font);
    font.MergeMode = true;  // the letters that the first one lacks
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(portFontNoto), static_cast<int>(portFontNoto_size), 22.0f * scale, &font);
    SetLook(scale);
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    SDL_ShowWindow(window);
    SDL_RaiseWindow(window);

    std::string typed = hasText ? *text : std::string();
    bool isDone = false, isYes = false, isUpper = true, isFirst = true;
    const char* const pictures = getenv("PCE_ASK_PICTURE");  // for tests: a picture of the window goes into this file (BMP)
    int frame = 0;
    // What a key or a button still holds from the game is not an answer.
    SDL_FlushEvents(SDL_EVENT_KEY_DOWN, SDL_EVENT_TEXT_INPUT);
    SDL_FlushEvents(SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_BUTTON_UP);
    while (!isDone) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) {
                SDL_PushEvent(&event);  // the program is to end: the host's loop sees it next
                isDone = true;
                break;
            }
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window)) {
                isDone = true;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (event.key.key == SDLK_ESCAPE) {
                    isDone = true;
                } else if ((event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) && (!hasText || io.WantTextInput)) {
                    isDone = isYes = true;
                }
            }
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                if (event.gbutton.button == SDL_GAMEPAD_BUTTON_START) {
                    isDone = isYes = true;
                } else if (event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) {
                    // (B rubs a letter out first, as on a console's keyboard)
                    typed.empty() || !hasText ? static_cast<void>(isDone = true) : EraseLast(&typed);
                }
            }
        }
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("##ask", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(question.empty() ? "Paper Cut Encore" : question.c_str());
        ImGui::PopTextWrapPos();
        if (hasText) {
            std::vector<char> line(typed.begin(), typed.end());
            line.resize(static_cast<size_t>(maxLength) * 4 + 1, '\0');
            ImGui::SetNextItemWidth(-1.0f);
            if (isFirst) {
                ImGui::SetKeyboardFocusHere();
            }
            if (ImGui::InputText("##text", line.data(), line.size())) {
                typed = line.data();
                while (CountLetters(typed) > maxLength) {
                    EraseLast(&typed);
                }
            }
            DrawLetters(&typed, maxLength, &isUpper, scale);
        }
        const ImVec2 size(150.0f * scale, 40.0f * scale);
        ImGui::SetCursorPos(ImVec2(io.DisplaySize.x - 2.0f * size.x - 26.0f * scale, io.DisplaySize.y - size.y - 18.0f * scale));
        if (ImGui::Button(portTrLabel("Cancel"), size)) {
            isDone = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("OK", size)) {
            isDone = isYes = true;
        }
        if (isFirst && !hasText) {
            ImGui::SetItemDefaultFocus();
        }
        isFirst = false;
        ImGui::End();
        ImGui::Render();
        SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColor(renderer, 23, 28, 43, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        if (pictures != nullptr && ++frame == 10) {
            if (SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr)) {
                SDL_SaveBMP(shot, pictures);
                SDL_DestroySurface(shot);
            }
        }
        SDL_RenderPresent(renderer);
        SDL_Delay(8);  // (where the display isn't waited for)
    }

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(own);
    ImGui::SetCurrentContext(before);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    if (parent != nullptr) {
        SDL_RaiseWindow(parent);
    }
    SDL_FlushEvents(SDL_EVENT_KEY_DOWN, SDL_EVENT_TEXT_INPUT);
    if (hasText && isYes) {
        *text = typed;
    }
    return isYes;
}

}  // namespace host
}  // namespace pce

#endif
#endif
