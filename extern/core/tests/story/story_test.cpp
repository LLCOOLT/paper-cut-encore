#include "pcc/story.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

#include "check.h"

using namespace pcc::story;
namespace fs = std::filesystem;

namespace {

struct ScriptEnded {
    int code = 0;
};

class MockWorld : public World {
public:
    std::string map = "gor_00";
    int story = 10;
    Vec3 pos = {0.0f, 0.0f, 0.0f};
    std::map<std::string, bool> flags;
    std::map<std::string, int> values;
    int coins = 0;
    int partner = 0;
    std::string lastItem;
    Pad lastPad;
    int sawHoldA = 0;
    bool hasMessage = false;
    int msgDismissFrames = 0;
    int clearsWall = 0;

    const char* GetName() override { return "mock"; }
    int GetFramesPerUpdate() override { return 1; }
    [[noreturn]] void End(int code) override { throw ScriptEnded{code}; }

    Screen GetScreen() override { return SCREEN_FIELD; }
    std::string GetMap() override { return map; }
    int GetStory() override { return story; }
    void SetStory(int s) override { story = s; }

    bool HasControl(const char**) override { return !hasMessage; }
    bool GetPlayer(Vec3* p) override {
        *p = pos;
        return true;
    }
    bool IsGrounded() override { return true; }
    void GetView(float* x, float* z) override {
        *x = 0.0f;
        *z = -1.0f;
    }
    bool FindPlace(const std::string&, Vec3*) override { return false; }
    bool GetFloor(const Vec3& from, float, float* y) override {
        if (from.z < -200.0f || from.z > 200.0f || from.x < -200.0f || from.x > 200.0f) {
            return false;
        }
        *y = 0.0f;
        return true;
    }
    bool IsClear(const Vec3& from, const Vec3& to) override {
        // Wall segment blocking x in [25, 35], z in [-40, 40]: forces pathfinding around it.
        const float minX = std::fmin(from.x, to.x), maxX = std::fmax(from.x, to.x);
        const float minZ = std::fmin(from.z, to.z), maxZ = std::fmax(from.z, to.z);
        if (maxX >= 25.0f && minX <= 35.0f && maxZ >= -40.0f && minZ <= 40.0f) {
            clearsWall++;
            return false;
        }
        return true;
    }

    bool GetFlag(const std::string& name) override { return flags[name]; }
    void SetFlag(const std::string& name, bool value) override { flags[name] = value; }
    int GetValue(const std::string& name) override { return values[name]; }
    void Give(const std::string& item) override { lastItem = item; }
    void AddCoins(int count) override { coins += count; }
    int GetPartner() override { return partner; }
    void AddPartner(int p) override { partner = p; }
    void SwapTo(int p) override { partner = p; }

    void Save() override {}
    bool IsSaving() override { return false; }

    bool GetMessage(Message* m) override {
        if (!hasMessage) {
            return false;
        }
        m->id = &hasMessage;
        m->label = "MSG_TEST";
        m->isChoice = false;
        m->cursor = -1;
        return true;
    }
    void Describe(const std::string&) override {}

    void SetPad(const Pad& pad) override {
        lastPad = pad;
        if ((pad.buttons & BUTTON_A) != 0) {
            sawHoldA++;
            if (hasMessage && ++msgDismissFrames >= 1) {
                hasMessage = false;
            }
        }
        // Simple kinematic move for walk_to (view is (0, -1)).
        const float dx = pad.x;
        const float dz = -pad.y;
        Vec3 next = {pos.x + dx * 4.0f, pos.y, pos.z + dz * 4.0f};
        if (IsClear(pos, next)) {
            pos = next;
        }
    }
    void ClearPad() override { lastPad = Pad(); }
};

}  // namespace

