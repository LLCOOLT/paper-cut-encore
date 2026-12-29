// Media Foundation's writer with Windows' own H.264 and AAC encoders. Its libraries are loaded when they are needed, so the
// game also starts where Windows lacks them.
#include "video.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#ifdef _WIN32
// The compiler's own names of these are macros here, which Windows' headers don't expect.
#undef __crc32b
#undef __crc32h
#undef __crc32w
#undef __crc32d
#undef __crc32cb
#undef __crc32ch
#undef __crc32cw
#undef __crc32cd
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define INITGUID
#include <windows.h>

#include <initguid.h>

#include <codecapi.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

namespace pce {
namespace tools {
namespace {

const LONGLONG SECOND = 10000000;  // in the units of the samples' times

/** The functions of the two libraries that are used. */
struct Library {
    decltype(&::MFStartup) startup = nullptr;
    decltype(&::MFShutdown) shutdown = nullptr;
    decltype(&::MFCreateMediaType) createMediaType = nullptr;
    decltype(&::MFCreateAttributes) createAttributes = nullptr;
    decltype(&::MFCreateMemoryBuffer) createMemoryBuffer = nullptr;
    decltype(&::MFCreateSample) createSample = nullptr;
    decltype(&::MFCreateSinkWriterFromURL) createWriter = nullptr;
    bool isThere = false;

    Library() {
        HMODULE platform = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        HMODULE writer = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        isThere = platform != nullptr && writer != nullptr && find(platform, "MFStartup", &startup) &&
                  find(platform, "MFShutdown", &shutdown) && find(platform, "MFCreateMediaType", &createMediaType) &&
                  find(platform, "MFCreateAttributes", &createAttributes) &&
                  find(platform, "MFCreateMemoryBuffer", &createMemoryBuffer) && find(platform, "MFCreateSample", &createSample) &&
                  find(writer, "MFCreateSinkWriterFromURL", &createWriter);
    }

private:
    template <class T>
    static bool find(HMODULE module, const char* name, T* function) {
        *function = reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(module, name)));
        return *function != nullptr;
    }
};

const Library& GetLibrary() {
    static const Library s_Library;
    return s_Library;
}

/** Holds one of the interfaces. */
template <class T>
class Ref {
public:
    Ref() {}
    Ref(const Ref&) = delete;
    ~Ref() { reset(); }
    void reset() {
        if (m_Object != nullptr) {
            m_Object->Release();
            m_Object = nullptr;
        }
    }
    T** operator&() { return &m_Object; }
    T* operator->() const { return m_Object; }
    T* get() const { return m_Object; }

private:
    T* m_Object = nullptr;
};

UINT64 Pack(int high, int low) { return static_cast<UINT64>(high) << 32 | static_cast<UINT32>(low); }

class MediaFoundationWriter : public VideoWriter {
public:
    MediaFoundationWriter(const std::string& path, int width, int height, int pictures)
        : m_Width(width), m_Height(height), m_Pictures(pictures) {
        wchar_t wide[MAX_PATH * 2];
        MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide, MAX_PATH * 2);
        wide[MAX_PATH * 2 - 1] = L'\0';
        m_Path = wide;
        std::replace(m_Path.begin(), m_Path.end(), L'/', L'\\');  // the other ones make it an address of the web
    }

    ~MediaFoundationWriter() override {
        m_Writer.reset();
        if (m_IsStarted) {
            GetLibrary().shutdown();
        }
        if (m_IsComStarted) {
            CoUninitialize();
        }
        if (!m_IsFinished && m_IsMade) {
            DeleteFileW(m_Path.c_str());
        }
    }

    bool open() {
        m_IsComStarted = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        m_IsStarted = check("start", GetLibrary().startup(MF_VERSION, MFSTARTUP_LITE));
        if (!m_IsStarted) {
            return false;
        }
        Ref<IMFAttributes> attributes;
        if (!check("attributes", GetLibrary().createAttributes(&attributes, 2))) {
            return false;
        }
        attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
        m_IsMade = check("file", GetLibrary().createWriter(m_Path.c_str(), nullptr, attributes.get(), &m_Writer));
        if (!m_IsMade || !addPictures()) {
            return false;
        }
        m_HasSound = addSound();
        return check("begin", m_Writer->BeginWriting());
    }

