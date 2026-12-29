#pragma once
// Films the game as it is shown and heard, into a video file.

#include <string>

namespace pce {
namespace replays {

/** Begins a video of this height at `path`. False: the last one is still being written. */
bool StartVideo(const std::string& path, int height);
/** Whether a video is still being written. */
bool IsVideoBusy();
/** After each frame of the game: its picture. */
void AddVideoFrame();
/** Ends the video; a thread writes the rest of it. */
void StopVideo();

enum VideoResult { VIDEO_NOTHING, VIDEO_SAVED, VIDEO_FAILED };
/** What became of the last video, told once. */
VideoResult TakeVideoResult();

}  // namespace replays
}  // namespace pce
