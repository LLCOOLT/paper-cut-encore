// Paper Cut 0.7.0's launcher style adapted for paper-cut-core (Fredoka loaded from assets/fonts).
#include "launcher_style.h"
#include "launcher_look.h"
#include "launcher_pcc_glue.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

LauncherFonts gLauncherFonts;

namespace {

SDL_Window* sWindow = nullptr;
SDL_Renderer* sRenderer = nullptr;
std::string sAssetsDir;
std::string sSubtitle = "for Paper Mario: The Thousand-Year Door";
std::string sWordmarkSecondLine;
bool sTealCurtains = false;
bool sStageConfetti = false;
bool sHasCalmOverride = false;
bool sCalmOverride = false;
bool sLargeText = false;
std::function<void(int)> sSoundCb;
std::vector<SDL_Texture*> sOwnedTextures;

ImGuiStyle sSaved;
float sSavedFontScale = 1.f;
constexpr float kFontLoadScale = 2.f;
bool sStyled = false;

ImFont* addFontFromAssets(const char* file, float px, const ImWchar* ranges) {
  if (!sAssetsDir.empty()) {
    const std::filesystem::path p = std::filesystem::u8path(sAssetsDir) / "fonts" / file;
    std::error_code ec;
    if (std::filesystem::is_regular_file(p, ec)) {
      ImFontConfig cfg;
      cfg.OversampleH = 2;
      cfg.OversampleV = 2;
      const std::string utf8 = p.u8string();
      return ImGui::GetIO().Fonts->AddFontFromFileTTF(utf8.c_str(), px, &cfg, ranges);
    }
  }
  return nullptr;
}

ImVec4 rgba(ImU32 c, float alpha = 1.f) {
  ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
  v.w *= alpha;
  return v;
}

} // namespace

void pccLauncherSetContext(SDL_Window* window, SDL_Renderer* renderer, const std::string& assetsDir,
                           const std::string& subtitle) {
  sWindow = window;
  sRenderer = renderer;
  sAssetsDir = assetsDir;
  if (!subtitle.empty()) {
    sSubtitle = subtitle;
  } else {
    sSubtitle = "for Paper Mario: The Thousand-Year Door";
  }
}

SDL_Window* pccLauncherWindow() { return sWindow; }
SDL_Renderer* pccLauncherRenderer() { return sRenderer; }
const std::string& pccLauncherAssetsDir() { return sAssetsDir; }
const std::string& pccLauncherSubtitle() { return sSubtitle; }

void pccLauncherSetTheme(const std::string& secondLine, bool tealCurtains, bool stageConfetti) {
  sWordmarkSecondLine = secondLine;
  sTealCurtains = tealCurtains;
  sStageConfetti = stageConfetti;
}
const std::string& pccLauncherWordmarkSecondLine() { return sWordmarkSecondLine; }
bool pccLauncherTealCurtains() { return sTealCurtains; }
bool pccLauncherStageConfetti() { return sStageConfetti; }

void pccLauncherSetCalmOverride(bool hasOverride, bool calm) {
  sHasCalmOverride = hasOverride;
  sCalmOverride = calm;
}
bool pccLauncherHasCalmOverride() { return sHasCalmOverride; }
bool pccLauncherCalmOverride() { return sCalmOverride; }

void pccLauncherSetLargeText(bool largeText) { sLargeText = largeText; }
bool pccLauncherLargeText() { return sLargeText; }

void pccLauncherSetSoundCallback(std::function<void(int)> cb) { sSoundCb = std::move(cb); }
void pccLauncherPlaySoundCallback(int kind) {
  if (sSoundCb) sSoundCb(kind);
}

void pccLauncherTrackTexture(SDL_Texture* tex) {
  if (tex != nullptr) {
    sOwnedTextures.push_back(tex);
  }
}

void pccLauncherShutdownTextures() {
  for (SDL_Texture* tex : sOwnedTextures) {
    if (tex != nullptr) {
      SDL_DestroyTexture(tex);
    }
  }
  sOwnedTextures.clear();
}

void pccLauncherResetFonts() {
  gLauncherFonts = LauncherFonts{};
  sStyled = false;
}

float launcherFontsScale() {
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
  return 1.6f; // phones and tablets: bigger text, sized for touch
#else
  return 1.f;
#endif
}

