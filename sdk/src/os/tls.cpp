#include "nn/os/os_ThreadLocalStorage.h"

#include "internal.h"
#include "tls.h"

namespace {

const uint32_t SLOT_COUNT = 128;

struct Slot {
    bool used;
    uint32_t generation;  // so that a reused slot does not show another thread's old value
    nn::os::TlsDestructor destructor;
};

struct Value {
    uint32_t generation;
    uintptr_t value;
};

std::mutex s_Mutex;
Slot s_Slots[SLOT_COUNT];
thread_local Value t_Values[SLOT_COUNT];

}  // namespace

nn::Result nn::os::AllocateTlsSlot(TlsSlot* slot, TlsDestructor destructor) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    for (uint32_t i = 0; i < SLOT_COUNT; i++) {
        if (!s_Slots[i].used) {
            s_Slots[i].used = true;
            s_Slots[i].generation++;
            s_Slots[i].destructor = destructor;
            slot->_innerValue = i;
            return nn::Result();
        }
    }
    pce::os::Fatal("out of thread-local slots");
}

void nn::os::FreeTlsSlot(TlsSlot slot) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Slots[slot._innerValue % SLOT_COUNT].used = false;
}

// Get and Set take no lock: the game only uses a slot between its allocation and its release.
uintptr_t nn::os::GetTlsValue(TlsSlot slot) {
    uint32_t i = slot._innerValue % SLOT_COUNT;
    return t_Values[i].generation == s_Slots[i].generation ? t_Values[i].value : 0;
}

void nn::os::SetTlsValue(TlsSlot slot, uintptr_t value) {
    uint32_t i = slot._innerValue % SLOT_COUNT;
    t_Values[i].generation = s_Slots[i].generation;
    t_Values[i].value = value;
}

void pce::os::RunTlsDestructors() {
    for (uint32_t i = 0; i < SLOT_COUNT; i++) {
        nn::os::TlsDestructor destructor = nullptr;
        uintptr_t value = 0;
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            if (s_Slots[i].used && t_Values[i].generation == s_Slots[i].generation) {
                destructor = s_Slots[i].destructor;
                value = t_Values[i].value;
                t_Values[i].value = 0;
            }
        }
        if (destructor != nullptr && value != 0) {
            destructor(value);
        }
    }
}
