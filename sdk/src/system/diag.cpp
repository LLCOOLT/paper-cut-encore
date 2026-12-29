#include "nn/diag/diag_Abort.h"

#include "../os/internal.h"

void nn::diag::detail::AbortImpl(const Result* result) {
    // The module is in bits 0-8, the description in bits 9-21.
    unsigned value = result->GetInnerValueForDebug();
    pce::os::Fatal("the game aborted on a failed result 0x%x (module %u, description %u)", value, value & 0x1ff,
                   value >> 9 & 0x1fff);
}

void nn::diag::detail::AbortImpl() { pce::os::Fatal("the game aborted (a check failed)"); }

bool nn::diag::detail::NotNullImpl(uintptr_t pointer) { return pointer != 0; }

void nn::detail::UnexpectedDefaultImpl() { pce::os::Fatal("the game aborted (a value no case expects)"); }
