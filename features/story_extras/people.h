#pragma once
// People that the features add to a map or give more to say. Each is there while his feature wants him; talking to him opens
// pages (pages/pages.h), and a fight can follow the talk. Main thread only.

#include <functional>
#include <string>

#include "types.h"

namespace wld {
namespace fld {
namespace npc {
class Npc;
}  // namespace npc
}  // namespace fld
}  // namespace wld

namespace pce {
namespace people {

struct Person {
    const char* name;  // his name on the map; for somebody of the game's own, the game's name for him
    const char* kind;  // the game's kind of character; null for somebody of the game's own, who is on the map anyway
    const char* map;
    f32 x, y, z;
    f32 direction;  // 90 looks to the right, 270 to the left
    bool (*isWanted)();
    void (*open)();       // opens the pages of the talk
    f32 scale = 1.0f;
    bool isDark = false;  // drawn much darker than the game has him
    u32 tint = 0;         // 0xRRGGBB, a third of which goes into his colours; 0 for none
    bool (*findPlace)(f32* x, f32* y, f32* z) = nullptr;  // where he stands, if only the map can tell; false: nowhere
    f32 reach = 0.0f;  // Mario begins the talk by bumping into him too, from this far away; 0: only by asking
    // An enemy of the map: he walks, looks for Mario and can be struck first. `ready` is called when he stands there and gives
    // him his battle; `open` isn't called for him.
    void (*ready)(wld::fld::npc::Npc* npc) = nullptr;
};

/** A global object of this type adds the person. */
struct Register {
    explicit Register(const Person& person);
};

/**
 * Once the pages are closed: the game's battle `battle` against the person. A loss leads back to the field. `after` is
 * called when it is over, and may open pages, which then follow in the same talk.
 */
void Fight(const std::string& battle, std::function<void(bool isWon)> after);
/** Whether the character is one that a feature put there. */
bool IsOurs(const wld::fld::npc::Npc* npc);
/** Once the pages are closed Mario gets the item from the person, held up as from a chest, and it goes into his bag. */
void HandOver(const std::string& item);
/** The person says this at the end of the talk, after what HandOver gives. */
void SayAfter(const std::string& text);
/** At the end of this talk the person goes away, until Mario comes to the map again. */
void Dismiss();
/** Somebody of the game's own talks as the game has it again, until Mario comes to the map again. */
void HandBack();
/** Once the pages are closed, the same talk goes on as the game has it. Only for somebody of the game's own. */
void TalkAsUsual();

/** Goes to another map, if Mario can walk. */
bool GoTo(const char* map, const char* entrance);

/** Gives Mario coins, up to the most he can carry. */
void AddCoins(s32 number);

/** Whether the story has reached the event. */
bool IsStoryAt(const char* event);

}  // namespace people
}  // namespace pce