    bool writePicture(const uint8_t* nv12) override {
        const LONGLONG start = m_PictureCount * SECOND / m_Pictures;
        const LONGLONG end = ++m_PictureCount * SECOND / m_Pictures;
        return write(m_PictureStream, nv12, static_cast<size_t>(m_Width) * m_Height * 3 / 2, start, end - start);
    }

    bool writeSound(const int16_t* samples, int frames) override {
        if (!m_HasSound || frames <= 0) {
            return true;
        }
        const LONGLONG start = m_SoundFrames * SECOND / SOUND_RATE;
        m_SoundFrames += frames;
        return write(m_SoundStream, samples, static_cast<size_t>(frames) * 2 * sizeof(int16_t), start,
                     m_SoundFrames * SECOND / SOUND_RATE - start);
    }

    bool finish() override {
        m_IsFinished = check("end", m_Writer->Finalize());
        return m_IsFinished;
    }

private:
    static bool check(const char* what, HRESULT result) {
        if (FAILED(result)) {
            fprintf(stderr, "[video] %s: 0x%08lx\n", what, static_cast<unsigned long>(result));
        }
        return SUCCEEDED(result);
    }

    /** What the encoder's two sides have in common. */
    void describe(IMFMediaType* type, const GUID& format) const {
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(MF_MT_SUBTYPE, format);
        type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        type->SetUINT64(MF_MT_FRAME_SIZE, Pack(m_Width, m_Height));
        type->SetUINT64(MF_MT_FRAME_RATE, Pack(m_Pictures, 1));
        type->SetUINT64(MF_MT_PIXEL_ASPECT_RATIO, Pack(1, 1));
        type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
        type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
        type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
        type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
    }

    bool addPictures() {
        Ref<IMFMediaType> out, in;
        if (!check("type", GetLibrary().createMediaType(&out)) || !check("type", GetLibrary().createMediaType(&in))) {
            return false;
        }
        describe(out.get(), MFVideoFormat_H264);
        // A game's sharp edges and letters want more than a film.
        out->SetUINT32(MF_MT_AVG_BITRATE, m_Height >= 1080 ? 18000000 : 8000000);
        describe(in.get(), MFVideoFormat_NV12);
        in->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(m_Width));
        in->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
        return check("H.264", m_Writer->AddStream(out.get(), &m_PictureStream)) &&
               check("pictures", m_Writer->SetInputMediaType(m_PictureStream, in.get(), nullptr));
    }

    bool addSound() {
        Ref<IMFMediaType> out, in;
        if (!check("type", GetLibrary().createMediaType(&out)) || !check("type", GetLibrary().createMediaType(&in))) {
            return false;
        }
        for (IMFMediaType* type : {out.get(), in.get()}) {
            type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, SOUND_RATE);
            type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        }
        out->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
        out->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
        in->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        in->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
        in->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, SOUND_RATE * 4);
        return check("AAC", m_Writer->AddStream(out.get(), &m_SoundStream)) &&
               check("sound", m_Writer->SetInputMediaType(m_SoundStream, in.get(), nullptr));
    }

    bool write(DWORD stream, const void* data, size_t size, LONGLONG time, LONGLONG duration) {
        Ref<IMFMediaBuffer> buffer;
        Ref<IMFSample> sample;
        BYTE* to = nullptr;
        if (!check("memory", GetLibrary().createMemoryBuffer(static_cast<DWORD>(size), &buffer)) ||
            !check("memory", buffer->Lock(&to, nullptr, nullptr))) {
            return false;
        }
        memcpy(to, data, size);
        buffer->Unlock();
        buffer->SetCurrentLength(static_cast<DWORD>(size));
        if (!check("sample", GetLibrary().createSample(&sample))) {
            return false;
        }
        sample->AddBuffer(buffer.get());
        sample->SetSampleTime(time);
        sample->SetSampleDuration(duration);
        return check("write", m_Writer->WriteSample(stream, sample.get()));
    }

    std::wstring m_Path;
    const int m_Width, m_Height, m_Pictures;
    Ref<IMFSinkWriter> m_Writer;
    DWORD m_PictureStream = 0, m_SoundStream = 0;
    LONGLONG m_PictureCount = 0, m_SoundFrames = 0;
    bool m_HasSound = false;
    bool m_IsComStarted = false, m_IsStarted = false, m_IsMade = false, m_IsFinished = false;
};

}  // namespace

