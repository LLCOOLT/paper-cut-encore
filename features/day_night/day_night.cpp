#include "day_night/day_night.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "as/context.h"
#include "fade/fade.h"
#include "gfx/exponential_fog.h"
#include "hud/hud.h"
#include "port/daynight.h"
#include "port/settings.h"
#include "port/tr.h"
#include "ui/manager.h"
#include "framework/package.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "sys/system.h"
#include "wld/fld/manager.h"
#include "wld/fld/state.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace day_night {

namespace {

enum Mode { MODE_OFF, MODE_REAL, MODE_CYCLE };

f32 s_Hour = 12.0f;

std::string s_HeldMap;  // a visit wants its own hour there
f32 s_HeldHour = 0.0f;

bool IsHeld() { return !s_HeldMap.empty() && pouch::g_PouchData != nullptr && s_HeldMap == pouch::g_PouchData->mapName.c_str(); }

int GetMode() {
    static const int* const s_Mode = portSettingsDeclare("daynight", 0, 0, 2);
    return IsHeld() ? static_cast<int>(MODE_REAL) : *s_Mode;
}
bool ShowsTime() {
    static const int* const s_Shows = portSettingsDeclare("daynight_clock", 1, 0, 1);
    return *s_Shows != 0;
}
bool Has24Hours() {
    static const int* const s_Form = portSettingsDeclare("daynight_clock_form", 0, 0, 1);
    return *s_Form == 1;
}

/** What the look has come to; it follows the hour and the room in small steps. */
struct Eased {
    bool hasStarted = false;
    std::string map;
    bool isBattle = false;
    f32 house = 0.0f;  // how far inside a house Mario is: 0 the street's look, 1 the indoor one
    int room = PORT_DAYNIGHT_NONE;
    f32 weight = 0.0f;
    f32 look[PORT_DAYNIGHT_LOOK] = {};
} s_Eased;

std::string s_House;  // the one whose door has blacked out the street, "": none

bool StartsWith(const std::string& text, const char* start) { return text.compare(0, strlen(start), start) == 0; }

bool HasOwnTime(const std::string& map) {
    if (portDayNightHeldMap(map.c_str()) != nullptr) {
        return true;
    }
    if (map == "aaa_00") {
        // The prologue and the epilogue in Mario's house.
        const pouch::GswEvent story;
        return story.CompareBW(as::string("STG0_00"), as::string("STG0_02")) ||
               story.CompareBW(as::string("STG8_END"), as::string("STG9_00"));
    }
    return false;
}

/** A battle's stage is up. The field's own isBattle says so as soon as an enemy is met, with the curtain still closing over the room. */
bool IsOnStage() { return pouch::g_PouchData != nullptr && pouch::g_PouchData->inBattle; }

int GetRoom(const std::string& map) {
    if (IsHeld()) {
        return PORT_DAYNIGHT_OUTDOOR;
    }
    if (!hud::IsInGame() || HasOwnTime(map)) {
        return PORT_DAYNIGHT_NONE;
    }
    if (IsOnStage()) {
        return portDayNightRoomKind(map.c_str());  // a battle has the hour of the room it is fought from
    }
    // A fog that a script has put up is a scene's own light.
    if (::g_Wld != nullptr && ::g_Wld->m_GfxObj != nullptr && ::g_Wld->m_GfxObj->m_EventFog != nullptr &&
        !::g_Wld->m_GfxObj->m_EventFog->isHidden()) {
        return PORT_DAYNIGHT_NONE;
    }
    return portDayNightRoomKind(map.c_str());
}

bool IsMenuOpen() {
    const wld::fld::StateManager* states = hud::IsInGame() ? wld::fld::g_Manager->m_StateManager : nullptr;
    return states != nullptr && states->m_Current != nullptr && states->m_Current->m_Id == wld::fld::STATE_MENU;
}

hud::Updater s_Updater([] {
    if (GetMode() == MODE_OFF) {
        s_Eased.hasStarted = false;
        s_Eased.weight = 0.0f;
        return;
    }
    s_Hour = IsHeld() ? s_HeldHour : portDayNightHourNow(IsMenuOpen());
    f32 wanted[PORT_DAYNIGHT_LOOK];
    portDayNightLookAt(s_Hour, wanted);
    const std::string map = pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName.c_str() : "";
    const int room = GetRoom(map);
    if (!s_Eased.hasStarted) {
        std::copy(std::begin(wanted), std::end(wanted), s_Eased.look);
    } else {
        // About two seconds for a new hour's colours; the time itself goes on far slower than this.
        for (int i = 0; i < PORT_DAYNIGHT_LOOK; i++) {
            s_Eased.look[i] += (wanted[i] - s_Eased.look[i]) * 0.0784f;
        }
    }
    if (room != PORT_DAYNIGHT_NONE) {
        s_Eased.room = room;  // kept while the look goes away
    }
    // (into a battle and out of it as into another room: behind the game's own cover)
    const bool isBattle = hud::IsInGame() && IsOnStage();
    if (map != s_Eased.map) {
        s_House.clear();
    }
    const f32 house = s_House.empty() ? 0.0f : 1.0f;
    if (!s_Eased.hasStarted || map != s_Eased.map || isBattle != s_Eased.isBattle) {
        s_Eased.house = house;
        s_Eased.weight = room != PORT_DAYNIGHT_NONE ? 1.0f : 0.0f;
    } else {
        s_Eased.house = std::clamp(s_Eased.house + (house - s_Eased.house > 0.0f ? 0.12f : -0.12f), 0.0f, 1.0f);
        s_Eased.weight = std::clamp(s_Eased.weight + (room != PORT_DAYNIGHT_NONE ? 0.12f : -0.12f), 0.0f, 1.0f);
    }
    s_Eased.map = map;
    s_Eased.isBattle = isBattle;
    s_Eased.hasStarted = true;
});

std::u16string GetTimeText() {
    const int minutes = static_cast<int>(s_Hour * 60.0f + 0.01f) % (24 * 60);
    const int hour = minutes / 60;
    char text[48];
    if (Has24Hours()) {
        snprintf(text, sizeof(text), "%d:%02d", hour, minutes % 60);
    } else {
        // (the language's own way to write it, from Paper Cut's texts)
        snprintf(text, sizeof(text), portTr(hour < 12 ? "%d:%02d AM" : "%d:%02d PM"), hour % 12 == 0 ? 12 : hour % 12, minutes % 60);
    }
    return features::ToWide(text);
}

/** The time in the corner of the field, with one of the game's icons. */
hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (GetMode() == MODE_OFF || !ShowsTime() || !hud::IsFieldFree() ||
        !s_Eased.hasStarted || HasOwnTime(s_Eased.map)) {
        return;
    }
    if (StartsWith(s_Eased.map, "kpa_") && s_Eased.map >= "kpa_02" && s_Eased.map <= "kpa_05") {
        return;  // Bowser's stages count their own time in this corner
    }
    // Below the place of the coins and points, which come and go at the top.
    // In a shop its points and the items stand there; the clock goes below them.
    const bool isInShop = ::ui::g_Manager != nullptr && ::ui::g_Manager->findBind("Shop_Normal") != nullptr;
    const f32 right = hud::WIDTH - 60.0f, top = isInShop ? 350.0f : 150.0f;
    hud::TextStyle style;
    style.size = 34.0f;
    style.align = hud::ALIGN_RIGHT;
    style.outline = hud::INK;
    const std::u16string text = GetTimeText();
    const hud::Point size = hud::Canvas::Measure(text, style);
    canvas.text(right, top, text, style);
    // As in Paper Cut: the Sun Stone by day, the Moon Stone by night.
    canvas.icon(right - size.x - 38.0f, top + size.y * 0.5f, 54.0f, s_Hour >= 6.0f && s_Hour < 19.0f ? "ITEM_KEY_SUN_STONE" : "ITEM_KEY_MOON_STONE");
});

}  // namespace

