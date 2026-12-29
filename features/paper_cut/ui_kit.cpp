// Paper Cut's windows, notices and lines of text in this game (port/ui_kit.h). What stands where, and how it opens and
// closes, is Paper Cut's own (src/common/ui_kit_shared_pc.c); this is what it is drawn with (port/ui_kit_draw.h), and what
// it has to know of the game.
//
// The kit counts from the middle of the picture, y up, 480 units high; Dear ImGui here has the hud's 1920 by 1080 places.
#include <math.h>
#include <stdarg.h>
#include <string.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include <imgui.h>

#include "framework/kit.h"
#include "fs/manager.h"
#include "game_look.h"
#include "game_look_source.h"
#include "game_pictures.h"
#include "hud/hud.h"
#include "imgui_layer.h"
#include "kit_window.h"
#include "launcher_style.h"
#include "menu_mouse/menu_mouse.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "page_host.h"
#include "pce/touch.h"
#include "port/ac_cue.h"
#include "port/button_markup.h"
#include "port/menu_tap.h"
#include "port/mode_hud.h"
#include "port/mode_hud_game.h"
#include "port/pou.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "port/results_game.h"
#include "port/scene_skip.h"
#include "port/ui_kit_draw.h"
#include "snd/manager.h"
#include "snd/snd.h"
#include "runs_results.h"
#include "ui/hud/hud.h"
#include "ui/manager.h"
#include "wld/fld/manager.h"

namespace {

namespace hud = pce::hud;
namespace paper_cut = pce::paper_cut;

const float WIDE = 4.0f / 3.0f;                       // the picture's width over that of a 4:3 one
const float UNIT_X = hud::WIDTH / (608.0f * WIDE);    // places for a unit across
const float UNIT_Y = hud::HEIGHT / 480.0f;            // and down
const float STATUS_BAR_HEIGHT = 150.0f;               // how far down the status bar comes, in places

ImDrawList* s_List = nullptr;  // where the kit draws, while it does
unsigned s_FrameCount = 0;
bool s_HasSomething = false;

ImVec2 ToScreen(float x, float y) { return ImVec2(hud::WIDTH * 0.5f + x * UNIT_X, hud::HEIGHT * 0.5f - y * UNIT_Y); }

/** Paper Cut's colours are 0xRRGGBBAA. */
ImU32 ToColour(unsigned rgba) { return IM_COL32(rgba >> 24, (rgba >> 16) & 0xff, (rgba >> 8) & 0xff, rgba & 0xff); }

/** A picture of the game as white paper to be tinted: how bright its pixels are stays, as far as `isShape` doesn't leave only its form. */
ImTextureID MakePaper(const char* name, bool isShape) {
    int width = 0, height = 0;
    const auto picture = paper_cut::GetIconByName(name, 64, &width, &height);
    if (picture == nullptr) {
        return ImTextureID{};
    }
    std::vector<unsigned char> pixels(picture->begin(), picture->end());
    for (size_t i = 0; i + 3 < pixels.size(); i += 4) {
        const int light = isShape ? 255 : std::min((pixels[i] + pixels[i + 1] + pixels[i + 2]) * 255 / (3 * 232), 255);
        if (light < 160) {  // the shadow, which shows in the round corners
            pixels[i + 3] = static_cast<unsigned char>(pixels[i + 3] * std::max(light - 60, 0) / 100);
        }
        pixels[i] = pixels[i + 1] = pixels[i + 2] = static_cast<unsigned char>(light);
    }
    return paper_cut::AddTexture(width, height, pixels.data());
}

// The paper of the game's long buttons without its shadow, and how much of the picture a round corner has.
const float BUTTON_WIDTH = 420.0f, BUTTON_HEIGHT = 80.0f, BUTTON_CORNER = 20.0f;
const char* const BUTTON_PAPER = "cmn/Btn_Select_SoundGallery/Btn_Select_L_Default.0@15,2,420,80";

ImTextureID GetPaper() {
    static ImTextureID s_Paper{};
    if (!s_Paper && ::fs::g_Manager != nullptr && gamelook::gameFont()) {  // (the game's files can be read by then)
        s_Paper = MakePaper(BUTTON_PAPER, false);
    }
    return s_Paper;
}

/** That paper on a place of the screen, with corners of `corner`. */
void DrawPaper(ImVec2 from, ImVec2 to, float corner, ImU32 colour) {
    const ImTextureID paper = GetPaper();
    if (!paper) {
        s_List->AddRectFilled(from, to, colour, corner);
        return;
    }
    const float u = BUTTON_CORNER / BUTTON_WIDTH, v = BUTTON_CORNER / BUTTON_HEIGHT;
    corner = std::min({corner, (to.x - from.x) * 0.5f, (to.y - from.y) * 0.5f});
    if (corner < 0.5f) {
        s_List->AddImage(paper, from, to, ImVec2(u, v), ImVec2(1.0f - u, 1.0f - v), colour);
        return;
    }
    const float x[4] = {from.x, from.x + corner, to.x - corner, to.x}, y[4] = {from.y, from.y + corner, to.y - corner, to.y};
    const float us[4] = {0.0f, u, 1.0f - u, 1.0f}, vs[4] = {0.0f, v, 1.0f - v, 1.0f};
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            if (x[i + 1] > x[i] && y[j + 1] > y[j]) {
                s_List->AddImage(paper, ImVec2(x[i], y[j]), ImVec2(x[i + 1], y[j + 1]), ImVec2(us[i], vs[j]), ImVec2(us[i + 1], vs[j + 1]), colour);
            }
        }
    }
}

