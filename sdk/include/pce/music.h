#pragma once
// Music and sounds from the player's own files in place of the game's.

#include <stdint.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pce {
namespace audio {

/** A sound file, decoded as it is read: stereo at SAMPLE_RATE. Not for two threads at once. */
class MusicFile {
public:
    virtual ~MusicFile() {}
    /** The next frames, 1.0 for full scale. Fewer than asked for only at the end. */
    virtual int Read(float (*out)[2], int count) = 0;
    /** Goes to a frame. False: the file has no such frame, or it can't be reached. */
    virtual bool Seek(int64_t frame) = 0;
    /** In frames, as the file says it; 0 when it doesn't. */
    virtual int64_t GetLength() const = 0;
};

/** What plays instead of a stream. */
struct MusicReplacement {
    std::string path;
    int64_t loopStart = 0;
    int64_t loopEnd = 0;  // 0: the end of the file
};

/**
 * Asked at the start of every stream: `stream` is the path of the game's file. True: `replacement` plays instead, and it
 * loops if the stream does. It may be called from any thread and must not wait. Set it once.
 */
void SetMusicFinder(std::function<bool(const std::string& stream, MusicReplacement* replacement)> find);
/** One more to ask, after that one and those added before it: the first that knows a file for the stream wins. */
void AddMusicFinder(std::function<bool(const std::string& stream, MusicReplacement* replacement)> find);
bool FindMusic(const std::string& stream, MusicReplacement* replacement);

/** The host's reader of sound files. Without one no file opens. Set it before the game starts. */
void SetMusicOpener(std::unique_ptr<MusicFile> (*open)(const std::string& path));
/** Another reader, for the paths that begin with `prefix` ("spm:"). The text stays. It is called on the streams' thread. */
void AddMusicOpener(const char* prefix, std::unique_ptr<MusicFile> (*open)(const std::string& path));
/** Opens a file; null when it can't be read. The path is UTF-8. */
std::unique_ptr<MusicFile> OpenMusicFile(const std::string& path);

/** The host's reader (host/src/music_file.h): what Windows can play, such as WAV, MP3, FLAC and M4A. */
std::unique_ptr<MusicFile> OpenHostMusicFile(const std::string& path);

/** What plays instead of a short sound: 16 bits, each channel on its own. */
struct SoundReplacement {
    std::vector<int16_t> samples[2];  // of the same length; the second empty: one channel
    int sampleRate = 48000;
    int64_t loopStart = 0;
    int64_t loopEnd = 0;  // 0: it plays once
};

/**
 * Asked whenever a short sound (no stream) starts: `name` is the one it has in the game's sound archive. Null: the game's own.
 * The volume, the place and everything else stay the game's. It may be called from any thread. Set it once.
 */
void SetSoundFinder(std::shared_ptr<const SoundReplacement> (*find)(const char* name));
std::shared_ptr<const SoundReplacement> FindSound(const char* name);

}  // namespace audio
}  // namespace pce
