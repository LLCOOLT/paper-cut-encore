// The emotes of the players: the game's own bubbles over their characters (Paper Cut's docs/PLAYERS.md).

#include <math.h>
#include <stdio.h>

#include <algorithm>

#include "coop.h"
#include "eft/manager.h"
#include "emote_room.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "player_card.h"
#include "port/achievements.h"
#include "port/tr.h"
#include "wld/chr/chr.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace coop {

void (*g_ToldEmote)(int player, int emote) = nullptr;
bool (*g_GetRemoteHead)(int body, f32 head[3]) = nullptr;

namespace {

const int SHOWN_COUNT = PLAYER_COUNT + REMOTE_BODIES;  // this computer's players, then the bodies of the others

const f32 SHOWN_FRAMES = 75.0f;
const int PAUSE_FRAMES = 40;  // between two of one player
const f32 HALF_WAY = 0.5f;
const f32 ABOVE_HEAD = 0.6f;

const struct {
    const char* name;
    const char* effect;
} EMOTES[EMOTE_COUNT] = {
    {"Surprised", "Eff_CMN_FLD_Fukidashi_Surprised"}, {"Puzzled", "Eff_CMN_FLD_Fukidashi_Question"},
    {"Thinking", nullptr}, {"Dizzy", "Eff_CMN_FLD_Fukidashi_Swoon"},
    {"Grumpy", "Eff_CMN_FLD_Fukidashi_Worries"},      {"Happy", "Eff_CMN_FLD_Fukidashi_Kirakira"},
};

struct Shown {
    eft::Handle effect;
    f32 frames = 0.0f;  // left
    bool isDrawn = false;
    int pause = 0;
};

Shown* GetShown() {
    static Shown* shown = new Shown[SHOWN_COUNT];
    return shown;
}

bool GetHeadOf(int who, f32 head[3]) {
    return who < PLAYER_COUNT ? GetHead(who, head) : g_GetRemoteHead != nullptr && g_GetRemoteHead(who - PLAYER_COUNT, head);
}

void End(Shown* shown) {
    if (shown->effect.isValid()) {
        eft::g_Manager->killEffect(shown->effect.m_Effect);
        shown->effect.m_Effect = nullptr;
    }
    shown->frames = 0.0f;
}

/** At the head. */
void Place(const Shown& shown, const f32 head[3]) {
    eft::Effect* const effect = shown.effect.m_Effect;
    const math::Vec3 place(head[0], head[1], head[2]);
    for (u32 i = 0; i < effect->m_EmitterCount; i++) {
        if (eft::Emitter* emitter = effect->getEmitter(i)) {
            emitter->m_Translate->set(place);
        }
    }
}

hud::Updater s_Updater([] {
    for (int player = 0; player < SHOWN_COUNT; player++) {
        Shown& shown = GetShown()[player];
        shown.pause = shown.pause > 0 ? shown.pause - 1 : 0;
        if (shown.frames <= 0.0f) {
            continue;
        }
        f32 head[3];
        if (!shown.isDrawn && !shown.effect.isValid()) {
            shown.frames = 0.0f;  // (gone with the map)
        } else if (--shown.frames <= 0.0f || hud::IsInBattle() || !GetHeadOf(player, head)) {
            End(&shown);
        } else if (!shown.isDrawn) {
            Place(shown, head);
        }
    }
});

// The game has no bubble with dots: they stand in its window, one after the other.
hud::Painter s_Painter([](hud::Canvas& canvas) {
    for (int player = 0; player < SHOWN_COUNT; player++) {
        const Shown& shown = GetShown()[player];
        f32 head[3];
        hud::Point place;
        if (shown.frames <= 0.0f || !shown.isDrawn || !GetHeadOf(player, head) ||
            !hud::Project(math::Vec3(head[0], head[1] + ABOVE_HEAD, head[2]), &place)) {
            continue;
        }
        const f32 width = 130.0f, height = 84.0f;
        canvas.window(place.x - width * 0.5f, place.y - height, width, height);
        const int dots = std::min(static_cast<int>((SHOWN_FRAMES - shown.frames) / 12.0f) + 1, 3);
        const hud::TextStyle style = {.size = 56.0f, .color = hud::INK, .align = hud::ALIGN_LEFT};
        canvas.text(place.x - 32.0f, place.y - height, std::u16string(static_cast<size_t>(dots), u'.'), style);
    }
});

}  // namespace

std::u16string GetEmoteName(int emote) { return features::ToWide(portTr(EMOTES[emote].name)); }

bool IsEmoting(int player) { return GetShown()[player].frames > 0.0f; }

int GetEmoteAt(f32 x, f32 y) {
    if (x * x + y * y < HALF_WAY * HALF_WAY) {
        return -1;
    }
    const f32 part = 2.0f * static_cast<f32>(M_PI) / EMOTE_COUNT;
    const f32 angle = atan2f(x, y);  // 0 is up, to the right it grows
    return (static_cast<int>(floorf(angle / part + 0.5f)) + EMOTE_COUNT) % EMOTE_COUNT;
}

namespace {
bool Show(int player, int emote) {
    f32 head[3];
    Shown& shown = GetShown()[player];
    if (emote < 0 || emote >= EMOTE_COUNT || shown.pause > 0 || eft::g_Manager == nullptr || hud::IsInBattle() || !GetHeadOf(player, head)) {
        return false;
    }
    End(&shown);
    shown.isDrawn = EMOTES[emote].effect == nullptr;
    if (!shown.isDrawn) {
        shown.effect = eft::g_Manager->entry(EMOTES[emote].effect);
        if (!shown.effect.isValid()) {
            return false;
        }
        shown.effect.m_Effect->m_GroupId = "OffscreenCaptureHide";  // as the game's own bubbles
        Place(shown, head);
    }
    shown.frames = SHOWN_FRAMES;
    shown.pause = PAUSE_FRAMES;
    return true;
}
}  // namespace

bool ShowEmote(int player, int emote) {
    if (!Show(player, emote)) {
        return false;
    }
    portAchievementCounterBit("emotes", emote);
    fprintf(stderr, "[coop] player %d's emote: %s\n", player + 1, EMOTES[emote].name);
    if (g_ToldEmote != nullptr) {
        g_ToldEmote(player, emote);
    }
    return true;
}

bool ShowRemoteEmote(int body, int emote) {
    const bool isShown = body >= 0 && body < REMOTE_BODIES && Show(PLAYER_COUNT + body, emote);
    if (isShown) {
        fprintf(stderr, "[coop] another computer's emote: %s\n", EMOTES[emote].name);
    }
    return isShown;
}

}  // namespace coop
}  // namespace pce