/** The windows of features (kit_window.h). */
struct Window {
    bool (*step)();
    void (*draw)();
};
std::vector<Window>& GetWindows() {
    static std::vector<Window>* s_Windows = new std::vector<Window>;
    return *s_Windows;
}

// Runs in each of the game's frames.
void DrawKit(ImDrawList* list) {
    s_FrameCount++;
    if (portScenePaused() && portKitRunning()) {
        // the last pictures before the game stands still: only the card that says so
        s_List = list;
        if (portUiKitHeldPost()) {
            portUiKitHeldDraw();
        }
        s_List = nullptr;
        return;
    }
    const bool hasResults = paper_cut::RunResults();
    // The cue for a command is one of the battle's own marks here (battle_cues.cpp), so the kit's isn't to come up with it.
    const int cue = gPortAcCueState;
    gPortAcCueState = 0;
    portUiKitFrame();
    gPortAcCueState = cue;
    const bool hasBoxes = portModeHudFrame() != 0;
    std::vector<void (*)()> windows;
    for (const Window& window : GetWindows()) {
        if (window.step()) {
            windows.push_back(window.draw);
        }
    }
    // (until the letters are there a window would stand there empty)
    if (portSceneSkipShade() > 0.0f) {
        s_List = list;
        portUiShadePass();  // (over the game, with the ring over it)
        s_List = nullptr;
    }
    if ((s_HasSomething || hasBoxes || hasResults || !windows.empty()) && portKitRunning()) {
        s_List = list;
        if (hasBoxes) {
            portModeHudDraw();
        }
        for (const auto draw : windows) {
            draw();
        }
        if (hasResults) {
            portResultsDraw();
        }
        if (s_HasSomething) {
            portUiKitDraw();
        }
        s_List = nullptr;
    }
    if (paper_cut::HasResultsUp()) {
        pce::input::SetOverlayMenuOpen(true);  // (the mouse and the fingers beside the controls are the screen's)
    }
}

const bool s_IsSet = [] {
    paper_cut::SetKit(DrawKit);
    return true;
}();

// ---------------------------------------------------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------------------------------------------------

/** One letter of UTF-8, and its length in bytes; a byte that begins none is a letter by itself. */
unsigned GetCode(const char* text, size_t* length) {
    const auto* const p = reinterpret_cast<const unsigned char*>(text);
    const size_t count = p[0] >= 0xf0 && p[0] < 0xf8 ? 4 : p[0] >= 0xe0 && p[0] < 0xf0 ? 3 : p[0] >= 0xc0 && p[0] < 0xe0 ? 2 : 1;
    unsigned code = count == 1 ? p[0] : p[0] & (0xff >> (count + 1));
    for (size_t i = 1; i < count; i++) {
        if ((p[i] & 0xc0) != 0x80) {
            *length = 1;
            return p[0];
        }
        code = code << 6 | (p[i] & 0x3f);
    }
    *length = count;
    return code;
}

