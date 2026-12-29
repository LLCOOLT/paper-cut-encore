// Paper Cut's Sound guide (core/settings/features/sound_guide.cpp has its rows, its key and its sounds) in this game: finds what
// is around Mario, lets the nearest of each kind sound in turn, and reads the room aloud when asked. Left and right
// are those of the picture; what is further up in it sounds higher.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "explore_aids/floor.h"
#include "explore_aids/ways.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "gfx/camera.h"
#include "hud/hud.h"
#include "message_pages/message_pages.h"
#include "paper_cut/comfort_setting.h"
#include "port/sound_guide.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "way_on.h"
#include "who_speaks/who_speaks.h"
#include "wld/cam/manager.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

using namespace sound_guide;
using pce::hud::GetText;

namespace {

enum { MODE_OFF, MODE_THINGS, MODE_WAY };
const pce::paper_cut::Setting s_Mode("sound_guide"), s_Volume("sound_guide_volume"), s_Reach("sound_guide_reach"),
    s_Pace("sound_guide_pace");
PortSoundGuidePlay s_Play;
PortSoundGuideSay s_Say;

enum Tone {
    TONE_WAY_OUT = PORT_GUIDE_WAY_OUT,
    TONE_PERSON = PORT_GUIDE_PERSON,
    TONE_ENEMY = PORT_GUIDE_ENEMY,
    TONE_SAVE = PORT_GUIDE_SAVE,
    TONE_HEART = PORT_GUIDE_HEART,
    TONE_ITEM = PORT_GUIDE_ITEM,
    TONE_WAY_ON = PORT_GUIDE_WAY_ON,
};
const f32 REACHES[] = {25.0f, 50.0f, 150.0f};  // Mario is about 4 high
const s32 PACES[] = {38, 60, 120};             // frames from round to round
const f32 HERE = 4.0f;
const f32 OUT_OF_ROOM = 500.0f;

struct Thing {
    Tone tone;
    f32 across, up;  // from Mario: to the right in the picture, and away from the camera
    f32 distance;
    std::u16string name;
    std::string nextMap;  // of a way out
    const char* label;    // of a way out: what it is
};
std::vector<Thing> s_Things;
s32 s_ClosedWays;  // they are counted and never pointed at

void Add(Tone tone, const math::Vec3& place, const std::u16string& name = u"", const std::string& nextMap = "", const char* label = "") {
    const wld::fld::player::Player* mario = explore_aids::GetMario();
    const gfx::Camera* camera = wld::cam::GetCamera();
    if (mario == nullptr || camera == nullptr || camera->m_View == nullptr) {
        return;
    }
    // Which way the camera looks, on the floor.
    f32 aheadX = camera->m_View->m_At.GetX() - camera->m_View->m_Eye.GetX();
    f32 aheadZ = camera->m_View->m_At.GetZ() - camera->m_View->m_Eye.GetZ();
    const f32 length = hypotf(aheadX, aheadZ);
    aheadX = length > 0.001f ? aheadX / length : 0.0f;
    aheadZ = length > 0.001f ? aheadZ / length : -1.0f;
    if (fabsf(place.get_y() - mario->m_Position.get_y()) > OUT_OF_ROOM) {
        return;  // the game keeps what isn't there yet far below or above
    }
    const f32 x = place.get_x() - mario->m_Position.get_x(), z = place.get_z() - mario->m_Position.get_z();
    s_Things.push_back({tone, z * aheadX - x * aheadZ, x * aheadX + z * aheadZ, hypotf(x, z), name, nextMap, label});
}

const char* GetWayLabel(s32 type) {
    using namespace wld::fld::maplink;
    return type == LINK_TYPE_DOOR || type == LINK_TYPE_BERO_DOOR_BG    ? "SOUND_GUIDE_DOOR"
           : type == LINK_TYPE_DOKAN || type == LINK_TYPE_DOKAN_BG ? "SOUND_GUIDE_PIPE"
                                                                    : "SOUND_GUIDE_WAY";
}

void Look() {
    s_Things.clear();
    s_ClosedWays = 0;
    for (const explore_aids::Exit& exit : explore_aids::FindExits(pouch::g_PouchData->mapName)) {
        if (!exit.isOpen) {
            s_ClosedWays++;
            continue;
        }
        Add(TONE_WAY_OUT, exit.place, u"", exit.nextMap, GetWayLabel(exit.type));
    }
    if (wld::fld::npc::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
            const auto& npc = static_cast<const wld::fld::npc::Npc&>(chr);
            if (chr.isVisible()) {
                Add(npc.m_Dispos.enemy ? TONE_ENEMY : TONE_PERSON, chr.m_Position, npc.m_Dispos.enemy ? u"" : who_speaks::GetNpcName(npc));
            }
        }
    }
    if (wld::fld::mobj::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::mobj::g_Manager->m_ChrList) {
            // The blocks' kinds; the ones that heal have their price after the name.
            const char* kind = chr.isVisible() ? chr.getId() : nullptr;
            if (kind != nullptr && strcmp(kind, "セーブブロック") == 0) {
                Add(TONE_SAVE, chr.m_Position);
            } else if (kind != nullptr && strncmp(kind, "回復ブロック", strlen("回復ブロック")) == 0) {
                Add(TONE_HEART, chr.m_Position);
            }
        }
    }
    if (wld::fld::item::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::item::g_Manager->m_ChrList) {
            const wld::fld::item::ItemData* data = static_cast<const wld::fld::item::Item&>(chr).m_Data;
            const std::u16string name = data != nullptr ? pce::hud::GetGameText(data->labelName) : u"";
            if (chr.isVisible() && !name.empty()) {  // (one without a name isn't out yet: a place kept for a reward)
                Add(TONE_ITEM, chr.m_Position, name);
            }
        }
    }
}

