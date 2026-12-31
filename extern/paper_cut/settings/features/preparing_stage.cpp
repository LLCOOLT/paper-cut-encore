// "Preparing graphics" and a link's stage (core/include/port/link_wait.h): the launcher's stage with what is being done,
// how far it has got and a way to stop it, presented frame by frame while the work runs on a thread of its own. What is
// waited for is each game's (the GameCube game's pipelines and room fades: warmup.cpp).
#include "../launcher_look.h"
#include "../launcher_shot.h"
#include "../launcher_style.h"
#include "../settings_ui.h"
#include "../launcher_stage.h"
#include "port/aurora_pc.h"
#include "port/button_markup.h"
#include "port/link_wait.h"
#include "port/menu_buttons.h"
#include "port/preparing_stage.h"
#include "port/quit.h"
#include "port/remake_music.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#include "port/tr.h"

#include <SDL3/SDL.h>
#include <aurora/aurora.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <thread>

extern "C" void portWatchdogFrame(void);      // each game's (port/platform.h, C only)
extern "C" void portInterpReplayForget(void); // each game's: the frame being recorded for the in-between ones is cut

namespace {

// any key, click, tap or button this frame
bool skipPressed() {
  bool skip = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END && !skip; k++) {
    skip = ImGui::IsKeyPressed(static_cast<ImGuiKey>(k), false);
  }
  return skip;
}

} // namespace

// a ring of paper dots, the gold one going round (the bar's colours)
void portPaperRing(ImDrawList* dl, ImVec2 c, float ring, float dot, float shadow, float seconds) {
  const int lit = static_cast<int>(seconds * 10.f) % 8;
  for (int i = 0; i < 8; i++) {
    const float a = 6.2831853f * static_cast<float>(i) / 8.f - 1.5707963f;
    const ImVec2 p(c.x + std::cos(a) * ring, c.y + std::sin(a) * ring);
    const int behind = (lit - i + 8) % 8; // (0: the gold one; the three before it fading)
    dl->AddCircleFilled(ImVec2(p.x + 1.5f * shadow, p.y + 2.f * shadow), dot, IM_COL32(20, 10, 30, 110));
    dl->AddCircleFilled(p, dot, behind == 0 ? kGold : behind < 3 ? IM_COL32(250, 222, 150, 255) : kPaper);
  }
}