/** "{A}" and the like stand for the picture of a button. The length of such a name with its braces, else 0. */
size_t GetButtonName(const char* text) {
    if (text[0] != '{') {
        return 0;
    }
    size_t length = 1;
    while (text[length] >= 'A' && text[length] <= 'Z') {
        length++;
    }
    gamelook::Glyph letter;
    return text[length] == '}' && paper_cut::GetButtonLetter(text + 1, length - 1, &letter) ? length + 1 : 0;
}

/** Paper Cut's own drawings of buttons and keys stand as letters in the page's font (button_markup.cpp, styleGlyph and kKeyBase). */
bool IsDrawnButton(unsigned code) { return code >= 0xe000 && code < 0xe400; }

/** The letter at `text` and its length in bytes. The page's font has those that the game's hasn't. */
gamelook::Glyph GetLetter(const char* text, size_t* length) {
    gamelook::Glyph letter;
    *length = GetButtonName(text);
    if (*length != 0) {
        paper_cut::GetButtonLetter(text + 1, *length - 2, &letter);
        return letter;
    }
    const unsigned code = GetCode(text, length);
    if (!IsDrawnButton(code) && gamelook::gameGlyph(code, &letter)) {
        return letter;
    }
    letter = gamelook::Glyph();
    letter.advance = 8.0f;
    const ImFont* const font = gLauncherFonts.body;
    ImFontGlyph* const glyph = font != nullptr && code <= IM_UNICODE_CODEPOINT_MAX ? const_cast<ImFont*>(font)->FindGlyphNoFallback(static_cast<ImWchar>(code)) : nullptr;
    if (glyph != nullptr) {
        const float scale = 21.6f / font->FontSize, top = 1.2f;  // (as settings/features/game_look.cpp places them)
        letter.tex = font->ContainerAtlas->TexID;
        letter.uv0 = ImVec2(glyph->U0, glyph->V0);
        letter.uv1 = ImVec2(glyph->U1, glyph->V1);
        letter.x0 = glyph->X0 * scale;
        letter.x1 = glyph->X1 * scale;
        letter.y0 = top + glyph->Y0 * scale;
        letter.y1 = top + glyph->Y1 * scale;
        letter.advance = glyph->AdvanceX * scale;
    }
    return letter;
}

/** Whether a letter of Chinese, Japanese or Korean: a line may end after each, without a space. */
bool IsWide(unsigned code) {
    return (code >= 0x1100 && code <= 0x115f) || (code >= 0x2e80 && code <= 0xa4cf) || (code >= 0xac00 && code <= 0xd7a3) ||
           (code >= 0xf900 && code <= 0xfaff) || (code >= 0xfe30 && code <= 0xfe4f) || (code >= 0xff00 && code <= 0xff60) ||
           (code >= 0xffe0 && code <= 0xffe6);
}

/** Closing marks, small kana and the long vowel's mark: Japanese and Chinese have none of them at the start of a line. */
bool CanStartLine(unsigned code) {
    static const char16_t NEVER[] = u"\u3001\u3002\u3005\u3009\u300b\u300d\u300f\u3011\u309d\u309e\u30fb\u30fc\u30fd\u30fe"
                                    u"\u3041\u3043\u3045\u3047\u3049\u3063\u3083\u3085\u3087\u308e"
                                    u"\u30a1\u30a3\u30a5\u30a7\u30a9\u30c3\u30e3\u30e5\u30e7\u30ee\u30f5\u30f6"
                                    u"\uff01\uff09\uff0c\uff0e\uff1a\uff1b\uff1f\uff3d\uff5d\uff5e";
    return std::find(std::begin(NEVER), std::end(NEVER) - 1, code) == std::end(NEVER) - 1;
}

/** Whether the game's font has all letters of a text. */
bool CanShow(const char* text) {
    while (*text != '\0') {
        size_t length;
        gamelook::Glyph letter;
        const unsigned code = GetCode(text, &length);
        if (code >= 0x80 && !gamelook::gameGlyph(code, &letter)) {
            return false;
        }
        text += length;
    }
    return true;
}

