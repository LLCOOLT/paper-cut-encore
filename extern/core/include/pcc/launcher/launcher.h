#pragma once
// Shared Paper Cut theatre-stage launcher interface (paper-cut-core).
// Both Paper Cut (GameCube) and Paper Cut Encore (Switch) implement Host and Program;
// empty lists hide their corresponding section automatically.

#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

namespace pcc {
namespace launcher {

struct SettingItem {
    std::string key;
    std::string name;
    std::string about;
    std::vector<std::string> values;
    int chosen = 0;
    int defaultValue = 0;
    bool isAction = false;
};

struct SettingGroup {
    std::string id;
    std::string name;
    std::vector<SettingItem> settings;
};

struct GameEntry {
    std::string id;
    std::string title;
    std::string path;
    std::string region;     // e.g. "US", "EU", "JP"
    std::string details;
    std::string fault;      // empty when playable
    bool ready = false;
    bool needsPrepare = false;
};

struct LinkedGame {
    std::string id;
    std::string title;
    std::string path;
    std::string status;
    std::string about;
    std::string error;
    bool linked = false;
    bool missing = false;
    bool acceptsFile = false;
    bool acceptsFolder = false;
    std::string fileFilter;
    std::vector<std::string> candidates;
};

struct ModEntry {
    std::string id;
    std::string name;
    std::string version;
    std::string author;
    bool enabled = false;
};

struct LanguageOption {
    std::string code;
    std::string name;
};

struct ProgressState {
    bool active = false;
    float fraction = 0.0f;  // 0..1
    std::string message;
    std::string error;
    bool canCancel = true;
};

struct LaunchRequest {
    enum Action { ACTION_QUIT, ACTION_PLAY, ACTION_CONTINUE, ACTION_TITLE };
    Action action = ACTION_QUIT;
    int gameIndex = -1;
};

/** Platform services supplied by the host program. */
struct Host {
    std::function<std::string(const char* key)> text;
    std::function<bool()> calmMotion;
    std::function<bool()> largeText;
    std::function<int(const char* key, int fallback)> getSetting;
    std::function<bool(const char* key, int value)> setSetting;
    std::function<void(int soundKind)> playSound;
    std::function<std::string(const std::string& filter, bool isFolder)> browsePath;
    std::function<void(const std::string& path)> openFolder;
    std::function<void(const std::string& text)> copyText;
};

/** Game-specific data and callbacks supplied by Paper Cut or Paper Cut Encore. */
struct Program {
    std::string appName = "Paper Cut";
    std::string wordmarkSecondLine;  // Optional second line under "Paper Cut" (e.g. "Encore")
    std::string subtitle = "for Paper Mario: The Thousand-Year Door";
    bool tealCurtains = false;       // true -> Encore's teal velvet curtains/valance
    bool stageConfetti = false;      // true -> Encore's drifting stage confetti
    std::string version;
    std::string dataFolder;
    std::string assetsFolder;  // fonts/ and lang/ root (paper-cut-core/assets or bundled copy)
    std::string aboutText;
    std::string newsText;
    std::string emptyGameText;
    std::string readyGameText;
    std::string needsPrepareText;
    std::string settingsNoteText;

    // Optional visual wordmark hook (nullptr -> default cut-paper wordmark).
    std::function<void(void* drawList, float cx, float top, float width, float scale, float time)> drawWordmark;
    // Optional mascot/cast hook along the stage front edge.
    std::function<void(void* drawList, float width, float height, float scale, float time)> drawCast;

    std::vector<GameEntry> games;
    std::function<void()> refreshGames;
    std::function<bool(const std::string& path)> addGame;
    std::function<bool(int index)> removeGame;
    std::function<bool(int index)> prepareGame;
    std::function<void()> cancelPrepare;
    std::function<ProgressState()> getProgress;

    std::vector<LinkedGame> linkedGames;
    std::string linkedGamesNoteText;
    std::function<bool(const std::string& id, const std::string& path)> linkGame;
    std::function<bool(const std::string& id)> unlinkGame;
    std::vector<LanguageOption> languages;
    std::string currentLanguage;
    std::function<void(const std::string& code)> setLanguage;

    std::vector<SettingGroup> settingGroups;
    std::function<bool(const std::string& key, int value)> chooseSetting;
    std::function<void(const std::string& groupId)> resetGroup;
    std::function<void()> resetAllSettings;

    std::vector<ModEntry> mods;
    std::function<void(const std::string& id, bool enabled)> toggleMod;

    // Optional onboarding flag & callback.
    bool showOnboarding = false;
    std::function<void()> finishOnboarding;

    // Optional Footlights home-page controls matching Paper Cut 0.7.1.
    std::string discWingTitle;        // Left wing heading override (default "Your discs")
    std::string presetSummary;        // Setup summary shown on the right of the Language row
    bool skipNextTime = false;
    std::function<void(bool)> setSkipNextTime;

    // Headless screenshot mode for layout verification (empty -> interactive window).
    int initialWidth = 1280;
    int initialHeight = 720;
    std::string screenshotPath;
    int screenshotFrames = 20;
    int initialTab = 0;
};

/** Runs the shared theatre-stage launcher window. Closes SDL cleanly before returning. */
LaunchRequest Run(const Host& host, Program& program);

}  // namespace launcher
}  // namespace pcc
