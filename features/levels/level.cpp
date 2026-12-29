#include "level.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

namespace pce {
namespace levels {
namespace {

const char MARK[] = "ENCORELEVEL1";
const char* const TYPES[THING_TYPE_COUNT] = {"start", "spot", "coin", "item", "object", "enemy"};
const char* const GOALS[GOAL_COUNT] = {"free", "reach", "coins", "items", "defeat", "survive"};

// No room of the game is larger; what is further away is a damaged number.
const float PLACE_MAX = 10000.0f;
const size_t THING_NAME_MAX = 64;
const size_t LINES_MAX = 2000;

bool HasName(ThingType type) { return type == THING_ITEM || type == THING_OBJECT || type == THING_ENEMY; }

/** Letters, digits and '_' only: names of rooms and of the story's events. */
bool IsPlain(const std::string& text, size_t limit) {
    return !text.empty() && text.size() <= limit &&
           std::all_of(text.begin(), text.end(), [](unsigned char c) { return isalnum(c) || c == '_'; });
}

bool IsPrintable(const std::string& text, size_t limit) {
    return text.size() <= limit && std::none_of(text.begin(), text.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; });
}

template <size_t Size>
int Find(const char* const (&names)[Size], const std::string& name) {
    for (size_t i = 0; i < Size; i++) {
        if (name == names[i]) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool ReadNumber(const std::string& text, int limit, int* number) {
    char* end;
    const long value = strtol(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || value < 0 || value > limit) {
        return false;
    }
    *number = static_cast<int>(value);
    return true;
}

bool ReadThing(ThingType type, const std::string& text, Thing* thing) {
    int used = 0;
    thing->type = type;
    if (sscanf(text.c_str(), "%f %f %f %f%n", &thing->x, &thing->y, &thing->z, &thing->angle, &used) != 4) {
        return false;
    }
    for (float value : {thing->x, thing->y, thing->z, thing->angle}) {
        if (!isfinite(value) || fabsf(value) > PLACE_MAX) {
            return false;
        }
    }
    std::string rest = text.substr(static_cast<size_t>(used));
    if (!rest.empty() && rest[0] == ' ') {
        rest.erase(0, 1);
    }
    thing->name = rest;
    return HasName(type) ? !rest.empty() && IsPrintable(rest, THING_NAME_MAX) : rest.empty();
}

bool ReadLine(const std::string& key, const std::string& value, Level* level) {
    if (key == "name") {
        level->name = value;
        return !value.empty() && IsPrintable(value, NAME_MAX);
    }
    if (key == "story") {
        level->story = value;
        return IsPlain(value, 15);
    }
    if (key == "goal") {
        const int goal = Find(GOALS, value);
        level->goal = static_cast<Goal>(goal);
        return goal >= 0;
    }
    if (key == "count") {
        return ReadNumber(value, COUNT_MAX, &level->count);
    }
    if (key == "time") {
        return ReadNumber(value, TIME_MAX, &level->time);
    }
    if (key == "room") {
        if (!IsPlain(value, 31) || level->rooms.size() == ROOMS_MAX || level->findRoom(value) != nullptr) {
            return false;
        }
        Room room;
        room.map = value;
        level->rooms.push_back(room);
        return true;
    }
    const int type = Find(TYPES, key);
    Thing thing;
    if (type < 0 || level->rooms.empty() || level->rooms.back().things.size() == THINGS_MAX ||
        !ReadThing(static_cast<ThingType>(type), value, &thing)) {
        return false;
    }
    // Mario starts at one place.
    if (thing.type == THING_START && level->countThings(THING_START) != 0) {
        return false;
    }
    level->rooms.back().things.push_back(thing);
    return true;
}

}  // namespace

Room* Level::findRoom(const std::string& map) {
    for (Room& room : rooms) {
        if (room.map == map) {
            return &room;
        }
    }
    return nullptr;
}

const Thing* Level::findStart(const Room** room) const {
    for (const Room& other : rooms) {
        for (const Thing& thing : other.things) {
            if (thing.type == THING_START) {
                *room = &other;
                return &thing;
            }
        }
    }
    return nullptr;
}

int Level::countThings(ThingType type) const {
    int count = 0;
    for (const Room& room : rooms) {
        for (const Thing& thing : room.things) {
            count += thing.type == type ? 1 : 0;
        }
    }
    return count;
}

const char* FindLack(const Level& level) {
    if (level.countThings(THING_START) == 0) {
        return "start";
    }
    switch (level.goal) {
    case GOAL_REACH:
        return level.countThings(THING_SPOT) == 0 ? "spot" : nullptr;
    case GOAL_COINS:
        return level.count < 1 || level.countThings(THING_COIN) < level.count ? "coins" : nullptr;
    case GOAL_ITEMS:
        return level.count < 1 || level.countThings(THING_ITEM) < level.count ? "items" : nullptr;
    case GOAL_DEFEAT:
        return level.countThings(THING_ENEMY) == 0 ? "enemies" : nullptr;
    case GOAL_SURVIVE:
        return level.time == 0 ? "time" : nullptr;
    default:
        return nullptr;
    }
}

std::string Write(const Level& level) {
    std::string text = std::string(MARK) + "\n";
    text += "name=" + level.name + "\nstory=" + level.story + "\ngoal=" + GOALS[level.goal] + "\n";
    text += "count=" + std::to_string(level.count) + "\ntime=" + std::to_string(level.time) + "\n";
    for (const Room& room : level.rooms) {
        text += "room=" + room.map + "\n";
        for (const Thing& thing : room.things) {
            char place[96];
            snprintf(place, sizeof(place), "%.2f %.2f %.2f %.1f", thing.x, thing.y, thing.z, thing.angle);
            text += std::string(TYPES[thing.type]) + "=" + place + (HasName(thing.type) ? " " + thing.name : "") + "\n";
        }
    }
    return text;
}

bool Read(const std::string& text, Level* level) {
    Level read;
    size_t lines = 0;
    for (size_t at = 0; at < text.size(); lines++) {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (lines == 0) {
            if (line != MARK) {
                return false;
            }
            continue;
        }
        if (line.empty()) {
            continue;
        }
        const size_t equals = line.find('=');
        if (equals == std::string::npos || lines > LINES_MAX || !ReadLine(line.substr(0, equals), line.substr(equals + 1), &read)) {
            return false;
        }
    }
    if (read.name.empty() || read.story.empty() || read.rooms.empty()) {
        return false;
    }
    *level = read;
    return true;
}

}  // namespace levels
}  // namespace pce