const Thing* FindNearest(Tone tone, f32 reach, s32* count = nullptr) {
    const Thing* best = nullptr;
    s32 found = 0;
    for (const Thing& thing : s_Things) {
        if (thing.tone != tone || thing.distance > reach) {
            continue;
        }
        found++;
        if (best == nullptr || thing.distance < best->distance) {
            best = &thing;
        }
    }
    if (count != nullptr) {
        *count = found;
    }
    return best;
}

/** The way out that brings Mario nearest to where the story goes on. */
const Thing* FindWayOn() {
    const Thing* best = nullptr;
    s32 bestRooms = 0;
    if (GetDistance(pouch::g_PouchData->mapName) == 0) {
        return nullptr;
    }
    for (const Thing& thing : s_Things) {
        const s32 rooms = thing.tone == TONE_WAY_OUT ? GetDistance(thing.nextMap) : -1;
        if (rooms >= 0 && (best == nullptr || rooms < bestRooms || (rooms == bestRooms && thing.distance < best->distance))) {
            best = &thing;
            bestRooms = rooms;
        }
    }
    return best;
}

// ---------------------------------------------------------------------------------------------------------------------
// The sounds
// ---------------------------------------------------------------------------------------------------------------------

struct Due {
    s32 frame;
    Tone tone;
    f32 pan, pitch, gain;
};
std::vector<Due> s_Due;
s32 s_Frame;

void Queue(const Thing& thing, Tone tone, s32 frame, f32 reach, f32 leastGain) {
    const f32 gain = std::max(1.0f - 0.75f * std::min(thing.distance / reach, 1.0f), leastGain);
    s_Due.push_back({frame, tone, std::clamp(thing.across / (reach * 0.6f), -1.0f, 1.0f),
                     powf(2.0f, std::clamp(thing.up / reach, -1.0f, 1.0f) * 0.3f),
                     gain * static_cast<f32>(s_Volume.Get()) / 100.0f});
}

