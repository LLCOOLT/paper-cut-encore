// Tests of the PC implementations of nn::os, mem, diag, time, settings, oe and account. Returns non-zero on failure.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <new>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifdef _WIN32
#include <windows.h>
#undef GetCurrentTime
#endif

#include "nn/account/account_Api.h"
#include "nn/diag/diag_Abort.h"
#include "nn/mem/mem_StandardAllocator.h"
#include "nn/oe/oe_ApplicationApi.h"
#include "nn/oe/oe_IdleApi.h"
#include "nn/oe/oe_PerformanceApi.h"
#include "nn/os/os_Event.h"
#include "nn/os/os_Fiber.h"
#include "nn/os/os_LightEvent.h"
#include "nn/os/os_LightMessageQueue.h"
#include "nn/os/os_MemoryInfo.h"
#include "nn/os/os_MessageQueue.h"
#include "nn/os/os_MultiWait.h"
#include "nn/os/os_Mutex.h"
#include "nn/os/os_ReaderWriterLock.h"
#include "nn/os/os_SystemEvent.h"
#include "nn/os/os_Thread.h"
#include "nn/os/os_ThreadLocalStorage.h"
#include "nn/os/os_TimerEvent.h"
#include "nn/time/time_Api.h"
#include "pce/system.h"

namespace nn {
namespace os {
struct SemaphoreType {
    uint64_t storage[5];
};
void InitializeSemaphore(SemaphoreType* semaphore, int initialCount, int maxCount);
void FinalizeSemaphore(SemaphoreType* semaphore);
void AcquireSemaphore(SemaphoreType* semaphore);
void ReleaseSemaphore(SemaphoreType* semaphore);
void ReleaseSemaphore(SemaphoreType* semaphore, int count);
}  // namespace os
namespace oe {
settings::LanguageCode GetDesiredLanguage();
}
namespace settings {
int32_t GetAvailableLanguageCodes(LanguageCode* outCodes, int32_t count);
}
namespace time {
Result Initialize();
}
}  // namespace nn

static std::atomic<int> s_Failures{0};
#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);       \
            fflush(stdout);                                                     \
            s_Failures++;                                                       \
        }                                                                       \
    } while (0)

// The game replaces these; the allocator must never come here.
static thread_local bool t_InAllocator;
static std::atomic<int> s_NewInAllocator{0};
void* operator new(size_t size) {
    if (t_InAllocator) {
        s_NewInAllocator++;
    }
    return malloc(size);
}
void operator delete(void* pointer) noexcept { free(pointer); }
void operator delete(void* pointer, size_t) noexcept { free(pointer); }

// Runs before every static constructor of default priority, as mem::g_Manager's set-up will.
static nn::mem::StandardAllocator* s_Early;
alignas(nn::mem::StandardAllocator) static unsigned char s_EarlyStorage[sizeof(nn::mem::StandardAllocator)];
static void* s_EarlyBlock;
__attribute__((constructor(101))) static void BeforeStaticConstructors() {
    t_InAllocator = true;
    nn::os::MemoryInfo info;
    nn::os::QueryMemoryInfo(&info);
    s_Early = new (s_EarlyStorage) nn::mem::StandardAllocator();
    s_Early->Initialize(nullptr, 0xf80000000, false);
    s_EarlyBlock = s_Early->Allocate(100, 0x10);
    memset(s_EarlyBlock, 0x5a, 100);
    t_InAllocator = false;
}

// A static mutex made by a constructor, as the game has.
static nn::os::Mutex s_StaticMutex(true);

using nn::TimeSpan;
namespace os = nn::os;

static TimeSpan Ms(int64_t ms) { return TimeSpan::FromMilliSeconds(ms); }
static double Seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Waits up to 2 s for `condition`: how long a thread takes to get somewhere is up to the PC.
template <class Condition>
static bool Eventually(Condition condition) {
    const double end = Seconds() + 2;
    while (!condition()) {
        if (Seconds() > end) {
            return false;
        }
        os::SleepThread(Ms(1));
    }
    return true;
}

