// What the host tells the game about the machine it runs on.
#pragma once

#include <stdint.h>

#include "nn/os/os_SystemEvent.h"
#include "nn/settings/settings_Language.h"

namespace pce {

// Queues a message for nn::oe::PopNotificationMessage (the values are nn::oe::Message*).
void PostNotificationMessage(uint32_t message);

// Asks the game to end. It finishes saving, leaves the exit handling section and then sleeps for good, so the
// host ends the process once WaitForExitRequestHandled returns true.
void RequestExit();
bool WaitForExitRequestHandled(int milliseconds);
// Called by RequestExit, on its thread, before anything else.
void SetExitListener(void (*listener)());

// Tests run faster than real time with a clock that stands still but for StepClock. Call UseStepClock before the game starts.
void UseStepClock();
void StepClock(int64_t nanoseconds);  // nothing happens without UseStepClock

// The language of the game; takes effect if set before StartGame. US English by default.
void SetLanguage(nn::settings::Language language);

// For the libraries that hand out system events (audio): set one up and signal it.
void CreateSystemEvent(nn::os::SystemEventType* event, bool autoClear);
void SignalSystemEvent(nn::os::SystemEventType* event);

}  // namespace pce