/**
 * A copy of `text` that stays for 31 more calls, whichever function makes them. A name in braces that has no picture here, as those of
 * Paper Cut's own actions ("{PHOTO}"), becomes the page's drawing of the button or key that does it, or its words where there is none.
 */
const char* Keep(const char* text) {
    static char s_Texts[32][512];
    static int s_Next = 0;
    char* const kept = s_Texts[s_Next];
    s_Next = (s_Next + 1) % 32;
    std::string words;
    while (*text != '\0') {
        const char* const end = text[0] == '{' && GetButtonName(text) == 0 ? strchr(text, '}') : nullptr;
        if (end != nullptr) {
            const std::string name(text, end + 1);
            words += gLauncherFonts.body != nullptr ? portButtonsUi(name.c_str()) : portButtonsWords(name.c_str(), 1);
            text = end + 1;
        } else {
            words += *text++;
        }
    }
    size_t length = std::min(words.size(), sizeof(s_Texts[0]) - 1);
    while (length < words.size() && length > 0 && (words[length] & 0xc0) == 0x80) {
        length--;  // (never half a letter)
    }
    memcpy(kept, words.data(), length);
    kept[length] = '\0';
    return kept;
}

}  // namespace

extern "C" {

// ---------------------------------------------------------------------------------------------------------------------
// The picture and the game
// ---------------------------------------------------------------------------------------------------------------------

// The screen's points are the places of Dear ImGui's picture here: whoever asks whether the pointer is on something has
// it in those.
int portKitScreen(PortKitScreen* out) {
    *out = PortKitScreen();
    out->picW = hud::WIDTH;
    out->picH = hud::HEIGHT;
    // The size of the screen in millimetres isn't known here (pointsPerMm), and the picture lies within its safe part.
    return 1;
}

int portKitScreenless(void) { return 1; }  // (without millimetres "Large text" alone decides)
float portKitWideScale(void) { return WIDE; }
int portKitTouchDiscs(float*, int) { return 0; }  // the places of the touch controls: the host has them for itself

int portKitRunning(void) { return gamelook::gameFont() ? 1 : 0; }
unsigned portKitFrameCount(void) { return s_FrameCount; }
unsigned portKitDrawnCount(void) { return s_FrameCount; }  // (every frame of the game is shown)
int portKitInBattle(void) { return hud::IsInBattle() ? 1 : 0; }
int portKitStartMenuUp(void) { return ui::hud::g_WinWork.openStep == ui::hud::WIN_OPEN_STEP_RUN ? 1 : 0; }
// The settings page, or a page of the Start menu's: each of them takes the mouse, which is how it is known.
int portKitSettingsUp(void) { return portSettingsIsOpen() != 0 || pce::input::IsOverlayMenuOpen() ? 1 : 0; }
int portKitLanguage(void) { return portTrLanguage(); }

float portKitHudBottom(float x0, float x1) {
    const float modes = portModeHudBottomOver(x0, x1);
    const u16 flags = ui::hud::g_StatusWork.flags;
    // (a battle shows the same bar, with its units' numbers)
    const bool isShown = hud::IsInGame() && (flags & ui::hud::STATUS_OPENING) != 0 && (flags & ui::hud::STATUS_WIN_HIDDEN) == 0;
    const f32 PAGE_FOOT = 0.34f;  // of a page in the game's message window, at the top (the recap): what the kit says stands below it
    const float page = pce::features::IsPageOpen() ? std::max(modes, PAGE_FOOT) : modes;
    return isShown ? std::max(page, STATUS_BAR_HEIGHT / hud::HEIGHT) : page;
}

float portKitLowBoxesTop(void) { return portModeHudLowTop(); }
/** How far a scene's bars stand in the picture once they are in; their way in and out is in their model only. */
int portKitBars(float* top, float* bottom) {
    if (wld::fld::g_Manager == nullptr || !hud::IsInGame() || !wld::fld::g_Manager->m_CinemaIsOut) {  // (out: the bars are up)
        return 0;
    }
    *top = *bottom = 45.0f;
    return 1;
}
int portKitGameBox(int, float*) { return 0; }  // the places of the game's own windows: not read from their layouts yet

// ---------------------------------------------------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------------------------------------------------

size_t portKitLetter(const char* p, int* wide, int* noLineStart) {
    size_t length = GetButtonName(p);
    *wide = *noLineStart = 0;
    if (length == 0) {
        const unsigned code = GetCode(p, &length);
        *wide = IsWide(code) ? 1 : 0;
        *noLineStart = CanStartLine(code) ? 0 : 1;
    }
    return length;
}

int portKitSpace(const char* p) { return p[0] == ' ' ? 1 : strncmp(p, "\xe3\x80\x80", 3) == 0 ? 3 : 0; }

float portUiTextWidth(const char* text, float scale) {
    float units = 0.0f;
    if (text == nullptr || !gamelook::gameFont()) {
        return 0.0f;
    }
    while (*text != '\0') {
        size_t length;
        units += GetLetter(text, &length).advance;
        text += length;
    }
    return units * scale * UNIT_Y / UNIT_X;  // (the letters keep their shape: as wide as they are high)
}

void portKitTextLine(float x, float y, float scaleX, float scaleY, unsigned rgba, int edge, const char* line) {
    if (s_List == nullptr || (rgba & 0xff) == 0) {
        return;
    }
    const float across = scaleX * UNIT_Y, down = scaleY * UNIT_Y;
    ImVec2 pen = ToScreen(x, y);
    while (*line != '\0') {
        size_t length;
        const bool isButton = IsDrawnButton(GetCode(line, &length));
        const gamelook::Glyph letter = GetLetter(line, &length);
        const ImU32 colour = isButton ? IM_COL32(0xff, 0xff, 0xff, rgba & 0xff) : ToColour(rgba);  // (it has colours of its own)
        line += length;
        if (letter.x1 > letter.x0) {
            const ImVec2 a(pen.x + letter.x0 * across, pen.y + letter.y0 * down), b(pen.x + letter.x1 * across, pen.y + letter.y1 * down);
            if (edge) {
                const ImU32 dark = IM_COL32(0x1e, 0x14, 0x14, rgba & 0xff);
                const float off = 2.0f * down;
                for (const ImVec2& d : {ImVec2(-off, 0.0f), ImVec2(off, 0.0f), ImVec2(0.0f, -off), ImVec2(0.0f, off)}) {
                    s_List->AddImage(letter.tex, ImVec2(a.x + d.x, a.y + d.y), ImVec2(b.x + d.x, b.y + d.y), letter.uv0, letter.uv1, dark);
                }
            }
            s_List->AddImage(letter.tex, a, b, letter.uv0, letter.uv1, colour);
        }
        pen.x += letter.advance * across;
    }
}

void portKitLineFit(const char*, float, float) {}  // (only Paper Cut's own tests read it)

void portKitWindow(float x, float y, float w, float h, unsigned rgba, float scale, float turn, float curve) {
    if (s_List == nullptr || (rgba & 0xff) == 0 || scale <= 0.0f || w <= 0.0f || h <= 0.0f) {
        return;
    }
    const ImVec2 middle = ToScreen(x + w * 0.5f, y - h * 0.5f);
    const float halfX = w * 0.5f * UNIT_X, halfY = h * 0.5f * UNIT_Y;
    const float corner = std::min({curve * UNIT_Y, halfX, halfY});
    const ImTextureID frame = gamelook::gameFrame();
    if (!frame) {
        s_List->AddRectFilled(ImVec2(middle.x - halfX * scale, middle.y - halfY * scale), ImVec2(middle.x + halfX * scale, middle.y + halfY * scale),
                              ToColour(rgba), corner * scale);
        return;
    }
    const float across[4] = {-halfX, -halfX + corner, halfX - corner, halfX};
    const float down[4] = {-halfY, -halfY + corner, halfY - corner, halfY};
    const float angle = -turn * 3.14159265f / 180.0f;  // (degrees to the left; down is up on the screen)
    const float cosine = cosf(angle) * scale, sine = sinf(angle) * scale;
    const auto place = [&](int i, int j) { return ImVec2(middle.x + across[i] * cosine - down[j] * sine, middle.y + across[i] * sine + down[j] * cosine); };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            const float u0 = i / 3.0f, u1 = (i + 1) / 3.0f, v0 = j / 3.0f, v1 = (j + 1) / 3.0f;
            s_List->AddImageQuad(frame, place(i, j), place(i + 1, j), place(i + 1, j + 1), place(i, j + 1), ImVec2(u0, v0), ImVec2(u1, v0),
                                 ImVec2(u1, v1), ImVec2(u0, v1), ToColour(rgba));
        }
    }
}

