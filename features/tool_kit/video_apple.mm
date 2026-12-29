// Apple video writer (macOS 13+ and iOS 15+) using AVAssetWriter with H.264 video and AAC audio.
#include "video.h"

#if defined(__APPLE__)

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>

#include <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <memory>
#include <string>

namespace pce {
namespace tools {
namespace {

class AppleVideoWriter : public VideoWriter {
public:
    AppleVideoWriter(const std::string& path, int width, int height, int pictures)
        : m_Path(path), m_Width(width), m_Height(height), m_Pictures(pictures) {}

    ~AppleVideoWriter() override {
        @autoreleasepool {
            if (m_IsStarted && !m_IsFinished && m_Writer != nil && m_Writer.status == AVAssetWriterStatusWriting) {
                [m_Writer cancelWriting];
            }
            m_Adaptor = nil;
            m_VideoInput = nil;
            m_AudioInput = nil;
            m_Writer = nil;
            if (m_AudioFormat != NULL) {
                CFRelease(m_AudioFormat);
                m_AudioFormat = NULL;
            }
            if (!m_IsFinished && m_FileTouched && m_URL != nil) {
                [[NSFileManager defaultManager] removeItemAtURL:m_URL error:nil];
            }
            m_URL = nil;
        }
    }

    bool open() {
        @autoreleasepool {
            NSString* nsPath = [NSString stringWithUTF8String:m_Path.c_str()];
            if (nsPath == nil || [nsPath length] == 0) {
                return false;
            }
            m_URL = [NSURL fileURLWithPath:nsPath];
            // AVAssetWriter fails if a file already exists at the output URL.
            [[NSFileManager defaultManager] removeItemAtURL:m_URL error:nil];

            NSError* error = nil;
            m_Writer = [[AVAssetWriter alloc] initWithURL:m_URL fileType:AVFileTypeMPEG4 error:&error];
            if (m_Writer == nil || error != nil) {
                fprintf(stderr, "[video] create writer: %s\n",
                        error != nil ? [[error localizedDescription] UTF8String] : "unknown error");
                return false;
            }
            m_FileTouched = true;

            if (!addVideoInput()) {
                return false;
            }
            m_HasSound = addAudioInput();

            if (![m_Writer startWriting]) {
                logWriterError("start writing");
                return false;
            }
            [m_Writer startSessionAtSourceTime:kCMTimeZero];
            m_IsStarted = true;
            return true;
        }
    }

    bool writePicture(const uint8_t* nv12) override {
        if (nv12 == nullptr || !m_IsStarted || m_IsFinished || m_Writer == nil || m_Adaptor == nil) {
            return false;
        }
        @autoreleasepool {
            if (!waitUntilReady(m_VideoInput)) {
                return false;
            }

            CVPixelBufferRef pb = NULL;
            CVReturn rc = kCVReturnError;
            if (m_Adaptor.pixelBufferPool != NULL) {
                rc = CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, m_Adaptor.pixelBufferPool, &pb);
            }
            if (rc != kCVReturnSuccess || pb == NULL) {
                NSDictionary* attrs = @{
                    (__bridge NSString*)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
                    (__bridge NSString*)kCVPixelBufferWidthKey : @(m_Width),
                    (__bridge NSString*)kCVPixelBufferHeightKey : @(m_Height),
                    (__bridge NSString*)kCVPixelBufferIOSurfacePropertiesKey : @{},
                };
                rc = CVPixelBufferCreate(kCFAllocatorDefault, static_cast<size_t>(m_Width), static_cast<size_t>(m_Height),
                                         kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, (__bridge CFDictionaryRef)attrs, &pb);
            }
            if (rc != kCVReturnSuccess || pb == NULL) {
                fprintf(stderr, "[video] create pixel buffer: %d\n", static_cast<int>(rc));
                return false;
            }

            if (CVPixelBufferLockBaseAddress(pb, 0) != kCVReturnSuccess) {
                CVPixelBufferRelease(pb);
                return false;
            }

            uint8_t* dstY = static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb, 0));
            const size_t dstYStride = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
            const size_t srcYStride = static_cast<size_t>(m_Width);
            if (dstY == NULL || dstYStride < srcYStride) {
                CVPixelBufferUnlockBaseAddress(pb, 0);
                CVPixelBufferRelease(pb);
                return false;
            }
            for (int y = 0; y < m_Height; y++) {
                memcpy(dstY + static_cast<size_t>(y) * dstYStride, nv12 + static_cast<size_t>(y) * srcYStride, srcYStride);
            }

