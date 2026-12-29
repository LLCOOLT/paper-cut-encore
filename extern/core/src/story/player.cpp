#include "pcc/story.h"

#include <map>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <thread>
#include <utility>
#include <vector>

#include "path.h"

namespace pcc {
namespace story {
namespace {

struct Step {
    int line;
    std::vector<std::string> words;
    std::string text;
};

struct Pilot {
    bool on = false;
    std::vector<Step> steps;
    size_t current = 0;
    Step step;  // the current one, its conditions resolved
    int frame = 0;   // frames spent in the step
    int total = 0;
    bool isNew = true;
    int control = 0;  // frames in a row that the player has had control
    // walk_to
    std::string map;
    Vec3 last;
    int stuck = 0, tries = 0, scene = 0;
    bool fought = false;
    bool jumped = false;
    // messages
    const void* message = nullptr;
    int messageFrame = 0;
    int story = -1;
    std::string lastMap;
    World* world = nullptr;
    Options options;
    std::vector<PathPoint> path;
    size_t leg = 0;
    Blocked blocked;
    Vec3 pathTo;
    int pathFrame = 0;
    int jump = 0;
    int quiet = 0;   // frames without control, a message or a battle
    int phase = 0;  // of a step made of several
    std::chrono::steady_clock::time_point stepStart, saveStart;
    std::string enterMap;
    Vec3 enterFrom;  // where `enter` last had control beside its place
    bool isAtEntrance = false, isTaken = false;
    size_t jumps = 0;
    bool hadControl = false;
    int walkStory = 0;
    // steps that arrive while the game runs
    size_t liveRead = 0;  // how far their file has been read
    int liveLines = 0;
} s;

/** A step that failed while steps are still to come: the run goes on. */
struct StepFailed {};

bool HasControl() { return s.world->HasControl(nullptr); }
Vec3 GetPlayer() {
    Vec3 pos;
    s.world->GetPlayer(&pos);
    return pos;
}

[[noreturn]] void Fail(const std::string& why) {
    fprintf(stderr, "[pilot] FAIL line %d \"%s\": %s\n", s.steps[s.current].line, s.steps[s.current].text.c_str(), why.c_str());
    s.world->Describe("near");
    if (!s.options.live.empty()) {
        throw StepFailed();
    }
    s.world->End(5);
}

uint32_t GetButton(const std::string& name) {
    static const struct {
        const char* name;
        uint32_t button;
    } BUTTONS[] = {
        {"a", BUTTON_A}, {"b", BUTTON_B}, {"x", BUTTON_X}, {"y", BUTTON_Y}, {"l", BUTTON_L}, {"r", BUTTON_R}, {"z", BUTTON_Z},
        {"start", BUTTON_START}, {"dleft", BUTTON_LEFT}, {"dright", BUTTON_RIGHT}, {"dup", BUTTON_UP}, {"ddown", BUTTON_DOWN},
    };
    for (const auto& button : BUTTONS) {
        if (name == button.name) {
            return button.button;
        }
    }
    return 0;
}

Pad ParseKeys(const std::string& keys) {
    Pad pad;
    std::stringstream stream(keys);
    for (std::string key; std::getline(stream, key, '+');) {
        if (key == "left") {
            pad.x = -1.0f;
        } else if (key == "right") {
            pad.x = 1.0f;
        } else if (key == "up") {
            pad.y = 1.0f;
        } else if (key == "down") {
            pad.y = -1.0f;
        } else if (GetButton(key) != 0) {
            pad.buttons |= GetButton(key);
        } else if (key != "none") {
            Fail("no such key: " + key);
        }
    }
    return pad;
}

/** The stick that moves the player along (dx, dz) as the camera sees it. */
void Point(Pad* pad, float dx, float dz, float tilt) {
    float fx = 0.0f, fz = -1.0f;
    s.world->GetView(&fx, &fz);
    const float length = sqrtf(fx * fx + fz * fz);
    if (length < 0.001f) {
        fx = 0.0f;
        fz = -1.0f;
    } else {
        fx /= length;
        fz /= length;
    }
    pad->x = (dx * -fz + dz * fx) * tilt;
    pad->y = (dx * fx + dz * fz) * tilt;
}

bool IsNumber(const std::string& word) {
    char* end;
    strtod(word.c_str(), &end);
    return !word.empty() && *end == '\0';
}
double ToNumber(const std::vector<std::string>& w, size_t i, double other) { return i < w.size() && IsNumber(w[i]) ? atof(w[i].c_str()) : other; }

bool Compare(float value, const std::string& op, float with) {
    return op[0] == '>' ? value >= with : op[0] == '<' ? value <= with : op == "!=" ? value != with : value == with;
}

/** One coordinate of the place `name`; "npc:NAME" for a character, "d" its distance to the player. */
bool GetCoordinate(std::string name, char axis, float* out) {
    Vec3 pos;
    if (name == "mario") {
        if (!s.world->GetPlayer(&pos)) {
            return false;
        }
    } else {
        if (name.compare(0, 4, "npc:") == 0) {
            name = name.substr(4);
        }
        if (!s.world->FindPlace(name, &pos)) {
            return false;
        }
    }
    if (axis == 'd') {
        const Vec3 player = GetPlayer();
        *out = sqrtf((pos.x - player.x) * (pos.x - player.x) + (pos.z - player.z) * (pos.z - player.z));
    } else {
        *out = axis == 'x' ? pos.x : axis == 'y' ? pos.y : pos.z;
    }
    return true;
}

/** The conditions of `unless` and `if`. */
bool Holds(const std::string& condition) {
    std::stringstream stream(condition);
    std::string kind, name, rest;
    stream >> kind;
    const auto split = [&](const std::string& term, std::string* left, std::string* op, float* value) {
        const size_t at = term.find_first_of("<>=!");
        if (at == std::string::npos) {
            return false;
        }
        const size_t end = term.find_first_not_of("<>=!", at);
        *left = term.substr(0, at);
        *op = term.substr(at, end - at);
        *value = static_cast<float>(atof(term.c_str() + end));
        return true;
    };
    std::string left, op;
    float value = 0.0f, now = 0.0f;
    if (kind == "mario" || kind == "hit") {
        name = "mario";
        if (kind == "hit") {
            stream >> name;
        }
        stream >> rest;
        return split(rest, &left, &op, &value) && GetCoordinate(name, left[0], &now) && Compare(now, op, value);
    }
    if (kind == "punies") {
        stream >> rest;
        return s.world->GetPunies() >= atoi(rest.c_str());
    }
    if (kind == "gswf") {
        stream >> name;
        return s.world->GetFlag(name);
    }
    if (kind == "gsw") {
        stream >> rest;
        return split(rest, &left, &op, &value) && Compare(static_cast<float>(s.world->GetValue(left)), op, value);
    }
    if (kind == "story") {
        stream >> rest;
        return split("s" + rest, &left, &op, &value) && Compare(static_cast<float>(s.world->GetStory()), op, value);
    }
    if (kind == "map") {
        stream >> name;
        return name == s.world->GetMap();
    }
    Fail("no such condition: " + condition);
}

/** Every 30 frames the keys go down for one update. */
void PressNowAndThen(const std::string& keys, Pad* pad) {
    if (s.frame % 30 < s.world->GetFramesPerUpdate()) {
        *pad = ParseKeys(keys);
    }
}

enum Result { AGAIN, DONE, PASS };  // PASS: done without using the frame

Result Walk(const std::vector<std::string>& w, Pad* pad) {
    Vec3 pos;
    const bool isThere = s.world->GetPlayer(&pos);
    if (s.isNew) {
        s.map = s.world->GetMap();
        s.stuck = s.tries = s.scene = 0;
        s.path.clear();
        s.blocked.clear();
        s.pathFrame = -10000;
        s.jump = 0;
        s.hadControl = false;
        s.walkStory = s.world->GetStory();
        s.fought = false;
        if (isThere) {
            s.last = pos;
        }
    }
    if (s.map != s.world->GetMap()) {
        return DONE;
    }
    const bool isPoint = IsNumber(w[1]);
    bool stops = isPoint;
    int limit = 1800;
    bool runs = false;
    std::string name = isPoint ? "" : w[1];
    for (size_t i = isPoint ? 3 : 2; i < w.size(); i++) {
        if (w[i] == "stop") {
            stops = true;
        } else if (w[i] == "run") {
            runs = true;
        } else if (w[1] == "npc" || w[1] == "item") {
            if (name == w[1]) {
                name = w[i];
                stops = true;
            } else {
                limit = atoi(w[i].c_str());
            }
        } else if (IsNumber(w[i])) {
            limit = atoi(w[i].c_str());
        }
    }
    if (s.fought && (s.world->GetScreen() == SCREEN_BATTLE)) {
        s.frame -= s.world->GetFramesPerUpdate();
        return AGAIN;
    }
    if ((s.world->GetScreen() == SCREEN_BATTLE)) {
        s.fought = true;
        s.frame -= s.world->GetFramesPerUpdate();
        return AGAIN;
    }
    if (!isThere || !HasControl()) {
        // An event took the player on the way: the walk has done its job. After a battle, control is waited for.
        s.scene += s.world->GetFramesPerUpdate();
        if (!isPoint && !stops && s.hadControl) {
            // On the way to an exit: a short scene that changes nothing is waited for, and the walk goes on.
            s.frame -= s.world->GetFramesPerUpdate();
            return s.scene >= 3600 || s.world->GetStory() != s.walkStory ? DONE : AGAIN;
        }
        if (s.scene >= (s.fought ? 1200 : s.hadControl ? 40 : 600)) {
            return DONE;
        }
        return s.frame > limit + 1200 ? DONE : AGAIN;
    }
    s.scene = 0;
    s.hadControl = true;
    Vec3 to;
    if (isPoint) {
        to.x = static_cast<float>(atof(w[1].c_str()));
        to.y = pos.y;
        to.z = static_cast<float>(atof(w[2].c_str()));
    } else if (!s.world->FindPlace(name, &to)) {
        if (w[1] == "item") {
            return DONE;
        }
        Fail("no such place on this map: " + name);
    }
    const float dx = to.x - pos.x, dz = to.z - pos.z;
    const float length = sqrtf(dx * dx + dz * dz);
    if (stops && (length < 10.0f || (!isPoint && length < 60.0f && s.stuck > 0))) {
        return DONE;
    }
    if (s.frame > limit) {
        char text[200];
        snprintf(text, sizeof(text), "not reached in %d frames: player at %.0f %.0f %.0f, it at %.0f %.0f %.0f", limit, pos.x, pos.y,
                 pos.z, to.x, to.y, to.z);
        Fail(text);
    }
    // A new way when the target has moved, when a scene has moved the player, and when he got stuck.
    if (s.frame - s.pathFrame > 600 || hypotf(to.x - s.pathTo.x, to.z - s.pathTo.z) > 40.0f) {
        bool reaches = false;
        s.path = FindPath(s.world, pos, to, s.blocked, &reaches);
        s.leg = 0;
        s.pathTo = to;
        s.pathFrame = s.frame;
        if (!reaches && s.tries == 0) {
            const Vec3 end = s.path.empty() ? pos : s.path.back().at;
            fprintf(stderr, "[pilot] no way found to %.0f %.0f %.0f: as far as %.0f %.0f %.0f, then straight on\n", to.x, to.y, to.z, end.x, end.y, end.z);
        }
    }
    while (s.leg < s.path.size() && hypotf(s.path[s.leg].at.x - pos.x, s.path[s.leg].at.z - pos.z) < 12.0f && s.world->IsGrounded()) {
        s.leg++;
    }
    const bool isOnPath = s.leg < s.path.size();
    const Vec3 next = isOnPath ? s.path[s.leg].at : to;
    const float nx = next.x - pos.x, nz = next.z - pos.z, nextLength = hypotf(nx, nz);
    if (nextLength > 1.0f) {
        const bool slows = isOnPath ? nextLength < 25.0f : stops && length < 60.0f;
        Point(pad, nx / nextLength, nz / nextLength, slows ? 0.55f + nextLength / 130.0f : 1.0f);
    }
    (void)runs;
    if (isOnPath && s.path[s.leg].jumps && next.y > pos.y + 8.0f && nextLength < 30.0f && s.jump == 0) {
        s.jump = 40;
    }
    if (s.frame % 20 < s.world->GetFramesPerUpdate() && !s.isNew) {
        const float moved = fabsf(pos.x - s.last.x) + fabsf(pos.z - s.last.z);
        s.stuck = moved < 6.0f ? s.stuck + 1 : 0;
        s.last = pos;
        if (s.stuck == 1 && s.jump == 0) {
            s.jump = 40;
        } else if (s.stuck >= 3) {
            // Something that is not in the map's own collision is here: around it.
            s.tries++;
            s.stuck = 0;
            if (nextLength > 1.0f) {
                s.blocked.push_back({pos.x + nx / nextLength * 20.0f, pos.z + nz / nextLength * 20.0f});
            }
            s.pathFrame = -10000;
        }
    }
    if (s.jump > 0) {
        s.jump -= s.world->GetFramesPerUpdate();
        if (s.jump > 20) {
            pad->buttons |= BUTTON_A;
        }
    }
    return AGAIN;
}

/** jump_to X Z, and each jump of run_jump. */
Result Jump(const std::vector<std::string>& w, Pad* pad) {
    Vec3 pos;
    const bool isThere = s.world->GetPlayer(&pos);
    if (!isThere || !HasControl()) {
        return s.frame > 300 ? DONE : AGAIN;
    }
    const float dx = static_cast<float>(atof(w[1].c_str())) - pos.x, dz = static_cast<float>(atof(w[2].c_str())) - pos.z;
    const float length = sqrtf(dx * dx + dz * dz);
    if (s.isNew) {
        s.jumped = false;
    }
    if (length > 8.0f) {
        Point(pad, dx / length, dz / length, 1.0f);
    }
    if (s.frame >= 4 && s.frame < 30) {
        pad->buttons |= BUTTON_A;
    }
    s.jumped = s.jumped || !s.world->IsGrounded();
    return (s.jumped && s.frame > 12 && s.world->IsGrounded()) || s.frame > ToNumber(w, 3, 150) ? DONE : AGAIN;
}

/** run_jump X1 [X2 ...]: a run along x with a full jump at each X; "X>L" lets go of the stick in the air at L. */
Result RunJump(const std::vector<std::string>& w, Pad* pad) {
    if (s.isNew) {
        s.jumps = 0;
        s.jumped = false;
    }
    Vec3 pos;
    if (!s.world->GetPlayer(&pos) || !HasControl()) {
        return s.frame > 3000 ? DONE : AGAIN;
    }
    const auto start = [&](size_t i) { return static_cast<float>(atof(w[i + 1].c_str())); };
    const float side = start(0) >= pos.x || (s.jumps > 0 && w.size() > 2 && start(1) > start(0)) ? 1.0f : -1.0f;
    if (s.isNew) {
        s.last.y = side;
    }
    const float way = s.last.y;
    const bool isGrounded = s.world->IsGrounded();
    if (s.jumped && isGrounded) {
        s.jumped = false;
        if (s.jumps >= w.size() - 1) {
            return DONE;
        }
    }
    Point(pad, way, 0.0f, 1.0f);
    if (!s.jumped && s.jumps < w.size() - 1 && isGrounded && (pos.x - start(s.jumps)) * way >= 0.0f) {
        s.jumps++;
        s.phase = s.frame;
        pad->buttons |= BUTTON_A;
    } else if (s.jumps > 0 && s.frame - s.phase < 30) {
        pad->buttons |= BUTTON_A;
        s.jumped = s.jumped || !isGrounded;
    }
    if (s.jumped) {
        const size_t cut = w[s.jumps].find('>');
        if (cut != std::string::npos && (pos.x - static_cast<float>(atof(w[s.jumps].c_str() + cut + 1))) * way >= 0.0f) {
            pad->x = pad->y = 0.0f;
        }
    }
    return s.frame > 3000 ? DONE : AGAIN;
}

/** One frame of the step `step`. */
Result Run(const Step& step, Pad* pad) {
    const std::vector<std::string>& w = step.words;
    const std::string& command = w[0];
    const auto need = [&](size_t count) {
        if (w.size() <= count) {
            Fail("too few words");
        }
    };
    // A wait that must be met within its limit.
    const auto wait = [&](bool isMet, double limit) {
        if (isMet) {
            return DONE;
        }
        // A map or a file needs its time from the disk, however fast the game runs: no step fails within 20 real seconds.
        if (s.frame > limit && std::chrono::steady_clock::now() - s.stepStart > std::chrono::seconds(20)) {
            Fail("not met in time");
        }
        return AGAIN;
    };
    if (command == "wait") {
        need(1);
        return s.frame >= atoi(w[1].c_str()) ? PASS : AGAIN;
    }
    if (command == "press" || command == "hold") {
        need(1);
        const int length = command == "press" ? s.world->GetFramesPerUpdate() * 2 : static_cast<int>(ToNumber(w, 2, 2));
        if (s.frame < length) {
            *pad = ParseKeys(w[1]);
        }
        return s.frame >= length + (command == "press" ? 2 : 0) ? (command == "press" ? DONE : PASS) : AGAIN;
    }
    if (command == "stick") {
        need(3);
        if (s.frame >= atoi(w[3].c_str())) {
            return PASS;
        }
        if (w.size() > 4) {
            *pad = ParseKeys(w[4]);
        }
        pad->x = static_cast<float>(atof(w[1].c_str())) / 100.0f;
        pad->y = static_cast<float>(atof(w[2].c_str())) / 100.0f;
        return AGAIN;
    }
    if (command == "walk_to") {
        need(1);
        return Walk(w, pad);
    }
    if (command == "jump_to") {
        need(2);
        return Jump(w, pad);
    }
    if (command == "where") {
        std::string what = w.size() > 1 ? w[1] : "";
        for (size_t i = 2; i < w.size(); i++) {
            what += " " + w[i];
        }
        s.world->Describe(what);
        return PASS;
    }
    if (command == "press_until_control") {
        need(1);
        if (s.isNew) {
            s.control = 0;
        }
        if (HasControl()) {
            return wait(s.control >= 60, 1e9);
        }
        PressNowAndThen(w[1], pad);
        return wait(false, ToNumber(w, 2, 3600));
    }
    if (command == "press_until_story" || command == "wait_story") {
        const size_t at = command == "wait_story" ? 1 : 2;
        need(at);
        const bool isMet = s.world->GetStory() >= atoi(w[at].c_str());
        if (at == 2 && !isMet) {
            PressNowAndThen(w[1], pad);
        }
        return wait(isMet, ToNumber(w, at + 1, 3600));
    }
    if (command == "press_until_map" || command == "wait_map") {
        const size_t at = command == "wait_map" ? 1 : 2;
        need(at);
        const bool isMet = w[at] == s.world->GetMap() && s.world->GetScreen() == SCREEN_FIELD;
        if (at == 2 && !isMet) {
            PressNowAndThen(w[1], pad);
        }
        return wait(isMet, ToNumber(w, at + 1, 3600));
    }
    if (command == "press_until_seq" || command == "wait_seq") {
        const size_t at = command == "wait_seq" ? 1 : 2;
        need(at);
        const int wanted = atoi(w[at].c_str());
        const Screen screen = s.world->GetScreen();
        const bool isMet = wanted == 1   ? screen == SCREEN_TITLE
                           : wanted == 2 ? screen == SCREEN_FIELD
                           : wanted == 4 ? screen == SCREEN_BATTLE || (w.back() == "fought" && s.fought)
                                         : screen == SCREEN_FILE_SELECT;
        if (at == 2 && !isMet) {
            PressNowAndThen(w[1], pad);
        }
        return wait(isMet, ToNumber(w, at + 1, 3600));
    }
    if (command == "until") {
        // Paper Cut's conditions; what can be asked of any engine: the hammer (or anything else) is over with control.
        return wait(s.control >= 10 && s.frame >= 10, ToNumber(w, w.size() - 1, 3600));
    }
    if (command == "wait_punies") {
        // Until N Punies follow Mario; on after MAX frames all the same, as they may be fewer for good.
        need(1);
        const bool isMet = s.world->GetPunies() >= atoi(w[1].c_str());
        if (isMet || s.frame > ToNumber(w, 2, 1800)) {
            fprintf(stderr, "[pilot] punies: %d follow\n", s.world->GetPunies());
            return DONE;
        }
        return AGAIN;
    }
    if (command == "dance") {
        // dance [MAX]: each button that the game asks for, pressed once, until the map is another one.
        if (s.isNew) {
            s.phase = 0;
            s.enterMap = s.world->GetMap();
        }
        const unsigned prompt = s.world->GetPrompt();
        if (prompt == 0) {
            s.phase = 0;
        } else {
            if (s.phase == 0) {
                s.phase = s.frame + 1;
                fprintf(stderr, "[pilot] prompt: buttons %x\n", prompt);
            }
            if (s.frame - s.phase < 4) {
                pad->buttons |= prompt;
            }
        }
        return wait(s.world->GetMap() != s.enterMap, ToNumber(w, 1, 36000));
    }
    if (command == "wave_dodge") {
        // wave_dodge PREFIX X ZFROM ZTO [MAX]: east to X past moving hazards, the objects PREFIX1 to PREFIX31,
        // between ZFROM and ZTO: a search over the ways of the next moments, where the hazards will be and where
        // the floor is no higher than here; replanned every few frames.
        need(4);
        // Where each was when it last moved and its way a frame: not every frame of ours moves them.
        struct Seen { Vec3 at, step; int frame; bool isMoving; };
        static std::map<int, Seen> seen;
        static float pace = 0.0f;  // theirs, the last seen
        if (s.isNew) {
            s.phase = 0;
            seen.clear();
        }
        const float target = static_cast<float>(atof(w[2].c_str()));
        const float zFrom = static_cast<float>(atof(w[3].c_str())), zTo = static_cast<float>(atof(w[4].c_str()));
        static float holdX = 0.0f, holdZ = 0.0f;
        static std::map<int, bool> floors;
        if (s.isNew) {
            holdX = holdZ = 0.0f;
            floors.clear();
        }
        if (s.world->GetScreen() != SCREEN_FIELD) {
            return wait(false, ToNumber(w, 5, 9000));
        }
        const Vec3 me = GetPlayer();
        struct Hazard { Vec3 at, step; };
        std::vector<Hazard> hazards;
        for (int i = 1; i <= 31; i++) {
            Vec3 at;
            if (!s.world->FindPlace(w[1] + std::to_string(i), &at) || at.y <= -500.0f) {
                seen.erase(i);
                continue;
            }
            const auto before = seen.find(i);
            if (before == seen.end() || fabsf(at.x - before->second.at.x) >= 60.0f) {
                seen[i] = {at, {0.0f, 0.0f, 0.0f}, s.frame, false};
                continue;
            }
            Seen& one = before->second;
            if (fabsf(at.x - one.at.x) > 0.01f && s.frame > one.frame) {
                const float n = static_cast<float>(s.frame - one.frame);
                one.step = {(at.x - one.at.x) / n, (at.y - one.at.y) / n, (at.z - one.at.z) / n};
                one.at = at;
                one.frame = s.frame;
                one.isMoving = true;
                pace = fabsf(one.step.x);
            }
            if (one.isMoving) {
                hazards.push_back({at, one.step});
            }
        }
        if (!HasControl()) {
            // Hit (he may be thrown past the target): say by what, and wait until he is put back.
            if (s.phase == 0) {
                s.phase = 1;
                for (const Hazard& h : hazards) {
                    if (fabsf(h.at.x - me.x) < 150.0f) {
                        fprintf(stderr, "[pilot] wave_dodge: stopped at %.0f %.0f, one at %+.0f %+.0f, speed %.2f\n", me.x, me.z,
                                h.at.x - me.x, h.at.z - me.z, h.step.x);
                    }
                }
            }
            return wait(false, ToNumber(w, 5, 9000));
        }
        s.phase = 0;
        if (me.x >= target) {
            return DONE;
        }
        constexpr int STEP = 8, DEPTH = 45, BEAM = 500;
        if (s.frame % STEP == 0) {
            const float speed = pace > 0.0f ? 1.1f * pace : 2.0f, cell = speed * STEP / 2.0f;
            const auto isOpen = [&](float x, float z) {
                if (z < zFrom || z > zTo) {
                    return false;
                }
                const int key = static_cast<int>(floorf(x / cell)) * 4096 + static_cast<int>(floorf(z / cell));
                const auto found = floors.find(key);
                if (found != floors.end()) {
                    return found->second;
                }
                float y = 0.0f;
                const bool open = s.world->GetFloor({x, me.y + 100.0f, z}, 300.0f, &y) && y < me.y + 20.0f;
                floors[key] = open;
                return open;
            };
            const auto isHit = [&](float x, float z, int t) {
                for (const Hazard& h : hazards) {
                    const float dx = h.at.x + h.step.x * t - x, dz = h.at.z + h.step.z * t - z;
                    if (dx >= -34.0f && dx <= 74.0f && dz >= -38.0f && dz <= 58.0f) {
                        return true;
                    }
                }
                return false;
            };
            struct Way { float x, z, firstX, firstZ; };
            std::vector<Way> ways{{me.x, me.z, 0.0f, 0.0f}}, next;
            Way best = ways[0];
            bool isReached = false;
            for (int depth = 0; depth < DEPTH && !isReached && !ways.empty(); depth++) {
                next.clear();
                std::map<int, bool> taken;
                for (const Way& way : ways) {
                    for (int move = 0; move < 9 && !isReached; move++) {
                        float mx = static_cast<float>(move % 3 - 1), mz = static_cast<float>(move / 3 - 1);
                        const float length = mx != 0.0f && mz != 0.0f ? 0.7071f : 1.0f;
                        mx *= length;
                        mz *= length;
                        const float x = way.x + mx * speed * STEP, z = way.z + mz * speed * STEP;
                        const int key = static_cast<int>(floorf(x / cell)) * 4096 + static_cast<int>(floorf(z / cell));
                        if (taken.count(key) || ((mx != 0.0f || mz != 0.0f) && !isOpen(x, z))) {
                            continue;
                        }
                        bool isClear = true;
                        for (int f = 2; f <= STEP && isClear; f += 2) {
                            isClear = !isHit(way.x + mx * speed * f, way.z + mz * speed * f, depth * STEP + f);
                        }
                        if (!isClear) {
                            continue;
                        }
                        taken[key] = true;
                        next.push_back({x, z, depth == 0 ? mx : way.firstX, depth == 0 ? mz : way.firstZ});
                        if (x >= target) {
                            best = next.back();
                            isReached = true;
                        }
                    }
                }
                if (next.size() > BEAM) {
                    std::nth_element(next.begin(), next.begin() + BEAM, next.end(),
                                     [](const Way& a, const Way& b) { return a.x > b.x; });
                    next.resize(BEAM);
                }
                if (!next.empty() && !isReached) {
                    best = *std::max_element(next.begin(), next.end(), [](const Way& a, const Way& b) { return a.x < b.x; });
                }
                ways.swap(next);
            }
            holdX = best.firstX;
            holdZ = best.firstZ;
        }

        if (holdX != 0.0f || holdZ != 0.0f) {
            Point(pad, holdX, holdZ, 1.0f);
        }
        return wait(false, ToNumber(w, 5, 9000));
    }
    if (command == "wait_flag") {
        // wait_flag FLAG [MAP] [MAX]: until the flag is set, or MAP is the map (a fight that was lost).
        need(1);
        const bool isMet = s.world->GetFlag(w[1]) || (w.size() > 2 && w[2] == s.world->GetMap());
        return wait(isMet, IsNumber(w.back()) ? atoi(w.back().c_str()) : 3600);
    }
    if (command == "wait_hit" || command == "wait_npc") {
        need(4);
        float now = 0.0f;
        if (!GetCoordinate(w[1], w[2][0], &now)) {
            Fail("no such object: " + w[1]);
        }
        return wait(Compare(now, w[3], static_cast<float>(atof(w[4].c_str()))), 3600);
    }
    if (command == "wait_y") {
        need(1);
        return wait(GetPlayer().y >= atof(w[1].c_str()), ToNumber(w, 2, 3600));
    }
    if (command == "story") {
        need(1);
        s.world->SetStory(atoi(w[1].c_str()));
        return PASS;
    }
    if (command == "flag") {
        need(1);
        s.world->SetFlag(w[1], true);
        return PASS;
    }
    if (command == "give") {
        need(1);
        s.world->Give(w[1]);
        return PASS;
    }
    if (command == "coins") {
        need(1);
        s.world->AddCoins(atoi(w[1].c_str()));
        return PASS;
    }
    if (command == "party" || command == "swap_to") {
        // party: the partner joins if it has not yet; both: it is out afterwards.
        need(1);
        const int partner = atoi(w[1].c_str());
        if (command == "party" && s.isNew) {
            s.world->AddPartner(partner);
        }
        const bool isOut = s.world->GetPartner() == partner;
        if (!isOut && HasControl() && s.frame % 120 < s.world->GetFramesPerUpdate()) {
            s.world->SwapTo(partner);
        }
        return wait(isOut && s.control >= 10, ToNumber(w, 2, 1200));
    }
    if (command == "swim_to") {
        // swim_to X Y [MAX] [stop] [fire NAME[,NAME]]: under water in a side view: along to X, a stroke (A) whenever the
        // player has sunk below Y. With fire, B is held while one of these characters is a little ahead. Water carries
        // him on for seconds: with stop, he is brought to rest at X.
        need(2);
        if (s.isNew) {
            s.enterMap = s.world->GetMap();
            s.phase = s.jump = 0;
            s.enterFrom = GetPlayer();
        }
        if (s.world->GetMap() != s.enterMap) {
            return DONE;
        }
        const Vec3 me = GetPlayer();
        const float speed = me.x - s.enterFrom.x;  // (a frame's way)
        s.enterFrom = me;
        if (!HasControl()) {
            s.phase = s.jump = 0;
            return wait(false, 1e9);
        }
        const bool isStop = std::find(w.begin(), w.end(), "stop") != w.end();
        const float x = static_cast<float>(atof(w[1].c_str())), y = static_cast<float>(atof(w[2].c_str()));
        if (fabsf(x - me.x) < 10.0f && (!isStop || fabsf(speed) < 0.2f)) {
            return DONE;
        }
        const float side = x > me.x ? 1.0f : -1.0f;
        bool isAhead = false;
        if (w.size() > 4 && w[w.size() - 2] == "fire") {
            std::stringstream names(w.back());
            for (std::string name; std::getline(names, name, ',');) {
                Vec3 foe;
                if (s.world->FindPlace(name, &foe)) {
                    const float ahead = (foe.x - me.x) * side;
                    isAhead = isAhead || (ahead > 0.0f && ahead < 120.0f && fabsf(foe.y - me.y) < 60.0f);
                }
            }
        }
        // A breath of a second at most, then half a second in which he moves on.
        if (s.jump == 0 && isAhead) {
            s.jump = s.frame + 1;
        } else if (s.jump != 0 && s.frame - s.jump > 90) {
            s.jump = 0;
        }
        if (s.jump != 0 && s.frame - s.jump <= 60) {
            pad->buttons |= BUTTON_B;
            return AGAIN;
        }
        // To stop there: no faster than can be braked on the way that is left.
        const bool isFast = isStop && speed * side > 0.3f * sqrtf(fabsf(x - me.x));
        Point(pad, isFast ? -side : side, 0.0f, 1.0f);
        if (s.phase == 0 || s.frame - s.phase >= 18) {
            if (me.y < y) {
                s.phase = s.frame + 1;
                pad->buttons |= BUTTON_A;
            }
        }
        return wait(false, ToNumber(w, 3, 3600));
    }
    if (command == "run_jump") {
        need(1);
        return RunJump(w, pad);
    }
    if (command == "talk" || command == "use") {
        // To a character or an object, then A until something comes of it.
        need(1);
        if (s.isNew) {
            s.phase = 0;
        }
        Message message;
        if (s.phase != 0 && (!HasControl() || s.world->GetMessage(&message))) {
            return DONE;
        }
        if (s.phase == 0) {
            const Result result = Walk({"walk_to", w[1], "stop", w.size() > 2 ? w[2] : "1800"}, pad);
            if (result != AGAIN) {
                s.phase = s.frame + 1;
            }
            return AGAIN;
        }
        Vec3 to;
        const Vec3 pos = GetPlayer();
        const int since = s.frame - s.phase;
        if (since < 12 && s.world->FindPlace(w[1], &to)) {
            const float length = hypotf(to.x - pos.x, to.z - pos.z);
            if (length > 1.0f) {
                Point(pad, (to.x - pos.x) / length, (to.z - pos.z) / length, 0.7f);  // turned to it
            }
        } else if (since % 40 < 4) {
            pad->buttons |= BUTTON_A;
        }
        return since > 400 ? wait(false, 0) : AGAIN;
    }
    if (command == "enter") {
        // Through an exit, a door or down a pipe, until the map is another or a pipe has led elsewhere on the same one.
        need(1);
        if (s.isNew) {
            s.phase = 0;
            s.isAtEntrance = s.isTaken = false;
            s.enterMap = s.world->GetMap();
        }
        if (s.world->GetMap() != s.enterMap) {
            return DONE;
        }
        if (s.phase == 0) {
            const Result result = Walk({"walk_to", w[1], "stop", w.size() > 2 ? w[2] : "2400"}, pad);
            if (result != AGAIN) {
                s.phase = s.frame + 1;
            }
            return AGAIN;
        }
        if (!HasControl()) {
            // On the way. What lies at the other end may be picked up on arrival: its notice wants a fresh A.
            s.isTaken = s.isTaken || s.isAtEntrance;
            Message message;
            if (s.quiet > 120 && !s.world->GetMessage(&message)) {
                PressNowAndThen("a", pad);
            }
            return wait(false, 1e9);
        }
        if (s.isTaken) {
            const Vec3 now = GetPlayer();
            const float dx = now.x - s.enterFrom.x, dy = now.y - s.enterFrom.y, dz = now.z - s.enterFrom.z;
            if (dx * dx + dy * dy + dz * dz > 60.0f * 60.0f) {
                return s.control >= 10 ? DONE : AGAIN;
            }
            s.isTaken = false;
        }
        // On a pipe: down. Before a door: A. At the edge of the map: further on.
        const int since = (s.frame - s.phase) % 360;
        Vec3 to;
        const Vec3 pos = GetPlayer();
        const float length = s.world->FindPlace(w[1], &to) ? hypotf(to.x - pos.x, to.z - pos.z) : 0.0f;
        const bool isAbove = s.world->FindPlace(w[1], &to) && to.y > pos.y + 8.0f;
        s.isAtEntrance = length < 30.0f;
        s.enterFrom = pos;
        if (isAbove && length < 100.0f) {
            // A pipe that stands higher than the player: up onto it.
            if (length > 3.0f) {
                Point(pad, (to.x - pos.x) / length, (to.z - pos.z) / length, length < 30.0f ? 0.4f + length / 50.0f : 1.0f);
            }
            if (since % 60 < 24) {
                pad->buttons |= BUTTON_A;
            }
        } else if (length < 30.0f && strcmp(s.world->GetName(), "encore") == 0) {
            // The remake takes a pipe by the button, where the GameCube game wants the stick down.
            // To its middle first, then still for a moment, then A.
            if (since % 120 < 60) {
                if (length > 6.0f) {
                    Point(pad, (to.x - pos.x) / length, (to.z - pos.z) / length, 0.35f);
                }
            } else if (since % 60 >= 30 && since % 60 < 34 && s.world->IsGrounded()) {
                pad->buttons |= BUTTON_A;
            }
        } else if (since < 60) {
            pad->y = -1.0f;
        } else if (length > 1.0f) {
            Point(pad, (to.x - pos.x) / length, (to.z - pos.z) / length, 1.0f);
            if (since >= 180 && since % 40 < 4) {
                pad->buttons |= BUTTON_A;
            }
        }
        return wait(false, s.phase + 1200);
    }
    if (command == "shot") {
        fprintf(stderr, "[pilot] shot %s at frame %d\n", w.size() > 1 ? w[1].c_str() : "", s.total);
        return PASS;
    }
    if (command == "save") {
        // A disk needs its time, however fast the game runs: this limit is in real seconds.
        const auto now = std::chrono::steady_clock::now();
        if (s.isNew) {
            s.world->Save();
            s.saveStart = now;
            return AGAIN;
        }
        return wait(!s.world->IsSaving(), now - s.saveStart < std::chrono::seconds(120) ? 1e9 : 0);
    }
    if (command == "end") {
        fprintf(stderr, "[pilot] END map=%s story=%d frames=%d\n", s.world->GetMap().c_str(), s.world->GetStory(), s.total);
        s.world->End(0);
    }
    Fail("a step this player does not know");
}

/** Reads the next message for the player: A when a window waits for it. */
void AnswerMessages(Pad* pad) {
    Message message;
    if (!s.options.readsMessages || pad->buttons != 0) {
        return;
    }
    if (!s.world->GetMessage(&message)) {
        s.message = nullptr;
        return;
    }
    {
        const bool isSelect = message.isChoice;
        if (s.message != message.id) {
            s.message = message.id;
            s.messageFrame = 0;
        if (!message.isChoice) {
            fprintf(stderr, "[pilot]   frame %d: message %s\n", s.total, message.label.c_str());
        }
        }
        const int frame = s.messageFrame;
        s.messageFrame += s.world->GetFramesPerUpdate();
        int option = 0;
        if (isSelect) {
            std::stringstream rules(s.options.choices);
            for (std::string rule; std::getline(rules, rule, ',');) {
                const size_t colon = rule.rfind(':');
                const std::string label = rule.substr(0, colon);
                if (colon != std::string::npos && (label == "*" || message.label.find(label) != std::string::npos)) {
                    option = atoi(rule.c_str() + colon + 1);
                    break;
                }
            }
            if (frame == 0) {
                fprintf(stderr, "[pilot] choice '%s': option %d\n", message.label.c_str(), option);
            }
            // The window opens, the cursor moves down one row every 12 frames, then A, and again if nothing came of it.
            const int at = (frame - 30) % 240;
            if (frame >= 30 && message.cursor >= 0) {
                if (message.cursor != option) {
                    pad->x = 0.0f;
                    pad->y = at % 12 < 4 ? (message.cursor < option ? -1.0f : 1.0f) : 0.0f;
                    // Answers side by side.
                    if (frame > 200) {
                        std::swap(pad->x, pad->y);
                        pad->x = -pad->x;
                    }
                } else if (at % 24 < 4) {
                    pad->buttons |= BUTTON_A;
                }
            } else if (frame >= 30 && at < option * 12) {
                pad->y = at % 12 < 4 ? -1.0f : 0.0f;
                pad->x = 0.0f;
            } else if (frame >= 30 && at >= option * 12 + 6 && at < option * 12 + 10) {
                pad->buttons |= BUTTON_A;
            }
        } else if (frame % 12 < s.world->GetFramesPerUpdate()) {
            pad->buttons |= BUTTON_A;
        }
    }
}

/** Adds one line of a script to the steps; a comment or an empty line adds none. */
void AddStep(int number, const std::string& line) {
    const size_t comment = line.find('#');
    std::string text = comment == std::string::npos ? line : line.substr(0, comment);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\r' || text.back() == '\t')) {
        text.pop_back();
    }
    Step step = {number, {}, text};
    std::stringstream words(text);
    for (std::string word; words >> word;) {
        step.words.push_back(word);
    }
    if (!step.words.empty()) {
        s.steps.push_back(step);
    }
}

bool Load(const char* path) {
    std::ifstream file(path);
    if (!file) {
        fprintf(stderr, "[pilot] FAIL: no script %s\n", path);
        return false;
    }
    int number = 0;
    for (std::string line; std::getline(file, line);) {
        AddStep(++number, line);
    }
    s.on = true;
    fprintf(stderr, "[pilot] %s: %d steps\n", path, static_cast<int>(s.steps.size()));
    return true;
}

/** Holds the game still until its file of live steps has new whole lines, and adds those. Ends it after 15 minutes. */
void WaitForSteps() {
    s.world->SetPad(Pad());
    fprintf(stderr, "[pilot] LIVE %d lines done\n", s.liveLines);
    fflush(stderr);
    for (int waited = 0; waited < 15 * 60 * 20; waited++) {
        std::ifstream file(s.options.live, std::ios::binary);
        std::stringstream all;
        all << file.rdbuf();
        const std::string text = all.str();
        const size_t end = text.rfind('\n');
        if (end != std::string::npos && end >= s.liveRead) {
            std::stringstream lines(text.substr(s.liveRead, end + 1 - s.liveRead));
            s.liveRead = end + 1;
            for (std::string line; std::getline(lines, line);) {
                AddStep(++s.liveLines, line);
            }
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    fprintf(stderr, "[pilot] LIVE no more steps came\n");
    s.world->End(6);
}

/** Resolves `unless COND; STEP`, `if COND; STEP`, `on_map NAME STEP`, and `@NAME STEP`; an empty step is passed over. */
Step Resolve(Step step) {
    while (!step.words.empty() && (step.words[0] == "unless" || step.words[0] == "if" || step.words[0] == "on_map" || step.words[0][0] == '@')) {
        const size_t first = step.text.find_first_not_of(" \t");
        step.text = first == std::string::npos ? "" : step.text.substr(first);
        size_t cut;
        bool take;
        if (step.words[0][0] == '@') {
            take = step.words[0].substr(1) == s.world->GetName();
            cut = step.words[0].size() + step.text.find('@');
        } else if (step.words[0] == "on_map") {
            take = step.words.size() > 1 && step.words[1] == s.world->GetMap();
            cut = step.text.find(step.words[1]) + step.words[1].size();
        } else {
            cut = step.text.find(';');
            if (cut == std::string::npos) {
                Fail("no ';'");
            }
            const size_t from = step.text.find(' ');
            take = Holds(step.text.substr(from + 1, cut - from - 1)) == (step.words[0] == "if");
            cut++;
        }
        step.text = take ? step.text.substr(cut) : "";
        step.words.clear();
        std::stringstream words(step.text);
        for (std::string word; words >> word;) {
            step.words.push_back(word);
        }
    }
    return step;
}

/** Takes the steps of one frame: up to one that needs another frame. */
void TakeSteps(int update, Pad* pad) {
    for (int guard = 0; guard < 1000; guard++) {
        if (s.current >= s.steps.size() && !s.options.live.empty()) {
            WaitForSteps();
            continue;
        }
        if (s.current >= s.steps.size()) {
            fprintf(stderr, "[pilot] END map=%s story=%d frames=%d (no end step)\n", s.world->GetMap().c_str(), s.world->GetStory(), s.total);
            s.world->End(0);
        }
        if (s.isNew) {
            s.step = Resolve(s.steps[s.current]);
            s.frame = 0;
            s.stepStart = std::chrono::steady_clock::now();
            if (!s.step.words.empty() && s.step.words[0] != "where") {
                fprintf(stderr, "[pilot] frame %d: %s\n", s.total, s.step.text.c_str());
            }
        }
        const Result result = s.step.words.empty() ? PASS : Run(s.step, pad);
        s.isNew = result != AGAIN;
        if (result == AGAIN) {
            s.frame += update;
            break;
        }
        if (!s.options.live.empty()) {
            fprintf(stderr, "[pilot] passed: %s\n", s.steps[s.current].text.c_str());
        }
        s.current++;
        if (result == DONE) {
            break;
        }
        *pad = Pad();
    }
}

}  // namespace

bool Start(World* world, const Options& options) {
    s.world = world;
    s.options = options;
    return Load(options.script.c_str());
}

void Frame() {
    if (!s.on) {
        return;
    }
    const int update = s.world->GetFramesPerUpdate();
    s.total += update;
    const std::string map = s.world->GetMap();
    if (!map.empty() && (s.world->GetStory() != s.story || s.lastMap != map)) {
        s.story = s.world->GetStory();
        s.lastMap = map;
        fprintf(stderr, "[pilot] frame %d: map %s, story %d\n", s.total, map.c_str(), s.story);
    }
    s.control = HasControl() ? s.control + update : 0;
    // A long time without anything for the player: what is the game doing?
    Message waiting;
    s.quiet = map.empty() || s.control > 0 || s.world->GetScreen() == SCREEN_BATTLE || s.world->GetMessage(&waiting) ? 0 : s.quiet + update;
    if (s.quiet == 1500 || s.quiet == 6000) {
        fprintf(stderr, "[pilot] frame %d: nothing for the player for %d frames\n", s.total, s.quiet);
        s.world->Describe("scripts");
    }
    if (s.options.leavesBattles && s.world->GetScreen() == SCREEN_BATTLE) {
        // The steps' limits stand still meanwhile.
        s.fought = true;
        s.world->ClearPad();
        return;
    }
    Pad pad;
    try {
        TakeSteps(update, &pad);
    } catch (const StepFailed&) {
        // The steps after it were meant for where it would have led.
        s.current = s.steps.size();
        s.isNew = true;
        s.phase = 0;
        s.jump = 0;
        s.path.clear();
        pad = Pad();
    }
    AnswerMessages(&pad);
    const float length = sqrtf(pad.x * pad.x + pad.y * pad.y);
    if (length > 1.0f) {
        pad.x /= length;
        pad.y /= length;
    }
    s.world->SetPad(pad);
}

}  // namespace story
}  // namespace pcc