void portUiFlat(float x, float y, float w, float h, unsigned rgba, float corner) {
    if (s_List != nullptr && (rgba & 0xff) != 0 && w > 0.0f && h > 0.0f) {
        const ImVec2 from = ToScreen(x, y), to = ToScreen(x + w, y - h);
        if (to.x - from.x >= hud::WIDTH && to.y - from.y >= hud::HEIGHT) {
            s_List->AddRectFilled(from, to, ToColour(rgba));  // (a shade over the whole picture is no paper)
        } else {
            DrawPaper(from, to, corner * UNIT_Y, ToColour(rgba));
        }
    }
}

void portUiRing(float cx, float cy, float outer, float inner, float kx, unsigned rgba) {
    const ImTextureID frame = gamelook::gameFrame();
    if (s_List == nullptr || !frame || outer <= inner || inner < 0.0f || (rgba & 0xff) == 0) {
        return;
    }
    // The window bent round: its rim at both edges, its paper between, all from the middle of the frame's picture.
    const int PARTS = 96;
    const float curve = std::min((outer - inner) / 3.0f, 20.0f);
    const float radii[4] = {outer, outer - curve, inner + curve, inner};
    const auto place = [&](float radius, int part) {
        const float angle = 2.0f * 3.14159265f * static_cast<float>(part % PARTS) / PARTS;
        return ToScreen(cx + cosf(angle) * radius * kx, cy + sinf(angle) * radius);
    };
    for (int band = 0; band < 3; band++) {
        const ImVec2 out(0.5f, band / 3.0f), in(0.5f, (band + 1) / 3.0f);
        for (int part = 0; part < PARTS; part++) {
            s_List->AddImageQuad(frame, place(radii[band], part), place(radii[band], part + 1), place(radii[band + 1], part + 1), place(radii[band + 1], part),
                                 out, out, in, in, ToColour(rgba));
        }
    }
}