            uint8_t* dstUV = static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb, 1));
            const size_t dstUVStride = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
            const size_t srcUVStride = static_cast<size_t>(m_Width);  // (width / 2) UV pairs = width bytes per row
            const int uvHeight = m_Height / 2;
            const uint8_t* srcUV = nv12 + static_cast<size_t>(m_Width) * static_cast<size_t>(m_Height);
            if (dstUV == NULL || dstUVStride < srcUVStride) {
                CVPixelBufferUnlockBaseAddress(pb, 0);
                CVPixelBufferRelease(pb);
                return false;
            }
            for (int y = 0; y < uvHeight; y++) {
                memcpy(dstUV + static_cast<size_t>(y) * dstUVStride, srcUV + static_cast<size_t>(y) * srcUVStride, srcUVStride);
            }
            CVPixelBufferUnlockBaseAddress(pb, 0);

            CVBufferSetAttachment(pb, kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2,
                                  kCVAttachmentMode_ShouldPropagate);
            CVBufferSetAttachment(pb, kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_709_2,
                                  kCVAttachmentMode_ShouldPropagate);
            CVBufferSetAttachment(pb, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2,
                                  kCVAttachmentMode_ShouldPropagate);

            const CMTime pts = CMTimeMake(m_PictureCount, m_Pictures);
            const BOOL ok = [m_Adaptor appendPixelBuffer:pb withPresentationTime:pts];
            CVPixelBufferRelease(pb);
            if (!ok) {
                logWriterError("append video");
                return false;
            }
            m_PictureCount++;
            return true;
        }
    }

    bool writeSound(const int16_t* samples, int frames) override {
        if (!m_HasSound || frames <= 0) {
            return true;
        }
        if (samples == nullptr || !m_IsStarted || m_IsFinished || m_Writer == nil || m_AudioInput == nil || m_AudioFormat == NULL) {
            return false;
        }
        @autoreleasepool {
            if (!waitUntilReady(m_AudioInput)) {
                return false;
            }
            const size_t byteSize = static_cast<size_t>(frames) * 2u * sizeof(int16_t);
            CMBlockBufferRef block = NULL;
            OSStatus st = CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, byteSize, kCFAllocatorDefault, NULL, 0,
                                                             byteSize, kCMBlockBufferAssureMemoryNowFlag, &block);
            if (st != noErr || block == NULL) {
                fprintf(stderr, "[video] audio block: %d\n", static_cast<int>(st));
                return false;
            }
            st = CMBlockBufferReplaceDataBytes(samples, block, 0, byteSize);
            if (st != noErr) {
                CFRelease(block);
                fprintf(stderr, "[video] audio copy: %d\n", static_cast<int>(st));
                return false;
            }

            CMSampleBufferRef sample = NULL;
            const CMTime pts = CMTimeMake(m_SoundFrames, SOUND_RATE);
            st = CMAudioSampleBufferCreateReadyWithPacketDescriptions(kCFAllocatorDefault, block, m_AudioFormat,
                                                                      static_cast<CMItemCount>(frames), pts, NULL, &sample);
            CFRelease(block);
            if (st != noErr || sample == NULL) {
                fprintf(stderr, "[video] audio sample: %d\n", static_cast<int>(st));
                return false;
            }

            const BOOL ok = [m_AudioInput appendSampleBuffer:sample];
            CFRelease(sample);
            if (!ok) {
                logWriterError("append audio");
                return false;
            }
            m_SoundFrames += frames;
            return true;
        }
    }

    bool finish() override {
        @autoreleasepool {
            if (!m_IsStarted || m_Writer == nil) {
                return false;
            }
            if (m_Writer.status == AVAssetWriterStatusFailed || m_Writer.status == AVAssetWriterStatusCancelled) {
                logWriterError("finish pre-check");
                return false;
            }
            [m_VideoInput markAsFinished];
            if (m_HasSound && m_AudioInput != nil) {
                [m_AudioInput markAsFinished];
            }
            dispatch_semaphore_t sem = dispatch_semaphore_create(0);
            [m_Writer finishWritingWithCompletionHandler:^{
                dispatch_semaphore_signal(sem);
            }];
            dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
            m_IsFinished = (m_Writer.status == AVAssetWriterStatusCompleted);
            if (!m_IsFinished) {
                logWriterError("finish");
            }
            return m_IsFinished;
        }
    }

