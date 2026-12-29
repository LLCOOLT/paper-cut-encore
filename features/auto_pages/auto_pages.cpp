// Paper Cut's "Auto-turn pages": presses A for the player once a page has been up long enough to be read, by its rules
// (port/src/common/auto_pages_pc.c). Never online, in versus or in a replay: each player has a setting of their own.
#include <algorithm>

#include "hud/hud.h"
#include "hud/keys.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "paper_cut/field_scenes.h"
#include "paper_cut/comfort_setting.h"
#include "port/replay.h"
#include "port/speech.h"
#include "port/versus.h"
#include "ui/hud/message_window.h"

extern "C" {
int portStateSyncOn(void);
}

namespace {

const s32 BASE_FRAMES = 75;           // a moment to see the page at all, in Paper Cut's 60 frames to the second
const s32 LETTER_FRAMES = 4;          // about 15 letters a second
const s32 WIDE_LETTER_FRAMES = 8;     // a Japanese, Chinese or Korean letter says more
const s32 MAX_FRAMES = 1200;
const s32 UNKNOWN_FRAMES = 60 * LETTER_FRAMES;  // for a window whose letters are not counted here

/** The time to read a text with its commands in it. */
s32 GetReadingFrames(const u16* text, s32 length) {
    s32 frames = 0;
    for (s32 i = 0; i < length && text[i] != 0; i++) {
        if (text[i] == 0x0e) {
            // A command: its group, its number, the bytes of its values, and those.
            i += i + 3 < length ? 3 + text[i + 3] / 2 : 3;
        } else if (text[i] == 0x0f) {
            i += 2;  // the end of a command
        } else if (text[i] > ' ') {
            frames += text[i] >= 0x1100 && text[i] < 0xff00 && (text[i] < 0x2000 || text[i] >= 0x3040) ? WIDE_LETTER_FRAMES
                                                                                                        : LETTER_FRAMES;
        }
    }
    return frames;
}

/** A page that waits for the player. */
struct Page {
    const void* window = nullptr;
    s32 place = 0;  // where in the text it is
    s32 frames = 0;  // to read it
};

Page FindPage() {
    if (ui::hud::g_MessageWindowManager != nullptr) {
        for (const ui::hud::MessageWindow& window : ui::hud::g_MessageWindowManager->m_Windows) {
            if ((window.m_Flags & ui::hud::MessageWindow::FLAG_OPEN) == 0) {
                continue;
            }
            if (window.m_Selector != nullptr) {
                return Page();  // a choice
            }
            if (window.m_Request == ui::hud::MessageWindow::REQUEST_KEY_WAIT && window.m_Owner != nullptr) {
                return {&window, (*window.m_Owner)->m_CommandNo, UNKNOWN_FRAMES};
            }
        }
    }
    Page page;
    if (msg::g_Manager == nullptr) {
        return page;
    }
    for (msg::Message& message : msg::g_Manager->m_Messages) {
        if (message.isSelect() || message.m_Selector != nullptr) {
            return Page();
        }
        if ((message.isKeyWait() || message.m_State == msg::Message::STATE_SCROLL_KEY) && !message.isSmallTalk() &&
            page.window == nullptr) {
            const s32 from = std::max(message.m_PageTop, 0);
            page = {&message, message.m_TextPos, GetReadingFrames(message.m_Text + from, message.m_TextPos - from)};
        }
    }
    return page;
}

const pce::paper_cut::Setting s_IsOn("auto_pages");

const s32 PRESS_FRAMES = 2;
const s32 HEARD_FRAMES = 15;  // a script that waits for a button asks in every frame
Page s_Page;
s32 s_Frames;
s32 s_HeardFrames;  // so long a script's own waiting still counts

pce::keys::Filter s_Filter([] { return s_IsOn.IsOn() && !portStateSyncOn() && !portReplayActive() && !portVersusOn(); }, [](pce::input::PlayerState& pad) {
    // While Mario walks free a text goes away by itself, and A would jump.
    const Page page = pce::hud::IsInGame() && !pce::hud::IsFieldFree() ? FindPage() : Page();
    if (page.window != s_Page.window || page.place != s_Page.place) {
        s_Page = page;
        s_Frames = 0;
    }
    if (s_HeardFrames > 0) {
        s_HeardFrames--;
        s_Frames = 0;  // (its own wait for a button: that press is the player's)
        return;
    }
    if (page.window == nullptr) {
        return;
    }
    const s32 wanted = std::min(BASE_FRAMES + page.frames, MAX_FRAMES) / 2;  // this game has 30 frames to the second
    // A page that is read aloud stays until it was. Pressed again after half a second, in case that window did not take it.
    if (++s_Frames >= wanted && !portSpeechBusy() && (s_Frames - wanted) % 15 < PRESS_FRAMES) {
        pad.buttons |= pce::input::Button_A;
    }
});

}  // namespace

/** A script of the game's asks for A, B, X or Y itself, or has a list open. */
void pce_ScriptReadsButton() {
    s_HeardFrames = HEARD_FRAMES;
    pce::field::NoteListening();
}