void portUiGraph(float x, float y, float w, float h, const unsigned char* a, const unsigned char* b, int n, unsigned rgbaA, unsigned rgbaB, float alpha) {
    if (s_List == nullptr || n <= 0) {
        return;
    }
    const float bar = w / static_cast<float>(n), foot = y - h;
    for (int series = 0; series < 2; series++) {
        const unsigned char* const values = series == 0 ? a : b;
        const unsigned rgba = portUiFade(series == 0 ? rgbaA : rgbaB, alpha);
        for (int i = 0; i < n && values != nullptr && (rgba & 0xff) != 0; i++) {
            const float left = x + bar * static_cast<float>(i);
            DrawPaper(ToScreen(left, foot + h * static_cast<float>(values[i]) / 255.0f), ToScreen(left + bar, foot), 0.0f, ToColour(rgba));
        }
    }
}

void portUiCursor(float x, float y) {
    int width, height;
    const ImTextureID hand = gamelook::icon(paper_cut::ICON_HAND, &width, &height);
    if (s_List == nullptr || !hand) {
        return;
    }
    // 32 units wide, the finger's tip (at 7/8 of the picture's width and 3/8 of its height) at the row
    const float scale = 32.0f * UNIT_Y / static_cast<float>(width), bob = 2.0f * sinf(static_cast<float>(s_FrameCount) * 0.25f);
    const ImVec2 tip = ToScreen(x - 2.0f + bob, y);
    const ImVec2 corner(tip.x - 0.875f * static_cast<float>(width) * scale, tip.y - 0.375f * static_cast<float>(height) * scale);
    s_List->AddImage(hand, corner, ImVec2(corner.x + static_cast<float>(width) * scale, corner.y + static_cast<float>(height) * scale));
}

