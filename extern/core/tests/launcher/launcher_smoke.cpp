// Standalone launcher smoke test: renders the shared theatre-stage launcher with mock data and saves screenshots.
#include <stdio.h>
#include <stdlib.h>

#include <string>

#include "pcc/launcher/launcher.h"

int main(int argc, char** argv) {
    const std::string outPath = argc > 1 ? argv[1] : "launcher_1280x720.bmp";
    const int width = argc > 2 ? atoi(argv[2]) : 1280;
    const int height = argc > 3 ? atoi(argv[3]) : 720;
    const int tab = argc > 4 ? atoi(argv[4]) : 0;

    pcc::launcher::Host host;
    host.calmMotion = [] { return true; };

    pcc::launcher::Program prog;
    prog.appName = "Paper Cut";
    prog.subtitle = "Encore — for Paper Mario: The Thousand-Year Door";
    prog.version = "0.1.0";
    prog.assetsFolder = "assets";
    prog.dataFolder = "data";
    prog.aboutText = "Shared paper-theatre launcher powered by paper-cut-core.";
    prog.newsText = "First draft of the shared launcher, core streaming/overlay modules, and all 21 feature packages merged.";
    prog.games = {
        {"ttyd_nx_us", "Paper Mario: TTYD (Switch)", "C:/Games/paper-switch-101", "US", "Ready • 1080p • 60 fps", "", true, false},
        {"ttyd_nx_jp", "Paper Mario: TTYD (JP)", "C:/Games/paper-switch-jp", "JP", "Needs shader preparation", "", true, true},
    };
    prog.linkedGames = {
        {"pm64", "Paper Mario (N64)", "", "Optional"},
    };
    prog.settingGroups = {
        {"display", "Display", {
            {"display.aspect", "Aspect ratio", "Match your display.", {"16:9", "16:10", "21:9", "4:3"}, 0, 0, false},
            {"display.vsync", "VSync", "Avoid tearing.", {"Off", "On"}, 1, 1, false},
        }},
        {"helpers", "Helpers", {
            {"battle_speed.menus", "Faster battle menus", "Skip menu pauses.", {"Off", "On"}, 1, 0, false},
        }},
    };
    prog.mods = {
        {"example", "Example Mod", "1.0", "Author", true},
    };
    prog.languages = {
        {"en", "English"},
        {"de", "Deutsch"},
        {"fr", "Français"},
        {"es", "Español"},
        {"ja", "日本語"},
    };
    prog.currentLanguage = "en";
    prog.initialWidth = width;
    prog.initialHeight = height;
    prog.initialTab = tab;
    prog.screenshotPath = outPath;
    prog.screenshotFrames = 12;

    pcc::launcher::Run(host, prog);
    printf("Saved %s (%dx%d tab %d)\n", outPath.c_str(), width, height, tab);
    return 0;
}
