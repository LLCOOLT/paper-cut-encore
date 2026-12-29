#pragma once
// Internal glue connecting Paper Cut 0.7.0's launcher_stage/brand/look/style files
// to paper-cut-core's standalone SDL3 + Dear ImGui launcher host.

#include <functional>
#include <string>

struct SDL_Renderer;
struct SDL_Window;

void pccLauncherSetContext(SDL_Window* window, SDL_Renderer* renderer, const std::string& assetsDir,
                           const std::string& subtitle);
SDL_Window* pccLauncherWindow();
SDL_Renderer* pccLauncherRenderer();
const std::string& pccLauncherAssetsDir();
const std::string& pccLauncherSubtitle();
void pccLauncherSetTheme(const std::string& secondLine, bool tealCurtains, bool stageConfetti);
const std::string& pccLauncherWordmarkSecondLine();
bool pccLauncherTealCurtains();
bool pccLauncherStageConfetti();
void pccLauncherSetCalmOverride(bool hasOverride, bool calm);
bool pccLauncherHasCalmOverride();
bool pccLauncherCalmOverride();
void pccLauncherSetLargeText(bool largeText);
bool pccLauncherLargeText();
void pccLauncherSetSoundCallback(std::function<void(int)> cb);
void pccLauncherPlaySoundCallback(int kind);
void pccLauncherShutdownTextures();
void pccLauncherResetFonts();
