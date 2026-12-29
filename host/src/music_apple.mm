// Native custom music decoding on macOS and iOS via AudioToolbox (ExtAudioFile).
#if defined(__APPLE__)

#include <AudioToolbox/ExtendedAudioFile.h>
#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

#include "pce/audio.h"
#include "pce/music.h"

namespace pce {
namespace audio {
namespace {

class AppleMusicFile : public MusicFile {
public:
    ~AppleMusicFile() override {
        if (m_File != nullptr) {
            ExtAudioFileDispose(m_File);
            m_File = nullptr;
        }
    }

    bool Open(const std::string& path) {
        if (path.empty()) {
            return false;
        }
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, reinterpret_cast<const UInt8*>(path.data()), static_cast<CFIndex>(path.size()), false);
        if (url == nullptr) {
            return false;
        }
        OSStatus status = ExtAudioFileOpenURL(url, &m_File);
        CFRelease(url);
        if (status != noErr || m_File == nullptr) {
            m_File = nullptr;
            return false;
        }

        AudioStreamBasicDescription fileFormat = {};
        UInt32 propSize = sizeof(fileFormat);
        status = ExtAudioFileGetProperty(m_File, kExtAudioFileProperty_FileDataFormat, &propSize, &fileFormat);
        if (status != noErr || !std::isfinite(fileFormat.mSampleRate) || fileFormat.mSampleRate <= 0.0 ||
            fileFormat.mChannelsPerFrame == 0) {
            return false;
        }
        m_FileRate = fileFormat.mSampleRate;

        SInt64 fileFrames = 0;
        propSize = sizeof(fileFrames);
        if (ExtAudioFileGetProperty(m_File, kExtAudioFileProperty_FileLengthFrames, &propSize, &fileFrames) == noErr &&
            fileFrames > 0) {
            m_FileLengthFrames = static_cast<int64_t>(fileFrames);
            const double outFrames =
                static_cast<double>(fileFrames) * static_cast<double>(SAMPLE_RATE) / m_FileRate;
            if (std::isfinite(outFrames) && outFrames > 0.0) {
                m_Length = static_cast<int64_t>(outFrames);
            }
        }

        AudioStreamBasicDescription clientFormat = {};
        clientFormat.mSampleRate = static_cast<Float64>(SAMPLE_RATE);
        clientFormat.mFormatID = kAudioFormatLinearPCM;
        clientFormat.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        clientFormat.mFramesPerPacket = 1;
        clientFormat.mChannelsPerFrame = 2;
        clientFormat.mBitsPerChannel = 32;
        clientFormat.mBytesPerPacket = sizeof(float) * 2;
        clientFormat.mBytesPerFrame = sizeof(float) * 2;
        status = ExtAudioFileSetProperty(m_File, kExtAudioFileProperty_ClientDataFormat, sizeof(clientFormat),
                                         &clientFormat);
        return status == noErr;
    }

    int Read(float (*out)[2], int count) override {
        if (m_File == nullptr || out == nullptr || count <= 0) {
            return 0;
        }
        int total = 0;
        while (total < count) {
            UInt32 frames = static_cast<UInt32>(std::min(count - total, 65536));
            AudioBufferList bufferList = {};
            bufferList.mNumberBuffers = 1;
            bufferList.mBuffers[0].mNumberChannels = 2;
            bufferList.mBuffers[0].mDataByteSize = frames * static_cast<UInt32>(sizeof(float) * 2);
            bufferList.mBuffers[0].mData = out + total;
            const OSStatus status = ExtAudioFileRead(m_File, &frames, &bufferList);
            if (status != noErr || frames == 0) {
                break;
            }
            total += static_cast<int>(frames);
        }
        return total;
    }

    bool Seek(int64_t frame) override {
        if (m_File == nullptr || m_FileRate <= 0.0 || frame < 0 || (m_Length > 0 && frame >= m_Length)) {
            return false;
        }
        const double targetDouble = static_cast<double>(frame) * m_FileRate / static_cast<double>(SAMPLE_RATE);
        if (!std::isfinite(targetDouble) || targetDouble < 0.0) {
            return false;
        }
        const SInt64 targetFrame = static_cast<SInt64>(targetDouble);
        if (m_FileLengthFrames > 0 && targetFrame >= m_FileLengthFrames) {
            return false;
        }
        return ExtAudioFileSeek(m_File, targetFrame) == noErr;
    }

    int64_t GetLength() const override { return m_Length; }

private:
    ExtAudioFileRef m_File = nullptr;
    double m_FileRate = 0.0;
    int64_t m_FileLengthFrames = 0;
    int64_t m_Length = 0;
};

}  // namespace

std::unique_ptr<MusicFile> OpenAppleMusicFile(const std::string& path) {
    auto file = std::make_unique<AppleMusicFile>();
    if (!file->Open(path)) {
        return nullptr;
    }
    return file;
}

}  // namespace audio
}  // namespace pce

#endif