private:
    void logWriterError(const char* stage) const {
        NSError* error = m_Writer != nil ? m_Writer.error : nil;
        fprintf(stderr, "[video] %s: status=%ld err=%s\n", stage, m_Writer != nil ? static_cast<long>(m_Writer.status) : -1L,
                error != nil ? [[error localizedDescription] UTF8String] : "none");
    }

    bool waitUntilReady(AVAssetWriterInput* input) const {
        static const int kMaxWaitIterations = 5000;  // ~10s at 2ms per poll
        for (int i = 0; i < kMaxWaitIterations; i++) {
            if (m_Writer.status == AVAssetWriterStatusFailed || m_Writer.status == AVAssetWriterStatusCancelled) {
                logWriterError("writer failed while waiting");
                return false;
            }
            if ([input isReadyForMoreMediaData]) {
                return true;
            }
            [NSThread sleepForTimeInterval:0.002];
        }
        fprintf(stderr, "[video] timed out waiting for encoder input\n");
        return false;
    }

    bool addVideoInput() {
        const int bitrate = m_Height >= 1080 ? 18000000 : 8000000;
        NSDictionary* compression = @{
            AVVideoAverageBitRateKey : @(bitrate),
            AVVideoExpectedSourceFrameRateKey : @(m_Pictures),
        };
        NSDictionary* colorProps = @{
            AVVideoColorPrimariesKey : AVVideoColorPrimaries_ITU_R_709_2,
            AVVideoTransferFunctionKey : AVVideoTransferFunction_ITU_R_709_2,
            AVVideoYCbCrMatrixKey : AVVideoYCbCrMatrix_ITU_R_709_2,
        };
        NSDictionary* videoSettings = @{
            AVVideoCodecKey : AVVideoCodecTypeH264,
            AVVideoWidthKey : @(m_Width),
            AVVideoHeightKey : @(m_Height),
            AVVideoCompressionPropertiesKey : compression,
            AVVideoColorPropertiesKey : colorProps,
        };
        m_VideoInput = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:videoSettings];
        m_VideoInput.expectsMediaDataInRealTime = NO;
        NSDictionary* pixelAttrs = @{
            (__bridge NSString*)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
            (__bridge NSString*)kCVPixelBufferWidthKey : @(m_Width),
            (__bridge NSString*)kCVPixelBufferHeightKey : @(m_Height),
        };
        m_Adaptor = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:m_VideoInput
                                                                                    sourcePixelBufferAttributes:pixelAttrs];
        if (m_VideoInput == nil || m_Adaptor == nil || ![m_Writer canAddInput:m_VideoInput]) {
            fprintf(stderr, "[video] cannot add H.264 video input\n");
            return false;
        }
        [m_Writer addInput:m_VideoInput];
        return true;
    }

    bool addAudioInput() {
        AudioStreamBasicDescription asbd;
        memset(&asbd, 0, sizeof(asbd));
        asbd.mSampleRate = static_cast<Float64>(SOUND_RATE);
        asbd.mFormatID = kAudioFormatLinearPCM;
        asbd.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
        asbd.mFramesPerPacket = 1;
        asbd.mChannelsPerFrame = 2;
        asbd.mBitsPerChannel = 16;
        asbd.mBytesPerFrame = 4;
        asbd.mBytesPerPacket = 4;

        AudioChannelLayout layout;
        memset(&layout, 0, sizeof(layout));
        layout.mChannelLayoutTag = kAudioChannelLayoutTag_Stereo;

        const OSStatus st =
            CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &asbd, sizeof(layout), &layout, 0, NULL, NULL, &m_AudioFormat);
        if (st != noErr || m_AudioFormat == NULL) {
            fprintf(stderr, "[video] audio format desc: %d\n", static_cast<int>(st));
            return false;
        }

        NSData* layoutData = [NSData dataWithBytes:&layout length:sizeof(layout)];
        NSDictionary* audioSettings = @{
            AVFormatIDKey : @(kAudioFormatMPEG4AAC),
            AVSampleRateKey : @(SOUND_RATE),
            AVNumberOfChannelsKey : @(2),
            AVEncoderBitRateKey : @(192000),
            AVChannelLayoutKey : layoutData,
        };
        m_AudioInput = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio outputSettings:audioSettings];
        m_AudioInput.expectsMediaDataInRealTime = NO;
        if (m_AudioInput == nil || ![m_Writer canAddInput:m_AudioInput]) {
            fprintf(stderr, "[video] cannot add AAC audio input; writing video without sound\n");
            m_AudioInput = nil;
            return false;
        }
        [m_Writer addInput:m_AudioInput];
        return true;
    }

    const std::string m_Path;
    const int m_Width, m_Height, m_Pictures;
    NSURL* m_URL = nil;
    AVAssetWriter* m_Writer = nil;
    AVAssetWriterInput* m_VideoInput = nil;
    AVAssetWriterInput* m_AudioInput = nil;
    AVAssetWriterInputPixelBufferAdaptor* m_Adaptor = nil;
    CMAudioFormatDescriptionRef m_AudioFormat = NULL;
    int64_t m_PictureCount = 0;
    int64_t m_SoundFrames = 0;
    bool m_HasSound = false;
    bool m_FileTouched = false;
    bool m_IsStarted = false;
    bool m_IsFinished = false;
};

}  // namespace

std::unique_ptr<VideoWriter> MakeVideoWriter(const std::string& path, int width, int height, int pictures) {
    if (path.empty() || width <= 0 || height <= 0 || (width & 1) != 0 || (height & 1) != 0 || pictures <= 0) {
        return nullptr;
    }
    std::unique_ptr<AppleVideoWriter> writer(new AppleVideoWriter(path, width, height, pictures));
    if (!writer->open()) {
        return nullptr;
    }
    return writer;
}

}  // namespace tools
}  // namespace pce

#endif
