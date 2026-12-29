// Skip any scene, Pause during scenes and B held for the texts (port/scene_skip.h), with Paper Cut's rules and times on this
// game's scenes. A scene that has a skip of the game's own is left by it, which leaves everything as the scene would have;
// the others run to their end at many times the speed, unseen under a black shade and silent, so whatever they give or change
// still happens.
#include "field_scenes.h"

#include <stdio.h>
#include <stdlib.h>

#include <string.h>

#include <algorithm>
#include <chrono>
#include <thread>

#include "encore/camera.h"
#include "fast_forward/fast_forward.h"
#include "framework/kit.h"
#include "hid/manager.h"
#include "hud/keys.h"
#include "mov/manager.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "online/online.h"
#include "pce/audio.h"
#include "pce/window.h"
#include "port/scene_skip.h"
#include "port/tips.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/select_window.h"
#include "ui/hud/selector.h"
#include "ui/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"

extern "C" int portReplayActive(void);

namespace {

using namespace pce;

// This game has 30 frames to the second and Paper Cut 60, so its counts are half of Paper Cut's.
const int HOLD_FRAMES = 22;   // + held this long fills the ring
const int AUTO_FRAMES = 5;    // a scene goes on this long before it skips by itself
const int HINT_AFTER = 20;    // in the first scene that can be skipped, its hint comes after this long
const int HINT_FRAMES = 150;  // and stays this long
const int TEXT_FRAMES = 6;    // B held this long in a conversation takes the texts on
const int RACE_SPEED = 64;    // one picture in so many is made meanwhile
const int LISTEN_FRAMES = 15;  // a script that waits for a button asks in every frame
const int OVER_FRAMES = 2;     // Mario can walk for so long: the scene is over
const int GRACE_FRAMES = 15;   // on a new map that may come and go while it starts
const int MOST_FRAMES = 30 * 60 * 5;  // the longest skip
const int SKIP_STEP = 4;       // a skipped scene's frame stands for so many
const int LONG_STEP_FRAMES = 30 * 60;
const int KEEP_FRAMES = 60;
const float SHADE_IN = 1.0f / 4.0f, SHADE_OUT = 1.0f / 8.0f;  // the shade's steps in a frame: black before the fast part

enum { SKIP_OFF, SKIP_HOLD, SKIP_AUTOMATIC };

int s_Hold = 0, s_Scene = 0, s_Hint = 0, s_TextHold = 0;
bool s_IsSkipping = false;
bool s_IsStopped = false;  // by B: the rest of the scene plays
bool s_IsRacingText = false;
bool s_WasMuted = false;
int s_Listening = 0, s_Over = 0, s_Grace = 0, s_Skipped = 0;
float s_Shade = 0.0f;
bool s_IsPaused = false;
int s_PausedPictures = 0;

int Get(const char* key, int standard, int max) { return *portSettingsDeclare(key, standard, 0, max); }

/** Between two maps, or a map is just starting. */
bool IsChangingMap() {
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    return features::IsInGame() && !field->isBattle() &&
           (features::GetPlayer() == nullptr || field->m_MaplinkManager->m_Step != wld::fld::maplink::Manager::STEP_FIELD);
}

/**
 * A scene: an event has Mario, with the black bars or without, and nothing waits for the player's say: no menu, no list or
 * button that a script asks for, no lesson, none of the parlor's games.
 */
bool IsInScene() {
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    const wld::fld::player::Player* const player = features::GetPlayer();
    if (player == nullptr || field->isBattle() || field->m_StateManager == nullptr || field->m_StateManager->m_Current == nullptr ||
        field->m_StateManager->m_Current->m_Id != wld::fld::STATE_FIELD_MAIN) {
        return false;
    }
    if (player->m_LectureMode || s_Listening > 0 || features::IsPageOpen() || ui::hud::g_WinWork.openStep != ui::hud::WIN_OPEN_STEP_CLOSED ||
        strncmp(pouch::g_PouchData->mapName.c_str(), "yuu_", 4) == 0) {
        return false;
    }
    return field->m_CinemaIsOut || (player->m_Flags->event & wld::fld::player::EVENT_EVENT) != 0;
}

bool HasMessage(bool isChoice) {
    if (msg::g_Manager == nullptr) {
        return false;
    }
    for (const auto& message : msg::g_Manager->m_Messages) {
        if (!isChoice || message.m_State == msg::Message::STATE_SELECT_WAIT || message.m_State == msg::Message::STATE_SELECT) {
            return true;
        }
    }
    return false;
}

/** A list or window waits for the player: a text's own list, the items or partners to pick from, the Glitz Pit's fighters. */
bool HasList() {
    if (ui::g_Manager == nullptr) {
        return false;
    }
    const ui::hud::SelectWindow* const items = ui::g_Manager->m_SelectWindow;
    if ((items != nullptr && items->m_Work != nullptr && items->m_Work->step == ui::hud::SELECT_STEP_SELECT) ||
        (ui::g_Manager->m_UseItem != nullptr && ui::g_Manager->m_UseItem->m_Busy == ui::hud::USE_ITEM_CHOOSE)) {
        return true;
    }
    for (ui::hud::Item& item : ui::g_Manager->m_Items) {
        if (item.m_Destroy) {
            continue;
        }
        if (const auto* const list = dynamic_cast<const ui::hud::Selector*>(&item); list != nullptr && list->m_State == ui::hud::Selector::STATE_CHOOSE) {
            return true;
        }
        if (const auto* const fighters = dynamic_cast<const ui::hud::TouRanking*>(&item); fighters != nullptr && !fighters->m_Finished) {
            return true;
        }
    }
    return false;
}

/** The player has to choose something. */
bool IsChoosing() { return (ui::g_Manager != nullptr && ui::g_Manager->m_Keyboard != nullptr) || HasMessage(true) || HasList(); }

/** The game itself offers to skip the scene with the + Button. */
bool IsSkipOffered() {
    return ui::g_Manager != nullptr && ui::g_Manager->m_Skip != nullptr && ui::g_Manager->m_Skip->m_Layer.isShown();
}

bool IsAllowed() { return !online::IsTogether() && !portReplayActive(); }

/** Once for each player, until "Show tips again": how a scene is skipped. */
void UpdateHint() {
    if (s_Hint > 0) {
        s_Hint = s_Hint >= HINT_FRAMES || s_Hold > 0 || s_IsSkipping ? 0 : s_Hint + 1;
    } else if (s_Scene == HINT_AFTER && !s_IsSkipping && portTipSeen(PORT_TIP_SCENE_SKIP) == 0 && portTipOffer(PORT_TIP_SCENE_SKIP) != 0) {
        s_Hint = 1;
    }
}

std::chrono::steady_clock::time_point s_SkipBegan;
int s_KeepFrames = 0;  // so long after the fast part, closed models stay in memory

void SetSkipping(bool isSkipping) {
    if (s_IsSkipping == isSkipping) {
        return;
    }
    const int frames = s_Skipped;
    s_IsSkipping = isSkipping;
    s_Over = s_Grace = s_Skipped = 0;
    pce_TimeProcesses(isSkipping, frames);
    if (isSkipping) {
        s_WasMuted = audio::IsMuted();
        audio::SetMuted(true);
    } else {
        audio::SetMuted(s_WasMuted);
    }
    if (isSkipping) {
        s_SkipBegan = std::chrono::steady_clock::now();
        fprintf(stderr, "[scene skip] begins in %s\n", pouch::g_PouchData->mapName.c_str());
    } else {
        const float seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - s_SkipBegan).count();
        fprintf(stderr, "[scene skip] ends in %s: %d frames in %.1f s\n", pouch::g_PouchData->mapName.c_str(), frames, seconds);
    }
}

