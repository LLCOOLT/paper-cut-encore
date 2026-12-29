#pragma once
// The bosses of Super Paper Mario and Sticker Star as they wait about the world (linked_fights_guests.cpp).

namespace linked {
namespace rivals {

/** He waits now: his time in the story has come, his game is linked and his setting is on. For any other fight false. */
bool HasCome(int fight);
/** The chapter after which he comes. */
int GetChapter(int fight);
/** He speaks to Mario and offers his fight; those who have been beaten can be fought again. */
void Meet(int fight);

}  // namespace rivals
}  // namespace linked