static void DrawIcon(float x, float y, int icon, float scale, ImU32 colour) {
    int width, height;
    // (a number of one of the GameCube game's own icons: this game hasn't it, and nothing is drawn)
    const ImTextureID texture = gamelook::icon(icon, &width, &height);
    if (s_List == nullptr || !texture || (colour & IM_COL32_A_MASK) == 0) {
        return;
    }
    const float size = 32.0f * scale * UNIT_Y / static_cast<float>(std::max(width, height));  // (the GameCube game's are 32 units)
    const ImVec2 middle = ToScreen(x, y);
    const float halfX = static_cast<float>(width) * size * 0.5f, halfY = static_cast<float>(height) * size * 0.5f;
    s_List->AddImage(texture, ImVec2(middle.x - halfX, middle.y - halfY), ImVec2(middle.x + halfX, middle.y + halfY), ImVec2(0, 0), ImVec2(1, 1), colour);
}

void portKitIcon(float x, float y, int icon, float scale, unsigned char alpha) { DrawIcon(x, y, icon, scale, IM_COL32(255, 255, 255, alpha)); }

void portKitModel(int, float, float, float, float, int) {}  // a partner's model within the kit: there is no way to draw one on this layer

void portKitGlow(float cx, float cy, float size, unsigned rgba, float alpha) {
    if (s_List == nullptr) {
        return;
    }
    // The light round the battle's buttons, whose colour is taken from it.
    static const ImTextureID s_Spot = MakePaper("battle/AC_Parts_Key/Key_Glow.1", true);
    if (!s_Spot) {
        return;
    }
    // Wide and faint to small and bright. (Laid over the picture: this layer can't add light to it.)
    static const float LAYERS[3][2] = {{1.0f, 0.32f}, {0.72f, 0.42f}, {0.46f, 0.55f}};
    for (const auto& layer : LAYERS) {
        const float half = size * layer[0] * 0.5f;
        s_List->AddImage(s_Spot, ToScreen(cx - half, cy + half), ToScreen(cx + half, cy - half), ImVec2(0, 0), ImVec2(1, 1),
                         ToColour(portUiFade(rgba, layer[1] * alpha)));
    }
}

void portKitFull(const char* what, int max) { fprintf(stderr, "[paper cut] no room for more of %s (%d)\n", what, max); }

void portKitQueue(int something, int) { s_HasSomething = something != 0; }  // (this layer is over all of the game's displays anyway)

// The kit is one layer over the finished picture: there is no pass of its own for a held picture.
void portUiHeldPass(void) {}
void portUiShadePass(void) {
    const float shade = portSceneSkipShade();
    if (s_List != nullptr && shade > 0.0f) {
        s_List->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(hud::WIDTH, hud::HEIGHT), ToColour(static_cast<unsigned>(shade * 255.0f)));
    }
}