Look GetLook() {
    Look look = {};
    if (GetMode() == MODE_OFF || !s_Eased.hasStarted || s_Eased.weight <= 0.001f || portDayNightLookIsDay(s_Eased.look)) {
        return look;
    }
    look.weight = s_Eased.weight;
    // Inside, the hour is softer: the rooms of this game are as dark as those of Paper Cut's remake look.
    const f32 INDOORS = PORT_DAYNIGHT_INDOOR_SHARE_REMAKE;
    f32 now[PORT_DAYNIGHT_LOOK];
    std::copy(std::begin(s_Eased.look), std::end(s_Eased.look), now);
    look.nearShare = 1.0f;
    if (s_Eased.isBattle) {
        portDayNightSofter(now, s_Eased.room == PORT_DAYNIGHT_OUTDOOR ? PORT_DAYNIGHT_BATTLE_SHARE : INDOORS, 0.5f, 0.0f);
    } else if (s_Eased.room == PORT_DAYNIGHT_SHAFTS || s_Eased.room == PORT_DAYNIGHT_INDOOR) {
        portDayNightSofter(now, INDOORS, 0.4f, 0.0f);
    } else if (s_Eased.room == PORT_DAYNIGHT_WINDOWS) {
        look.nearShare = INDOORS;  // (what is seen through the windows takes the whole hour)
    } else if (s_Eased.house > 0.0f) {
        f32 inside[PORT_DAYNIGHT_LOOK];  // (the street stays black: no light of the sky into it)
        std::copy(std::begin(now), std::end(now), inside);
        portDayNightSofter(inside, INDOORS, 0.0f, 0.0f);
        for (int i = 0; i < PORT_DAYNIGHT_LOOK; i++) {
            now[i] += (inside[i] - now[i]) * s_Eased.house;
        }
    }
    look.isForest = !s_Eased.isBattle && s_Eased.room == PORT_DAYNIGHT_WINDOWS && StartsWith(s_Eased.map, "mri_");
    static_assert(sizeof(look.colors) == sizeof(now));
    memcpy(&look.colors, now, sizeof(look.colors));
    if (StartsWith(s_Eased.map, "bom_")) {
        look.colors.stars = 0.0f;  // the snow fields' sky is overcast
    }
    return look;
}