// A thread running `function` until Join.
struct Thread {
    os::ThreadType type;
    Thread() = default;
    Thread(os::ThreadFunction function, void* argument, int priority = 16) { Start(function, argument, priority); }
    void Start(os::ThreadFunction function, void* argument, int priority = 16) {
        CHECK(os::CreateThread(&type, function, argument, nullptr, 0x4000, priority).IsSuccess());
        os::SetThreadName(&type, "test");
        os::StartThread(&type);
    }
    void Join() {
        os::WaitThread(&type);
        os::DestroyThread(&type);
    }
};

static void TestThreads() {
    static os::ThreadType* seen;
    static int priority;
    Thread thread(
        [](void*) {
            seen = os::GetCurrentThread();
            priority = os::GetThreadCurrentPriority(os::GetCurrentThread());
            os::SleepThread(Ms(20));
        },
        nullptr, 7);
    thread.Join();
    CHECK(seen == &thread.type);
    CHECK(priority == 7);
    CHECK(os::GetThreadCurrentPriority(os::GetCurrentThread()) == 16);
    CHECK(os::GetThreadAvailableCoreMask() == 7);
    CHECK(os::GetCurrentCoreNumber() == 0);
    os::ThreadType unstarted;
    os::CreateThread(&unstarted, [](void*) {}, nullptr, nullptr, 0x1000, 16, 2);
    os::WaitThread(&unstarted);
    os::DestroyThread(&unstarted);
    os::YieldThread();
    double before = Seconds();
    os::SleepThread(Ms(16));
    double slept = Seconds() - before;
    CHECK(slept >= 0.0155 && slept < 1);
}

static os::MutexType s_Mutex;
static int s_Counter;

static void TestMutex() {
    for (int recursive = 0; recursive < 2; recursive++) {
        os::InitializeMutex(&s_Mutex, recursive != 0, 0);
        s_Counter = 0;
        static bool isRecursive;
        isRecursive = recursive != 0;
        Thread threads[4];
        for (Thread& thread : threads) {
            thread.Start(
                [](void*) {
                    for (int i = 0; i < 5000; i++) {
                        os::LockMutex(&s_Mutex);
                        if (isRecursive) {
                            os::LockMutex(&s_Mutex);
                        }
                        s_Counter++;
                        if (isRecursive) {
                            os::UnlockMutex(&s_Mutex);
                        }
                        os::UnlockMutex(&s_Mutex);
                    }
                },
                nullptr);
        }
        for (Thread& thread : threads) {
            thread.Join();
        }
        CHECK(s_Counter == 20000);
        os::LockMutex(&s_Mutex);
        CHECK(os::TryLockMutex(&s_Mutex) == (recursive != 0));
        if (recursive) {
            os::UnlockMutex(&s_Mutex);
        }
        static bool other;
        Thread thread([](void*) { other = os::TryLockMutex(&s_Mutex); }, nullptr);
        thread.Join();
        CHECK(!other);
        os::UnlockMutex(&s_Mutex);
        os::FinalizeMutex(&s_Mutex);
    }
    CHECK(s_StaticMutex.TryLock());
    s_StaticMutex.Unlock();
}

static os::LightEventType s_Light;
static os::EventType s_Event;
static std::atomic<int> s_Woken;

static void TestLightEvents() {
    os::InitializeLightEvent(&s_Light, false, os::EventClearMode_AutoClear);
    CHECK(!os::TryWaitLightEvent(&s_Light));
    double before = Seconds();
    CHECK(!os::TimedWaitLightEvent(&s_Light, Ms(30)));
    CHECK(Seconds() - before >= 0.025);
    os::SignalLightEvent(&s_Light);
    CHECK(os::TryWaitLightEvent(&s_Light));
    CHECK(!os::TryWaitLightEvent(&s_Light));
    os::SignalLightEvent(&s_Light);
    CHECK(os::TimedWaitLightEvent(&s_Light, Ms(1000)));
    // Auto-clear: one signal, one waiter.
    s_Woken = 0;
    Thread a([](void*) { os::WaitLightEvent(&s_Light); s_Woken++; }, nullptr);
    Thread b([](void*) { os::WaitLightEvent(&s_Light); s_Woken++; }, nullptr);
    os::SleepThread(Ms(20));
    os::SignalLightEvent(&s_Light);
    CHECK(Eventually([] { return s_Woken >= 1; }));
    os::SleepThread(Ms(40));
    CHECK(s_Woken == 1);
    os::SignalLightEvent(&s_Light);
    a.Join();
    b.Join();
    CHECK(s_Woken == 2);
    os::FinalizeLightEvent(&s_Light);

    // Manual-clear: a signal wakes every waiter, even when cleared at once.
    os::InitializeLightEvent(&s_Light, false, os::EventClearMode_ManualClear);
    s_Woken = 0;
    Thread c([](void*) { os::WaitLightEvent(&s_Light); s_Woken++; }, nullptr);
    Thread d([](void*) { os::WaitLightEvent(&s_Light); s_Woken++; }, nullptr);
    // Long enough for both to be waiting.
    os::SleepThread(Ms(200));
    os::SignalLightEvent(&s_Light);
    os::ClearLightEvent(&s_Light);
    CHECK(Eventually([] { return s_Woken == 2; }));
    os::SignalLightEvent(&s_Light);  // lets a straggler go after a failure
    c.Join();
    d.Join();
    os::SignalLightEvent(&s_Light);
    CHECK(os::TryWaitLightEvent(&s_Light) && os::TryWaitLightEvent(&s_Light));
    os::InitializeLightEvent(&s_Light, true, os::EventClearMode_ManualClear);
    CHECK(os::TryWaitLightEvent(&s_Light));
}