void PlayRound() {
    const f32 reach = REACHES[s_Reach.Get()];
    const s32 pace = PACES[s_Pace.Get()];
    if (s_Frame % pace == 0) {
        Look();
        s32 frame = s_Frame;
        for (s32 tone = TONE_WAY_OUT; tone <= TONE_ITEM; tone++) {
            if (const Thing* thing = FindNearest(static_cast<Tone>(tone), reach)) {
                Queue(*thing, thing->tone, frame, reach, 0.0f);
                frame += 5;
            }
        }
    } else if (s_Mode.Get() == MODE_WAY && s_Frame % pace == pace / 2) {
        Look();
        if (const Thing* way = FindWayOn()) {
            // From wherever it is in the room.
            Queue(*way, TONE_WAY_ON, s_Frame, std::max(way->distance, reach), 0.35f);
        }
    }
    for (size_t i = 0; i < s_Due.size();) {
        if (s_Due[i].frame <= s_Frame) {
            s_Play(s_Due[i].tone, s_Due[i].pan, s_Due[i].pitch, s_Due[i].gain);
            s_Due.erase(s_Due.begin() + i);
        } else {
            i++;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The reading
// ---------------------------------------------------------------------------------------------------------------------

std::u16string GetDirection(const Thing& thing) {
    if (thing.distance < HERE) {
        return GetText("SOUND_GUIDE_TO_HERE");
    }
    const s32 eighth = static_cast<s32>(floorf(atan2f(thing.up, thing.across) / 0.7853982f + 0.5f)) & 7;
    return GetText(("SOUND_GUIDE_TO_" + std::to_string(eighth)).c_str());
}

void ReadNearest(std::u16string* text, Tone tone, const char* one, const char* many, const char* nameless) {
    s32 count = 0;
    if (const Thing* thing = FindNearest(tone, 1e9f, &count)) {
        *text += u" " + GetText(count == 1 ? one : many, {thing->name.empty() ? GetText(nameless) : thing->name, GetDirection(*thing),
                                                          pce::hud::ToText(count)});
    }
}

/** Aloud, and what of it is shown: the whole would cover the room. */
void Say(const std::u16string& text, const std::u16string& shown) {
    if (s_Say != nullptr) {
        s_Say(pce::shared::ToUtf8(text).c_str(), pce::shared::ToUtf8(shown).c_str());
    }
}

void ReadRoom() {
    if (explore_aids::GetMario() == nullptr) {
        const std::u16string text = GetText("SOUND_GUIDE_ONLY_FIELD");
        Say(text, text);
        return;
    }
    Look();
    const std::string map = pouch::g_PouchData->mapName.c_str();
    std::u16string place = explore_aids::GetRoomName(map);
    place += place.empty() ? u"" : u". ";  // a few areas have no name
    std::u16string text = place, ways;
    for (const Thing& thing : s_Things) {
        if (thing.tone == TONE_WAY_OUT) {
            ways += (ways.empty() ? u"" : u", ") + GetText(thing.label, {GetDirection(thing)});
        }
    }
    text += (ways.empty() ? GetText("SOUND_GUIDE_NO_WAYS") : GetText("SOUND_GUIDE_WAYS_OUT", {ways}));
    if (s_ClosedWays > 0) {
        char line[200];
        snprintf(line, sizeof(line), portTrGame("%d more closed for now."), static_cast<int>(s_ClosedWays));
        text += u" " + pce::features::ToWide(line);
    }
    ReadNearest(&text, TONE_PERSON, "SOUND_GUIDE_PERSON", "SOUND_GUIDE_PEOPLE", "SOUND_GUIDE_SOMEONE");
    ReadNearest(&text, TONE_ENEMY, "SOUND_GUIDE_ENEMY", "SOUND_GUIDE_ENEMIES", "SOUND_GUIDE_SOMEONE");
    if (const Thing* block = FindNearest(TONE_SAVE, 1e9f)) {
        text += u" " + GetText("SOUND_GUIDE_SAVE", {GetDirection(*block)});
    }
    if (const Thing* block = FindNearest(TONE_HEART, 1e9f)) {
        text += u" " + GetText("SOUND_GUIDE_HEART", {GetDirection(*block)});
    }
    ReadNearest(&text, TONE_ITEM, "SOUND_GUIDE_ITEM", "SOUND_GUIDE_ITEMS", "SOUND_GUIDE_SOMETHING");
    std::u16string wayOn;
    if (GetDistance(map) == 0) {
        wayOn = GetText("SOUND_GUIDE_IS_HERE");
    } else if (const Thing* way = FindWayOn()) {
        wayOn = GetText("SOUND_GUIDE_WAY_ON", {GetText(way->label, {GetDirection(*way)})});
    } else {
        wayOn = GetNextPlace().empty() ? GetText("SOUND_GUIDE_NO_WAY_ON") : pce::features::ToWide(portTrGame("No open way on from here yet."));
    }
    Say(text + u" " + wayOn, place + wayOn);
}

// ---------------------------------------------------------------------------------------------------------------------

bool s_IsAsked;  // waits until the menu is closed

/** Mario comes into another area: its name is said once the room is there. */
void SayNewArea() {
    const s32 WAIT = 15;
    static std::string s_Area;
    static s32 s_Frames = 0;
    if (!s_Mode.IsOn()) {
        s_Area.clear();
        return;
    }
    const std::string map = pouch::g_PouchData->mapName.c_str();
    const std::string area = map.substr(0, map.find('_'));
    s_Frames = area == s_Area || !pce::hud::IsFieldFree() ? 0 : s_Frames + 1;
    if (s_Frames < WAIT) {
        return;
    }
    s_Area = area;
    const std::u16string name = explore_aids::GetRoomName(map);
    if (!name.empty()) {
        Say(name, u"");
    }
}

pce::features::EachFrame s_EachFrame([] {
    if (!pce::hud::IsInGame()) {
        s_IsAsked = false;
        s_Due.clear();
        return;
    }
    if (s_IsAsked && !pce::features::IsPageOpen() && !message_pages::IsAnyOpen()) {
        s_IsAsked = false;
        ReadRoom();
    }
    SayNewArea();
    if (s_Play == nullptr || s_Mode.Get() == MODE_OFF || !pce::hud::IsFieldFree() || message_pages::IsAnyOpen()) {
        s_Due.clear();
        return;
    }
    s_Frame++;
    PlayRound();
});

}  // namespace

extern "C" {

int portSoundGuideOn(void) { return s_Mode.IsOn(); }

int portSoundGuideAskWhere(void) {
    s_IsAsked = s_Mode.IsOn();
    return s_IsAsked;
}

void portSoundGuideSetOutput(PortSoundGuidePlay play, PortSoundGuideSay say) {
    s_Play = play;
    s_Say = say;
}

}  // extern "C"
