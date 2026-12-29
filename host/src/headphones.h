// The game's surround sound on headphones: four speakers around the head, the front pair 30 degrees to the left and right,
// the rear pair 110 degrees, behind. Backed by extern/core's shared Headphone mixer at SAMPLE_RATE (48 kHz).
#pragma once

#include "pcc/audio.h"
#include "pce/audio.h"

namespace pce {
namespace audio {

class Headphones {
public:
    Headphones() = default;

    /** One frame: front left and right, rear left and right, to the left and the right ear. */
    void Mix(const float (&speakers)[4], float (*ears)[2]) { m_Core.Mix(speakers, *ears); }

private:
    pcc::audio::Headphones m_Core{SAMPLE_RATE};
};

}  // namespace audio
}  // namespace pce