static void TestEventsAndMultiWait() {
    os::InitializeEvent(&s_Event, true, os::EventClearMode_AutoClear);
    CHECK(os::TryWaitEvent(&s_Event));
    CHECK(!os::TryWaitEvent(&s_Event));
    Thread a([](void*) { os::SleepThread(Ms(20)); os::SignalEvent(&s_Event); }, nullptr);
    os::WaitEvent(&s_Event);
    a.Join();
    os::FinalizeEvent(&s_Event);
    os::InitializeEvent(&s_Event, false, os::EventClearMode_ManualClear);
    os::SignalEvent(&s_Event);
    CHECK(os::TryWaitEvent(&s_Event) && os::TryWaitEvent(&s_Event));
    os::ClearEvent(&s_Event);
    CHECK(!os::TryWaitEvent(&s_Event));

    static os::EventType second, third;
    os::InitializeEvent(&second, false, os::EventClearMode_ManualClear);
    os::InitializeEvent(&third, false, os::EventClearMode_ManualClear);
    Thread b([](void*) { os::SleepThread(Ms(20)); os::SignalEvent(&third); }, nullptr);
    CHECK(os::WaitAny(&s_Event, &second, &third) == 2);
    b.Join();
    os::SignalEvent(&second);
    CHECK(os::WaitAny(&s_Event, &second, &third) == 1);
    os::SignalEvent(&s_Event);
    CHECK(os::WaitAny(&s_Event, &second, &third) == 0);

    os::SystemEventType system;
    pce::CreateSystemEvent(&system, true);
    CHECK(!os::TimedWaitSystemEvent(&system, Ms(10)));
    pce::SignalSystemEvent(&system);
    os::WaitSystemEvent(&system);
    CHECK(!os::TryWaitSystemEvent(&system));
    pce::SignalSystemEvent(&system);
    os::ClearSystemEvent(&system);
    CHECK(!os::TryWaitSystemEvent(&system));
    os::DestroySystemEvent(&system);
}

static os::SemaphoreType s_Semaphore;

static void TestSemaphore() {
    os::InitializeSemaphore(&s_Semaphore, 2, 10);
    static std::atomic<int> inside, most;
    Thread threads[6];
    for (Thread& thread : threads) {
        thread.Start(
            [](void*) {
                for (int i = 0; i < 20; i++) {
                    os::AcquireSemaphore(&s_Semaphore);
                    int now = ++inside;
                    if (now > most) {
                        most = now;
                    }
                    os::YieldThread();
                    inside--;
                    os::ReleaseSemaphore(&s_Semaphore);
                }
            },
            nullptr);
    }
    for (Thread& thread : threads) {
        thread.Join();
    }
    CHECK(most <= 2 && most >= 1);
    os::ReleaseSemaphore(&s_Semaphore, 8);
    for (int i = 0; i < 10; i++) {
        os::AcquireSemaphore(&s_Semaphore);
    }
    os::FinalizeSemaphore(&s_Semaphore);
}

static os::ReaderWriterLockType s_Lock;
static int s_Left, s_Right;