float launcherUiScale(float touch) {
  const ImVec2 d = ImGui::GetIO().DisplaySize;
  if (touch > 1.f || launcherFontsScale() > 1.f) {
    // phones and tablets (sizes in points): from the screen's short side, so
    // a phone either way up (about 400) gets about 0.9 (16 pt text, 43 pt
    // buttons) and a tablet the full touch size
    const float shortSide = std::fmin(d.x, d.y);
    return std::fmin(std::fmax(touch, launcherFontsScale()), std::fmax(0.85f, shortSide / 440.f));
  }
  // the window's size against a 1280x800 one, 1x to 2x
  const float fit = std::fmin(d.x / 1280.f, d.y / 800.f);
  return std::fmin(2.f, std::fmax(1.f, fit));
}

extern "C" void portUiInit(void) {
  if (gLauncherFonts.title != nullptr || ImGui::GetCurrentContext() == nullptr) {
    return;
  }
  const float load = kFontLoadScale * launcherFontsScale();
  ImGuiIO& io = ImGui::GetIO();
  if (io.Fonts->Fonts.empty()) {
    io.Fonts->AddFontDefault();
  }
  static const ImWchar kLatin[] = {0x0020, 0x00FF, 0x0100, 0x017F, 0x2010, 0x2027,
                                    0x2030, 0x203A, 0x20AC, 0x20AC, 0};
  static const ImWchar kAscii[] = {0x0020, 0x007E, 0};
  gLauncherFonts.title = addFontFromAssets("Fredoka-Bold.ttf", 42.f * load, kLatin);
  gLauncherFonts.logo = addFontFromAssets("Fredoka-Bold.ttf", 64.f * load, kAscii);
  gLauncherFonts.heading = addFontFromAssets("Fredoka-Bold.ttf", 23.f * load, kLatin);
  gLauncherFonts.body = addFontFromAssets("Fredoka-Medium.ttf", 18.f * load, kLatin);

  ImFont* fallback = io.Fonts->Fonts[0];
  if (gLauncherFonts.body == nullptr) gLauncherFonts.body = fallback;
  if (gLauncherFonts.heading == nullptr) gLauncherFonts.heading = gLauncherFonts.body;
  if (gLauncherFonts.title == nullptr) gLauncherFonts.title = gLauncherFonts.heading;
  if (gLauncherFonts.logo == nullptr) gLauncherFonts.logo = gLauncherFonts.title;
}

void launcherStyleInit(float scale) {
  if (sStyled) {
    return;
  }
  sStyled = true;
  portUiInit();
  sSavedFontScale = ImGui::GetIO().FontGlobalScale;
  const float textBoost = sLargeText ? 1.25f : 1.f;
  ImGui::GetIO().FontGlobalScale = scale * textBoost / (kFontLoadScale * launcherFontsScale());
  sSaved = ImGui::GetStyle();
  launcherPaperStyle(ImGui::GetStyle(), scale);
}

void launcherPaperStyle(ImGuiStyle& s, float scale) {
  s.WindowRounding = 14.f * scale;
  s.ChildRounding = 14.f * scale;
  s.FrameRounding = 10.f * scale;
  s.PopupRounding = 10.f * scale;
  s.GrabRounding = 10.f * scale;
  s.TabRounding = 10.f * scale;
  s.ScrollbarRounding = 10.f * scale;
  s.WindowPadding = ImVec2(18.f * scale, 16.f * scale);
  s.FramePadding = ImVec2(12.f * scale, 7.f * scale);
  s.ItemSpacing = ImVec2(10.f * scale, 9.f * scale);
  s.WindowBorderSize = 0.f;
  s.ChildBorderSize = 0.f;
  s.FrameBorderSize = 1.f;
  s.TabBorderSize = 0.f;
  ImVec4* c = s.Colors;
  c[ImGuiCol_Text] = rgba(kInk);
  c[ImGuiCol_TextDisabled] = rgba(IM_COL32(108, 80, 58, 255));
  c[ImGuiCol_WindowBg] = rgba(kPaper, 0.f);
  c[ImGuiCol_ChildBg] = rgba(kPaper, 0.f);
  c[ImGuiCol_PopupBg] = rgba(kPaper);
  c[ImGuiCol_ModalWindowDimBg] = rgba(IM_COL32(24, 14, 34, 255), 0.55f);
  c[ImGuiCol_Border] = rgba(IM_COL32(190, 156, 116, 255));
  c[ImGuiCol_FrameBg] = rgba(IM_COL32(232, 210, 172, 255));
  c[ImGuiCol_FrameBgHovered] = rgba(IM_COL32(248, 234, 204, 255));
  c[ImGuiCol_FrameBgActive] = rgba(IM_COL32(252, 222, 150, 255));
  c[ImGuiCol_Button] = rgba(IM_COL32(236, 214, 176, 255));
  c[ImGuiCol_ButtonHovered] = rgba(IM_COL32(252, 222, 150, 255));
  c[ImGuiCol_ButtonActive] = rgba(kGold);
  c[ImGuiCol_Header] = rgba(kGold, 0.55f);
  c[ImGuiCol_HeaderHovered] = rgba(kGold, 0.35f);
  c[ImGuiCol_HeaderActive] = rgba(kGold, 0.75f);
  c[ImGuiCol_Tab] = rgba(IM_COL32(236, 214, 176, 255));
  c[ImGuiCol_TabHovered] = rgba(IM_COL32(252, 222, 150, 255));
  c[ImGuiCol_TabSelected] = rgba(kPaper);
  c[ImGuiCol_TabSelectedOverline] = rgba(kCurtain);
  c[ImGuiCol_CheckMark] = rgba(kCurtain);
  c[ImGuiCol_SliderGrab] = rgba(kCurtain);
  c[ImGuiCol_SliderGrabActive] = rgba(IM_COL32(160, 20, 32, 255));
  c[ImGuiCol_Separator] = rgba(IM_COL32(222, 196, 160, 255));
  c[ImGuiCol_ScrollbarBg] = rgba(kPaper, 0.f);
  c[ImGuiCol_ScrollbarGrab] = rgba(IM_COL32(214, 186, 146, 255));
  c[ImGuiCol_NavCursor] = rgba(IM_COL32(214, 150, 30, 255));
  c[ImGuiCol_TableHeaderBg] = rgba(IM_COL32(232, 210, 172, 255));
  c[ImGuiCol_TableBorderStrong] = rgba(IM_COL32(190, 156, 116, 255));
  c[ImGuiCol_TableBorderLight] = rgba(IM_COL32(222, 196, 160, 255));
  c[ImGuiCol_TableRowBg] = rgba(kPaper, 0.f);
  c[ImGuiCol_TableRowBgAlt] = rgba(IM_COL32(236, 214, 176, 255), 0.35f);
}