std::unique_ptr<VideoWriter> MakeVideoWriter(const std::string& path, int width, int height, int pictures) {
    if (!GetLibrary().isThere) {
        return nullptr;
    }
    std::unique_ptr<MediaFoundationWriter> writer(new MediaFoundationWriter(path, width, height, pictures));
    if (!writer->open()) {
        return nullptr;
    }
    return writer;
}

}  // namespace tools
}  // namespace pce
#elif defined(__APPLE__)
// Implemented in features/tool_kit/video_apple.mm using AVAssetWriter.
#elif !defined(__ANDROID__)
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <vector>

namespace pce {
namespace tools {
namespace {

std::string FindFfmpeg() {
    const char* pathEnv = getenv("PATH");
    if (pathEnv == nullptr || pathEnv[0] == '\0') {
        return {};
    }
    const char* cursor = pathEnv;
    for (;;) {
        const char* colon = strchr(cursor, ':');
        const size_t len = colon != nullptr ? static_cast<size_t>(colon - cursor) : strlen(cursor);
        if (len > 0) {
            std::string candidate(cursor, len);
            if (candidate.back() != '/') {
                candidate.push_back('/');
            }
            candidate += "ffmpeg";
            struct stat st;
            if (access(candidate.c_str(), X_OK) == 0 && stat(candidate.c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
                return candidate;
            }
        }
        if (colon == nullptr) {
            break;
        }
        cursor = colon + 1;
    }
    return {};
}

bool WaitChild(pid_t pid) {
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return false;
        }
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool WriteAllFd(int fd, const void* data, size_t size) {
    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    while (size > 0) {
        ssize_t n;
        do {
            n = write(fd, ptr, size);
        } while (n < 0 && errno == EINTR);
        if (n <= 0) {
            return false;
        }
        ptr += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

bool WriteAllPipe(int fd, const void* data, size_t size) {
    sigset_t pipeMask, oldMask;
    sigemptyset(&pipeMask);
    sigaddset(&pipeMask, SIGPIPE);
    const bool blocked = (pthread_sigmask(SIG_BLOCK, &pipeMask, &oldMask) == 0);
    const bool wasBlocked = blocked && sigismember(&oldMask, SIGPIPE) == 1;

    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    bool ok = true;
    int savedErrno = 0;
    while (size > 0) {
        ssize_t n;
        do {
            n = write(fd, ptr, size);
        } while (n < 0 && errno == EINTR);
        if (n <= 0) {
            savedErrno = errno;
            ok = false;
            break;
        }
        ptr += n;
        size -= static_cast<size_t>(n);
    }

    if (blocked && !wasBlocked) {
        if (!ok && savedErrno == EPIPE) {
            struct timespec zero = {0, 0};
            while (sigtimedwait(&pipeMask, nullptr, &zero) < 0 && errno == EINTR) {
            }
        }
        pthread_sigmask(SIG_SETMASK, &oldMask, nullptr);
    }
    return ok;
}

class FfmpegVideoWriter : public VideoWriter {
public:
    FfmpegVideoWriter(std::string ffmpeg, std::string path, int width, int height, int pictures)
        : m_Ffmpeg(std::move(ffmpeg)), m_Path(std::move(path)), m_Width(width), m_Height(height), m_Pictures(pictures) {}

    ~FfmpegVideoWriter() override {
        if (m_VideoPipeFd >= 0) {
            close(m_VideoPipeFd);
            m_VideoPipeFd = -1;
        }
        if (m_VideoPid > 0) {
            if (!m_IsFinished) {
                kill(m_VideoPid, SIGTERM);
            }
            WaitChild(m_VideoPid);
            m_VideoPid = -1;
        }
        if (m_AudioFd >= 0) {
            close(m_AudioFd);
            m_AudioFd = -1;
        }
        if (!m_TempVideo.empty()) {
            unlink(m_TempVideo.c_str());
            m_TempVideo.clear();
        }
        if (!m_TempAudio.empty()) {
            unlink(m_TempAudio.c_str());
            m_TempAudio.clear();
        }
        if (!m_IsFinished && m_DidStartMux) {
            unlink(m_Path.c_str());
        }
    }

    bool open() {
        std::string videoTmpl = m_Path + ".video.XXXXXX.mp4";
        const int videoFd = mkstemps(&videoTmpl[0], 4);
        if (videoFd < 0) {
            fprintf(stderr, "[video] mkstemps video: %s\n", strerror(errno));
            return false;
        }
        close(videoFd);
        m_TempVideo = std::move(videoTmpl);

        std::string audioTmpl = m_Path + ".audio.XXXXXX.pcm";
        m_AudioFd = mkstemps(&audioTmpl[0], 4);
        if (m_AudioFd < 0) {
            fprintf(stderr, "[video] mkstemps audio: %s\n", strerror(errno));
            return false;
        }
        m_TempAudio = std::move(audioTmpl);

        int pipeFds[2] = {-1, -1};
        if (pipe(pipeFds) != 0) {
            fprintf(stderr, "[video] pipe: %s\n", strerror(errno));
            return false;
        }

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_adddup2(&actions, pipeFds[0], STDIN_FILENO);
        posix_spawn_file_actions_addclose(&actions, pipeFds[0]);
        posix_spawn_file_actions_addclose(&actions, pipeFds[1]);
        posix_spawn_file_actions_addclose(&actions, m_AudioFd);

        const std::string sizeArg = std::to_string(m_Width) + "x" + std::to_string(m_Height);
        const std::string fpsArg = std::to_string(m_Pictures);
        std::vector<std::string> args = {
            m_Ffmpeg, "-y", "-v", "error", "-f", "rawvideo", "-pix_fmt", "nv12", "-s", sizeArg, "-r", fpsArg,
            "-i", "pipe:0", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-preset", "ultrafast", "-crf", "20",
            "-f", "mp4", m_TempVideo,
        };
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (std::string& arg : args) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);

        pid_t pid = -1;
        const int spawnErr = posix_spawnp(&pid, m_Ffmpeg.c_str(), &actions, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        close(pipeFds[0]);
        if (spawnErr != 0) {
            close(pipeFds[1]);
            fprintf(stderr, "[video] posix_spawnp video: %s\n", strerror(spawnErr));
            return false;
        }
        m_VideoPid = pid;
        m_VideoPipeFd = pipeFds[1];
        return true;
    }

    bool writePicture(const uint8_t* nv12) override {
        if (nv12 == nullptr || m_VideoPipeFd < 0) {
            return false;
        }
        const size_t bytes = static_cast<size_t>(m_Width) * static_cast<size_t>(m_Height) * 3u / 2u;
        return WriteAllPipe(m_VideoPipeFd, nv12, bytes);
    }

    bool writeSound(const int16_t* samples, int frames) override {
        if (frames <= 0) {
            return true;
        }
        if (samples == nullptr || m_AudioFd < 0) {
            return false;
        }
        const size_t bytes = static_cast<size_t>(frames) * 2u * sizeof(int16_t);
        if (!WriteAllFd(m_AudioFd, samples, bytes)) {
            return false;
        }
        m_SoundFrames += frames;
        return true;
    }

    bool finish() override {
        if (m_VideoPipeFd >= 0) {
            close(m_VideoPipeFd);
            m_VideoPipeFd = -1;
        }
        bool videoOk = false;
        if (m_VideoPid > 0) {
            videoOk = WaitChild(m_VideoPid);
            m_VideoPid = -1;
        }
        if (m_AudioFd >= 0) {
            if (close(m_AudioFd) != 0) {
                videoOk = false;
            }
            m_AudioFd = -1;
        }
        if (!videoOk) {
            cleanupTempFiles();
            return false;
        }
        if (m_SoundFrames > 0) {
            m_DidStartMux = true;
            const std::string rateArg = std::to_string(SOUND_RATE);
            std::vector<std::string> args = {
                m_Ffmpeg, "-y", "-v", "error", "-i", m_TempVideo, "-f", "s16le", "-ar", rateArg, "-ac", "2",
                "-i", m_TempAudio, "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-f", "mp4", m_Path,
            };
            std::vector<char*> argv;
            argv.reserve(args.size() + 1);
            for (std::string& arg : args) {
                argv.push_back(const_cast<char*>(arg.c_str()));
            }
            argv.push_back(nullptr);

            pid_t muxPid = -1;
            const int spawnErr = posix_spawnp(&muxPid, m_Ffmpeg.c_str(), nullptr, nullptr, argv.data(), environ);
            if (spawnErr != 0) {
                fprintf(stderr, "[video] posix_spawnp mux: %s\n", strerror(spawnErr));
                cleanupTempFiles();
                return false;
            }
            m_IsFinished = WaitChild(muxPid);
            cleanupTempFiles();
            if (!m_IsFinished) {
                unlink(m_Path.c_str());
            }
            return m_IsFinished;
        }
        if (rename(m_TempVideo.c_str(), m_Path.c_str()) == 0) {
            m_TempVideo.clear();
            m_IsFinished = true;
        } else {
            fprintf(stderr, "[video] rename: %s\n", strerror(errno));
        }
        cleanupTempFiles();
        return m_IsFinished;
    }

private:
    void cleanupTempFiles() {
        if (!m_TempVideo.empty()) {
            unlink(m_TempVideo.c_str());
            m_TempVideo.clear();
        }
        if (!m_TempAudio.empty()) {
            unlink(m_TempAudio.c_str());
            m_TempAudio.clear();
        }
    }

    const std::string m_Ffmpeg;
    const std::string m_Path;
    const int m_Width, m_Height, m_Pictures;
    std::string m_TempVideo;
    std::string m_TempAudio;
    int m_VideoPipeFd = -1;
    int m_AudioFd = -1;
    pid_t m_VideoPid = -1;
    int64_t m_SoundFrames = 0;
    bool m_DidStartMux = false;
    bool m_IsFinished = false;
};

}  // namespace

std::unique_ptr<VideoWriter> MakeVideoWriter(const std::string& path, int width, int height, int pictures) {
    if (path.empty() || width <= 0 || height <= 0 || (width & 1) != 0 || (height & 1) != 0 || pictures <= 0) {
        return nullptr;
    }
    std::string ffmpeg = FindFfmpeg();
    if (ffmpeg.empty()) {
        return nullptr;
    }
    std::unique_ptr<FfmpegVideoWriter> writer(new FfmpegVideoWriter(std::move(ffmpeg), path, width, height, pictures));
    if (!writer->open()) {
        return nullptr;
    }
    return writer;
}

}  // namespace tools
}  // namespace pce
#else
#include <stdio.h>

#include "port/video_export.h"

namespace pce {
namespace tools {

namespace {

/** Paper Cut's encoder for Android. Its pictures come as NV12 here, which it takes as they are. */
class AndroidVideoWriter : public VideoWriter {
public:
    explicit AndroidVideoWriter(const PortVideoEncoder& encoder) : m_Encoder(encoder) {}
    ~AndroidVideoWriter() override { end(false); }