static void TestReaderWriterLock() {
    os::InitializeReaderWriterLock(&s_Lock);
    Thread readers[3], writer;
    static std::atomic<bool> stop;
    static std::atomic<int> torn;
    for (Thread& thread : readers) {
        thread.Start(
            [](void*) {
                while (!stop) {
                    os::AcquireReadLock(&s_Lock);
                    if (s_Left != s_Right) {
                        torn++;
                    }
                    os::ReleaseReadLock(&s_Lock);
                }
            },
            nullptr);
    }
    writer.Start(
        [](void*) {
            for (int i = 0; i < 500; i++) {
                os::AcquireWriteLock(&s_Lock);
                s_Left++;
                os::YieldThread();
                s_Right++;
                os::ReleaseWriteLock(&s_Lock);
            }
        },
        nullptr);
    writer.Join();
    stop = true;
    for (Thread& thread : readers) {
        thread.Join();
    }
    CHECK(torn == 0 && s_Left == 500);
    os::FinalizeReaderWriterLock(&s_Lock);
}

static uintptr_t s_QueueBuffer[4];
static os::MessageQueueType s_Queue;
static os::LightMessageQueueType s_LightQueue;

static void TestMessageQueues() {
    os::InitializeMessageQueue(&s_Queue, s_QueueBuffer, 4);
    static std::atomic<int> sent;
    Thread sender(
        [](void*) {
            for (uintptr_t i = 1; i <= 100; i++) {
                os::SendMessageQueue(&s_Queue, i);
                sent++;
            }
        },
        nullptr);
    CHECK(Eventually([] { return sent >= 4; }));
    os::SleepThread(Ms(30));
    CHECK(sent == 4);  // full: the sender blocks
    for (uintptr_t i = 1; i <= 100; i++) {
        uintptr_t message;
        os::ReceiveMessageQueue(&message, &s_Queue);
        CHECK(message == i);
    }
    sender.Join();

    static uintptr_t buffer[2];
    static std::atomic<uintptr_t> got;
    os::InitializeLightMessageQueue(&s_LightQueue, buffer, 2);
    uintptr_t message = 0;
    CHECK(!os::TryReceiveLightMessageQueue(&message, &s_LightQueue));
    CHECK(!os::TryPeekLightMessageQueue(&message, &s_LightQueue));
    Thread receiver(
        [](void*) {
            uintptr_t value;
            os::ReceiveLightMessageQueue(&value, &s_LightQueue);
            got = value;
        },
        nullptr);
    os::SleepThread(Ms(30));
    CHECK(got == 0);  // empty: the receiver blocks
    os::SendLightMessageQueue(&s_LightQueue, 42);
    receiver.Join();
    CHECK(got == 42);
    os::SendLightMessageQueue(&s_LightQueue, 7);
    CHECK(os::TryPeekLightMessageQueue(&message, &s_LightQueue) && message == 7);
    CHECK(os::TryReceiveLightMessageQueue(&message, &s_LightQueue) && message == 7);
    CHECK(!os::TryReceiveLightMessageQueue(&message, &s_LightQueue));
    os::FinalizeLightMessageQueue(&s_LightQueue);
}

static void TestTls() {
    static os::TlsSlot slot;
    static std::atomic<uintptr_t> destroyed;
    CHECK(os::AllocateTlsSlot(&slot, [](uintptr_t value) { destroyed += value; }).IsSuccess());
    os::SetTlsValue(slot, 1);
    Thread thread(
        [](void*) {
            CHECK(os::GetTlsValue(slot) == 0);
            os::SetTlsValue(slot, 2);
            CHECK(os::GetTlsValue(slot) == 2);
        },
        nullptr);
    thread.Join();
    CHECK(os::GetTlsValue(slot) == 1);
    CHECK(destroyed == 2);
    os::FreeTlsSlot(slot);
    os::TlsSlot again;
    os::AllocateTlsSlot(&again, nullptr);
    CHECK(os::GetTlsValue(again) == 0);
    os::FreeTlsSlot(again);
}

static os::TimerEventType s_Timer;