// the stage, into the open frame: head; line (a percent or a count, in gold; nullptr none); a paper bar fraction
// full (< 0: none), or a spinner in its place (spin); the note. The stage's foot (below the note) in *bottom.
void portStageDraw(float seconds, const char* head, const char* line, float fraction, bool spin, const char* note,
                   float* bottom) {
  const float scale = launcherUiScale(1.f);
  launcherStyleInit(scale);
  ImVec2 stageMin, stageMax;
  launcherBackdrop(seconds, scale, &stageMin, &stageMax);
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const float fontScale = ImGui::GetIO().FontGlobalScale;
  const float cx = (stageMin.x + stageMax.x) * 0.5f;
  const float cy = (stageMin.y + stageMax.y) * 0.5f;
  const float headSize = gLauncherFonts.title->FontSize * fontScale * 1.25f;
  const float bodySize = gLauncherFonts.heading->FontSize * fontScale * 1.2f;
  const bool bar = fraction >= 0.f;
  const ImVec2 hs = gLauncherFonts.title->CalcTextSizeA(headSize, FLT_MAX, 0.f, head);
  const ImVec2 ls =
      line != nullptr ? gLauncherFonts.heading->CalcTextSizeA(bodySize * 1.4f, FLT_MAX, 0.f, line) : ImVec2(0.f, 0.f);
  const ImVec2 ns = gLauncherFonts.heading->CalcTextSizeA(bodySize * 0.8f, FLT_MAX, 0.f, note);
  const float barH = 14.f * scale;
  const float spinR = 13.f * scale;
  const float block = bar ? barH + 12.f * scale : spin ? spinR * 2.f + 12.f * scale : 0.f;
  float y = cy - (hs.y + ls.y + ns.y + 6.f * scale + (line != nullptr ? 8.f * scale : 0.f) + block +
                  (line == nullptr && block == 0.f ? 6.f * scale : 0.f)) *
                     0.5f;
  launcherOutlinedText(dl, gLauncherFonts.title, headSize, ImVec2(cx - hs.x * 0.5f, y), head, kPaper, kCurtain,
                       4.f * scale);
  y += hs.y + 6.f * scale;
  if (line != nullptr) {
    launcherOutlinedText(dl, gLauncherFonts.heading, bodySize * 1.4f, ImVec2(cx - ls.x * 0.5f, y), line, kGold,
                         IM_COL32(60, 20, 30, 255), 3.f * scale);
    y += ls.y + 8.f * scale;
  }
  if (bar) {
    // a paper progress bar: cream track, gold fill
    const float barW = std::min(stageMax.x - stageMin.x - 40.f * scale, 420.f * scale);
    const ImVec2 b0(cx - barW * 0.5f, y), b1(cx + barW * 0.5f, y + barH);
    dl->AddRectFilled(ImVec2(b0.x + 3.f * scale, b0.y + 4.f * scale), ImVec2(b1.x + 3.f * scale, b1.y + 4.f * scale),
                      IM_COL32(20, 10, 30, 110), barH * 0.5f);
    dl->AddRectFilled(b0, b1, kPaper, barH * 0.5f);
    if (fraction > 0.f) {
      dl->AddRectFilled(ImVec2(b0.x + 2.f * scale, b0.y + 2.f * scale),
                        ImVec2(b0.x + 2.f * scale + (barW - 4.f * scale) * std::min(fraction, 1.f), b1.y - 2.f * scale),
                        kGold, barH * 0.5f);
    }
    y += barH + 12.f * scale;
  } else if (spin) {
    // no count to show
    portPaperRing(dl, ImVec2(cx, y + spinR), spinR, 3.2f * scale, scale, seconds);
    y += spinR * 2.f + 12.f * scale;
  }
  launcherOutlinedText(dl, gLauncherFonts.heading, bodySize * 0.8f, ImVec2(cx - ns.x * 0.5f, y), note, kPaper,
                       IM_COL32(60, 20, 30, 255), 2.f * scale);
  if (bottom != nullptr) {
    *bottom = y + ns.y;
  }
  launcherStyleEnd();
}

namespace {

// --- A link's stage (core/include/port/link_wait.h): the same stage, while a game or a folder is read ---

std::thread::id sFrameThread; // (the thread that begins the frames: the only one the stage is presented from)
bool sLinkPresenting = false;

// the back button (a controller's own, the keyboard's Escape, Android's back) or the mouse's right button
bool linkBackPressed() {
  return portMenuUiPressed(PORT_MENU_BACK) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
         ImGui::IsKeyPressed(ImGuiKey_AppBack, false) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
}

// the link's stage for this frame; true when Cancel was pressed (by its button, a tap, a click, or back)
bool drawLinkStage(float seconds, const PortLinkState& st) {
  char line[96] = "";
  float fraction = -1.f;
  if (st.total > 0) {
    std::snprintf(line, sizeof(line), portTr(st.countFormat != nullptr ? st.countFormat : "%d of %d files"),
                  std::min(st.done, st.total), st.total);
    fraction = static_cast<float>(st.done) / static_cast<float>(st.total);
  } else if (st.done > 0) {
    std::snprintf(line, sizeof(line), portTr("%d files read"), st.done);
  } else if (st.listed > 0) {
    std::snprintf(line, sizeof(line), portTr("%d files found"), st.listed);
  }
  const char* note = st.cancelled      ? portTr("Cancelling...")
                     : st.note != nullptr ? portTr(st.note)
                                         : portTr("Reading your own files, on this device only. A large folder takes a while.");
  float bottom = 0.f;
  portStageDraw(seconds, portTr(st.what), line[0] != '\0' ? line : nullptr, fraction, fraction < 0.f, note, &bottom);
  if (!st.cancellable || st.cancelled) {
    return false;
  }
  if (st.anyPressStops) {
    return skipPressed() || linkBackPressed(); // (its note says so: no button of its own)
  }
  // Cancel: a paper button under the note, focused, so a tap, a click, a controller's confirm or Enter presses it
  const float scale = launcherUiScale(1.f);
  launcherStyleInit(scale);
  ImGui::PushFont(gLauncherFonts.body);
  const char* label = portButtonsUi(portTr("{B} Cancel"));
  const ImVec2 size(ImGui::CalcTextSize(label).x + 48.f * scale, ImGui::GetFrameHeight() + 12.f * scale);
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, bottom + 18.f * scale), ImGuiCond_Always, ImVec2(0.5f, 0.f));
  ImGui::SetNextWindowSize(ImVec2(size.x + 24.f * scale, size.y + 24.f * scale), ImGuiCond_Always);
  ImGui::SetNextWindowFocus();
  bool pressed = false;
  if (ImGui::Begin("##link_cancel", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoSavedSettings)) {
    pressed = launcherButton(label, size, scale);
    ImGui::SetItemDefaultFocus();
  }
  ImGui::End();
  ImGui::PopFont();
  launcherStyleEnd();
  return pressed || linkBackPressed();
}

