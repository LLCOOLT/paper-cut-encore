#include "state.h"
#include "code_mods/lua_host.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <initializer_list>
#include <vector>

#include "encore/restart.h"
#include "fade/fade.h"
#include "framework/mode.h"
#include "nn/nlib/MemoryStream.h"
#include "pouch/pouch.h"
#include "pouch/serialize.h"
#include "pouch/switch.h"
#include "quick_resume/place.h"
#include "save/data/archive.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "scene/manager.h"
#include "snd/fnd/string_find.h"
#include "tool_kit/tools.h"
#include "wld/chr/style_mode.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"

namespace pouch {
extern __attribute__((visibility("hidden"))) snd::fnd::StringFind<s32> s_GswEventTable;  // pouch/script.cpp
}

namespace pce {
namespace states {
namespace {

enum Step { STEP_NONE, STEP_DARKEN, STEP_END_SCENE, STEP_ARRIVE };

struct Loading {
    Step step = STEP_NONE;
    int frames = 0;
    bool isPractice = false;
    std::function<void()> prepare;
    State state;
};
Loading s_Loading;
bool s_IsPractice = false;

const char FILE_MARK[] = "PCESTATE1";
// The fade's length, and how long it is waited for at most if something else takes its place.
const s32 FADE_MSEC = 200;
const int FADE_FRAMES = 30;

bool IsSaveIdle() { return save::g_Manager != nullptr && save::g_Manager->m_Storage->m_Tasks->isIdle(); }

/** The pouch as a save file's document; empty when that fails. */
std::string WriteDocument() {
    std::vector<u8> buffer(save::data::Pouch::BUFFER_SIZE);
    nn::nlib::MemoryOutputStream stream(buffer.data(), buffer.size());
    save::data::JsonWriter writer;
    writer.m_Generator = new save::data::JsonWriter::Generator();
    // The same setting as the game's own save.
    nn::nlib::msgpack::JsonStreamGeneratorSettings settings = {0x100};
    writer.m_Generator->Init(settings);
    writer.m_Generator->Open(&stream);
    writer.writeRoot(*pouch::g_PouchData);
    if (writer.m_Generator->GetErrorValue() != 0) {
        return std::string();
    }
    return std::string(reinterpret_cast<const char*>(buffer.data()), stream.Pos());
}

using nn::nlib::msgpack::MpObject;

bool HasMaps(MpObject* object, std::initializer_list<const char*> names) {
    return std::all_of(names.begin(), names.end(), [object](const char* name) {
        const MpObject* part = object->GetMapObject(name);
        return part != nullptr && part->IsMap();
    });
}

/**
 * Whether the text can be read as a document; the pouch is not touched. The game's reader takes for granted that every
 * group is there, and the game that it knows the story event (pouch/serialize.h).
 */
bool IsDocument(const std::string& document) {
    nn::nlib::MemoryInputStream stream(document.data(), document.size());
    save::data::JsonReader reader(&stream);
    MpObject* root = reader.m_Root.get();
    if (reader.error() != 0 || root == nullptr || !root->IsMap() ||
        !HasMaps(root, {"mario", "follower", "koopa", "countDownWork", "lottery", "deathInfo", "nextFadeInfo", "badgeShopWork",
                        "yuugijouWork", "johoyaSaveData", "Switch"})) {
        return false;
    }
    MpObject* letters = root->GetMapObject("sw_event_str");
    if (letters == nullptr || !letters->IsArray()) {
        return false;
    }
    char story[pouch::GSW_EVENT_LENGTH] = {};
    for (size_t i = 0; i < std::min<size_t>(letters->m_Size, sizeof(story)); i++) {
        nn::nlib::msgpack::Unbox(&(*letters->m_Via.array)[i], &story[i]);
    }
    // What an earlier, longer name left behind the end of this one doesn't matter.
    return memchr(story, '\0', sizeof(story)) != nullptr && HasStoryEvent(story);
}

void ReadDocument(const std::string& document) {
    nn::nlib::MemoryInputStream stream(document.data(), document.size());
    save::data::JsonReader reader(&stream);
    if (reader.error() == 0) {
        reader.readRoot(*pouch::g_PouchData);
        pouch::g_PouchData->upgrade();
    }
}

/** Once a file is loaded or begun, the practice is over; "try again" after a game over goes on with it. */
void Update() {
    static bool s_WasGameOver = false;
    const scene::Manager* manager = scene::g_Manager;
    const char* scene = manager != nullptr && manager->m_CurrentEntry != nullptr
                            ? *reinterpret_cast<const char* const*>(manager->m_CurrentEntry) : "";
    if (strcmp(scene, "B_Title") == 0 || strcmp(scene, "C_Load") == 0) {
        s_IsPractice = false;
    }
    if (strcmp(scene, "F_GameOver") == 0) {
        s_WasGameOver = true;
    } else if (*scene != '\0') {
        if (s_WasGameOver && pouch::g_PouchData->startMode != pouch::START_AUTO_SAVE) {
            s_IsPractice = false;
        }
        s_WasGameOver = false;
    }
    switch (s_Loading.step) {
    case STEP_DARKEN: {
        if (!tools::IsInGame() || wld::fld::g_Manager->m_ReturnTitle || wld::fld::g_Manager->m_GameOverEnd) {
            s_Loading = Loading();  // the game went elsewhere by itself
            break;
        }
        const fade::Fade* fade = fade::g_Manager->getFade(fade::CH_Field);
        if ((fade == nullptr || !const_cast<fade::Fade*>(fade)->isEnd()) && ++s_Loading.frames < FADE_FRAMES) {
            break;
        }
        if (IsSaveIdle()) {
            s_Loading.step = STEP_END_SCENE;
            wld::fld::g_Manager->m_ExitRequest = true;
        }
        break;
    }
    case STEP_END_SCENE:
        if (*scene != '\0' && strcmp(scene, "D_GamePlay") != 0) {
            // The title or a game over came first. The next field must not end as it begins.
            wld::fld::g_Manager->m_ExitRequest = false;
            s_Loading = Loading();
        }
        break;
    case STEP_ARRIVE:
        if (tools::GetMario() != nullptr && !tools::IsLoadingMap()) {
            fprintf(stderr, "[state] back on %s\n", s_Loading.state.map.c_str());
            const State state = s_Loading.state;
            s_Loading = Loading();
            code_mods::lua::GiveValues(state.mods);
        }
        break;
    default:
        break;
    }
}
tools::Task s_Task(Update);

}  // namespace

bool HasMap(const std::string& map) { return wld::fld::gmap::FindMapDataByName(map.c_str()) != nullptr; }
bool HasStoryEvent(const char* name) { return pouch::s_GswEventTable.Find(name) != nullptr; }

const char* GetRefusal() {
    if (features::IsModeOn()) {
        return "SAVE_STATES_NOT_IN_MODE";
    }
    if (s_Loading.step != STEP_NONE || !tools::IsFieldFree() || tools::IsLoadingMap() || !IsSaveIdle()) {
        return "SAVE_STATES_NOT_NOW";
    }
    wld::fld::player::Player* mario = tools::GetMario();
    if (pouch::g_PouchData->side == pouch::SIDE_KOOPA) {  // (his levels are games of their own)
        return "SAVE_STATES_ONLY_MARIO";
    }
    // As a boat, a tube or sideways he comes back in that shape (PouchData::entryMode, which is in the document).
    if (!quick_resume::IsSafe()) {
        return "SAVE_STATES_ONLY_STANDING";
    }
    if ((pouch::g_PouchData->countDown.flags & pouch::COUNTDOWN_RUNNING) != 0) {
        return "SAVE_STATES_NOT_COUNTDOWN";
    }
    return nullptr;
}

bool Take(State* state) {
    if (GetRefusal() != nullptr) {
        return false;
    }
    State taken;
    taken.document = WriteDocument();
    if (taken.isEmpty()) {
        return false;
    }
    taken.place = quick_resume::GetPlace();
    taken.map = pouch::g_PouchData->mapName;
    taken.isPeach = pouch::g_PouchData->side == pouch::SIDE_PEACH;
    taken.slot = pouch::g_PouchData->config.saveSlot;
    taken.time = static_cast<s64>(::time(nullptr));
    taken.mods = code_mods::lua::KeepValues();
    fprintf(stderr, "[state] taken on %s at %s, %d bytes\n", taken.map.c_str(), taken.place.c_str(), static_cast<int>(taken.document.size()));
    *state = taken;
    return true;
}

std::string WritePouch() { return WriteDocument(); }

bool ReadPouch(const std::string& document) {
    if (!IsDocument(document)) {
        return false;
    }
    pouch::PouchData* data = pouch::g_PouchData;
    const auto config = data->config;
    const s64 fieldTime = data->fieldTime;
    ReadDocument(document);
    data->config = config;
    data->fieldTime = fieldTime;  // (what runs on this map counts from it)
    return true;
}

bool Load(const State& state, bool isPractice, const std::function<void()>& prepare) {
    if (state.isEmpty() || GetRefusal() != nullptr || !HasMap(state.map) || !IsDocument(state.document)) {
        return false;
    }
    s_Loading = Loading();
    s_Loading.step = STEP_DARKEN;
    s_Loading.isPractice = isPractice;
    s_Loading.prepare = prepare;
    s_Loading.state = state;
    // Mario stands still until the map is gone, and his stop goes with him: the same stop as at a way into a map.
    wld::fld::player::Player* mario = tools::GetMario();
    mario->m_StopWait->requestStop(mario, "save_states", as::ContextHandle(), false, true, 800, false, true, false, true);
    fade::g_Manager->run(fade::CH_Field, "black_out", FADE_MSEC, math::Vec3());
    fprintf(stderr, "[state] going back to %s\n", state.map.c_str());
    return true;
}

bool IsLoading() { return s_Loading.step != STEP_NONE; }
bool IsPractice() { return s_IsPractice; }

std::string Write(const State& state, const std::string& name) {
    std::string text = std::string(FILE_MARK) + "\n";
    text += "name=" + name + "\n";
    text += "map=" + state.map + "\n";
    text += "place=" + state.place + "\n";
    text += "slot=" + std::to_string(state.slot) + "\n";
    text += state.isPeach ? "peach=1\n" : "";
    text += "time=" + std::to_string(state.time) + "\n\n";
    return text + state.document;
}

bool Read(const std::string& text, State* state, std::string* name) {
    const size_t end = text.find("\n\n");
    if (end == std::string::npos || text.compare(0, strlen(FILE_MARK) + 1, std::string(FILE_MARK) + "\n") != 0) {
        return false;
    }
    State read;
    for (size_t at = strlen(FILE_MARK) + 1; at < end;) {
        const size_t lineEnd = std::min(text.find('\n', at), end);
        const std::string line = text.substr(at, lineEnd - at);
        const size_t equals = line.find('=');
        if (equals != std::string::npos) {
            const std::string key = line.substr(0, equals), value = line.substr(equals + 1);
            if (key == "name") {
                *name = value;
            } else if (key == "map") {
                read.map = value;
            } else if (key == "place") {
                read.place = value;
            } else if (key == "peach") {
                read.isPeach = value == "1";
            } else if (key == "slot") {
                read.slot = atoi(value.c_str());
            } else if (key == "time") {
                read.time = atoll(value.c_str());
            }
        }
        at = lineEnd + 1;
    }
    read.document = text.substr(end + 2);
    f32 at[4];
    // The game keeps the names of the map and of the way in in 256 bytes each (scene/scenes/d_game_play.cpp), and a
    // parameter of a scene in 128.
    if (read.map.empty() || read.map.size() > 32 || read.place.size() > 96 ||
        sscanf(read.place.c_str(), "*%f,%f,%f,%f", &at[0], &at[1], &at[2], &at[3]) != 4 ||
        !std::all_of(at, at + 4, [](f32 value) { return isfinite(value) && fabsf(value) < 100000.0f; }) || !IsDocument(read.document)) {
        return false;
    }
    *state = read;
    return true;
}

}  // namespace states
}  // namespace pce