static void TestTimers() {
    os::InitializeTimerEvent(&s_Timer, os::EventClearMode_AutoClear);
    CHECK(!os::TryWaitTimerEvent(&s_Timer));
    double before = Seconds();
    os::StartOneShotTimerEvent(&s_Timer, Ms(40));
    CHECK(!os::TryWaitTimerEvent(&s_Timer));
    os::WaitTimerEvent(&s_Timer);
    CHECK(Seconds() - before >= 0.039);
    CHECK(!os::TryWaitTimerEvent(&s_Timer));
    before = Seconds();
    os::StartPeriodicTimerEvent(&s_Timer, Ms(20), Ms(20));
    for (int i = 0; i < 5; i++) {
        os::WaitTimerEvent(&s_Timer);
    }
    double took = Seconds() - before;
    printf("  5 periods of 20 ms: %.1f ms\n", took * 1000);
    CHECK(took >= 0.099 && took < 2);
    os::StopTimerEvent(&s_Timer);
    os::TryWaitTimerEvent(&s_Timer);
    os::SleepThread(Ms(30));
    CHECK(!os::TryWaitTimerEvent(&s_Timer));
    os::SignalTimerEvent(&s_Timer);
    CHECK(os::TryWaitTimerEvent(&s_Timer));
    // A signal wakes a waiter on a stopped timer.
    Thread thread([](void*) { os::WaitTimerEvent(&s_Timer); }, nullptr);
    os::SleepThread(Ms(20));
    os::SignalTimerEvent(&s_Timer);
    thread.Join();
    os::FinalizeTimerEvent(&s_Timer);
}

static os::FiberType s_Fiber, s_Inner;
static int s_Steps[16], s_StepCount;

static os::FiberType* InnerMain(void*) {
    s_Steps[s_StepCount++] = 10;
    os::SwitchToFiber(nullptr);
    s_Steps[s_StepCount++] = 11;
    return nullptr;
}

static os::FiberType* FiberMain(void* argument) {
    volatile char deep[0x80000];  // the stack is the size asked for
    deep[0] = deep[sizeof(deep) - 1] = 1;
    s_Steps[s_StepCount++] = *static_cast<int*>(argument);
    os::SwitchToFiber(&s_Inner);
    s_Steps[s_StepCount++] = 2;
    os::SwitchToFiber(nullptr);
    os::SwitchToFiber(&s_Inner);
    s_Steps[s_StepCount++] = 3;
    return nullptr;
}

static void TestFibers() {
    static int one = 1;
    memset(&s_Fiber, 0, sizeof(s_Fiber));
    memset(&s_Inner, 0, sizeof(s_Inner));
    os::InitializeFiber(&s_Fiber, FiberMain, &one, nullptr, 0x2000000, 0);
    os::InitializeFiber(&s_Inner, InnerMain, nullptr, nullptr, 0x100000, 0);
    os::SwitchToFiber(&s_Fiber);
    s_Steps[s_StepCount++] = 20;
    os::SwitchToFiber(&s_Fiber);
    s_Steps[s_StepCount++] = 21;
    const int expected[] = {1, 10, 2, 20, 11, 3, 21};
    CHECK(s_StepCount == 7 && memcmp(s_Steps, expected, sizeof(expected)) == 0);
    os::FinalizeFiber(&s_Fiber);
    os::FinalizeFiber(&s_Inner);
}

static void TestTicks() {
    CHECK(os::GetSystemTickFrequency() == 19200000);
    CHECK(os::ConvertToTick(Ms(1000)).m_Value == 19200000);
    CHECK(os::ConvertToTimeSpan(os::Tick(19200000 * INT64_C(100000))).GetNanoSeconds() == INT64_C(100000000000000));
    os::Tick start = os::GetSystemTick();
    TimeSpan active = nn::oe::GetProgramTotalActiveTime();
    os::SleepThread(Ms(50));
    int64_t ms = os::ConvertToTimeSpan(os::Tick(os::GetSystemTick().m_Value - start.m_Value)).GetMilliSeconds();
    CHECK(ms >= 49 && ms < 1000);
    CHECK(nn::oe::GetProgramTotalActiveTime().GetNanoSeconds() > active.GetNanoSeconds());
}

static uint32_t Random(uint32_t* state) {
    *state = *state * 1664525 + 1013904223;
    return *state >> 8;
}

struct Stress {
    nn::mem::StandardAllocator* allocator;
    uint32_t seed;
    int rounds;
};

// Blocks passed between threads, so that they are freed by another than the one that made them.
static std::atomic<unsigned char*> s_Exchange[64];