int main() {
    MockWorld world;
    const fs::path script = "story_test_tmp.txt";
    {
        std::ofstream out(script, std::ios::binary | std::ios::trunc);
        out << "# Test script for pcc_story\n"
               "flag STARTED\n"
               "story 20\n"
               "coins 42\n"
               "give MUSHROOM\n"
               "on_map wrong_map coins 100\n"
               "on_map gor_00 coins 8\n"
               "@other coins 999\n"
               "@mock coins 5\n"
               "if gswf STARTED; flag SAW_IF\n"
               "unless gswf STARTED; flag SAW_BAD_UNLESS\n"
               "if story >=20; flag SAW_STORY\n"
               "if gswf STARTED; if story >=20; flag SAW_IF_IF\n"
               "if gswf STARTED; if gswf NEVER; flag SAW_BAD_IF_IF_1\n"
               "if gswf NEVER; if story >=20; flag SAW_BAD_IF_IF_2\n"
               "if gswf STARTED;\t  if story >=20; flag SAW_IF_IF_WS\n"
               "  if gswf STARTED; if story >=20; flag SAW_INDENTED_IF_IF\n"
               "if mario x>-10; if story >=20; flag SAW_MARIO_IF\n"
               "if mario x>-10; if mario x>500; flag SAW_BAD_MARIO_IF\n"
               "if gswf STARTED; if story >=20; coins 3\n"
               "if gswf STARTED; if gswf NEVER; coins 1000\n"
               "unless gswf NEVER; if gswf STARTED; flag SAW_UNLESS_IF\n"
               "unless gswf STARTED; if gswf STARTED; flag SAW_BAD_UNLESS_IF_1\n"
               "unless gswf NEVER; if gswf NEVER; flag SAW_BAD_UNLESS_IF_2\n"
               "@encore if gswf STARTED; if story >=20; flag SAW_BAD_ENCORE_CHAIN\n"
               "@mock if gswf STARTED; if story >=20; flag SAW_MOCK_CHAIN\n"
               "@mock if gswf STARTED; if gswf NEVER; flag SAW_BAD_MOCK_CHAIN\n"
               "on_map gor_00 if gswf STARTED; if story >=20; flag SAW_MAP_CHAIN\n"
               "on_map gor_00 if gswf STARTED; if gswf NEVER; flag SAW_BAD_MAP_CHAIN\n"
               "on_map wrong_map if gswf STARTED; if story >=20; flag SAW_BAD_WRONG_MAP_CHAIN\n"
               "hold a 3\n"
               "walk_to 60 0 240\n"
               "end\n";
    }

    Options opts;
    opts.script = script.generic_u8string();
    CHECK(!Start(&world, {"story_missing_xyz.txt", true, "", false, ""}));
    CHECK(Start(&world, opts));

    // Also test automatic message advancement on the first frame.
    world.hasMessage = true;
    int exitCode = -1;
    try {
        for (int i = 0; i < 400; i++) {
            Frame();
        }
    } catch (const ScriptEnded& e) {
        exitCode = e.code;
    }

    CHECK(exitCode == 0);
    CHECK(world.flags["STARTED"]);
    CHECK(world.flags["SAW_IF"]);
    CHECK(!world.flags["SAW_BAD_UNLESS"]);
    CHECK(world.flags["SAW_STORY"]);
    CHECK(world.flags["SAW_IF_IF"]);
    CHECK(!world.flags["SAW_BAD_IF_IF_1"]);
    CHECK(!world.flags["SAW_BAD_IF_IF_2"]);
    CHECK(world.flags["SAW_IF_IF_WS"]);
    CHECK(world.flags["SAW_INDENTED_IF_IF"]);
    CHECK(world.flags["SAW_MARIO_IF"]);
    CHECK(!world.flags["SAW_BAD_MARIO_IF"]);
    CHECK(world.flags["SAW_UNLESS_IF"]);
    CHECK(!world.flags["SAW_BAD_UNLESS_IF_1"]);
    CHECK(!world.flags["SAW_BAD_UNLESS_IF_2"]);
    CHECK(!world.flags["SAW_BAD_ENCORE_CHAIN"]);
    CHECK(world.flags["SAW_MOCK_CHAIN"]);
    CHECK(!world.flags["SAW_BAD_MOCK_CHAIN"]);
    CHECK(world.flags["SAW_MAP_CHAIN"]);
    CHECK(!world.flags["SAW_BAD_MAP_CHAIN"]);
    CHECK(!world.flags["SAW_BAD_WRONG_MAP_CHAIN"]);
    CHECK(world.story == 20);
    CHECK(world.coins == 58);  // 42 + 8 + 5 + 3
    CHECK(world.lastItem == "MUSHROOM");
    CHECK(world.sawHoldA >= 3);
    CHECK(!world.hasMessage);
    CHECK(world.clearsWall > 0);  // pathfinder queried and routed around the wall
    CHECK(world.pos.x >= 50.0f);

    std::error_code ec;
    fs::remove(script, ec);
    return Finish();
}