namespace {

/** How far the day has gone in this look, and how far that is dusk's (0 to 1); nothing while it is day. */
bool HasDayGone(f32* fade, f32* dusk) {
    if (GetMode() == MODE_OFF || !s_Eased.hasStarted || s_Eased.weight <= 0.001f || portDayNightLookIsDay(s_Eased.look)) {
        return false;
    }
    Colors colors;
    memcpy(&colors, s_Eased.look, sizeof(colors));
    *fade = s_Eased.weight * std::clamp(colors.skyAmount / 0.86f, 0.0f, 1.0f);
    *dusk = std::clamp(colors.glowAmount / 0.55f, 0.0f, 1.0f);
    return true;
}

}  // namespace

bool GetWindowLight(float* fade, float* dusk) {
    if ((s_Eased.room != PORT_DAYNIGHT_SHAFTS && s_Eased.room != PORT_DAYNIGHT_INDOOR && s_Eased.room != PORT_DAYNIGHT_WINDOWS) ||
        StartsWith(s_Eased.map, "mri_")) {
        return false;  // (the Great Tree's whole far layer takes the sky already)
    }
    return HasDayGone(fade, dusk);
}

void DimBeam(const char* effect, float* color) {
    if (effect == nullptr || strstr(effect, "_ENV_") == nullptr || strstr(effect, "_TV_") != nullptr) {
        return;
    }
    bool isBeam = false;
    for (const char* const word : {"Lightshaft", "Rayshaft", "Sunlight", "SunLight", "Light_Fort"}) {
        isBeam = isBeam || strstr(effect, word) != nullptr;
    }
    f32 fade = 0.0f, dusk = 0.0f;
    if (!isBeam || !HasDayGone(&fade, &dusk)) {
        return;
    }
    // (Paper Cut's daynight_shafts_aurora.c: the moon's light is cool and dim, at dusk it is warmer)
    const f32 cool = fade * (1.0f - dusk), warm = fade * dusk;
    color[0] *= 1.0f - 0.45f * cool - 0.10f * warm;
    color[1] *= 1.0f - 0.25f * cool - 0.30f * warm;
    color[2] *= 1.0f - 0.45f * warm;
    color[3] *= 1.0f - 0.82f * fade;
}

void OnHouse(const char* house, bool isInside) {
    if (isInside) {
        s_House = house;
    } else if (s_House == house) {
        s_House.clear();
    }
}

void HoldHour(const char* map, float hour) {
    s_HeldMap = map;
    s_HeldHour = hour;
}

bool IsInHouse() { return !s_House.empty(); }

void OnScriptFade(s32 channel, const char* fade, s32 milliseconds) {
    if (GetMode() == MODE_OFF) {
        return;
    }
    const as::Context* context = as::Context::current();
    asIScriptFunction* function = context != nullptr && context->m_ScriptContext != nullptr ? context->m_ScriptContext->GetFunction(0) : nullptr;
    if (function == nullptr || function->GetModuleName() == nullptr || function->GetName() == nullptr) {
        return;
    }
    // Mario falls asleep: the long fade of the inns (and of Glitzville's beds, which use the inns' function) and of the
    // train's bunk. The inns' script has a short one too, for a photo, which is no sleep.
    const char* module = function->GetModuleName();
    bool sleeps = channel == ::fade::CH_Field && strcmp(fade, "world_link_out") == 0 && milliseconds >= 1000 &&
                  (strstr(module, "evt_inn") != nullptr || strstr(module, "rsh_02_Bed") != nullptr);
    if (channel == ::fade::CH_Skip) {
        // The player skips the night, before or after that fade.
        for (const char* name : {"kinopio_house_talk_evt_fadeout", "action_bed_SkipFadeout", "evt_normal_yado_SkipFadeout",
                                 "evt_nidome_bed_SkipFadeout"}) {
            sleeps = sleeps || strcmp(function->GetName(), name) == 0;
        }
    }
    // A night that is skipped after its fade is still one: the scene can be skipped for about six seconds from there.
    static u32 s_LastSleep = 0;
    const u32 now = sys::g_Counter;
    if (!sleeps || (s_LastSleep != 0 && now - s_LastSleep < 300)) {
        return;
    }
    s_LastSleep = now;
    portDayNightSlept();
}

}  // namespace day_night
}  // namespace pce

// (the pass over the finished scene is this host's own, and there wherever the game runs)
extern "C" int portDayNightAvailable(void) { return 1; }
extern "C" const char* portDayNightWhyLocked(const int*) { return nullptr; }
