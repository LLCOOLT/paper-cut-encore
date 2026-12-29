// Paper Cut's quiz (port/party.h) in this game: Thwomp's Quiz Show. The show is Paper Cut's own code, its rounds, points, lines
// and what stands where (extern/paper_cut, src/aurora/quiz_show_screen_aurora.c). Here it gets its turn in each frame, everybody's
// controller, the mouse and the fingers, this game's sounds and music, and what it draws with; show_data.cpp has what it asks about.
//
// It is a mode of features/framework: Mario stands still where he is, and the player's file is as it was afterwards.
#include <dolphin/pad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "framework/kit.h"
#include "gfx/camera.h"
#include "framework/mode.h"
#include "paper_cut/online_seats.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "mode_kit/party_pads.h"
#include "paper_cut/kit_window.h"
#include "paper_cut/runs_start.h"
#include "paper_cut/settings_tab.h"
#include "pce/touch.h"
#include "port/party.h"
#include "port/quiz_show_game.h"
#include "port/results.h"
#include "port/statesync.h"
#include "port/text_scale.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "port/ui_kit_draw.h"
#include "snd/manager.h"
#include "snd/snd.h"
#include "tool_kit/pad.h"
#include "ui/hud/items.h"
#include "ui/hud/hud.h"
#include "ui/manager.h"
#include "wld/cam/manager.h"
#include "wld/fld/player/player.h"

extern "C" {
int portSettingsIsOpen(void);
}

namespace pce {
namespace {

using namespace modes;

const int TICKS = 2;  // the show counts sixty frames a second, this game has thirty

bool s_IsOn = false;       // the mode runs the show
bool s_IsDrawn = false;    // the show has something to draw in this frame
bool s_WasUp = false;      // the show has come up
bool s_HasLeft = false;    // a guest in a room has left the host's show, which goes on without him
int s_LetGoFrames = 0;     // what closed the show isn't pressed in the game, too

PartyPads s_Pads;

// The pointer in this frame, in the kit's units.
PartyPointer s_Pointer;

/** The show has the controls: not its results page, which reads them itself, and not under the settings page. */
bool HasControls() { return s_IsOn && portQuizShowActive() != 0 && portResultsUp() == 0 && portSettingsIsOpen() == 0; }

/** The game's own controller is empty while the show is up. */
tools::PadFilter s_Filter(tools::PAD_ORDER_REPLAY, [](tools::Pad* pad) {
    if (s_IsOn && portQuizShowActive() != 0) {
        *pad = tools::Pad();
        s_LetGoFrames = 1;
    } else if (s_LetGoFrames > 0) {
        s_LetGoFrames = pad->hold != 0 && s_LetGoFrames < 120 ? s_LetGoFrames + 1 : 0;
        *pad = tools::Pad();
    }
});

bool Step() {
    static bool s_WasTaken = false;
    s_IsDrawn = false;
    if (s_IsOn && !features::IsModeOn()) {
        s_IsOn = false;  // the mode was left from outside: the show ends in this frame
        input::SetOverlayMenuOpen(false);
        SetScriptValue("quiz.host", "");
    } else if (!s_IsOn) {
        s_WasTaken = false;
        // A guest in a room: the host's show is followed all the time, and comes up here as soon as Mario is free.
        if (portStateSyncPartyRole() == 2 || portQuizShowActive() != 0) {
            portQuizShowFrame();
            s_HasLeft = s_HasLeft && portQuizShowActive() != 0;
            if (portStateSyncPartyRole() == 2 && portQuizShowActive() != 0 && !s_HasLeft && (features::IsFieldFree() || online::IsRiding()) && !features::IsModeOn()) {
                features::RequestMode("quiz_party");
            }
        }
        return false;
    }
    if (ui::g_Manager != nullptr && ui::g_Manager->m_Caption != nullptr) {
        ui::g_Manager->m_Caption->m_Holding = false;  // (the place's name goes, too, also one that has just come up)
        ui::g_Manager->m_Caption->close();
    }
    const bool isTaken = HasControls();
    s_Pads.read(isTaken && s_WasTaken);
    if (s_WasTaken && !isTaken && portSettingsIsOpen() == 0) {
        input::SetOverlayMenuOpen(false);
    }
    s_WasTaken = isTaken;
    s_Pointer.kind = 0;
    if (isTaken) {
        s_Pointer.read();
        input::SetOverlayMenuOpen(true);  // (the mouse and the fingers beside the controls are the show's)
    }
    for (int i = 0; i < TICKS; i++) {
        portQuizShowFrame();
        s_Pads.clear();
        s_Pointer.kind = s_Pointer.kind == 1 ? 0 : s_Pointer.kind;
    }
    fflush(stdout);  // (the show writes its questions and results into the log)
    return s_IsDrawn && portSettingsIsOpen() == 0;
}

paper_cut::KitWindow s_Window(Step, portQuizShowDraw);

/** The Thwomp himself beside Mario, as he stands in Shhwonk Fortress: quiz_party.as puts him there and lets him stomp. */
int s_Stomps = 0;
const f32 HOST_X = 7.0f, HOST_Z = 3.0f;  // beside Mario
const f32 HOST_WAY = 0.6f;               // of the way from the camera to there

/**
 * Beside Mario there may be a wall or a post. So the Thwomp stands nearer to the camera on the line to that place and is as
 * much smaller: the picture is the same, and what hides him has to be nearer still.
 */
void PlaceHost() {
    const wld::fld::player::Player* const player = features::GetPlayer();
    const ::gfx::Camera* const camera = wld::cam::GetCamera();
    if (player == nullptr) {
        return;
    }
    const math::Vec3 beside(player->m_Position.get_x() + HOST_X, player->m_Position.get_y(), player->m_Position.get_z() + HOST_Z);
    const bool isSeen = camera != nullptr && camera->m_View != nullptr;
    const f32 way = isSeen ? HOST_WAY : 1.0f;
    const math::Vec3 eye = isSeen ? math::Vec3(camera->m_View->m_Eye.GetX(), camera->m_View->m_Eye.GetY(), camera->m_View->m_Eye.GetZ()) : beside;
    const math::Vec3 place = eye + (beside - eye) * way;
    SetScriptValue("quiz.x", std::to_string(place.get_x()));
    SetScriptValue("quiz.y", std::to_string(place.get_y()));
    SetScriptValue("quiz.z", std::to_string(place.get_z()));
    SetScriptValue("quiz.scale", std::to_string(way));
}

void CallHost(bool isWanted) {
    SetScriptValue("quiz.host", isWanted ? "on" : "");
    if (isWanted) {
        PlaceHost();
    }
    if (isWanted && !RunScript("quiz_party/quiz_party.as", "quiz_party::host")) {
        SetScriptValue("quiz.host", "");
    }
}

/** The questions of the day depend only on the date, as long as both players have the same version. */
void Start() {
    const bool isToday = GetScriptValue("mode.today") == "quiz_party";
    SetScriptValue("mode.today", "");
    const char* why = nullptr;
    s_IsOn = true;
    s_WasUp = false;
    s_Pads.start();
    s_HasLeft = false;
    if (portStateSyncPartyRole() == 2) {
        // (nothing to start: the host's is shown)
    } else if ((isToday ? portQuizShowStartDay(("quiz " + GetDate()).c_str(), &why) : portQuizShowStart(&why)) == 0) {
        s_IsOn = false;
        Say(portTr(why));
        return;
    }
    WaitFor([] {
        const bool isUp = portQuizShowActive() != 0;
        s_WasUp = s_WasUp || isUp;
        return (s_WasUp && !isUp) || s_HasLeft || !s_IsOn || (portStateSyncPartyRole() == 2 && !isUp);
    }, [] {
        s_IsOn = false;
        CallHost(false);
    }, false);
    CallHost(true);
}
Mode s_Mode("quiz_party", Start);

}  // namespace
}  // namespace pce