    bool writePicture(const uint8_t* nv12) override { return portVideoAndroidNv12(m_Encoder.self, nv12, m_Count++) != 0; }
    bool writeSound(const int16_t* samples, int frames) override {
        return m_Encoder.audio(m_Encoder.self, samples, static_cast<unsigned>(frames)) != 0;
    }
    bool finish() override { return end(true); }

private:
    bool end(bool isKept) {
        if (m_IsEnded) {
            return false;
        }
        m_IsEnded = true;
        char why[128] = "";
        const bool isGood = m_Encoder.close(m_Encoder.self, isKept ? 1 : 0, why, sizeof(why)) != 0;
        if (!isGood) {
            fprintf(stderr, "[video] %s\n", why);
        }
        return isGood;
    }

    PortVideoEncoder m_Encoder;
    unsigned m_Count = 0;
    bool m_IsEnded = false;
};

}  // namespace

std::unique_ptr<VideoWriter> MakeVideoWriter(const std::string& path, int width, int height, int pictures) {
    PortVideoEncoder encoder = {};
    char why[128] = "";
    if (portVideoEncoderSystem(&encoder, path.c_str(), width, height, pictures, why, sizeof(why)) == 0) {
        fprintf(stderr, "[video] %s\n", why);
        return nullptr;
    }
    return std::make_unique<AndroidVideoWriter>(encoder);
}
}  // namespace tools
}  // namespace pce
#endif
