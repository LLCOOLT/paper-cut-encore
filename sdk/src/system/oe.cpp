// The console as the game sees it: docked, at normal clocks, always in focus.

#include "nn/oe/oe_ApplicationApi.h"
#include "nn/oe/oe_IdleApi.h"
#include "nn/oe/oe_PerformanceApi.h"
#include "pce/system.h"

#include <atomic>

#include "../os/internal.h"

// Declared only by the game's main_loop.cpp.
namespace nn {
namespace oe {

settings::LanguageCode GetDesiredLanguage();

}  // namespace oe
}  // namespace nn

namespace {

const uint32_t MESSAGE_CAPACITY = 64;
const int FOCUS_IN_FOCUS = 1;

struct State {
    uint32_t messages[MESSAGE_CAPACITY];
    uint32_t head;
    uint32_t count;
    int exitSections;
    bool exitRequested;
};

State s_State;
std::atomic<int> s_Language{nn::settings::Language_AmericanEnglish};
std::atomic<float> s_ApplicationVolume{1.0f};
std::atomic<float> s_AppletVolume{1.0f};
std::atomic<bool> s_InactivityExtended{false};
// From the first call, which nn::oe::Initialize makes.
int64_t ActiveNanoseconds() {
    static const int64_t start = pce::os::MonotonicNanoseconds();
    return pce::os::MonotonicNanoseconds() - start;
}

pce::os::Bucket& StateBucket() { return pce::os::BucketFor(&s_State); }

}  // namespace

void pce::PostNotificationMessage(uint32_t message) {
    os::Bucket& bucket = StateBucket();
    std::lock_guard<std::mutex> lock(bucket.mutex);
    if (s_State.count == MESSAGE_CAPACITY) {
        // Nobody is listening; drop the oldest.
        s_State.head = (s_State.head + 1) % MESSAGE_CAPACITY;
        s_State.count--;
    }
    s_State.messages[(s_State.head + s_State.count) % MESSAGE_CAPACITY] = message;
    s_State.count++;
    bucket.changed.notify_all();
}

static std::atomic<void (*)()> s_ExitListener{nullptr};

void pce::SetExitListener(void (*listener)()) { s_ExitListener = listener; }

void pce::RequestExit() {
    if (void (*const listener)() = s_ExitListener) {
        listener();
    }
    {
        std::lock_guard<std::mutex> lock(StateBucket().mutex);
        s_State.exitRequested = true;
    }
    PostNotificationMessage(nn::oe::MessageExitRequest);
}

bool pce::WaitForExitRequestHandled(int milliseconds) {
    os::Bucket& bucket = StateBucket();
    std::unique_lock<std::mutex> lock(bucket.mutex);
    return os::WaitFor(bucket, lock, static_cast<int64_t>(milliseconds) * 1000000,
                       [] { return s_State.exitRequested && s_State.exitSections == 0; });
}

void pce::SetLanguage(nn::settings::Language language) { s_Language = language; }

void nn::oe::Initialize() { ActiveNanoseconds(); }

nn::settings::LanguageCode nn::oe::GetDesiredLanguage() {
    return nn::settings::LanguageCode::Make(static_cast<nn::settings::Language>(s_Language.load()));
}

nn::oe::OperationMode nn::oe::GetOperationMode() { return OperationMode_Console; }

nn::oe::PerformanceMode nn::oe::GetPerformanceMode() { return PerformanceMode_Normal; }

// The header's FocusState names no values.
nn::oe::FocusState nn::oe::GetCurrentFocusState() { return static_cast<FocusState>(FOCUS_IN_FOCUS); }

// Blocks until the host posts something.
nn::oe::Message nn::oe::PopNotificationMessage() {
    pce::os::Bucket& bucket = StateBucket();
    std::unique_lock<std::mutex> lock(bucket.mutex);
    bucket.changed.wait(lock, [] { return s_State.count > 0; });
    Message message = s_State.messages[s_State.head];
    s_State.head = (s_State.head + 1) % MESSAGE_CAPACITY;
    s_State.count--;
    return message;
}

// The console's clock speeds, focus handling and notification switches have nothing to control here.
void nn::oe::SetPerformanceConfiguration(PerformanceMode, int32_t) {}
void nn::oe::SetCpuBoostMode(CpuBoostMode) {}
void nn::oe::SetFocusHandlingMode(FocusHandlingMode) {}
void nn::oe::SetOperationModeChangedNotificationEnabled(bool) {}
void nn::oe::SetPerformanceModeChangedNotificationEnabled(bool) {}
void nn::oe::SetResumeNotificationEnabled(bool) {}

void nn::oe::GetExpectedVolumeBalance(float* application, float* applet) {
    *application = s_ApplicationVolume;
    *applet = s_AppletVolume;
}

void nn::oe::SetExpectedVolumeBalance(float application, float applet) {
    s_ApplicationVolume = application;
    s_AppletVolume = applet;
}

void nn::oe::EnterExitRequestHandlingSection() {
    std::lock_guard<std::mutex> lock(StateBucket().mutex);
    s_State.exitSections++;
}

void nn::oe::LeaveExitRequestHandlingSection() {
    pce::os::Bucket& bucket = StateBucket();
    std::lock_guard<std::mutex> lock(bucket.mutex);
    if (s_State.exitSections > 0) {
        s_State.exitSections--;
    }
    bucket.changed.notify_all();
}

nn::TimeSpan nn::oe::GetProgramTotalActiveTime() {
    return nn::TimeSpan::FromNanoSeconds(ActiveNanoseconds());
}

bool nn::oe::IsUserInactivityDetectionTimeExtended() { return s_InactivityExtended; }
void nn::oe::SetUserInactivityDetectionTimeExtended(bool isExtended) { s_InactivityExtended = isExtended; }