// portLinkRun's presenter: work on a thread of its own, the stage presented frame by frame until it is done (shown
// only past a quarter of a second). Only between frames on the frame's thread, no window of a page open.
int presentLink(void (*work)(void*), void* user) {
  ImGuiContext* g = ImGui::GetCurrentContext();
  if (sLinkPresenting || g == nullptr || !g->WithinFrameScope || g->CurrentWindowStack.Size > 1 ||
      std::this_thread::get_id() != sFrameThread) {
    return 0;
  }
  sLinkPresenting = true;
  std::atomic<bool> finished{false};
  std::thread worker([&] {
    work(user);
    finished.store(true);
  });
  const Uint64 start = SDL_GetTicks();
  while (!finished.load() && SDL_GetTicks() - start < 250) {
    SDL_Delay(2);
  }
  if (!finished.load()) {
    PortLinkState st{};
    portLinkState(&st);
    std::printf("[link] %s: shown after %llu ms\n", st.what, static_cast<unsigned long long>(SDL_GetTicks() - start));
    std::fflush(stdout);
    portInterpReplayForget(); // (the frame being recorded for the in-between frames is cut by these)
    const bool launcherWas = gPortLauncherShown;
    gPortLauncherShown = true; // a tap reaches Dear ImGui here as on the launcher (settings_ui.cpp)
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    portQuitFramesPause(1);
    int frames = 0;
    while (!finished.load()) {
      portMenuUiFrame(); // every controller, each with its own confirm and back
      portLinkState(&st);
      if (drawLinkStage(static_cast<float>(SDL_GetTicks() - start) / 1000.f, st)) {
        portLinkCancel();
      }
      portAuroraEndFrame();
      launcherShotFrame(static_cast<float>(SDL_GetTicks() - start) / 1000.f); // tests: $TTYD_LAUNCHER_SHOT
      portAuroraBeginFrame(); // exits the program if the window is closed
      portWatchdogFrame();    // a frame drawn ($TTYD_WATCHDOG: the wait is no hang)
      frames++;
    }
    portQuitFramesPause(0);
    gPortLauncherShown = launcherWas;
    if (!launcherWas) {
      portUiReleaseInput(); // the game gets the keyboard and controller
    }
    std::printf("[link] %s: stage shown %d frames\n", st.what, frames);
    std::fflush(stdout);
  }
  worker.join();
  sLinkPresenting = false;
  return 1;
}

[[maybe_unused]] const bool sLinkPresenter = [] {
  portLinkSetPresenter(presentLink);
  return true;
}();

} // namespace

extern "C" void portPreparingStageDraw(float seconds, const char* line, int percent) {
  portStageDraw(seconds, portTr("Preparing graphics"), line, percent >= 0 ? static_cast<float>(percent) / 100.f : -1.f,
              percent < 0, portTr("Only the first time. Press any button to start now."));
}

extern "C" int portPreparingSkipPressed(void) { return skipPressed() ? 1 : 0; }

namespace {
// Android, at the first frame: the games linked before read back behind the link's stage (a folder Android's picker
// gave is listed whole through the content resolver: the remake's romfs took long enough to leave the window black
// on an AYN Thor), so nothing lists one later on the frame's thread
[[maybe_unused]] void primeWork(void*) {
  portRemakeFolderPrime();
  portSpmInit();
  portSsInit();
}
} // namespace

extern "C" void portLinkUiFrame(void) {
  sFrameThread = std::this_thread::get_id();
#ifdef __ANDROID__
  static bool sPrimed = false;
  if (!sPrimed) {
    sPrimed = true;
    portLinkLater("Reading your linked games", primeWork, nullptr, nullptr, 0);
  }
#endif
  portLinkFrame();
}
