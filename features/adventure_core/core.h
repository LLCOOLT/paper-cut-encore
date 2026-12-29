#pragma once
// What the adventure options have in common: the state of the game they ask for, a function each frame, notices, and the
// record a rule keeps in the player's file.

#include <string>

#include "as/context.h"
#include "as/handle.h"
#include "as/script.h"
#include "types.h"

namespace pce {
namespace adventure {

/** A static object of this type has `function` called after every frame (on the main thread), once its feature is ready. */
struct FrameFunction {
    explicit FrameFunction(void (*function)(), const char* file = __builtin_FILE());
};

/** A file is being played: a map or a battle is there, and it is no title, menu or game over. */
bool IsInGame();
/** Mario stands in the field and can walk; no menu, scene or battle. */
bool IsFieldFree();
/** A battle is up. */
bool IsInBattle();
/** The battle is one of the lessons, where rules must not lock the player in. */
bool IsLesson();
/** The rules hold: a file is being played and no mode has lent the player another. */
bool IsOwnFile();

/** The chapter the story is in: 0 the prologue, 1 to 8, 9 when it is finished. */
s32 GetChapter();

/**
 * Shows the text with this label in the game's message window as soon as Mario can walk; several come one after another.
 * `name` and `number` go where the text has "{name}" and "{number}".
 */
void ShowNotice(const char* label, const std::u16string& name = std::u16string(), s32 number = 0);

/**
 * Starts `function` ("void NAME::main()") of a script, which stops Mario and talks to the player. False: not now, for
 * another one is talking or Mario isn't free; ask again in the next frame.
 */
bool StartTalk(const as::ScriptHandle& script, const char* function);

/**
 * Shows the label's text as the banner that also opens a battle. False: there is no battle, it isn't ready, or another
 * banner shows; ask again in the next frame. The label must stay where it is.
 */
bool ShowBanner(const char* label, bool isGood);

/** A partner's name in the game's language. */
std::u16string GetPartnerName(s32 partner);

/**
 * A number that is saved with the player's file, 0 while it has never been set. It is kept among the game's own words, in
 * the save file under "PCE_" and its name.
 */
s32 GetRecord(const char* name);
void SetRecord(const char* name, s32 value);

/** A number of the port's own, from 0 to `count` - 1; the game's own random numbers stay as they are. */
s32 Random(s32 count);

}  // namespace adventure
}  // namespace pce
