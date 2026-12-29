// The system's voice (pce/voice.h) on macOS 13+ and iOS 15+ using AVSpeechSynthesizer.
#include "pce/voice.h"

#if defined(__APPLE__)

#import <AVFAudio/AVFAudio.h>
#import <Foundation/Foundation.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>

namespace pce {
namespace voice {
namespace {

std::atomic<uint64_t> s_Generation{0};
std::atomic<bool> s_Speaking{false};

NSString* MapLanguage(const std::string& language) {
    static const struct {
        const char* code;
        NSString* bcp47;
    } LANGUAGES[] = {
        {"en", @"en-US"}, {"de", @"de-DE"}, {"fr", @"fr-FR"}, {"es", @"es-ES"}, {"it", @"it-IT"},
        {"nl", @"nl-NL"}, {"ja", @"ja-JP"}, {"ko", @"ko-KR"}, {"zh", @"zh-CN"},
    };
    for (const auto& entry : LANGUAGES) {
        if (language == entry.code) {
            return entry.bcp47;
        }
    }
    return [AVSpeechSynthesisVoice currentLanguageCode];
}

float MapRate(int rate) {
    const int clamped = std::clamp(rate, -10, 10);
    const float minRate = AVSpeechUtteranceMinimumSpeechRate;
    const float defRate = AVSpeechUtteranceDefaultSpeechRate;
    const float maxRate = AVSpeechUtteranceMaximumSpeechRate;
    const float r = static_cast<float>(clamped) / 10.0f;
    const float speechRate = r < 0.0f ? defRate + r * (defRate - minRate) : defRate + r * (maxRate - defRate);
    return std::clamp(speechRate, minRate, maxRate);
}

}  // namespace
}  // namespace voice
}  // namespace pce

@interface PceSpeechDelegate : NSObject <AVSpeechSynthesizerDelegate>
@property(nonatomic, strong) AVSpeechUtterance* activeUtterance;
@property(nonatomic, assign) uint64_t activeGeneration;
@end

@implementation PceSpeechDelegate

- (void)speechSynthesizer:(AVSpeechSynthesizer*)synthesizer didStartSpeechUtterance:(AVSpeechUtterance*)utterance {
    (void)synthesizer;
    if (utterance == self.activeUtterance && self.activeGeneration == pce::voice::s_Generation.load()) {
        pce::voice::s_Speaking.store(true);
    }
}

- (void)speechSynthesizer:(AVSpeechSynthesizer*)synthesizer didFinishSpeechUtterance:(AVSpeechUtterance*)utterance {
    (void)synthesizer;
    if (utterance == self.activeUtterance && self.activeGeneration == pce::voice::s_Generation.load()) {
        self.activeUtterance = nil;
        pce::voice::s_Speaking.store(false);
    }
}

- (void)speechSynthesizer:(AVSpeechSynthesizer*)synthesizer didCancelSpeechUtterance:(AVSpeechUtterance*)utterance {
    (void)synthesizer;
    if (utterance == self.activeUtterance && self.activeGeneration == pce::voice::s_Generation.load()) {
        self.activeUtterance = nil;
        pce::voice::s_Speaking.store(false);
    }
}

@end

namespace pce {
namespace voice {
namespace {

// Main-queue only.
AVSpeechSynthesizer* s_Synth = nil;
PceSpeechDelegate* s_Delegate = nil;

AVSpeechSynthesizer* EnsureSynthesizer() {
    if (s_Synth == nil) {
        s_Delegate = [[PceSpeechDelegate alloc] init];
        s_Synth = [[AVSpeechSynthesizer alloc] init];
        s_Synth.delegate = s_Delegate;
    }
    return s_Synth;
}

}  // namespace

void Say(const std::u16string& text, const std::string& language, int rate) {
    if (text.empty()) {
        Stop();
        return;
    }
    NSString* nsText = nil;
    NSString* bcp47 = nil;
    @autoreleasepool {
        nsText = [NSString stringWithCharacters:reinterpret_cast<const unichar*>(text.data()) length:text.size()];
        bcp47 = MapLanguage(language);
    }
    if (nsText == nil || [nsText length] == 0) {
        Stop();
        return;
    }
    const float speechRate = MapRate(rate);
    const uint64_t gen = s_Generation.fetch_add(1) + 1;
    s_Speaking.store(true);
    dispatch_async(dispatch_get_main_queue(), ^{
        if (s_Generation.load() != gen) {
            return;
        }
        AVSpeechSynthesizer* synth = EnsureSynthesizer();
        AVSpeechUtterance* utterance = [AVSpeechUtterance speechUtteranceWithString:nsText];
        AVSpeechSynthesisVoice* voice = bcp47 != nil ? [AVSpeechSynthesisVoice voiceWithLanguage:bcp47] : nil;
        if (voice == nil) {
            voice = [AVSpeechSynthesisVoice voiceWithLanguage:[AVSpeechSynthesisVoice currentLanguageCode]];
        }
        utterance.voice = voice;
        utterance.rate = speechRate;
        // Advance active tracking before stopping so didCancel for the prior utterance cannot clear s_Speaking.
        s_Delegate.activeUtterance = utterance;
        s_Delegate.activeGeneration = gen;
        [synth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
        [synth speakUtterance:utterance];
    });
}

void Stop() {
    const uint64_t gen = s_Generation.fetch_add(1) + 1;
    s_Speaking.store(false);
    dispatch_async(dispatch_get_main_queue(), ^{
        if (s_Generation.load() != gen || s_Synth == nil) {
            return;
        }
        s_Delegate.activeUtterance = nil;
        s_Delegate.activeGeneration = gen;
        [s_Synth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
    });
}

bool IsSpeaking() { return s_Speaking.load(); }

bool IsMissing() { return false; }

}  // namespace voice
}  // namespace pce

#endif
