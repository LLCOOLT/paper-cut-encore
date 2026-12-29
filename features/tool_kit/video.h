#pragma once
// Writes a video file (MP4) with the encoders Windows has. One thread makes it, writes it and ends it.

#include <stdint.h>

#include <memory>
#include <string>

namespace pce {
namespace tools {

class VideoWriter {
public:
    static const int SOUND_RATE = 48000;

    virtual ~VideoWriter() {}
    /** The next picture: `width` * `height` * 3 / 2 bytes as NV12, in the colours of HD video (BT.709, 16 to 235). */
    virtual bool writePicture(const uint8_t* nv12) = 0;
    /** Sound: `frames` pairs of samples, left and right, at SOUND_RATE. Nothing is written when there is no encoder for it. */
    virtual bool writeSound(const int16_t* samples, int frames) = 0;
    /** Ends the file. Without this call, or when it fails, the file is deleted. */
    virtual bool finish() = 0;
};

/** Null when Windows can't write videos (some editions lack the encoders) or the file can't be made. The size: even numbers. */
std::unique_ptr<VideoWriter> MakeVideoWriter(const std::string& path, int width, int height, int pictures);

}  // namespace tools
}  // namespace pce