/** For a skip that is under way: whether its scene goes on, over a map's end too. */
bool GoesOn(bool isInScene) {
    if (IsChangingMap() && IsAllowed()) {
        s_Grace = GRACE_FRAMES;
        return true;
    }
    if (isInScene) {
        s_Over = 0;
        return true;
    }
    if (!features::IsInGame() || !IsAllowed() || wld::fld::g_Manager->isBattle() || s_Listening > 0) {
        return false;
    }
    if (s_Grace > 0) {
        s_Grace--;
        return true;
    }
    return ++s_Over < OVER_FRAMES;
}

/** A film has a clock of its own, which no speed changes: it ends here, as when its script stops it. */
void StopFilm() {
    if (mov::g_Manager == nullptr) {
        return;
    }
    const auto& movies = mov::g_Manager->m_Movies;
    if (std::none_of(movies.begin(), movies.end(), [](const auto& movie) { return movie->isPlaying() && !movie->m_Param.m_Background; })) {
        return;
    }
    fprintf(stderr, "[scene skip] the film is stopped\n");
    for (const auto& movie : movies) {
        movie->stop();
    }
    mov::g_Manager->m_Movies.clear();
}

void UpdateSkip(bool isInScene, int choice) {
    if (s_IsSkipping && ++s_Skipped > MOST_FRAMES) {
        s_IsStopped = true;  // (a scene that lasts longer than this isn't skipped again and again)
        SetSkipping(false);
    }
    if (s_IsSkipping ? !GoesOn(isInScene) : !isInScene) {
        s_Hold = s_Scene = s_Hint = 0;
        s_IsStopped = false;
        SetSkipping(false);
        return;
    }
    s_Scene++;
    const hid::Manager& pad = *hid::g_Manager;
    if (s_IsSkipping && ((pad.m_PadTrigger & hid::PAD_B) != 0 || IsChoosing())) {
        // (a choice ends an automatic skip for its time only)
        s_IsStopped = (pad.m_PadTrigger & hid::PAD_B) != 0;
        SetSkipping(false);
    } else if (choice == SKIP_AUTOMATIC && !s_IsSkipping && !s_IsStopped) {
        SetSkipping(s_Scene > AUTO_FRAMES && !IsChoosing());
    }
    // (+ that was down already as the scene began is no hold)
    if (s_IsSkipping || choice == SKIP_OFF || IsChoosing() || (pad.m_PadHold & hid::PAD_PLUS) == 0) {
        s_Hold = 0;
    } else if (s_Hold > 0 || (pad.m_PadTrigger & hid::PAD_PLUS) != 0) {
        s_Hold++;
        if (s_Hold >= HOLD_FRAMES) {
            s_Hold = 0;
            SetSkipping(true);
        }
    }
    if (choice != SKIP_OFF) {
        UpdateHint();
    }
    if (s_IsSkipping && s_Shade >= 1.0f) {
        features::RequestSpeed(RACE_SPEED);
        StopFilm();
    }
}