using namespace pce;

extern "C" {

// ---------------------------------------------------------------------------------------------------------------------
// The quiz as Paper Cut's pages know it
// ---------------------------------------------------------------------------------------------------------------------

int portQuizActive(void) { return portQuizShowActive(); }
int portQuizLastWinner(int* score) { return portQuizShowLastWinner(score); }
int portQuizStart(const char** why) {
    *why = portQuizActive() != 0 ? "A party game is already up." : runs::GetStartRefusal("quiz_party");
    if (*why != nullptr) {
        return 0;
    }
    runs::AskStart("quiz_party");
    return 1;
}

// ---------------------------------------------------------------------------------------------------------------------
// The show's turn, the field, the controllers (port/quiz_show_game.h, port/party.h)
// ---------------------------------------------------------------------------------------------------------------------

void portQuizGameQueue(void) { s_IsDrawn = true; }
int portQuizGamePlayed(void) { return s_IsOn && features::IsInGame() ? 1 : 0; }
int portQuizGameInBattle(void) { return hud::IsInBattle() ? 1 : 0; }
int portQuizGameReady(void) { return s_IsOn ? 1 : 0; }
/** The mode has stopped Mario. The status bar, which comes when he stands still, stays away. */
void portQuizGameHold(int isHeld) {
    using namespace ui::hud;
    s_HasLeft = isHeld == 0 && portStateSyncPartyRole() == 2 && portQuizShowActive() != 0;
    u16& flags = g_StatusWork.flags;
    const u16 SLIDES = STATUS_OPENING | STATUS_OPEN_PENDING | STATUS_CLOSING | STATUS_CLOSE_PENDING;
    if (isHeld != 0) {
        flags = static_cast<u16>((flags & ~(STATUS_OPENING | STATUS_OPEN_PENDING | STATUS_OPENED | STATUS_FORCE_OPEN)) | STATUS_CLOSED | STATUS_FORCE_CLOSE);
    } else if ((flags & STATUS_CLOSED) != 0) {
        flags = static_cast<u16>((flags & ~(SLIDES | STATUS_CLOSED)) | STATUS_CLOSING | STATUS_CLOSE_PENDING);
    }
}

// Paper Cut's own random numbers (port/party_rand.h), the same on every device.
unsigned long long portPartyHash(const char* text) { return portPartyRandHash(text); }
unsigned portPartyNext(PortPartyRand* r) { return portPartyRandNext(r); }
int portPartyBelow(PortPartyRand* r, int n) { return portPartyRandBelow(r, n); }

unsigned short portPartyPressed(int pad) { return s_Pads.getPressed(pad); }
unsigned portPartyConnected(void) {
    unsigned connected = 1;
    for (int player = 1; player < PartyPads::PLAYERS; player++) {
        connected |= s_Pads.isConnected(player) ? 1u << player : 0;
    }
    return connected;
}

int portQuizGamePoint(float* x, float* y) {
    *x = s_Pointer.x;
    *y = s_Pointer.y;
    return s_Pointer.kind;
}
void portQuizGameKeyZone(float, float, float, float) {}  // the touch controls step aside while the show has the fingers
void portQuizGameMenuPads(void) {}                       // A and B are what they are here

// ---------------------------------------------------------------------------------------------------------------------
// Sounds and music: those of the Thwomp's own quiz in Shhwonk Fortress
// ---------------------------------------------------------------------------------------------------------------------

void portQuizGameSound(int sound) {
    static const char* const SOUNDS[] = {"SE_EVT_hei_Quiz_Question", "SE_EVT_hei_Quiz_LightOn", "SE_EVT_hei_Quiz_Correct1", "SE_EVT_hei_Quiz_Correct_Finish",
                                         "SE_EVT_hei_Quiz_Incorrect1"};
    if (snd::Manager::s_Instance != nullptr) {
        snd::se::Play("", SOUNDS[sound], snd::Fade(0.0f), 0.0f, 1.0f);
    }
}

void portQuizGameMusic(int want, int was) {
    if (snd::Manager::s_Instance == nullptr) {
        return;
    }
    const float FADE = 500.0f;
    if (want == PORT_QUIZ_MUSIC_NONE) {
        snd::bgm::Stop(FADE);
        snd::bgm::ResumePause(FADE);
        return;
    }
    if (was == PORT_QUIZ_MUSIC_NONE) {
        snd::bgm::Pause(FADE);  // (what is played now comes over the room's own, which waits)
    }
    snd::bgm::Play(want == PORT_QUIZ_MUSIC_SHOW ? "BGM_EVT_Quiz_Intro" : want == PORT_QUIZ_MUSIC_QUESTION ? "BGM_EVT_Quiz" : portQuizGameTune(want - PORT_QUIZ_MUSIC_TUNE)->music,
                   0.0f, 0.0f, 1.0f, 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------------------------------------------------

static float GetGrown(float scale) { return portUiGameScale(scale, scale * 1.2f); }  // (Large text)

int portPartyWindowOpen(PortUiOpen* o, float x, float y, float w, float h) { return portUiDialog(o, x, y, w, h, 0); }
int portPartyText(float x, float y, float scale, unsigned rgba, float width, const char* text) {
    return portUiText(x, y, GetGrown(scale), rgba, PORT_UI_LEFT, width, text);
}
int portPartyTextLines(float scale, float width, const char* text) { return portUiTextLines(GetGrown(scale), width, text); }
int portPartyTextAbove(float x, float y, float scale, unsigned rgba, float width, const char* text) {
    return portPartyText(x, y + static_cast<float>(std::max(portPartyTextLines(scale, width, text) - 1, 0)) * 24.0f * GetGrown(scale), scale, rgba, width, text);
}
float portPartyTextWidth(const char* text, float scale) { return portUiTextWidth(text, GetGrown(scale)); }

void portQuizGameIcon(int icon, float x, float y, float scale, int black, float alpha) {
    const unsigned char opacity = static_cast<unsigned char>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
    if (icon > 0 && black != 0) {
        paper_cut::DrawIconShape(x, y, icon, scale, opacity);
    } else if (icon > 0) {
        portKitIcon(x, y, icon, scale, opacity);
    }
}
void portQuizGameHost(int stomp) {
    if (stomp != 0) {
        modes::SetScriptValue("quiz.stomp", std::to_string(++s_Stomps));
    }
}
float portQuizGameHostRoom(void) { return modes::GetScriptValue("quiz.host").empty() ? 0.0f : 190.0f; }

const char* portQuizGameNote(void) { return "\xe2\x99\xaa"; }

// ---------------------------------------------------------------------------------------------------------------------
// What is kept, in the modes' own file
// ---------------------------------------------------------------------------------------------------------------------

int portQuizGameTrialBest(int rights) {
    if (rights > modes::GetSavedNumber("quiz.best")) {
        modes::SaveNumber("quiz.best", rights);
    }
    return modes::GetSavedNumber("quiz.best");
}

void portQuizGameDayDone(int rights) {
    const std::string day = std::to_string(modes::GetDay()) + ":", kept = modes::GetSaved("quiz.day_result");
    if (kept.compare(0, day.size(), day) != 0) {
        modes::Save("quiz.day_result", day + std::to_string(rights));  // the first try counts
    }
}

}  // extern "C"
