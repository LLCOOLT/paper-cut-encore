// What Paper Cut's Clip that (extern/paper_cut, port/clip.h) takes from this game: the presented picture and the mixed
// sound. Where a system's encoder isn't among Paper Cut's shared ones, the tools' own writes the video.
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "pce/gfx.h"
#include "port/clip.h"
#include "port/video_export.h"
#include "shared/shared.h"
#include "tool_kit/capture.h"
#include "tool_kit/video.h"

namespace {

using namespace pce;

typedef void (*PictureTaker)(void* user, const unsigned char* rgba, unsigned int w, unsigned int h);

/** Reading a picture back waits for the graphics card, so a thread of its own does it. It is never deleted. */
struct Reader {
    std::mutex mutex;
    std::condition_variable isAsked;
    PictureTaker taker = nullptr;
    void* user = nullptr;
};

void Read(Reader* reader) {
    gfx::Picture picture;
    for (;;) {
        PictureTaker taker;
        void* user;
        {
            std::unique_lock<std::mutex> lock(reader->mutex);
            reader->isAsked.wait(lock, [reader] { return reader->taker != nullptr; });
            taker = reader->taker;
            user = reader->user;
        }
        const bool isRead = gfx::CaptureScreen(&picture) && picture.width > 0 && picture.height > 0;
        {
            std::lock_guard<std::mutex> lock(reader->mutex);
            reader->taker = nullptr;
        }
        taker(user, isRead ? picture.pixels.data() : nullptr, static_cast<unsigned>(picture.width), static_cast<unsigned>(picture.height));
    }
}

int Capture(PictureTaker done, void* user) {
    static Reader* s_Reader = nullptr;
    if (s_Reader == nullptr) {
        s_Reader = new Reader;
        std::thread(Read, s_Reader).detach();
    }
    std::lock_guard<std::mutex> lock(s_Reader->mutex);
    if (s_Reader->taker != nullptr) {
        return 0;
    }
    s_Reader->taker = done;
    s_Reader->user = user;
    s_Reader->isAsked.notify_one();
    return 1;
}

/** On the sound's thread. */
void Listen(const int16_t* samples, int frames) {
    if (void (*const tap)(const short*, unsigned, int, int) = portClipAudioTap) {
        tap(samples, static_cast<unsigned>(frames), 2, tools::VideoWriter::SOUND_RATE);
    }
}

shared::EachFrame s_Frame([] {
    gPortClipCapture = Capture;
    static bool s_IsListening = false;
    const bool listens = portClipAudioTap != nullptr;
    if (listens != s_IsListening) {
        s_IsListening = listens;
        listens ? tools::AddSoundListener(Listen) : tools::RemoveSoundListener(Listen);
    }
    portClipBeforeCopyDisp();
});

}  // namespace

extern "C" {

void (*portClipAudioTap)(const short* pcm, unsigned frames, int channels, int rate) = nullptr;
// (only Paper Cut's tests end in a way that has to wait for a clip)
void (*gPortTestExitWait)(void) = nullptr;

#if defined(__APPLE__)  // (Android's is Paper Cut's own: extern/paper_cut/settings/features/video_encoder_android.cpp)
namespace {
struct Encoder {
    std::unique_ptr<tools::VideoWriter> writer;
    int width, height;
    std::vector<unsigned char> nv12;
};
}  // namespace

int portVideoEncoderSystem(PortVideoEncoder* out, const char* path, int width, int height, int fps, char* err, size_t errSize) {
    std::unique_ptr<Encoder> encoder(new Encoder{tools::MakeVideoWriter(path, width, height, fps), width, height, {}});
    if (encoder->writer == nullptr) {
        snprintf(err, errSize, "no video encoder");
        return 0;
    }
    encoder->nv12.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 3 / 2);
    out->self = encoder.release();
    out->video = [](void* self, const unsigned char* rgba, unsigned) {
        Encoder& to = *static_cast<Encoder*>(self);
        portVideoRgbaToNv12(rgba, to.width, to.height, to.nv12.data());
        return to.writer->writePicture(to.nv12.data()) ? 1 : 0;
    };
    out->audio = [](void* self, const short* stereo, unsigned frames) {
        return static_cast<Encoder*>(self)->writer->writeSound(stereo, static_cast<int>(frames)) ? 1 : 0;
    };
    out->close = [](void* self, int keep, char* why, size_t whySize) {
        const std::unique_ptr<Encoder> to(static_cast<Encoder*>(self));
        const bool isDone = keep != 0 && to->writer->finish();  // (without it the file is deleted)
        if (keep != 0 && !isDone) {
            snprintf(why, whySize, "the encoder failed");
        }
        return isDone || keep == 0 ? 1 : 0;
    };
    out->name = "the system's";
    return 1;
}
#endif

}  // extern "C"