/** No script, sound or clock goes on, and the last picture stays. Only the controller is read, for the + that goes on. */
void HoldGame() {
    audio::SetPaused(true);
    while (s_IsPaused && !pce::gfx::IsWindowClosing()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        keys::NextFrame();
        hid::g_Manager->main();
        if ((hid::g_Manager->m_PadTrigger & hid::PAD_PLUS) != 0) {
            portScenePauseEnd("+");
        }
    }
    // (let go too, or its release would be the next pause)
    while ((hid::g_Manager->m_PadHold & hid::PAD_PLUS) != 0 && !pce::gfx::IsWindowClosing()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        keys::NextFrame();
        hid::g_Manager->main();
    }
    hid::g_Manager->m_PadTrigger = 0;
    hid::g_Manager->m_PadRelease = 0;
    audio::SetPaused(false);
}

void UpdatePause(bool isInScene, int choice) {
    static bool s_IsShort = false;  // + went down in this scene, and may still be a short press
    if (s_IsPaused) {
        // (the picture with the card in it comes up first)
        if (++s_PausedPictures > 2) {
            HoldGame();
            s_IsPaused = false;
        }
        return;
    }
    if (!isInScene || s_IsSkipping || IsSkipOffered() || IsChoosing() || Get("scene_pause", 0, 1) == 0) {
        s_IsShort = false;
        return;
    }
    const hid::Manager& pad = *hid::g_Manager;
    s_IsShort = s_IsShort || (pad.m_PadTrigger & hid::PAD_PLUS) != 0;
    // With the skip on its button, only a press that ends before the ring is full pauses.
    const bool isAsked = choice == SKIP_HOLD ? (pad.m_PadRelease & hid::PAD_PLUS) != 0 : (pad.m_PadTrigger & hid::PAD_PLUS) != 0;
    if (s_IsShort && isAsked) {
        s_IsShort = false;
        s_IsPaused = true;
        s_PausedPictures = 0;
        fprintf(stderr, "[scene pause] held\n");
    }
}