static void StressMain(void* argument) {
    Stress* stress = static_cast<Stress*>(argument);
    nn::mem::StandardAllocator* allocator = stress->allocator;
    uint32_t seed = stress->seed;
    struct Slot {
        unsigned char* data;
        size_t size;
    } slots[64] = {};
    t_InAllocator = true;
    for (int round = 0; round < stress->rounds; round++) {
        Slot& slot = slots[Random(&seed) % 64];
        size_t size = Random(&seed) % 100 < 95 ? Random(&seed) % 1200 : Random(&seed) % 40000;
        if (slot.data != nullptr) {
            for (size_t i = 0; i < slot.size; i += 61) {
                CHECK(slot.data[i] == static_cast<unsigned char>(slot.size + i));
            }
            CHECK(allocator->GetSizeOf(slot.data) >= slot.size);
        }
        if (slot.data != nullptr && Random(&seed) % 4 == 0) {
            size_t keep = size < slot.size ? size : slot.size;
            unsigned char* moved = static_cast<unsigned char*>(allocator->Reallocate(slot.data, size + 1));
            if (moved != nullptr) {
                for (size_t i = 0; i < keep; i += 61) {
                    CHECK(moved[i] == static_cast<unsigned char>(slot.size + i));
                }
                slot.data = moved;
                slot.size = size;
            }
        } else {
            allocator->Free(slot.data);
            size_t alignment = Random(&seed) % 8 == 0 ? static_cast<size_t>(32) << (Random(&seed) % 8) : 16;
            slot.data = static_cast<unsigned char*>(allocator->Allocate(size, alignment));
            slot.size = size;
            CHECK((reinterpret_cast<uintptr_t>(slot.data) & (alignment - 1)) == 0);
        }
        if (slot.data == nullptr) {
            slot.size = 0;
        }
        for (size_t i = 0; i < slot.size; i += 61) {
            slot.data[i] = static_cast<unsigned char>(slot.size + i);
        }
        if (Random(&seed) % 16 == 0) {
            unsigned char* mine = static_cast<unsigned char*>(allocator->Allocate(Random(&seed) % 512));
            allocator->Free(s_Exchange[Random(&seed) % 64].exchange(mine));
        }
    }
    for (Slot& slot : slots) {
        allocator->Free(slot.data);
    }
    t_InAllocator = false;
}

static void RunStress(nn::mem::StandardAllocator* allocator, int rounds) {
    Stress stress[4];
    Thread threads[4];
    for (int i = 0; i < 4; i++) {
        stress[i] = {allocator, static_cast<uint32_t>(i + 1) * 7919, rounds};
        threads[i].Start(StressMain, &stress[i]);
    }
    for (Thread& thread : threads) {
        thread.Join();
    }
    for (std::atomic<unsigned char*>& block : s_Exchange) {
        allocator->Free(block.exchange(nullptr));
    }
}

static void TestAllocator() {
    const size_t size = 0x400000;
    unsigned char* memory = static_cast<unsigned char*>(malloc(size + 1));
    {
        nn::mem::StandardAllocator allocator;
        allocator.Initialize(memory + 1, size);  // a misaligned block
        const size_t empty = allocator.GetTotalFreeSize();
        const size_t largest = allocator.GetAllocatableSize();
        CHECK(largest > size - 0x10000 && largest <= empty);
        void* whole = allocator.Allocate(largest);
        CHECK(whole != nullptr && allocator.Allocate(16) == nullptr && allocator.GetAllocatableSize() == 0);
        allocator.Free(whole);
        CHECK(allocator.Allocate(size) == nullptr);
        CHECK(allocator.Allocate(~static_cast<size_t>(0)) == nullptr);
        CHECK(allocator.Allocate(0) != nullptr);
        allocator.Free(nullptr);
        allocator.Finalize();
        allocator.Initialize(memory + 1, size, false);

        // Fill with small blocks, free them, then one large block must fit again.
        static void* blocks[100000];
        int count = 0;
        while (count < 100000 && (blocks[count] = allocator.Allocate(48)) != nullptr) {
            count++;
        }
        CHECK(count > 50000);
        for (int i = 0; i < count; i++) {
            allocator.Free(blocks[i]);
        }
        void* large = allocator.Allocate(largest - 0x100);
        CHECK(large != nullptr);
        allocator.Free(large);
        RunStress(&allocator, 4000);
        CHECK(allocator.GetAllocatableSize() == largest);
        CHECK(allocator.GetTotalFreeSize() == empty);
    }
    free(memory);
}