void portUiSfx(int id) {
    if (snd::Manager::s_Instance == nullptr) {
        return;  // (a notice can come up before the game has its sounds)
    }
    static const struct {
        int id;
        const char* name;
    } SOUNDS[] = {
        {PORT_UI_SFX_OPEN, "SE_SYS_Menu_Record_Window_In"}, {PORT_UI_SFX_CLOSE, "SE_SYS_Menu_Record_Window_Out"},
        {PORT_UI_SFX_MOVE, "SE_SYS_Menu_Cursor"},           {PORT_UI_SFX_OK, "SE_SYS_Menu_Decide"},
        {PORT_UI_SFX_BACK, "SE_SYS_Menu_Cancel"},           {PORT_UI_SFX_CANT, "SE_SYS_Menu_NG"},
    };
    for (const auto& sound : SOUNDS) {
        if (sound.id == id) {
            snd::se::Play("", sound.name, snd::Fade(0.0f), 0.0f, 1.0f);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Icons
// ---------------------------------------------------------------------------------------------------------------------

int portUiPadIcon(int button, int pressed) { return paper_cut::GetButtonIcon(button, pressed != 0); }
int portUiHudIcon(int which) { return which >= PORT_UI_HUD_MARIO && which <= PORT_UI_HUD_FP ? paper_cut::ICON_HUD + which : -1; }
int portUiHudPartnerIcon(int partner) { return partner >= 1 && partner <= 7 ? paper_cut::ICON_PARTNERS + partner : -1; }
int portUiPartnerIcon(int partner) { return portUiHudPartnerIcon(partner); }

// ---------------------------------------------------------------------------------------------------------------------
// Words
// ---------------------------------------------------------------------------------------------------------------------

// The game's text is UTF-8 for Paper Cut's code here (PORT_GAME_TEXT_UTF8, port/tr.h). The names of buttons stay in it, so
// it is portTrGame that is asked: portTr puts the letters of the page's own font in their place, which the kit hasn't.

const char* portUiGameTextMade(const char* shown) {
    char text[1024];
    portTextForGame(shown != nullptr ? shown : "", text, sizeof(text));
    return Keep(text);
}

const char* portUiGameText(const char* english) { return english != nullptr ? Keep(portTrGame(english)) : ""; }

const char* portUiGameTextOr(const char* shown, const char* english) {
    if (shown != nullptr && english != nullptr && strcmp(shown, english) != 0 && CanShow(shown)) {
        return portUiGameTextMade(shown);
    }
    return portUiGameText(english != nullptr ? english : shown);
}

const char* portUiGameFormat(const char* english, ...) {
    if (english == nullptr) {
        return "";
    }
    char text[1024];
    va_list values;
    va_start(values, english);
    vsnprintf(text, sizeof(text), portTrGame(english), values);
    va_end(values);
    return portUiGameTextMade(text);
}

// ---------------------------------------------------------------------------------------------------------------------
// The menus, the pointer, and what isn't here yet
// ---------------------------------------------------------------------------------------------------------------------

int portMenuOpen(void) {
    if (portKitStartMenuUp() || (ui::g_Manager != nullptr && ui::g_Manager->m_Keyboard != nullptr)) {
        return 1;
    }
    if (msg::g_Manager != nullptr) {
        for (const auto& message : msg::g_Manager->m_Messages) {
            if (message.m_State == msg::Message::STATE_SELECT_WAIT || message.m_State == msg::Message::STATE_SELECT) {
                return 1;
            }
        }
    }
    // (the file select and the windows of choices say themselves, in each frame, that they are there)
    return pce::menu_mouse::IsBattleMenuUp() || pce::menu_mouse::IsListUp() ? 1 : 0;
}

}  // extern "C"

void pce::paper_cut::DrawIconShape(float x, float y, int icon, float scale, unsigned char alpha) { DrawIcon(x, y, icon, scale, IM_COL32(0, 0, 0, alpha)); }

bool pce::paper_cut::DrawKitPicture(const char* name, float x, float y, float width, float height, unsigned char alpha, unsigned char shade) {
    struct Picture {
        ImTextureID texture{};
        float form = 1.0f;  // its width over its height
    };
    static auto& s_Pictures = *new std::map<std::string, Picture>;
    Picture& picture = s_Pictures[name];
    if (!picture.texture) {
        int w = 0, h = 0;
        const auto pixels = GetIconByName(name, 128, &w, &h);
        if (pixels == nullptr || w <= 0 || h <= 0) {
            return false;
        }
        picture.texture = AddTexture(w, h, pixels->data());
        picture.form = static_cast<float>(w) / static_cast<float>(h);
    }
    if (s_List == nullptr || !picture.texture || height <= 0.0f) {
        return false;
    }
    const float form = width * UNIT_X / (height * UNIT_Y) / picture.form;
    const float u = form < 1.0f ? 0.5f - 0.5f * form : 0.0f, v = form > 1.0f ? 0.5f - 0.5f / form : 0.0f;
    s_List->AddImage(picture.texture, ToScreen(x, y), ToScreen(x + width, y - height), ImVec2(u, v), ImVec2(1.0f - u, 1.0f - v),
                     IM_COL32(shade, shade, shade, alpha));
    return true;
}

pce::paper_cut::KitWindow::KitWindow(bool (*step)(), void (*draw)()) { GetWindows().push_back({step, draw}); }