void Update() {
    if (hid::g_Manager == nullptr) {
        return;
    }
    const int choice = Get("skip_any_scene", SKIP_HOLD, SKIP_AUTOMATIC);
    const bool isInScene = IsInScene() && IsAllowed();
    UpdatePause(isInScene, choice);
    UpdateSkip(isInScene, choice);
    s_KeepFrames = s_IsSkipping && s_Shade >= 1.0f ? KEEP_FRAMES : std::max(s_KeepFrames - 1, 0);
    s_Listening = std::max(s_Listening - 1, 0);
    s_Shade = s_IsSkipping ? std::min(s_Shade + SHADE_IN, 1.0f) : std::max(s_Shade - SHADE_OUT, 0.0f);
    const bool isHeld = Get("text_hold_skip", 0, 1) != 0 && IsAllowed() && HasMessage(false) && !IsChoosing() &&
                        (hid::g_Manager->m_PadHold & hid::PAD_B) != 0;
    s_TextHold = isHeld ? s_TextHold + 1 : 0;
    s_IsRacingText = s_IsSkipping || s_TextHold > TEXT_FRAMES;
}
features::EachFrame s_Frame(Update);

// The card before a chapter stays until a button is pressed, which no speed does: A comes by itself under the shade.
keys::Filter s_CardEnd([] { return s_IsSkipping && s_Shade >= 1.0f && pouch::g_PouchData != nullptr && pouch::g_PouchData->mapName == "sys_01"; },
                       [](input::PlayerState& pad) {
                           static unsigned s_Count = 0;
                           pad.buttons |= ++s_Count % 20 < 2 ? input::Button_A : 0;
                       });

}  // namespace

/**
 * While a scene is skipped under the black shade, each frame stands for several: what waits, walks, fades or plays counts time,
 * not frames. A skip that lasts long goes on in the usual steps, in case something in it needs them.
 */
f32 pce_GetSkipStep() {
    static const int s_Step = getenv("PCE_SKIP_STEP") != nullptr ? std::clamp(atoi(getenv("PCE_SKIP_STEP")), 1, 16) : SKIP_STEP;
    return s_IsSkipping && s_Shade >= 1.0f && s_Skipped < LONG_STEP_FRAMES ? static_cast<f32>(s_Step) : 1.0f;
}

bool pce_KeepsClosedModels() { return s_KeepFrames > 0 && !IsChangingMap(); }

bool pce_RushesText() { return s_IsSkipping && s_Shade >= 1.0f && getenv("PCE_SLOW_TEXT") == nullptr; }

bool pce::field::IsRacingText() { return s_IsRacingText; }
bool pce::field::IsSkippingScene() { return s_IsSkipping; }
void pce::field::NoteListening() { s_Listening = LISTEN_FRAMES; }

extern "C" {

float portSceneSkipShade(void) { return s_Shade; }

int portSceneSkipRing(float* fill) {
    *fill = 0.0f;
    if (s_Hint > 0) {
        *fill = static_cast<float>(s_Hint * 2);  // in Paper Cut's frames, for its fade
        return 3;
    }
    if (s_IsSkipping) {
        *fill = 1.0f;
        return 2;
    }
    if (s_Hold > 0) {
        *fill = static_cast<float>(s_Hold) / static_cast<float>(HOLD_FRAMES);
        return 1;
    }
    return 0;
}

int portScenePaused(void) { return s_IsPaused ? 1 : 0; }

void portScenePauseEnd(const char* why) {
    if (s_IsPaused) {
        s_IsPaused = false;
        fprintf(stderr, "[scene pause] goes on (%s)\n", why);
    }
}

// The loop that holds the game reads the controller itself.
void portScenePauseHeldFrame(void) {}

}  // extern "C"
