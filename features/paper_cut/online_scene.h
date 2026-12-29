#pragma once
// The host's scenes and talks on the screens of those who are in his map (online_scene.cpp).

namespace gfx {
namespace cam {
class View;
}
}  // namespace gfx

namespace pce {
namespace online {

/** Whether a scene that others see is on, theirs or this player's own. */
bool IsSceneShared();
/** The player whose scene this game sees, or -1. */
int GetWatchedScene();
/** This player's Mario stands unseen, and the picture is the host's, for as long as he plays somebody in the host's game. */
void SetRiding(bool isRiding);
/** A watcher who follows somebody else than the host, or moves the camera himself: then the picture is this game's (online_watch.cpp). */
bool IsWatchingAway();
/** False: a watcher has turned from the host, and doesn't go where he goes. */
bool FollowsHost();
/** The view that the game has made for this frame, moved as the watcher wants it. */
void TurnWatchersView(::gfx::cam::View* view);
/** Whether this player has been in a scene of his own for a while: the people of his room are his then. */
bool IsInOwnScene();

}  // namespace online
}  // namespace pce