bool launcherRedButton(const char* label, ImVec2 size) {
  ImGui::PushStyleColor(ImGuiCol_Button, rgba(kCurtain));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgba(IM_COL32(226, 62, 64, 255)));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, rgba(IM_COL32(160, 20, 32, 255)));
  ImGui::PushStyleColor(ImGuiCol_Text, rgba(IM_COL32(255, 255, 255, 255)));
  const bool pressed = ImGui::Button(label, size);
  launcherClipCheck(label);
  ImGui::PopStyleColor(4);
  return pressed;
}

void launcherStyleEnd() {
  if (sStyled) {
    ImGui::GetStyle() = sSaved;
    ImGui::GetIO().FontGlobalScale = sSavedFontScale;
    sStyled = false;
  }
}

void launcherPaperCard(ImDrawList* dl, ImVec2 a, ImVec2 b, float scale) {
  launcherPanelPaper(dl, a, b, scale);
}

void launcherOutlinedText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text, ImU32 fill,
                          ImU32 outline, float thickness) {
  dl->AddText(font, size, ImVec2(pos.x + thickness * 1.6f, pos.y + thickness * 2.f), IM_COL32(20, 10, 30, 150), text);
  for (int i = 0; i < 16; i++) {
    const float a = i * 6.283185f / 16.f;
    dl->AddText(font, size, ImVec2(pos.x + std::cos(a) * thickness, pos.y + std::sin(a) * thickness), outline, text);
  }
  dl->AddText(font, size, pos, fill, text);
}

void launcherTitleText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text) {
  const float t = 0.0467f * size;
  const ImVec2 off(pos.x + 1.6f * t, pos.y + 2.f * t);
  for (int i = 0; i < 12; i++) {
    const float a = i * 6.283185f / 12.f;
    const float r = t * (i % 2 == 0 ? 1.4f : 0.8f);
    dl->AddText(font, size, ImVec2(off.x + std::cos(a) * r, off.y + std::sin(a) * r), IM_COL32(20, 10, 30, 34), text);
  }
  for (int i = 0; i < 16; i++) {
    const float a = i * 6.283185f / 16.f;
    dl->AddText(font, size, ImVec2(pos.x + std::cos(a) * t, pos.y + std::sin(a) * t), kCurtain, text);
  }
  dl->AddText(font, size, pos, kPaper, text);
}

void launcherSparkle(ImDrawList* dl, ImVec2 c, float r, ImU32 color) {
  const float k = r * 0.1875f;
  const ImVec2 pts[8] = {{c.x, c.y - r}, {c.x + k, c.y - k}, {c.x + r, c.y}, {c.x + k, c.y + k},
                         {c.x, c.y + r}, {c.x - k, c.y + k}, {c.x - r, c.y}, {c.x - k, c.y - k}};
  dl->AddConvexPolyFilled(pts, 8, color);
}
