// The message queues and their light form, which behave the same here.

#include "nn/os/os_LightMessageQueue.h"
#include "nn/os/os_MessageQueue.h"

#include <string.h>

#include "internal.h"

using pce::os::Bucket;
using pce::os::BucketFor;

namespace {

struct Queue {
    uintptr_t* buffer;
    size_t capacity;
    size_t head;
    size_t count;
};
static_assert(sizeof(Queue) <= sizeof(nn::os::MessageQueueType), "Queue fits");
static_assert(sizeof(Queue) <= sizeof(nn::os::LightMessageQueueType), "Queue fits");

template <class Type>
Queue* Get(Type* type) {
    return reinterpret_cast<Queue*>(const_cast<unsigned char*>(type->storage));
}

template <class Type>
void Initialize(Type* type, uintptr_t* buffer, size_t count) {
    memset(type->storage, 0, sizeof(type->storage));
    Get(type)->buffer = buffer;
    Get(type)->capacity = count;
}

void Send(Queue* queue, const void* key, uintptr_t message) {
    Bucket& bucket = BucketFor(key);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    bucket.changed.wait(lock, [queue] { return queue->count < queue->capacity; });
    queue->buffer[(queue->head + queue->count) % queue->capacity] = message;
    queue->count++;
    bucket.changed.notify_all();
}

// `remove` is false to peek. Waits for a message only if `wait`.
bool Receive(uintptr_t* message, Queue* queue, const void* key, bool wait, bool remove) {
    Bucket& bucket = BucketFor(key);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    if (wait) {
        bucket.changed.wait(lock, [queue] { return queue->count > 0; });
    } else if (queue->count == 0) {
        return false;
    }
    *message = queue->buffer[queue->head];
    if (remove) {
        queue->head = (queue->head + 1) % queue->capacity;
        queue->count--;
        bucket.changed.notify_all();
    }
    return true;
}

}  // namespace

void nn::os::InitializeMessageQueue(MessageQueueType* queue, uintptr_t* buffer, size_t count) {
    Initialize(queue, buffer, count);
}
void nn::os::SendMessageQueue(MessageQueueType* queue, uintptr_t message) { Send(Get(queue), queue, message); }
void nn::os::ReceiveMessageQueue(uintptr_t* message, MessageQueueType* queue) {
    Receive(message, Get(queue), queue, true, true);
}

void nn::os::InitializeLightMessageQueue(LightMessageQueueType* queue, uintptr_t* buffer, size_t count) {
    Initialize(queue, buffer, count);
}
void nn::os::FinalizeLightMessageQueue(LightMessageQueueType* /*queue*/) {}
void nn::os::SendLightMessageQueue(LightMessageQueueType* queue, uintptr_t message) {
    Send(Get(queue), queue, message);
}
void nn::os::ReceiveLightMessageQueue(uintptr_t* message, LightMessageQueueType* queue) {
    Receive(message, Get(queue), queue, true, true);
}
bool nn::os::TryReceiveLightMessageQueue(uintptr_t* message, LightMessageQueueType* queue) {
    return Receive(message, Get(queue), queue, false, true);
}
bool nn::os::TryPeekLightMessageQueue(uintptr_t* message, const LightMessageQueueType* queue) {
    return Receive(message, Get(queue), queue, false, false);
}
