// What the Japanese release of the GameCube version had and the later ones changed.
//
// Three things need nothing here, as this version has them by itself: Zess T. makes Trial Stew from a Thunder Rage and a
// Thunder Bolt, Mario stays at the Shadow Queen's side when he says yes to her, and the sound of Attack FX R is a frog's.
//
// The frogs are a word in the texts, which is changed as the texts come, so no text of the game is kept here. The crowd
// is counted where the harbor sets it up (game/src/script/gor_00.cpp). The flashes follow the shakes of the time bomb's
// room and the white that covers the Palace's last room.
#include <string.h>

#include <map>
#include <string>
#include <utility>

#include "encore/features.h"
#include "fade/fade.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "gfx/camera.h"
#include "math/vector.h"
#include "msg/manager.h"
#include "paper_cut/comfort_setting.h"
#include "pouch/pouch.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace gamecube_versions {
namespace {

using namespace pce::features;

bool IsOn(const char* key) { return pce_GetOption(key) != 0; }

bool IsMap(const char* name) { return IsInGame() && pouch::g_PouchData->mapName == name; }

// --- the frogs ---------------------------------------------------------------------------------------------------------

/** Hooktail as Mario's attack hits her, and as it weakens her; and the message about her. */
const char* const FROG_LABELS[] = {"stg1_gon_21", "stg1_gon_31_04", "kj_omote_0003"};

/** How many characters the tag at `text` takes up, 0 if there is none: its mark, two numbers, a size and that many bytes. */
size_t GetTagLength(const char16_t* text) {
    return text[0] == 0x0e ? 4 + text[3] / 2 : text[0] == 0x0f ? 3 : 0;
}

/** The text with the crickets made into frogs. The tags in it stay as they are. */
std::u16string MakeFrogs(const char16_t* text) {
    static const std::pair<std::u16string, std::u16string> WORDS[] = {
        {u"cricket", u"frog"},  {u"Cricket", u"Frog"},  {u"CRICKET", u"FROG"},
        {u"chirp", u"croak"},   {u"Chirp", u"Croak"},   {u"CHIRP", u"CROAK"},
    };
    std::u16string changed;
    while (*text != 0) {
        size_t length = GetTagLength(text);
        const std::u16string* other = nullptr;
        for (const auto& word : WORDS) {
            if (length == 0 && std::char_traits<char16_t>::compare(text, word.first.c_str(), 1) == 0) {
                size_t same = 0;
                while (same < word.first.size() && text[same] == word.first[same]) {
                    same++;
                }
                if (same == word.first.size()) {
                    length = same;
                    other = &word.second;
                    break;
                }
            }
        }
        if (other != nullptr) {
            changed += *other;
        } else {
            length = length == 0 ? 1 : length;
            changed.append(text, length);
        }
        text += length;
    }
    return changed;
}

std::u16string CopyText(const char16_t* text) {
    size_t length = 0;
    while (text[length] != 0) {
        const size_t tag = GetTagLength(text + length);
        length += tag != 0 ? tag : 1;
    }
    return std::u16string(text, length);
}

void UpdateFrogs() {
    // What the texts were; those of a chapter are only there while Mario is in its places.
    static std::map<std::string, std::u16string> s_Own;
    static bool s_IsOn = false;
    static s32 s_Wait = 0;
    const bool isOn = IsOn("gamecube_versions.frogs");
    if (!IsInGame() || (!isOn && !s_IsOn) || (isOn == s_IsOn && ++s_Wait < 30)) {
        return;
    }
    s_Wait = 0;
    if (!isOn) {
        for (const auto& text : s_Own) {
            SetText(text.first, text.second);
        }
        s_Own.clear();
        s_IsOn = false;
        return;
    }
    s_IsOn = true;
    for (const char* label : FROG_LABELS) {
        const char16_t* text = msg::AsChar16(msg::g_Manager->getText(label));
        if (s_Own.count(label) != 0 || text[0] == 0 || (text[0] == u' ' && text[1] == 0)) {
            continue;
        }
        s_Own[label] = CopyText(text);
        SetText(label, MakeFrogs(text));
    }
}

// --- the flashes -------------------------------------------------------------------------------------------------------

// Not among "all": who turns that on may not know what flashes do to some people.
// Less flashing wins over them.
const paper_cut::Setting s_LessFlashing("less_flashing");
bool HasFlashes() { return pce_GetOption("gamecube_versions.flashes") != 0 && !s_LessFlashing.IsOn(); }

/** What is still to be shown: every `STEP` frames white, or white and black in turn. */
const s32 STEP = 6;
s32 s_Flashes, s_FlashFrame;
bool s_AreDark;

void StartFlashes(s32 count, bool areDark) {
    s_Flashes = count;
    s_FlashFrame = 0;
    s_AreDark = areDark;
}

void UpdateFlashes() {
    if (s_Flashes == 0) {
        return;
    }
    if (!IsInGame() || !HasFlashes()) {
        s_Flashes = 0;
        return;
    }
    if (s_FlashFrame++ % STEP == 0) {
        // A fade that begins covered and uncovers the screen by itself: nothing stays on it whatever happens next.
        fade::g_Manager->run(fade::CH_System, s_AreDark && s_Flashes % 2 == 0 ? "black_in" : "white_in", 100, math::Vec3(0.0f, 0.0f, 0.0f));
        s_Flashes--;
    }
}

/** Whether the scene has begun another shake of the camera since the last frame. */
bool HasShakeBegun() {
    static f32 s_Left = 0.0f;
    const f32 left = g_Wld->m_GfxObj->getCamera3d()->m_Shake->m_Channels[0].m_Count;
    const bool hasBegun = left > s_Left;
    s_Left = left;
    return hasBegun;
}

/**
 * The room of the time bomb shakes in fifteen steps one after the other, all begun by its scene, and at no other time.
 * The GameCube version flashed with the fifth, and the Japanese release twice more with the eighth, the twelfth and the
 * fourteenth. That each step shows as one new shake here is taken from the scene's script, not seen.
 */
void WatchTimeBomb() {
    static s32 s_Count = 0;
    if (!HasFlashes() || !IsMap("mri_14")) {
        s_Count = 0;
        return;
    }
    if (!HasShakeBegun()) {
        return;
    }
    s_Count++;
    if (s_Count == 5) {
        StartFlashes(1, false);
    } else if (s_Count == 8 || s_Count == 12 || s_Count == 14) {
        StartFlashes(2, false);
    }
}

/** In the Palace's last room light and dark took turns as the white came. */
void WatchShadowQueen() {
    static bool s_WasWhite = false;
    if (!HasFlashes() || !IsMap("las_29")) {
        s_WasWhite = false;
        return;
    }
    // A fade that takes over from another keeps the first one's m_Name; what draws it has the right one.
    fade::Fade* fade = fade::g_Manager->getFade(fade::CH_Field);
    fade::FadeSub* shown = fade != nullptr ? fade->getSub() : nullptr;
    // The scene of her coming has the only one that takes a tenth of a second; the others there, as when she is beaten, are slow
    // or at once.
    const bool isWhite = shown != nullptr && strcmp(shown->getFadeName(), "white_out") == 0 && shown->getTime() > 1.0f && shown->getTime() < 10.0f;
    if (isWhite && !s_WasWhite) {
        StartFlashes(8, true);
    }
    s_WasWhite = isWhite;
}

EachFrame s_Frame([] {
    UpdateFrogs();
    WatchTimeBomb();
    WatchShadowQueen();
    UpdateFlashes();
});

}  // namespace
}  // namespace gamecube_versions
}  // namespace pce
