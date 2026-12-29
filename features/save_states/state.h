#pragma once
// States of the game: taken while Mario stands on a map, and put back later in the same run or in another one.
//
// Why a state is not a copy of the memory. What the game is at one moment is spread over places that can't be put back:
// - the heaps (mem::Manager) grow through one range of addresses, and what was freed since is in use for other things;
// - scripts, files, sounds, movies and saves have threads of their own, and a fiber's or a thread's place in its work is
//   on its stack, outside of the heaps;
// - models, textures and buffers in the heaps name objects of the graphics card, which are gone once the game let go of
//   them, and pictures that the card still works on read the same memory.
// An old copy laid over all that would name things that don't exist any more.
//
// What a state holds instead is what the game itself can begin from: the document it writes into a save file (Mario, the
// partners, items, the story, every flag, the local ones of the area too) and Mario's exact place. To put it back, the
// game's scene ends as for the title screen, which releases everything in the game's own order, and begins again with
// this file at this place, as after "try again" on the game over screen. So a load takes as long as a change of the map,
// and what only the map knows starts anew: where characters walk, what lies on the ground, objects without a flag.
//
// A state can be taken where that loses nothing that matters: on the ground, able to walk, as Mario or Peach in their own
// shape, with no countdown. In battles and events there is none.

#include <functional>
#include <map>
#include <string>

#include "types.h"

namespace pce {
namespace states {

struct State {
    std::string document;  // the pouch as the game writes it into a save file
    std::string map;
    std::string place;  // "*x,y,z,angle", which the game takes for a way in
    bool isPeach = false;  // Peach is played, which a save file can't say
    s32 slot = 0;       // the save file that was played
    s64 time = 0;       // of the computer's clock, in seconds since 1970
    std::map<std::string, std::string> mods;  // the Lua mods' own values, for this run of the program: not in its file

    bool isEmpty() const { return document.empty(); }
};

/** Why no state can be taken or put back now, as the label of a text; null when it can. */
const char* GetRefusal();
/** The game as it is now. False: GetRefusal says why. */
bool Take(State* state);
/**
 * Puts the state back: the picture goes dark, and the game begins again there. False when it can't now. `isPractice`: from
 * here on the game doesn't save by itself, until a file is loaded or begun; its save blocks still do. `prepare` may change the pouch,
 * once it is the state's and before the map is loaded.
 */
bool Load(const State& state, bool isPractice = true, const std::function<void()>& prepare = nullptr);
/** A state is being put back. */
bool IsLoading();
/** The game goes on from a state that was put back as practice. */
bool IsPractice();

/** The pouch as a save file's text, in a mode too, and back into the pouch; the settings and the file's number stay. */
std::string WritePouch();
bool ReadPouch(const std::string& document);

/** Whether this game has the map (by its full name, as the pouch keeps it), and the story event. */
bool HasMap(const std::string& map);
bool HasStoryEvent(const char* name);

/** The state as the text of a file, with a name for the player; and back. False: that is no state. */
std::string Write(const State& state, const std::string& name);
bool Read(const std::string& text, State* state, std::string* name);

}  // namespace states
}  // namespace pce
