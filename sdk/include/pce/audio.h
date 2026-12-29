// Where the mixed sound goes. The sound library mixes blocks on its own thread and hands them to an Output; without one
// the sounds run by the clock and nobody hears them.
#pragma once

namespace nn {
namespace atk {
class SoundHandle;
}
}  // namespace nn

namespace pce {
namespace audio {

const int SAMPLE_RATE = 48000;
const int CHANNEL_COUNT = 6;  // front left and right, rear left and right, centre, low frequencies
const int BLOCK_FRAMES = 240;  // 5 ms

class Output {
public:
    virtual ~Output() {}
    // Waits until there is room for a block, at most `milliseconds`. True if there is.
    virtual bool WaitForRoom(int milliseconds) = 0;
    // Takes one block of interleaved samples (1.0 is full scale). Only after WaitForRoom gave true.
    virtual void Write(const float* samples) = 0;
};

// Sets the output. Call it before the game starts; the output must live as long as the program.
void SetOutput(Output* output);

// Has `add` called for each block before the output takes it, on the sound thread: it may add to the samples. Null: nobody.
void SetExtraSound(void (*add)(float* samples, int frames));
// One more of that kind beside SetExtraSound's, for as long as the program runs.
void AddExtraSound(void (*add)(float* samples, int frames));

// How loud (0 to 1) and where (-1 left to 1 right) the sound of `handle` is heard from its place, before its own level in the
// archive; as if it weren't muted. False: it doesn't play.
bool GetHeard(const nn::atk::SoundHandle& handle, float* volume, float* pan);

// Silence, whatever plays. The sounds run on. Any thread may call these and the ones below.
void SetMuted(bool isMuted);
bool IsMuted();
// Holds every sound where it is, in silence, until it is let go on.
void SetPaused(bool isPaused);
// For a film: the output gets silence, and the sound goes on by just the blocks that MixBlocks is asked for, on the thread that asks.
// They go to the listener. (Without an output the clock goes on giving them.)
void SetFilmed(bool isFilmed);
void MixBlocks(int count);
// How loud everything is, 0 to 1.
void SetLoudness(float loudness);
float GetLoudness();
// Whether it is silent while another program's window is in front.
void SetMutedInBackground(bool isMuted);
bool IsMutedInBackground();

enum Speakers {
    Speakers_Device,  // the front, middle, low and rear speakers that the device has: 5.1
    Speakers_Stereo,  // only the front pair, with what the others would have played
    Speakers_Headphones,  // the front pair, as four speakers around the head would sound on headphones
    Speakers_Mono,        // the front pair, both with the same
    Speakers_Sides,       // as Speakers_Device, and those at the sides with the rear pair: 7.1
};
void SetSpeakers(Speakers speakers);
Speakers GetSpeakers();
// Has `listener` called with every block that goes to the output, on the sound's own thread: it must be quick. Null for none.
void SetListener(void (*listener)(const float* samples));
// The same for a game without an output (a test's), with the extra sounds in it, which only an output is given otherwise.
void SetRecorder(void (*recorder)(const float* samples));

// The host's output to the system's sound device (host/src/audio_output.cpp). It goes on in silence while there is
// no device and moves along when the default device changes.
Output* OpenDeviceOutput();

}  // namespace audio
}  // namespace pce
