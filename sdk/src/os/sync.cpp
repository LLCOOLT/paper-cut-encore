// Mutex, semaphore and reader/writer lock.

#include "nn/os/os_Mutex.h"
#include "nn/os/os_ReaderWriterLock.h"
#include "nn/os/os_Thread.h"

#include <string.h>

#include "internal.h"

// The game's copy of AngelScript declares the semaphore itself (as_nn.h); no other header does.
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
}  // namespace nn

using pce::os::Bucket;
using pce::os::BucketFor;
using pce::os::Fatal;

namespace {

// MutexType::_mutex: the locked bit, and above it how many threads wait.
const unsigned LOCKED = 1;
const unsigned WAITER = 2;

// True if the caller already owns it and the lock has been counted.
bool Relock(nn::os::MutexType* mutex, nn::os::ThreadType* self) {
    if ((mutex->_mutex & LOCKED) == 0 || mutex->_ownerThread != self) {
        return false;
    }
    if (!mutex->_isRecursive) {
        Fatal("non-recursive mutex %p locked twice by one thread", static_cast<void*>(mutex));
    }
    mutex->_nestCount++;
    return true;
}

void Take(nn::os::MutexType* mutex, nn::os::ThreadType* self) {
    mutex->_mutex |= LOCKED;
    mutex->_ownerThread = self;
    mutex->_nestCount = 1;
}

struct Semaphore {
    int count;
    int maximum;
};
static_assert(sizeof(Semaphore) <= sizeof(nn::os::SemaphoreType), "Semaphore fits");

struct RwLock {
    int readers;
    int writerDepth;
    int waitingWriters;
    nn::os::ThreadType* writer;
};
static_assert(sizeof(RwLock) <= sizeof(nn::os::ReaderWriterLockType), "RwLock fits");

RwLock* Get(nn::os::ReaderWriterLockType* lock) { return reinterpret_cast<RwLock*>(lock->storage); }

}  // namespace

void nn::os::InitializeMutex(MutexType* mutex, bool recursive, int lockLevel) {
    memset(mutex, 0, sizeof(*mutex));
    mutex->_isRecursive = recursive;
    mutex->_lockLevel = lockLevel;
}

void nn::os::FinalizeMutex(MutexType* /*mutex*/) {}

void nn::os::LockMutex(MutexType* mutex) {
    ThreadType* self = GetCurrentThread();
    Bucket& bucket = BucketFor(mutex);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    if (Relock(mutex, self)) {
        return;
    }
    if ((mutex->_mutex & LOCKED) != 0) {
        mutex->_mutex += WAITER;
        bucket.changed.wait(lock, [mutex] { return (mutex->_mutex & LOCKED) == 0; });
        mutex->_mutex -= WAITER;
    }
    Take(mutex, self);
}

bool nn::os::TryLockMutex(MutexType* mutex) {
    ThreadType* self = GetCurrentThread();
    std::lock_guard<std::mutex> lock(BucketFor(mutex).mutex);
    if ((mutex->_mutex & LOCKED) != 0 && mutex->_ownerThread == self && !mutex->_isRecursive) {
        return false;
    }
    if (Relock(mutex, self)) {
        return true;
    }
    if ((mutex->_mutex & LOCKED) != 0) {
        return false;
    }
    Take(mutex, self);
    return true;
}

void nn::os::UnlockMutex(MutexType* mutex) {
    Bucket& bucket = BucketFor(mutex);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    if ((mutex->_mutex & LOCKED) == 0 || mutex->_ownerThread != GetCurrentThread()) {
        Fatal("mutex %p unlocked by a thread that does not hold it", static_cast<void*>(mutex));
    }
    if (--mutex->_nestCount == 0) {
        mutex->_ownerThread = nullptr;
        mutex->_mutex &= ~LOCKED;
        if (mutex->_mutex >= WAITER) {
            bucket.changed.notify_all();
        }
    }
}

void nn::os::InitializeSemaphore(SemaphoreType* type, int initialCount, int maxCount) {
    memset(type, 0, sizeof(*type));
    Semaphore* semaphore = reinterpret_cast<Semaphore*>(type);
    semaphore->count = initialCount;
    semaphore->maximum = maxCount;
}

void nn::os::FinalizeSemaphore(SemaphoreType* /*semaphore*/) {}

void nn::os::AcquireSemaphore(SemaphoreType* type) {
    Semaphore* semaphore = reinterpret_cast<Semaphore*>(type);
    Bucket& bucket = BucketFor(type);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    bucket.changed.wait(lock, [semaphore] { return semaphore->count > 0; });
    semaphore->count--;
}

void nn::os::ReleaseSemaphore(SemaphoreType* semaphore) { ReleaseSemaphore(semaphore, 1); }

void nn::os::ReleaseSemaphore(SemaphoreType* type, int count) {
    Semaphore* semaphore = reinterpret_cast<Semaphore*>(type);
    Bucket& bucket = BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    if (count > semaphore->maximum - semaphore->count) {
        Fatal("semaphore %p released past its maximum of %d", static_cast<void*>(type), semaphore->maximum);
    }
    semaphore->count += count;
    bucket.changed.notify_all();
}

void nn::os::InitializeReaderWriterLock(ReaderWriterLockType* lock) { memset(lock->storage, 0, sizeof(lock->storage)); }

void nn::os::FinalizeReaderWriterLock(ReaderWriterLockType* /*lock*/) {}

// Waiting writers hold off new readers, so that a stream of loads cannot starve the cache reset. A thread must
// therefore not take the read side twice. The writer itself may take either side again.
void nn::os::AcquireReadLock(ReaderWriterLockType* type) {
    RwLock* state = Get(type);
    ThreadType* self = GetCurrentThread();
    Bucket& bucket = BucketFor(type);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    if (state->writer != self) {
        bucket.changed.wait(lock, [state] { return state->writer == nullptr && state->waitingWriters == 0; });
    }
    state->readers++;
}

void nn::os::ReleaseReadLock(ReaderWriterLockType* type) {
    Bucket& bucket = BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    if (--Get(type)->readers == 0) {
        bucket.changed.notify_all();
    }
}

void nn::os::AcquireWriteLock(ReaderWriterLockType* type) {
    RwLock* state = Get(type);
    ThreadType* self = GetCurrentThread();
    Bucket& bucket = BucketFor(type);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    if (state->writer != self) {
        state->waitingWriters++;
        bucket.changed.wait(lock, [state] { return state->writer == nullptr && state->readers == 0; });
        state->waitingWriters--;
        state->writer = self;
    }
    state->writerDepth++;
}

void nn::os::ReleaseWriteLock(ReaderWriterLockType* type) {
    RwLock* state = Get(type);
    Bucket& bucket = BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    if (--state->writerDepth == 0) {
        state->writer = nullptr;
        bucket.changed.notify_all();
    }
}
