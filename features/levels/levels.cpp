// Levels of the player's own: made, tested and played in the rooms of the game, and changes to its maps.
//
// A session begins with a state of the game (save_states/state.h) and ends by putting it back, so whatever happens in a
// level, the player's file is as before. While it lasts, nothing is written to a save file (pce_KeepsFile). A game over
// belongs to the level; "try again" goes on in it, and the title or the save file end the session.
//
// Things are placed when Mario can walk in a room, each time its map was loaded. The editor has no cursor of its own:
// Mario walks, and things are placed where he stands or in front of him. F2 opens the editor's list, or in play the one to
// start again or leave.
//
// Files in the save folder: levels/NAME.level, levels/best.txt (the best times, in frames), and for changes to a map
// maps/MAP.level, a level with one room of which only objects and enemies count.
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "encore/features.h"
#include "encore/restart.h"
#include "framework/package.h"
#include "level.h"
#include "lent_moves/lent_moves.h"
#include "mode_kit/kit.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "pce/hotkeys.h"
#include "placer.h"
#include "port/levels.h"
#include "pouch/pouch.h"
#include "save_states/state.h"
#include "scene/manager.h"
#include "tool_kit/tools.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

namespace pce {
namespace levels {
namespace {

namespace fs = std::filesystem;

const int KEY_F2 = 0x71;
const char FILE_END[] = ".level";
const size_t FILE_SIZE_MAX = 256 << 10;
const size_t UNDO_MAX = 32;
// Ten units of the GameCube version are one of this one: a step in front of him, and what he touches at the goal.
const f32 PLACE_DISTANCE = 3.0f;
const f32 SPOT_RADIUS = 4.0f;
// An item taken while editing comes back once he is this far away.
const f32 ITEM_DISTANCE = 6.0f;
const int FRAMES_PER_SECOND = 30;

/** Items to place, for whose names the game has texts of its own. */
const char* const ITEMS[] = {"ITEM_USE_KINOKO", "ITEM_USE_SUPER_KINOKO", "ITEM_USE_ULTRA_KINOKO", "ITEM_USE_KINKYUU_KINOKO",
                             "ITEM_USE_BIRIBIRI_KINOKO", "ITEM_USE_FIRE_FLOWER", "ITEM_USE_HEART", "ITEM_USE_FLOWER",
                             "ITEM_USE_STARPIECE"};
const char* const GOAL_LABELS[GOAL_COUNT] = {"LEVELS_GOAL_FREE", "LEVELS_GOAL_REACH", "LEVELS_GOAL_COINS",
                                             "LEVELS_GOAL_ITEMS", "LEVELS_GOAL_DEFEAT", "LEVELS_GOAL_SURVIVE"};

enum Mode { MODE_OFF, MODE_EDIT, MODE_PLAY };
enum Result { RESULT_NONE, RESULT_WON, RESULT_TIME_UP, RESULT_LOST };

struct Session {
    Mode mode = MODE_OFF;
    states::State before;
    Level level;
    std::string file;       // its name without folder and ending
    bool isMap = false;     // changes to a map of the game, not a level
    bool isTest = false;    // played from the editor
    bool isEnding = false;  // the state from before is on its way back
    std::vector<Level> undo;
    // Of a play.
    int frames = 0;
    bool isStarted = false;
    Result result = RESULT_NONE;
    bool isNewBest = false;
    std::set<int> gone;  // numbers of things that were taken or beaten, or that a room doesn't have
    int coins = 0, items = 0, enemies = 0;
};
Session s_Session;

std::string s_PlacedMap;  // whose things are placed
Level s_MapChanges;       // of that map, outside of a session
bool s_WasGameOver = false;
tools::ScreenLine s_Line;

std::u16string Wide(const std::string& text) { return features::ToWide(text); }
std::u16string Say(const char* label, const std::vector<std::u16string>& values = {}) {
    return tools::Format(tools::GetText(label), values);
}
void Notify(const char* label, const std::vector<std::u16string>& values = {}) { tools::Notify(Say(label, values)); }

std::string FormatTime(int frames) {
    const int tenths = frames * 10 / FRAMES_PER_SECOND;
    char text[32];
    snprintf(text, sizeof(text), "%d:%02d.%d", tenths / 600, tenths / 10 % 60, tenths % 10);
    return text;
}

const std::string& GetMap() { return pouch::g_PouchData->mapName; }

// ---------------------------------------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------------------------------------

fs::path GetFolder(bool isMap) { return fs::u8path(tools::GetUserPath(isMap ? "maps" : "levels")); }
fs::path GetFile(bool isMap, const std::string& name) { return GetFolder(isMap) / fs::u8path(name + FILE_END); }

bool ReadFile(bool isMap, const std::string& name, Level* level) {
    const fs::path path = GetFile(isMap, name);
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > FILE_SIZE_MAX) {
        return false;
    }
    std::ifstream file(path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return Read(text, level);
}

bool WriteFile(bool isMap, const std::string& name, const Level& level) {
    std::error_code error;
    fs::create_directories(GetFolder(isMap), error);
    const fs::path path = GetFile(isMap, name);
    fs::path part = path;
    part += ".part";
    std::ofstream file(part, std::ios::binary | std::ios::trunc);
    file << Write(level);
    file.close();
    if (file) {
        fs::rename(part, path, error);
        if (!error) {
            return true;
        }
    }
    fs::remove(part, error);
    return false;
}

std::vector<std::string> ListFiles() {
    std::vector<std::string> names;
    std::error_code error;
    for (fs::directory_iterator it(GetFolder(false), error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() == FILE_END) {
            names.push_back(it->path().stem().u8string());
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

/** A file's name for a new level: its letters and digits, with a number when there is such a file. */
std::string MakeFileName(const std::string& level) {
    std::string name;
    for (unsigned char c : level) {
        name += isalnum(c) && c < 0x80 ? static_cast<char>(tolower(c)) : '_';
    }
    // With "level_" in front no name can be one that Windows keeps for a device.
    name = "level_" + name;
    std::error_code error;
    std::string result = name;
    for (int i = 2; fs::exists(GetFile(false, result), error); i++) {
        result = name + "_" + std::to_string(i);
    }
    return result;
}

const char BEST_FILE[] = "levels/best.txt";

int ReadBest(const std::string& file) {
    std::vector<std::string> lines;
    tools::ReadLines(BEST_FILE, &lines);
    for (const std::string& line : lines) {
        const std::vector<std::string> parts = tools::Split(line, '=');
        if (parts.size() == 2 && parts[0] == file) {
            return atoi(parts[1].c_str());
        }
    }
    return 0;
}

void WriteBest(const std::string& file, int frames) {
    std::vector<std::string> lines;
    tools::ReadLines(BEST_FILE, &lines);
    lines.erase(std::remove_if(lines.begin(), lines.end(),
                               [&](const std::string& line) { return tools::Split(line, '=')[0] == file; }), lines.end());
    lines.push_back(file + "=" + std::to_string(frames));
    tools::WriteLines(BEST_FILE, lines);
}

// ---------------------------------------------------------------------------------------------------------------------
// A session's beginning and end
// ---------------------------------------------------------------------------------------------------------------------

/** Forgets the session without going anywhere: the game has gone to another file by itself. */
void Drop() {
    s_Session = Session();
    s_PlacedMap.clear();
    s_Line.hide();
    fprintf(stderr, "[level] over\n");
}

/** Begins the game anew at a place, with the player's things as they were before the session. */
bool GoTo(const std::string& map, const std::string& place) {
    states::State state = s_Session.before;
    state.map = map;
    state.place = place;
    const std::string story = s_Session.isMap ? std::string() : s_Session.level.story;
    return states::Load(state, false, [story] {
        if (!story.empty()) {
            snprintf(pouch::g_PouchData->gswEvent, sizeof(pouch::g_PouchData->gswEvent), "%s", story.c_str());
        }
    });
}

void SayWhyNot() {
    const char* refusal = states::GetRefusal();
    Notify(refusal != nullptr ? refusal : "LEVELS_FAILED");
}

/** Begins a session, or goes on with it from the editor to a test and back. False: nothing has changed. */
bool Begin(Mode mode, const Level& level, const std::string& file, bool isMap, const std::string& map, const std::string& place) {
    const Session old = s_Session;
    Session session;
    session.mode = mode;
    session.level = level;
    session.file = file;
    session.isMap = isMap;
    session.isTest = mode == MODE_PLAY && old.mode == MODE_EDIT;
    session.before = old.before;
    if (old.mode == MODE_OFF && !states::Take(&session.before)) {
        SayWhyNot();
        return false;
    }
    // The file may be somebody else's. The game stops at the name of a room or of a story event that it doesn't know.
    if (!states::HasMap(map) || (!isMap && !states::HasStoryEvent(level.story.c_str()))) {
        Notify("LEVELS_LACK_MAP");
        return false;
    }
    s_Session = session;
    if (!GoTo(map, place)) {
        s_Session = old;
        SayWhyNot();
        return false;
    }
    fprintf(stderr, "[level] %s \"%s\"\n", mode == MODE_EDIT ? "editing" : "playing", level.name.c_str());
    return true;
}

/** Puts the player's game back. The session lasts until it is. */
void End() {
    if (s_Session.mode == MODE_OFF || s_Session.isEnding) {
        return;
    }
    if (!states::Load(s_Session.before, false, Drop)) {
        SayWhyNot();
        return;
    }
    s_Session.isEnding = true;
}

std::string MakePlace(const Thing& thing) {
    char place[96];
    snprintf(place, sizeof(place), "*%.2f,%.2f,%.2f,%.2f", thing.x, thing.y, thing.z, thing.angle);
    return place;
}

bool Play(const Level& level, const std::string& file) {
    if (const char* lack = FindLack(level)) {
        std::string label = std::string("LEVELS_LACK_") + features::ToCapitals(lack);
        Notify(label.c_str());
        return false;
    }
    const Room* room = nullptr;
    const Thing* start = level.findStart(&room);
    return Begin(MODE_PLAY, level, file, false, room->map, MakePlace(*start));
}

/** Where Mario stands. */
Thing GetHere() {
    Thing here;
    wld::fld::player::Player* mario = tools::GetMario();
    if (mario != nullptr) {
        const math::Vec3 at = mario->getPos();
        here.x = at.get_x();
        here.y = at.get_y();
        here.z = at.get_z();
        here.angle = mario->m_Dir;
    }
    return here;
}

f32 GetDistance(const Thing& a, const Thing& b) {
    const f32 x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return sqrtf(x * x + y * y + z * z);
}

void Edit(const Level& level, const std::string& file, bool isMap) {
    const Room* room = nullptr;
    const Thing* start = isMap ? nullptr : level.findStart(&room);
    const Thing here = GetHere();
    Begin(MODE_EDIT, level, file, isMap, start != nullptr ? room->map : GetMap(), MakePlace(start != nullptr ? *start : here));
}

// ---------------------------------------------------------------------------------------------------------------------
// The lists
// ---------------------------------------------------------------------------------------------------------------------

typedef tools::List::Row Row;

// What a list asked for that has to wait until it is gone and Mario can walk.
std::function<void()> s_Later;
int s_LaterFrames = 0;

void CloseAnd(const std::function<void()>& action) {
    s_Later = action;
    s_LaterFrames = 0;
    tools::CloseLists();
}

void Open(const std::function<std::u16string()>& text, const std::function<std::vector<Row>()>& rows) {
    tools::List list;
    list.text = text;
    list.rows = rows;
    tools::OpenList(list);
}

/** What the session's level has in this room; made when it has nothing there yet, or null when it can't have more rooms. */
Room* GetRoomHere(bool makes) {
    Room* room = s_Session.level.findRoom(GetMap());
    if (room == nullptr && makes && s_Session.level.rooms.size() < ROOMS_MAX) {
        Room added;
        added.map = GetMap();
        s_Session.level.rooms.push_back(added);
        room = &s_Session.level.rooms.back();
    }
    return room;
}

/** Another number for each thing of the level. */
int GetNumber(const Level& level, const Room& room, size_t index) {
    return static_cast<int>((&room - level.rooms.data()) * THINGS_MAX + index);
}

/** Puts the things of this room into the map. */
void PlaceRoom(const Level& level, bool isEdited, bool withItems) {
    const Room* room = level.findRoom(GetMap());
    bool isMissing = false;
    for (size_t i = 0; room != nullptr && i < room->things.size(); i++) {
        const Thing& thing = room->things[i];
        const int number = GetNumber(level, *room, i);
        const bool isItem = thing.type == THING_ITEM || thing.type == THING_COIN;
        // An enemy would go for the one who edits.
        if ((isEdited && thing.type == THING_ENEMY) || (!withItems && isItem) || s_Session.gone.count(number) != 0) {
            continue;
        }
        if (!Place(thing, number, s_Session.mode == MODE_OFF)) {
            isMissing = true;
            s_Session.gone.insert(number);
        }
    }
    if (isMissing) {
        Notify("LEVELS_MISSING");
    }
}

/** For changes of the level in the editor: `change` gets this room, and what was before can be had back. */
void Change(const std::function<bool(Room*)>& change) {
    const Level old = s_Session.level;
    Room* room = GetRoomHere(true);
    if (room == nullptr || !change(room)) {
        s_Session.level = old;
        Notify("LEVELS_FULL");
        return;
    }
    s_Session.undo.push_back(old);
    if (s_Session.undo.size() > UNDO_MAX) {
        s_Session.undo.erase(s_Session.undo.begin());
    }
    // The numbers of the things behind it have moved.
    s_Session.gone.clear();
    for (size_t i = 0; i < THINGS_MAX * ROOMS_MAX; i++) {
        TakeAway(static_cast<int>(i));
    }
    PlaceRoom(s_Session.level, true, true);
}

void Undo() {
    if (s_Session.undo.empty()) {
        return;
    }
    s_Session.gone.clear();
    for (size_t i = 0; i < THINGS_MAX * ROOMS_MAX; i++) {
        TakeAway(static_cast<int>(i));
    }
    s_Session.level = s_Session.undo.back();
    s_Session.undo.pop_back();
    PlaceRoom(s_Session.level, true, true);
}

void AddThing(ThingType type, const std::string& name) {
    CloseAnd([type, name] {
        Thing thing = GetHere();
        thing.type = type;
        thing.name = name;
        if (type != THING_START && type != THING_SPOT) {
            const math::Vec3 forward = tools::GetMario()->getDirVec();
            thing.x += forward.get_x() * PLACE_DISTANCE;
            thing.z += forward.get_z() * PLACE_DISTANCE;
        }
        Change([thing](Room* room) {
            if (thing.type == THING_START) {
                // There is one, in one of the rooms.
                for (Room& other : s_Session.level.rooms) {
                    other.things.erase(std::remove_if(other.things.begin(), other.things.end(),
                                                      [](const Thing& t) { return t.type == THING_START; }), other.things.end());
                }
            }
            if (room->things.size() >= THINGS_MAX) {
                return false;
            }
            room->things.push_back(thing);
            return true;
        });
    });
}

void TakeAwayNearest() {
    const Room* room = GetRoomHere(false);
    if (room == nullptr || room->things.empty()) {
        Notify("LEVELS_NONE");
        return;
    }
    const Thing here = GetHere();
    size_t nearest = 0;
    for (size_t i = 1; i < room->things.size(); i++) {
        if (GetDistance(room->things[i], here) < GetDistance(room->things[nearest], here)) {
            nearest = i;
        }
    }
    Change([nearest](Room* changed) {
        changed->things.erase(changed->things.begin() + static_cast<std::ptrdiff_t>(nearest));
        return true;
    });
}

void OpenNames(const char* about, ThingType type, const std::vector<std::string>& names) {
    Open([about, names] { return tools::GetText(names.empty() ? "LEVELS_NONE" : about); }, [type, names] {
        std::vector<Row> rows;
        for (const std::string& name : names) {
            rows.push_back({GetShownName(type, name), [type, name] { AddThing(type, name); }});
        }
        return rows;
    });
}

void OpenItems() {
    Open([] { return tools::GetText("LEVELS_ITEM_ABOUT"); }, [] {
        std::vector<Row> rows;
        for (const char* id : ITEMS) {
            const wld::fld::item::ItemData* data = wld::fld::item::GetData(id);
            if (data != nullptr && data->labelName != nullptr) {
                rows.push_back({msg::AsChar16(msg::g_Manager->getText(data->labelName)), [id] { AddThing(THING_ITEM, id); }});
            }
        }
        return rows;
    });
}

void OpenPlace() {
    Open([] { return tools::GetText("LEVELS_PLACE_ABOUT"); }, [] {
        std::vector<Row> rows;
        rows.push_back({tools::GetText("LEVELS_OBJECT"), [] { OpenNames("LEVELS_OBJECT_ABOUT", THING_OBJECT, ListObjects()); }});
        rows.push_back({tools::GetText("LEVELS_ENEMY"), [] { OpenNames("LEVELS_ENEMY_ABOUT", THING_ENEMY, ListEnemies()); }});
        if (!s_Session.isMap) {
            rows.push_back({tools::GetText("LEVELS_COIN"), [] { AddThing(THING_COIN, std::string()); }});
            rows.push_back({tools::GetText("LEVELS_ITEM"), OpenItems});
            rows.push_back({tools::GetText("LEVELS_START"), [] { AddThing(THING_START, std::string()); }});
            rows.push_back({tools::GetText("LEVELS_SPOT"), [] { AddThing(THING_SPOT, std::string()); }});
        }
        return rows;
    });
}

void AskNumber(const char* question, int limit, int* number) {
    std::string text = std::to_string(*number);
    if (tools::AskText(tools::GetText(question), 4, &text)) {
        *number = std::min(std::max(atoi(text.c_str()), 0), limit);
    }
}

/** The name as a level may have it: no control characters, and not cut inside a letter. */
std::string CleanName(std::string name) {
    name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; }), name.end());
    if (name.size() > NAME_MAX) {
        size_t end = NAME_MAX;
        while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xc0) == 0x80) {
            end--;
        }
        name.resize(end);
    }
    return name;
}

bool AskName(std::string* name) {
    std::string text = *name;
    if (!tools::AskText(tools::GetText("LEVELS_NAME_ASK"), NAME_MAX, &text) || CleanName(text).empty()) {
        return false;
    }
    *name = CleanName(text);
    return true;
}

void OpenRules() {
    Open([] { return Wide(s_Session.level.name); }, [] {
        Level& level = s_Session.level;
        std::vector<Row> rows;
        rows.push_back({tools::GetText(GOAL_LABELS[level.goal]), [] {
            s_Session.level.goal = static_cast<Goal>((s_Session.level.goal + 1) % GOAL_COUNT);
        }});
        if (level.goal == GOAL_COINS || level.goal == GOAL_ITEMS) {
            rows.push_back({Say("LEVELS_COUNT", {Wide(std::to_string(level.count))}), [] {
                AskNumber("LEVELS_COUNT_ASK", COUNT_MAX, &s_Session.level.count);
            }});
        }
        rows.push_back({Say("LEVELS_TIME", {Wide(std::to_string(level.time))}), [] {
            AskNumber("LEVELS_TIME_ASK", TIME_MAX, &s_Session.level.time);
        }});
        rows.push_back({tools::GetText("LEVELS_RENAME"), [] { AskName(&s_Session.level.name); }});
        return rows;
    });
}

bool Save() {
    if (!WriteFile(s_Session.isMap, s_Session.file, s_Session.level)) {
        Notify("LEVELS_FAILED");
        return false;
    }
    Notify("LEVELS_SAVED", {Wide(s_Session.level.name)});
    return true;
}

void OpenEditor() {
    Open([] {
        const Room* room = GetRoomHere(false);
        return Say("LEVELS_EDITOR_ABOUT",
                   {Wide(s_Session.level.name), Wide(std::to_string(room != nullptr ? room->things.size() : 0))});
    }, [] {
        std::vector<Row> rows;
        rows.push_back({tools::GetText("LEVELS_PLACE"), OpenPlace});
        rows.push_back({tools::GetText("LEVELS_TAKE_AWAY"), [] { CloseAnd(TakeAwayNearest); }});
        if (!s_Session.undo.empty()) {
            rows.push_back({tools::GetText("LEVELS_UNDO"), [] { CloseAnd(Undo); }});
        }
        if (!s_Session.isMap) {
            rows.push_back({tools::GetText("LEVELS_RULES"), OpenRules});
            rows.push_back({tools::GetText("LEVELS_TEST"), [] {
                CloseAnd([] {
                    if (Save()) {
                        const Level level = s_Session.level;
                        Play(level, s_Session.file);
                    }
                });
            }});
        }
        rows.push_back({tools::GetText("LEVELS_SAVE"), [] { CloseAnd([] { Save(); }); }});
        rows.push_back({tools::GetText("LEVELS_CLOSE"), [] {
            CloseAnd([] {
                if (Save()) {
                    End();
                }
            });
        }});
        rows.push_back({tools::GetText("LEVELS_DROP"), [] { CloseAnd(End); }});
        return rows;
    });
}

std::u16string GetResultText() {
    const std::u16string name = Wide(s_Session.level.name), time = Wide(FormatTime(s_Session.frames));
    switch (s_Session.result) {
    case RESULT_WON:
        return Say(s_Session.isNewBest ? "LEVELS_WON_BEST" : "LEVELS_WON", {name, time});
    case RESULT_TIME_UP:
        return Say("LEVELS_TIME_UP", {name});
    case RESULT_LOST:
        return Say("LEVELS_LOST", {name});
    default:
        return Say("LEVELS_PLAY_ABOUT", {name});
    }
}

/** While a level is played, and when it is over. */
void OpenPlayed() {
    Open(GetResultText, [] {
        std::vector<Row> rows;
        rows.push_back({tools::GetText("LEVELS_AGAIN"), [] {
            CloseAnd([] {
                const bool isTest = s_Session.isTest;
                const Level level = s_Session.level;
                if (Play(level, s_Session.file)) {
                    s_Session.isTest = isTest;
                }
            });
        }});
        if (s_Session.isTest) {
            rows.push_back({tools::GetText("LEVELS_EDIT"), [] {
                CloseAnd([] {
                    const Level level = s_Session.level;
                    Edit(level, s_Session.file, false);
                });
            }});
        }
        rows.push_back({tools::GetText("LEVELS_LEAVE"), [] { CloseAnd(End); }});
        return rows;
    });
}

void NewLevel() {
    CloseAnd([] {
        Level level;
        if (!AskName(&level.name)) {
            return;
        }
        level.story = pouch::g_PouchData->gswEvent;
        Room room;
        room.map = GetMap();
        Thing start = GetHere();
        start.type = THING_START;
        room.things.push_back(start);
        level.rooms.push_back(room);
        Edit(level, MakeFileName(level.name), false);
    });
}

void EditMap() {
    CloseAnd([] {
        const std::string map = GetMap();
        Level level;
        if (!ReadFile(true, map, &level)) {
            // Saving would write over a file that is there but can't be read: a newer one, or one that was damaged.
            std::error_code error;
            if (fs::exists(GetFile(true, map), error) || error) {
                Notify("LEVELS_BROKEN");
                return;
            }
            level = Level();
            level.name = map;
            level.story = pouch::g_PouchData->gswEvent;
            level.goal = GOAL_FREE;
        }
        if (level.findRoom(map) == nullptr) {
            Room room;
            room.map = map;
            level.rooms.push_back(room);
        }
        Edit(level, map, true);
    });
}

void OpenFile(const std::string& file) {
    Level level;
    if (!ReadFile(false, file, &level)) {
        Notify("LEVELS_BROKEN");
        return;
    }
    const int best = ReadBest(file);
    Open([level, best] {
        return best != 0 ? Say("LEVELS_BEST", {Wide(level.name), Wide(FormatTime(best))}) : Wide(level.name);
    }, [level, file] {
        return std::vector<Row>{
            {tools::GetText("LEVELS_PLAY"), [level, file] { CloseAnd([level, file] { Play(level, file); }); }},
            {tools::GetText("LEVELS_EDIT"), [level, file] { CloseAnd([level, file] { Edit(level, file, false); }); }},
            {tools::GetText("LEVELS_REMOVE"), [file] {
                Open([] { return tools::GetText("LEVELS_REMOVE_SURE"); }, [file] {
                    return std::vector<Row>{{tools::GetText("LEVELS_YES"), [file] {
                        std::error_code error;
                        fs::remove(GetFile(false, file), error);
                        tools::CloseLists();
                    }}};
                });
            }}};
    });
}

void OpenMain() {
    Open([] { return tools::GetText("LEVELS_MAIN_ABOUT"); }, [] {
        std::vector<Row> rows = {{tools::GetText("LEVELS_NEW"), NewLevel}, {tools::GetText("LEVELS_MAP"), EditMap}};
        for (const std::string& file : ListFiles()) {
            Level level;
            rows.push_back({Wide(ReadFile(false, file, &level) ? level.name : file), [file] { OpenFile(file); }});
        }
        return rows;
    });
}

// ---------------------------------------------------------------------------------------------------------------------
// The frame
// ---------------------------------------------------------------------------------------------------------------------

void Finish(Result result) {
    s_Session.result = result;
    if (result == RESULT_WON) {
        const int best = ReadBest(s_Session.file);
        s_Session.isNewBest = best == 0 || s_Session.frames < best;
        if (s_Session.isNewBest) {
            WriteBest(s_Session.file, s_Session.frames);
        }
    }
    fprintf(stderr, "[level] result %d after %d frames\n", result, s_Session.frames);
    OpenPlayed();
}

/** Counts what was taken and beaten since the last frame. */
void CountGone(const Room& room) {
    for (size_t i = 0; i < room.things.size(); i++) {
        const Thing& thing = room.things[i];
        const int number = GetNumber(s_Session.level, room, i);
        if (thing.type == THING_START || thing.type == THING_SPOT || thing.type == THING_OBJECT ||
            s_Session.gone.count(number) != 0 || IsThere(number)) {
            continue;
        }
        s_Session.gone.insert(number);
        s_Session.coins += thing.type == THING_COIN ? 1 : 0;
        s_Session.items += thing.type == THING_ITEM ? 1 : 0;
        s_Session.enemies += thing.type == THING_ENEMY ? 1 : 0;
    }
}

bool IsAtSpot(const Room& room) {
    const Thing here = GetHere();
    return std::any_of(room.things.begin(), room.things.end(),
                       [&](const Thing& thing) { return thing.type == THING_SPOT && GetDistance(thing, here) <= SPOT_RADIUS; });
}

/** How far the goal's count is, and to where it goes; 0 for goals without one. */
void GetProgress(int* count, int* whole) {
    const Level& level = s_Session.level;
    *count = level.goal == GOAL_COINS ? s_Session.coins : level.goal == GOAL_ITEMS ? s_Session.items : s_Session.enemies;
    *whole = level.goal == GOAL_DEFEAT ? level.countThings(THING_ENEMY)
             : level.goal == GOAL_COINS || level.goal == GOAL_ITEMS ? level.count : 0;
}

void UpdatePlay(bool isFree) {
    const Level& level = s_Session.level;
    if (s_Session.result != RESULT_NONE) {
        return;
    }
    s_Session.isStarted = s_Session.isStarted || isFree;
    if (!s_Session.isStarted) {
        return;
    }
    // The clock stands still in the pause menu.
    if (wld::fld::g_Manager->m_StateManager->m_Current->m_Id != wld::fld::STATE_MENU) {
        s_Session.frames++;
    }
    int count = 0, whole = 0;
    if (isFree) {
        const Room* room = level.findRoom(GetMap());
        if (room != nullptr) {
            CountGone(*room);
        }
        GetProgress(&count, &whole);
        const bool isTimeUp = level.time > 0 && s_Session.frames >= level.time * FRAMES_PER_SECOND;
        if ((level.goal == GOAL_REACH && room != nullptr && IsAtSpot(*room)) || (whole > 0 && count >= whole) ||
            (level.goal == GOAL_SURVIVE && isTimeUp)) {
            Finish(RESULT_WON);
        } else if (isTimeUp) {
            Finish(RESULT_TIME_UP);
        }
    }
    GetProgress(&count, &whole);
    const std::u16string name = Wide(level.name), time = Wide(FormatTime(s_Session.frames));
    s_Line.show(whole > 0 ? Say("LEVELS_HUD_COUNT", {name, time, Wide(std::to_string(count)), Wide(std::to_string(whole))})
                          : Say("LEVELS_HUD", {name, time}),
                tools::CORNER_TOP_LEFT, 2);
}

/** Puts back what the one who edits has taken, once he is away from it. */
void UpdateEdit() {
    const Room* room = GetRoomHere(false);
    const Thing here = GetHere();
    for (size_t i = 0; room != nullptr && i < room->things.size(); i++) {
        const Thing& thing = room->things[i];
        const int number = GetNumber(s_Session.level, *room, i);
        if ((thing.type == THING_COIN || thing.type == THING_ITEM) && s_Session.gone.count(number) == 0 && !IsThere(number) &&
            GetDistance(thing, here) > ITEM_DISTANCE) {
            Place(thing, number);
        }
    }
}

/** Follows the game when it leaves the field by itself. */
void WatchScene() {
    const scene::Manager* manager = scene::g_Manager;
    const char* scene = manager != nullptr && manager->m_CurrentEntry != nullptr
                            ? *reinterpret_cast<const char* const*>(manager->m_CurrentEntry) : "";
    if (strcmp(scene, "F_GameOver") == 0) {
        s_WasGameOver = true;
    } else if (strcmp(scene, "D_GamePlay") == 0) {
        if (s_WasGameOver && s_Session.mode != MODE_OFF) {
            if (pouch::g_PouchData->startMode != pouch::START_AUTO_SAVE) {
                Drop();  // he chose his save file
            } else if (s_Session.mode == MODE_PLAY && s_Session.result == RESULT_NONE) {
                Finish(RESULT_LOST);
            }
        }
        s_WasGameOver = false;
    } else if (*scene != '\0') {
        s_WasGameOver = false;
        if (s_Session.mode != MODE_OFF) {
            Drop();
        }
    }
}

/**
 * Whether a map is being entered, so nothing placed is left. Menus, battles and coming back to life in the field have
 * states of their own and keep the map: things placed again after them would stand there twice.
 */
bool IsMapGone() {
    if (!tools::IsInGame()) {
        return true;
    }
    const wld::fld::StateManager* states = wld::fld::g_Manager->m_StateManager;
    return states == nullptr || states->m_Current == nullptr || states->m_Current->m_Id == wld::fld::STATE_ENTER_FIELD;
}

void Update() {
    WatchScene();
    // What a first adventure can do at the level's story event, on a file that hasn't found it yet.
    lent_moves::Lend(lent_moves::LENDER_LEVEL, s_Session.mode == MODE_PLAY && !s_Session.isMap && !s_Session.isEnding
                                                   ? lent_moves::GetMovesOfStory(s_Session.level.story) : 0);
    if (tools::TakeAction("levels.open") && s_Session.mode == MODE_OFF) {
        OpenMain();
    }
    static bool s_WasKey = false;
    // F2, or L and R held together, which a controller and the screen have too.
    const bool isKey = s_Session.mode != MODE_OFF && (input::IsKeyHeld(KEY_F2) || modes::IsStopHeld());
    const bool isPressed = isKey && !s_WasKey;
    s_WasKey = isKey && (s_WasKey || tools::IsFieldFree());  // (L opens the ring of partners first: the press waits for its end)

    if (s_Session.isEnding && !states::IsLoading()) {
        s_Session.isEnding = false;  // a game over came first; he can leave again
    }
    if (IsMapGone()) {
        s_PlacedMap.clear();
    }
    if (!tools::IsInGame() || states::IsLoading() || tools::IsLoadingMap()) {
        s_Later = nullptr;
        s_Line.update();
        return;
    }
    const bool isFree = tools::IsFieldFree();
    if (isFree && s_PlacedMap != GetMap()) {
        s_PlacedMap = GetMap();
        BeginMap();
        if (s_Session.mode != MODE_OFF) {
            PlaceRoom(s_Session.level, s_Session.mode == MODE_EDIT, true);
        } else if (pce_GetOption("levels.map_changes") != 0 && ReadFile(true, GetMap(), &s_MapChanges)) {
            PlaceRoom(s_MapChanges, false, false);
            s_Session.gone.clear();
        }
    }
    // Mario is free a few frames before he stands again, which a session's beginning asks of him.
    if (s_Later && ((isFree && states::GetRefusal() == nullptr) || ++s_LaterFrames > 5 * FRAMES_PER_SECOND)) {
        const std::function<void()> action = std::move(s_Later);
        s_Later = nullptr;
        if (isFree) {
            action();
        }
    } else if (s_Session.mode == MODE_PLAY && !s_Session.isEnding) {
        UpdatePlay(isFree);
        // Also after the results were closed with B, which leaves him in a level that is over.
        if (isPressed && isFree) {
            OpenPlayed();
        }
    } else if (s_Session.mode == MODE_EDIT && isFree) {
        UpdateEdit();
        if (isPressed) {
            OpenEditor();
        }
    }
    if (s_Session.mode != MODE_PLAY) {
        s_Line.hide();
    }
    s_Line.update();
}
tools::Task s_Task(Update);

}  // namespace
}  // namespace levels
}  // namespace pce

bool pce_KeepsFile() { return pce::levels::s_Session.mode != pce::levels::MODE_OFF || portLevelHeld() != 0; }