#ifdef _WIN32
static DWORD MemoryState(const void* address) {
    MEMORY_BASIC_INFORMATION info = {};
    VirtualQuery(address, &info, sizeof(info));
    return info.State;
}
#endif

static void TestRootAllocator() {
    // Made before any static constructor ran.
    CHECK(s_Early->GetSizeOf(s_EarlyBlock) >= 100);
    CHECK(static_cast<unsigned char*>(s_EarlyBlock)[99] == 0x5a);
    s_Early->Free(s_EarlyBlock);

    nn::mem::StandardAllocator& root = *s_Early;
    CHECK(root.GetTotalFreeSize() > UINT64_C(0x200000000));
    CHECK(root.GetAllocatableSize() > UINT64_C(0x200000000));
    // Sub-heaps as mem::Manager carves them.
    void* sound = root.Allocate(0x10000000, 0x400000);
    CHECK(sound != nullptr && (reinterpret_cast<uintptr_t>(sound) & 0x3fffff) == 0);
    {
        nn::mem::StandardAllocator sub;
        sub.Initialize(sound, 0x10000000, false);
        void* block = sub.Allocate(0x1000);
        CHECK(block != nullptr);
        sub.Free(block);
    }
    CHECK(root.GetSizeOf(sound) >= 0x10000000);
    root.Free(sound);
    for (int round = 0; round < 3; round++) {
        const size_t size = 0x4000000;
        unsigned char* large = static_cast<unsigned char*>(root.Allocate(size));
        void* guard = root.Allocate(5000);
        CHECK(large != nullptr);
        memset(large, round, size);
        root.Free(large);
#ifdef _WIN32
        CHECK(MemoryState(large + size / 2) == MEM_RESERVE);  // given back
#endif
        // Smaller pieces of the same space are usable again.
        unsigned char* piece = static_cast<unsigned char*>(root.Allocate(0x30000, 0x10000));
        unsigned char* next = static_cast<unsigned char*>(root.Allocate(0x200000));
        memset(piece, 1, 0x30000);
        memset(next, 2, 0x200000);
        piece = static_cast<unsigned char*>(root.Reallocate(piece, 0x500000));
        CHECK(piece != nullptr && piece[0x2ffff] == 1);
        memset(piece, 3, 0x500000);
        root.Free(next);
        root.Free(piece);
        root.Free(guard);
    }
    RunStress(&root, 20000);
    CHECK(s_NewInAllocator == 0);
}

// Allocates and frees small blocks, keeping a window of them live.
static void SpeedMain(void* argument) {
    nn::mem::StandardAllocator* allocator = static_cast<nn::mem::StandardAllocator*>(argument);
    void* live[256] = {};
    uint32_t seed = 12345;
    for (int i = 0; i < 1000000; i++) {
        uint32_t random = Random(&seed);
        void*& slot = live[random % 256];
        size_t size = 8 + (random >> 8) % 505;
        if (allocator != nullptr) {
            allocator->Free(slot);
            slot = allocator->Allocate(size, 16);
        } else {
            free(slot);
            slot = malloc(size);
        }
        *static_cast<volatile char*>(slot) = 1;
    }
    for (void* slot : live) {
        if (allocator != nullptr) {
            allocator->Free(slot);
        } else {
            free(slot);
        }
    }
}

static double Speed(nn::mem::StandardAllocator* allocator, int threadCount) {
    Thread threads[4];
    double before = Seconds();
    for (int i = 0; i < threadCount; i++) {
        threads[i].Start(SpeedMain, allocator);
    }
    for (int i = 0; i < threadCount; i++) {
        threads[i].Join();
    }
    return (Seconds() - before) / (1000000.0 * threadCount) * 1e9;
}

static void TestSpeed() {
    for (int threads = 1; threads <= 4; threads += 3) {
        double ours = Speed(s_Early, threads);
        double theirs = Speed(nullptr, threads);
        printf("small allocate+free, %d thread(s): %.1f ns (malloc %.1f ns), wall time per pair\n", threads, ours,
               theirs);
    }
}

