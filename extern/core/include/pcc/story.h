#pragma once
// Plays a game's story from a script, for tests. The player knows the steps; the game it plays is behind World, which
// each engine implements. Coordinates are the GameCube game's units: an engine with others converts them.

#include <stdint.h>

#include <string>

namespace pcc {
namespace story {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

/** The GameCube controller's names; an engine maps them to its own buttons by what they do in the field. */
enum Button : uint32_t {
    BUTTON_A = 1 << 0,  // jump, talk, confirm
    BUTTON_B = 1 << 1,  // hammer, cancel
    BUTTON_X = 1 << 2,  // the partner's ability
    BUTTON_Y = 1 << 3,  // Plane Mode, Boat Mode
    BUTTON_L = 1 << 4,
    BUTTON_R = 1 << 5,  // Paper Mode, Tube Mode
    BUTTON_Z = 1 << 6,
    BUTTON_START = 1 << 7,
    BUTTON_LEFT = 1 << 8,  // the directional pad
    BUTTON_RIGHT = 1 << 9,
    BUTTON_UP = 1 << 10,
    BUTTON_DOWN = 1 << 11,
};

struct Pad {
    uint32_t buttons = 0;
    float x = 0.0f, y = 0.0f;  // the stick, -1 to 1; up is positive
};

/** A message window that waits for the player. */
struct Message {
    const void* id = nullptr;  // differs from window to window
    std::string label;
    bool isChoice = false;
    int cursor = -1;  // the option the cursor is on; -1: the engine cannot tell
};

enum Screen { SCREEN_OTHER, SCREEN_TITLE, SCREEN_FILE_SELECT, SCREEN_FIELD, SCREEN_BATTLE };

class World {
public:
    virtual ~World() = default;

    /** The engine's name in scripts: "@NAME STEP" is a step for it alone. */
    virtual const char* GetName() = 0;
    /** How many sixtieths of a second pass from one call of Frame to the next. */
    virtual int GetFramesPerUpdate() = 0;
    [[noreturn]] virtual void End(int code) = 0;

    virtual Screen GetScreen() = 0;
    virtual std::string GetMap() = 0;  // empty outside the game
    virtual int GetStory() = 0;
    virtual void SetStory(int story) = 0;

    /** Whether the player can walk now; `why` gets the reason when not. */
    virtual bool HasControl(const char** why) = 0;
    /** False: there is no player now. */
    virtual bool GetPlayer(Vec3* position) = 0;
    virtual bool IsGrounded() = 0;
    /** Where the camera looks to, on the ground; any length. */
    virtual void GetView(float* x, float* z) = 0;
    /** The place called `name`: an exit, an area, a character, an object, an item or a part of the map. */
    virtual bool FindPlace(const std::string& name, Vec3* position) = 0;
    /** The highest ground at or below `from`, at most `depth` under it. False: none, or none to stand on (water). */
    virtual bool GetFloor(const Vec3& from, float depth, float* y) = 0;
    /** Whether nothing of the map is between the two points. */
    virtual bool IsClear(const Vec3& from, const Vec3& to) = 0;

    virtual bool GetFlag(const std::string& name) = 0;
    virtual void SetFlag(const std::string& name, bool value) = 0;
    virtual int GetValue(const std::string& name) = 0;
    virtual void Give(const std::string& item) = 0;
    virtual void AddCoins(int count) = 0;
    virtual int GetPartner() = 0;  // the one following: 1 Goombella ... 7 Ms. Mowz; 0 none
    virtual void AddPartner(int partner) = 0;
    /** Starts the change to `partner`, as when the player picks it. Called while the player has control. */
    virtual void SwapTo(int partner) = 0;

    virtual void Save() = 0;
    virtual bool IsSaving() = 0;

    virtual bool GetMessage(Message* message) = 0;

    /** The Great Tree's Punies that follow Mario now: 0 where there are none, or for an engine that cannot tell. */
    virtual int GetPunies() { return 0; }

    // The buttons (BUTTON_*) that a minigame asks for while it takes them, as in a dance; 0 when it asks for none.
    virtual unsigned GetPrompt() { return 0; }

    /** Writes the state to the log; `what`: "", "near", "npcs", "mobjs", "items", "links", "punies [x z r [y]]" or "all". */
    virtual void Describe(const std::string& what) = 0;

    virtual void SetPad(const Pad& pad) = 0;
    virtual void ClearPad() = 0;  // the controller is the game's (or the battle player's) again
};

struct Options {
    std::string script;
    bool readsMessages = true;   // A when a message waits
    std::string choices;         // "LABEL:N,*:N": the option picked in a choice; 0 is the first
    bool leavesBattles = false;  // something else plays the battles
    // A file that steps are added to while the game runs. After the script's last step, and after a step that failed,
    // the game stands still until the next lines come. "": the run ends there.
    std::string live;
};

/** Loads the script; false: there is none. */
bool Start(World* world, const Options& options);
/** Call once for each update of the game: sets the controller for the next one. */
void Frame();

}  // namespace story
}  // namespace pcc