bool pce_RestartFromState(scene::Manager* manager) {
    using namespace pce::states;
    if (s_Loading.step != STEP_END_SCENE) {
        return false;
    }
    // Set for the end of the scene only; a field that begins doesn't clear it.
    wld::fld::g_Manager->m_ExitRequest = false;
    // From here on as the file select does with the file it has read. The save file's number stays the one that is played.
    ReadDocument(s_Loading.state.document);
    pouch::PouchData* data = pouch::g_PouchData;
    data->mapName = s_Loading.state.map;
    data->beroName = s_Loading.state.place;
    data->startMode = pouch::START_LOAD_GAME;
    data->requestSide = s_Loading.state.isPeach ? pouch::SIDE_PEACH : pouch::SIDE_MARIO;
    if (s_Loading.prepare) {
        s_Loading.prepare();
    }
    if (!data->nextFadeInfo.name.empty()) {
        fade::g_Manager->setNextRun(0, data->nextFadeInfo.name.c_str(), data->nextFadeInfo.msec);
    }
    // "Try again" after a game over leads here and not to what was played before.
    save::g_Manager->m_Pouch->save(save::data::Pouch::SLOT_TEMP, nullptr);
    manager->m_Params->set("mapId", "%s", s_Loading.state.map.c_str());
    manager->m_Params->set("linkId", "%s", s_Loading.state.place.c_str());
    s_IsPractice = s_IsPractice || s_Loading.isPractice;
    s_Loading.step = STEP_ARRIVE;
    return true;
}

bool pce_IsPractice() { return pce::states::IsPractice(); }