static void TestSystem() {
    CHECK(nn::time::Initialize().IsSuccess());
    CHECK(nn::time::DateToDays(1, 1, 1) == 0);
    CHECK(nn::time::DateToDays(1970, 1, 1) == 719162);
    int year, month, day;
    nn::time::DaysToDate(&year, &month, &day, nn::time::DateToDays(2024, 2, 29));
    CHECK(year == 2024 && month == 2 && day == 29);
    nn::time::PosixTime now;
    CHECK(nn::time::StandardUserSystemClock::GetCurrentTime(&now).IsSuccess() && now.value > 1700000000);
    nn::time::CalendarTime calendar;
    nn::time::CalendarAdditionalInfo info;
    now.value = 86400 * 19000 + 12 * 3600;
    CHECK(nn::time::ToCalendarTime(&calendar, &info, now).IsSuccess());
    CHECK(calendar.year == 2022 && calendar.month == 1);
    CHECK(nn::time::ToCalendarTime(&calendar, nullptr, now).IsSuccess());

    nn::oe::Initialize();
    CHECK(strcmp(nn::oe::GetDesiredLanguage().string, "en-US") == 0);
    pce::SetLanguage(nn::settings::Language_French);
    nn::settings::LanguageCode codes[32];
    int32_t count = nn::settings::GetAvailableLanguageCodes(codes, 32);
    CHECK(count == 18 && strcmp(codes[nn::settings::Language_French].string, nn::oe::GetDesiredLanguage().string) == 0);
    CHECK(nn::oe::GetOperationMode() == nn::oe::OperationMode_Console);
    CHECK(nn::oe::GetPerformanceMode() == nn::oe::PerformanceMode_Normal);
    CHECK(static_cast<int>(nn::oe::GetCurrentFocusState()) == 1);
    nn::oe::SetExpectedVolumeBalance(0.25f, 0.5f);
    float application, applet;
    nn::oe::GetExpectedVolumeBalance(&application, &applet);
    CHECK(application == 0.25f && applet == 0.5f);
    nn::oe::SetUserInactivityDetectionTimeExtended(true);
    CHECK(nn::oe::IsUserInactivityDetectionTimeExtended());

    // The notification thread blocks until the host posts.
    static std::atomic<uint32_t> received;
    nn::oe::EnterExitRequestHandlingSection();
    Thread thread(
        [](void*) {
            received = nn::oe::PopNotificationMessage();
            os::SleepThread(Ms(20));
            nn::oe::LeaveExitRequestHandlingSection();
        },
        nullptr, 0);
    os::SleepThread(Ms(30));
    CHECK(received == 0);
    CHECK(!pce::WaitForExitRequestHandled(10));
    pce::RequestExit();
    CHECK(pce::WaitForExitRequestHandled(2000));
    CHECK(received == nn::oe::MessageExitRequest);
    thread.Join();

    nn::account::Initialize();
    nn::account::UserHandle handle;
    nn::account::Uid uid = {};
    CHECK(nn::account::TryOpenPreselectedUser(&handle));
    CHECK(nn::account::GetUserId(&uid, handle).IsSuccess() && uid._data[0] != 0);

    CHECK(nn::diag::detail::NotNullImpl(reinterpret_cast<uintptr_t>(&handle)));
    CHECK(!nn::diag::detail::NotNullImpl(0));
}

int main() {
    double start = Seconds();
    struct {
        const char* name;
        void (*run)();
    } const tests[] = {
        {"threads", TestThreads},
        {"mutex", TestMutex},
        {"light events", TestLightEvents},
        {"events, multi-wait, system events", TestEventsAndMultiWait},
        {"semaphore", TestSemaphore},
        {"reader/writer lock", TestReaderWriterLock},
        {"message queues", TestMessageQueues},
        {"thread-local storage", TestTls},
        {"timer events", TestTimers},
        {"fibers", TestFibers},
        {"ticks", TestTicks},
        {"allocator", TestAllocator},
        {"root allocator", TestRootAllocator},
        {"system", TestSystem},
        {"allocation speed", TestSpeed},
    };
    for (const auto& test : tests) {
        printf("%s\n", test.name);
        fflush(stdout);
        test.run();
    }
    printf("%d failure(s), %.1f s\n", s_Failures.load(), Seconds() - start);
    fflush(stdout);
    // As the game ends: without static destructors.
    _Exit(s_Failures == 0 ? 0 : 1);
}
