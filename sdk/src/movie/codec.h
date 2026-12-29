#pragma once
// What reads the samples of one track of a film. movie::Decoder (movie.cpp) runs one on a thread of its own.

#include <stddef.h>
#include <stdint.h>

#include <memory>

#include "port/webm.h"

namespace movie {

/** One track of a film: what MediaData points at. */
struct Track {
    WebmTrack info = {};
    size_t largestSample = 0;
    int frameRate = 0;
    // A film that can't be read: its one track ends at once, without a picture.
    bool isEmpty = false;
};

/** Turns samples into pictures or sound, one after another. */
class Codec {
public:
    virtual ~Codec() {}
    /** The most bytes that Give writes. */
    virtual size_t GetOutputSize() const = 0;
    /** Reads a sample. `isLate`: the film has nothing left to show, so quickness counts more than beauty. */
    virtual void Take(const uint8_t* data, size_t size, int64_t time, bool isLate) = 0;
    /** Whether Give has something. */
    virtual bool IsReady() = 0;
    /** The next picture (NV12) or piece of sound (16 bits), with its time in microseconds; the count of bytes. */
    virtual size_t Give(uint8_t* to, int64_t* time) = 0;
    /** Begins again: the next sample is the first of the film. */
    virtual void Reset() = 0;
};

/** The decoder of a VP9 or a Vorbis track; null if it doesn't start. */
std::unique_ptr<Codec> MakePictures(const Track& track);
std::unique_ptr<Codec> MakeSound(const Track& track);

}  // namespace movie
