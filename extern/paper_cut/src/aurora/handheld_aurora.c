/* Linux ARM64 handhelds: found, configured and given their preset
 * (port/include/port/handheld.h; docs/HANDHELDS.md). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <aurora/aurora.h>

#include "port/handheld.h"
#include "port/resume.h"
#include "port/settings.h"
#include "port/weak_pc.h"
#include "port/widescreen.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

int portRaspberryPi(void); /* device_kind_aurora.c, with portHandheld */

void portHandheldConfig(void* configPtr) {
    AuroraConfig* config = (AuroraConfig*)configPtr;
    const unsigned long mib = portMachineMiB();
    config->lowMemoryGfx = portWeakPcFind(portHandheld());
    if (portLowEndPc() || portLowMemoryGfx()) {
        printf("[gfx] a low-end %s (%lu MiB, %d threads)%s%s\n",
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
               "phone or tablet",
#else
               "computer",
#endif
               mib, SDL_GetNumLogicalCPUCores(),
               portLowMemoryGfx() ? ", the smaller graphics buffers" : "",
               portLowEndPc() ? ", pipelines built in the background unless no_pop_in is chosen" : "");
        fflush(stdout);
    }
    if (!portHandheld()) {
        return;
    }
    printf("[handheld] a handheld (%lu MiB): OpenGL ES, smaller graphics buffers%s\n", mib,
           config->lowMemoryGfx ? "" : " off");
    /* OpenGL ES: these chips' Vulkan (Panfrost's PanVK, the vendors' blobs) is missing or young;
     * $TTYD_GPU (main_aurora.c, read after this) still chooses */
    config->desiredBackend = BACKEND_OPENGLES;
    config->msaa = 1;
    config->startFullscreen = true;
}

static void setKey(const char* key, int value) {
    char text[16];
    snprintf(text, sizeof(text), "%d", value);
    portSettingsSetKey(key, text);
}

/* The Raspberry Pi preset, at the first start on one (a desktop or a TV, so its window, screen shape and
 * controls are left alone): Vulkan stays (v3dv), the costly effects off. The Pi 5 draws at 2x inside
 * (1280x960: sharp enough on a TV); the Pi 4, about half as fast, at 1x and 30 frames a second (the game
 * still runs at 60). Graphics > any of them can go back up. */
static void piPreset(int pi) {
    static const struct {
        const char* key;
        int value;
    } kPreset[] = {
        {"msaa", 0},      {"supersample", 0},   {"post_filter", 0},   {"texture_upscale", 0},
        {"bloom", 0},     {"hdr", 0},           {"rt_lighting", 0},   {"paper_shadows", 0},
        {"paper_edges", 0}, {"paper_physics", 0}, {"rewind", 0},      {"vsync", 1},
    };
    size_t i;
    for (i = 0; i < sizeof(kPreset) / sizeof(kPreset[0]); i++) {
        setKey(kPreset[i].key, kPreset[i].value);
    }
    portSettingsSetKey("framerate", "60"); /* no in-between frames */
    setKey("resolution", pi >= 5 ? 2 : 1);
    setKey("aniso", pi >= 5 ? 2 : 0);
    if (pi < 5) {
        setKey("battery_saver", 2); /* drawn at 30 frames a second */
    }
    printf("[gfx] a Raspberry Pi %d: its preset (%dx inside, the costly effects off%s)\n", pi, pi >= 5 ? 2 : 1,
           pi < 5 ? ", drawn at 30 frames a second" : "");
    fflush(stdout);
}

void portHandheldPreset(void) {
    static const struct {
        const char* key;
        int value;
    } kPreset[] = {
        {"msaa", 0},          {"supersample", 0},     {"post_filter", 0},  {"aniso", 0},
        {"texture_upscale", 0}, {"bloom", 0},         {"hdr", 0},          {"paper_shadows", 0},
        {"paper_edges", 0},   {"paper_physics", 0},   {"rewind", 0},       {"side_bars", 0},
        {"resolution", 1},    /* 640x480 inside: the screen's own lines */
        {"battery_saver", 2}, /* always: drawn at 30 frames a second (the game still runs at 60) */
        {"vsync", 1},         {"fullscreen", 2},
    };
    /* (one flag for both: a device's one-time preset, the handheld's or the Raspberry Pi's) */
    int* done = portSettingsDeclare("handheld_preset", 0, 0, 1);
    size_t i;
    if (!portHandheld() && portRaspberryPi() != 0 && !*done) {
        piPreset(portRaspberryPi());
        *done = 1;
        portSettingsApply();
        portSettingsSave();
        return;
    }
    if (!portHandheld() || *done) {
        return;
    }
    for (i = 0; i < sizeof(kPreset) / sizeof(kPreset[0]); i++) {
        setKey(kPreset[i].key, kPreset[i].value);
    }
    portSettingsSetKey("framerate", "60"); /* no in-between frames */
    {
        /* the screen's shape: 4:3 (640x480) as the game is; wider ones (3:2 at 720x480, 16:9) at their own
         * aspect, not 16:9's bars */
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
        const float aspect = mode != NULL && mode->h > 0 ? (float)mode->w / (float)mode->h : 4.f / 3.f;
        const int wide = aspect > 1.4f;
        setKey("widescreen", wide);
        setKey("aspect_ratio", wide ? PORT_ASPECT_WINDOW : PORT_ASPECT_4_3);
        printf("[handheld] the Handheld preset: %dx%d, %s\n", mode != NULL ? mode->w : 0, mode != NULL ? mode->h : 0,
               wide ? "the screen's own aspect" : "4:3");
    }
    *done = 1;
    portSettingsApply();
    portSettingsSave();
}

/* Select + Start: held together, a clean quit (PortMaster's exit hotkey, without killing the game) */
static int sBack, sStart;

void portHandheldEvent(const void* sdlEvent) {
    const SDL_Event* event = (const SDL_Event*)sdlEvent;
    if (!portHandheld()) {
        return;
    }
    switch (event->type) {
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        const int down = event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        if (event->gbutton.button == SDL_GAMEPAD_BUTTON_BACK) {
            sBack = down;
        } else if (event->gbutton.button == SDL_GAMEPAD_BUTTON_START) {
            sStart = down;
        } else {
            break;
        }
        if (down && sBack && sStart) {
            SDL_Event quit;
            SDL_zero(quit);
            quit.type = SDL_EVENT_QUIT;
            printf("[handheld] Select + Start: quitting\n");
            portResumeFlush();
            portSettingsSave();
            SDL_PushEvent(&quit); /* Aurora's exit, as closing the window (vi_aurora.c) */
        }
        break;
    }
    case SDL_EVENT_KEY_DOWN:
        /* the power or sleep key (the firmware sleeps or ends us next): where the player is, saved now */
        if (event->key.scancode == SDL_SCANCODE_POWER || event->key.scancode == SDL_SCANCODE_SLEEP) {
            printf("[handheld] the power key: saving\n");
            portResumeFlush();
            portSettingsSave();
        }
        break;
    default:
        break;
    }
}
