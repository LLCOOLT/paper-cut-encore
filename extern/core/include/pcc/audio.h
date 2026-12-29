#pragma once
// Sound from files the players bring, decoded to 16-bit stereo, and a mix for headphones. The files may be damaged or
// cut off: opening one then fails with the reason, or it plays as far as it goes.

#include <stddef.h>
#include <stdint.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace pcc {
namespace audio {

struct StreamInfo {
    int channels = 0;  // in the file; out come always two
    int rate = 0;
    uint32_t length = 0;  // frames
    bool loops = false;   // the file has a loop of its own
    uint32_t loopStart = 0, loopEnd = 0;  // frames; the end is the first one not heard
};

/** A piece of music, decoded as it is read. Not for two threads at once. */
class Stream {
public:
    virtual ~Stream() = default;

    const StreamInfo& GetInfo() const { return m_Info; }
    /** The next frames, left and right by turns: the file's first two channels, or a single one on both sides. Gives
     *  how many there were: fewer than asked for only at the end, or where a damaged file stops. It plays through
     *  once; a loop is the caller's Seek. */
    virtual size_t Read(int16_t* out, size_t frames) = 0;
    /** To `frame`. False: there is no such frame (its length is one too many), or a damaged file can't be read up to
     *  it. A frame past the end leaves the stream where it was. */
    virtual bool Seek(uint32_t frame) = 0;

protected:
    StreamInfo m_Info;
};

/** Where bytes come from: up to `size` of them at `offset` into `out`. Gives how many there were. */
using ReadFunction = std::function<size_t(uint64_t offset, void* out, size_t size)>;

/** BRSTM, the Wii's music streams: DSP-ADPCM, PCM16 or PCM8. It is read block by block as it plays. nullptr: it isn't
 *  one that plays here, and `error`, if given, says why. */
std::unique_ptr<Stream> OpenBrstm(ReadFunction read, std::string* error = nullptr);

/** One frame of the GameCube's and Wii's DSP-ADPCM: up to 14 samples (`count`) from 8 bytes. `coefficients` has 16;
 *  `last` and `before` are the sample just before the frame and the one before that, and are moved on. */
void DecodeAdpcm(const uint8_t* frame, const int16_t* coefficients, int16_t* last, int16_t* before, int16_t* out,
                 int count);

#ifndef PCC_AUDIO_NO_OPUS  // set by module.cmake when there is no libopus

/** The largest Opus file that opens; good for ReadFile's limit. */
const size_t OPUS_FILE_MAX = size_t(96) << 20;

/** Opus in the Switch SDK's container (.lopus, .opus). Always 48000 Hz. A cut-off file plays as far as it goes.
 *  nullptr: it isn't one that plays here, and `error`, if given, says why. */
std::unique_ptr<Stream> OpenSwitchOpus(std::vector<uint8_t> file, std::string* error = nullptr);
/** A quick look at a file, for lists: whether it has the container's header, and a first packet that fits. */
bool IsSwitchOpus(const ReadFunction& read);

/** Gets each comment of an Ogg Opus file, "KEY=value", those under 256 bytes. The text is the file's: anything may be
 *  in it. A loop is in LOOPSTART, LOOPLENGTH and LOOPEND, in frames; reading them is the caller's. */
using TagFunction = std::function<void(std::string_view text)>;

/** Ogg Opus (.opus, RFC 7845): the file's first stream, of one or two channels or in one of the surround layouts.
 *  Always 48000 Hz. nullptr: it isn't one that plays here or it is damaged or cut off in the middle of a page, and
 *  `error`, if given, says why; `tag` may have been called by then. */
std::unique_ptr<Stream> OpenOggOpus(std::vector<uint8_t> file, const TagFunction& tag = nullptr,
                                    std::string* error = nullptr);
/** Whether a file with these first bytes (4 are enough) is an Ogg file, of whatever codec. */
bool IsOgg(const void* start, size_t size);

#endif

/** Four speakers around the head, heard on headphones: the front pair 30 degrees to the left and right, the rear pair
 *  110 degrees, behind. */
class Headphones {
public:
    /** `rate`: the mix's, 8000 to 192000 Hz. */
    explicit Headphones(int rate);

    /** One frame: front left and right, rear left and right, to the left and the right ear. */
    void Mix(const float speakers[4], float ears[2]);
    /** A block: `stereo` has the front pair, by turns, and gets the result. `surround` goes to both rear speakers;
     *  each of the last three may be nullptr. */
    void Mix(int16_t* stereo, const int32_t* surround, const int32_t* rearLeft, const int32_t* rearRight,
             size_t frames);

private:
    static const int SPEAKERS = 4;
    static const int DELAY_MAX = 128;  // samples; the longest way around the head is 0.66 ms

    struct Ear {
        float b0, b1, a1;  // the head's shadow
        float lastIn = 0.0f, lastOut = 0.0f;
        float delay;  // samples
    };
    struct Speaker {
        Ear ears[2];
        float rear;            // how much of the roll-off it gets, 0 in front
        float lowPass = 0.0f;  // the roll-off's
        float line[DELAY_MAX] = {};
        int at = 0;
    };

    static Ear MakeEar(float angle, int side, float rate);
    static float GetDelayed(const Speaker& speaker, float delay);
    static float Filter(Ear* ear, float in);

    Speaker m_Speakers[SPEAKERS];
    float m_RearLowPass;
};

}  // namespace audio
}  // namespace pcc
