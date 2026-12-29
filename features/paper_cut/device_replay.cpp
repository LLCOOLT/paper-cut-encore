// What Paper Cut's pages ask about replays (port/replay.h), answered by features/replays. What is recorded, step by step, is counted by
// Paper Cut's own track (extern/paper_cut/src/common/replay_track_pc.c).
#include "port/replay.h"

#include <string>

#include "port/playmodes.h"
#include "replays/replays.h"

using namespace pce;

extern "C" {

// (no header has these: settings/features/boards.cpp and video_export.cpp declare them as they are here)
int portReplayCanRecordHere(void);
int portReplayCanRestart(void);
void portReplayLeaveWith(const char* env, const char* value);
int portReplayPlayingBoard(int* board, unsigned* frames, int* done);
const char* portReplayPlayingPath(void);
int portReplayRestartForBoard(int board, const char* name);
int portReplayRestartPlay(const char* path, const char* env, const char* value);
int portReplayRestartRace(const char* path);

int portReplayCanRecordHere(void) { return replays::GetRefusal() == nullptr ? 1 : 0; }
int portReplayCanRestart(void) { return replays::GetRefusal() == nullptr ? 1 : 0; }
void portReplayLeaveWith(const char*, const char*) { replays::Stop(); }

int portReplayPlayingBoard(int* board, unsigned* frames, int* done) {
    const port_replay_file::Replay* const replay = replays::GetReplay();
    if (portReplayPlaying() == 0 || replay == nullptr || replay->board < 0 || replays::IsFilmed() || replays::IsEnding()) {  // (a film shows the run alone)
        return 0;
    }
    *board = replay->board;
    *frames = replay->boardFrames;
    *done = static_cast<int>(replay->boardDone);
    return 1;
}
const char* portReplayPlayingPath(void) { return replays::GetPath().c_str(); }

int portReplayRestartForBoard(int board, const char* name) { return replays::AskRecord(name, board) ? 1 : 0; }
int portReplayRestartRecording(const char* name, int isFromSave) {
    return (isFromSave != 0 ? replays::AskRecord(name, -1) : replays::AskRecordFromTitle(name)) ? 1 : 0;
}
int portReplayRestartPlay(const char* path, const char* env, const char* value) { return replays::AskPlay(path, false, env, value) ? 1 : 0; }
int portReplayRestartRace(const char* path) { return path != nullptr && replays::AskRace(path) ? 1 : 0; }

int portReplayRaceBoardFrames(unsigned* frames) {
    const port_replay_file::Replay* const replay = replays::GetReplay();
    if (!replays::IsRacing() || replay == nullptr || replay->board < 0 || replay->boardDone == 0) {
        return 0;
    }
    *frames = replay->boardFrames;
    return 1;
}

}  // extern "C"
