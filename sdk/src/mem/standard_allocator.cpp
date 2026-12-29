// nn::mem::StandardAllocator: a two-level segregated fit heap, with a list per small size in front of it so that most
// small requests take only that size's lock. All of its bookkeeping lives at the start of the block it manages. Given
// no block, it reserves address space, commits it as it fills up and gives large freed blocks back.
//
// This is the game's operator new, running before and after everything else: nothing here may need a static
// constructor, call operator new or malloc, or use a container that does.

#include "nn/mem/mem_StandardAllocator.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <malloc/malloc.h>
#endif

#include <mutex>
#include <new>

#include "../os/internal.h"
#include "virtual_memory.h"

using pce::os::Fatal;

namespace {

const size_t ALIGNMENT = 16;
const size_t HEADER = 16;
const size_t MINIMUM_BLOCK = 32;
const size_t FREE = 1;
// Set on a free block that may have pages given back to the system.
const size_t HOLES = 2;
// Set on a block that waits in a small-size list: allocated as far as the heap below knows.
const size_t CACHED = 4;
const size_t FLAGS = ALIGNMENT - 1;
const int FIRST_LEVELS = 40;
const int SECOND_LEVELS = 16;
// Far beyond what the game asks for, and address space is all it costs until used.
const size_t LARGEST_RESERVATION = static_cast<size_t>(sizeof(void*) >= 8 ? UINT64_C(0x400000000) : 0x40000000);
const size_t SMALLEST_RESERVATION = 0x4000000;
const size_t COMMIT_STEP = 0x400000;
// Pages are given back and taken again in this unit, a multiple of every system's page size.
const size_t PAGE_UNIT = 0x10000;
const size_t DECOMMIT_THRESHOLD = 0x100000;
const size_t LARGEST_CACHED = 1024 + HEADER;
const int CLASS_COUNT = (LARGEST_CACHED - MINIMUM_BLOCK) / ALIGNMENT + 1;
const size_t CLASS_LIMIT = 0x100000;  // bytes kept per size, less in a small heap

uint8_t* s_RootBegin = nullptr;
uint8_t* s_RootEnd = nullptr;

#ifdef __APPLE__
bool IsExternalMallocPointer(const struct Heap* heap, const void* address);
#endif

struct Block {
    size_t sizeAndFlags;  // the size counts this header
    Block* previous;      // the block just below in memory
    // Only in free blocks:
    Block* nextFree;
    Block* previousFree;

    size_t size() const { return sizeAndFlags & ~FLAGS; }
    bool isFree() const { return (sizeAndFlags & FREE) != 0; }
    Block* next() { return reinterpret_cast<Block*>(reinterpret_cast<uint8_t*>(this) + size()); }
    void* data() { return reinterpret_cast<uint8_t*>(this) + HEADER; }
};
static_assert(offsetof(Block, nextFree) <= HEADER, "header size");

struct alignas(64) SizeClass {
    std::mutex mutex;
    Block* blocks;  // linked by nextFree
    size_t bytes;   // their usable bytes
};

struct Heap {
    std::mutex mutex;  // may be held while taking a class's, never the other way round
    size_t classLimit;
    SizeClass classes[CLASS_COUNT];
    uint8_t* first;       // the lowest block
    Block* sentinel;      // a used block of size 0 that ends the heap
    uint8_t* limit;       // where the heap could end after committing everything
    void* reservation;    // null when the caller owns the memory
    size_t reservationSize;
    size_t freeBytes;     // the usable bytes of the free blocks
    uint64_t firstBits;
    uint16_t secondBits[FIRST_LEVELS];
    Block* lists[FIRST_LEVELS][SECOND_LEVELS];
};

#ifdef __APPLE__
bool IsExternalMallocPointer(const Heap* heap, const void* address) {
    const uint8_t* raw = static_cast<const uint8_t*>(address);
    return (raw < heap->first || raw >= heap->limit) &&
           (s_RootBegin == nullptr || raw < s_RootBegin || raw >= s_RootEnd);
}
#endif

uintptr_t AlignUp(uintptr_t value, size_t alignment) { return (value + alignment - 1) & ~(alignment - 1); }

int Log2(uint64_t value) { return 63 - __builtin_clzll(value); }

void Map(size_t size, int* first, int* second) {
    int log = Log2(size);
    *first = log < FIRST_LEVELS ? log : FIRST_LEVELS - 1;
    *second = static_cast<int>(size >> (*first - 4)) & (SECOND_LEVELS - 1);
}

void AddFree(Heap* heap, Block* block) {
    int first, second;
    Map(block->size(), &first, &second);
    block->sizeAndFlags |= FREE;
    block->previousFree = nullptr;
    block->nextFree = heap->lists[first][second];
    if (block->nextFree != nullptr) {
        block->nextFree->previousFree = block;
    }
    heap->lists[first][second] = block;
    heap->firstBits |= UINT64_C(1) << first;
    heap->secondBits[first] |= 1u << second;
    heap->freeBytes += block->size() - HEADER;
}

void RemoveFree(Heap* heap, Block* block) {
    int first, second;
    Map(block->size(), &first, &second);
    if (block->nextFree != nullptr) {
        block->nextFree->previousFree = block->previousFree;
    }
    if (block->previousFree != nullptr) {
        block->previousFree->nextFree = block->nextFree;
    } else {
        heap->lists[first][second] = block->nextFree;
        if (block->nextFree == nullptr) {
            heap->secondBits[first] &= ~(1u << second);
            if (heap->secondBits[first] == 0) {
                heap->firstBits &= ~(UINT64_C(1) << first);
            }
        }
    }
    block->sizeAndFlags &= ~FREE;
    heap->freeBytes -= block->size() - HEADER;
}

// `flags` are HOLES or nothing: FREE is AddFree's to set.
void SetSize(Block* block, size_t size, size_t flags = 0) {
    block->sizeAndFlags = size | flags;
    block->next()->previous = block;
}

// Makes a block free, joined to the free blocks on either side.
void Release(Heap* heap, Block* block) {
    size_t size = block->size();
    size_t holes = block->sizeAndFlags & HOLES;
    Block* next = block->next();
    if (next->isFree()) {
        RemoveFree(heap, next);
        size += next->size();
        holes |= next->sizeAndFlags & HOLES;
    }
    Block* previous = block->previous;
    if (previous != nullptr && previous->isFree()) {
        RemoveFree(heap, previous);
        size += previous->size();
        holes |= previous->sizeAndFlags & HOLES;
        block = previous;
    }
    SetSize(block, size, holes);
    AddFree(heap, block);
}

// Frees a block the game is done with, and gives its pages back if it is a large one.
void ReleaseAndReturn(Heap* heap, Block* block) {
    if (heap->reservation != nullptr && block->size() >= DECOMMIT_THRESHOLD) {
        // Past the header and links that a free block keeps.
        uintptr_t from = AlignUp(reinterpret_cast<uintptr_t>(block) + MINIMUM_BLOCK, PAGE_UNIT);
        uintptr_t to = (reinterpret_cast<uintptr_t>(block) + block->size()) & ~(PAGE_UNIT - 1);
        if (to > from) {
            pce::platform::Decommit(reinterpret_cast<void*>(from), to - from);
            block->sizeAndFlags |= HOLES;
        }
    }
    Release(heap, block);
}

// Makes the first `size` bytes of a block usable again, and a header after them.
bool Recommit(Block* block, size_t size) {
    if ((block->sizeAndFlags & HOLES) == 0) {
        return true;
    }
    size_t length = size + MINIMUM_BLOCK < block->size() ? size + MINIMUM_BLOCK : block->size();
    uintptr_t from = reinterpret_cast<uintptr_t>(block) & ~(PAGE_UNIT - 1);
    uintptr_t to = AlignUp(reinterpret_cast<uintptr_t>(block) + length, PAGE_UNIT);
    return pce::platform::Commit(reinterpret_cast<void*>(from), to - from);
}

// Cuts a used block down to `size` and frees the rest, if the rest can be a block.
void Trim(Heap* heap, Block* block, size_t size, size_t holes) {
    size_t rest = block->size() - size;
    if (rest < MINIMUM_BLOCK) {
        return;
    }
    SetSize(block, size);
    Block* tail = block->next();
    tail->previous = block;
    SetSize(tail, rest, holes);
    Release(heap, tail);
}

int ClassOf(size_t blockSize) { return static_cast<int>((blockSize - MINIMUM_BLOCK) / ALIGNMENT); }

// Returns the small-size lists' blocks to the heap; the heap's lock is held.
void Flush(Heap* heap) {
    for (SizeClass& sizeClass : heap->classes) {
        Block* block;
        {
            std::lock_guard<std::mutex> lock(sizeClass.mutex);
            block = sizeClass.blocks;
            sizeClass.blocks = nullptr;
            sizeClass.bytes = 0;
        }
        while (block != nullptr) {
            Block* next = block->nextFree;
            block->sizeAndFlags &= ~CACHED;
            Release(heap, block);
            block = next;
        }
    }
}

Block* Find(Heap* heap, size_t size) {
    // Round up to the next list, whose every block is large enough.
    size_t rounded = size + (static_cast<size_t>(1) << (Log2(size) - 4)) - 1;
    int first, second;
    Map(rounded, &first, &second);
    unsigned seconds = heap->secondBits[first] & (~0u << second);
    if (seconds == 0) {
        uint64_t firsts = heap->firstBits & (~UINT64_C(0) << (first + 1));
        if (firsts != 0) {
            first = __builtin_ctzll(firsts);
            seconds = heap->secondBits[first];
        }
    }
    if (seconds != 0) {
        return heap->lists[first][__builtin_ctz(seconds)];
    }
    // The list the size itself falls in may still hold one that fits.
    Map(size, &first, &second);
    for (Block* block = heap->lists[first][second]; block != nullptr; block = block->nextFree) {
        if (block->size() >= size) {
            return block;
        }
    }
    return nullptr;
}

// Commits more of the reservation, enough to add `size` bytes if there is room.
bool Grow(Heap* heap, size_t size) {
    uint8_t* end = reinterpret_cast<uint8_t*>(heap->sentinel) + HEADER;
    size_t room = heap->limit - end;
    if (room == 0) {
        return false;
    }
    Block* last = heap->sentinel->previous;
    size_t have = last != nullptr && last->isFree() ? last->size() : 0;
    size_t needed = size > have ? size - have : 0;
    if (needed > room) {
        return false;
    }
    size_t amount = AlignUp(needed + HEADER, COMMIT_STEP);
    if (amount > room) {
        amount = room;
    }
    if (!pce::platform::Commit(end, amount)) {
        return false;
    }
    Block* block = heap->sentinel;
    Block* sentinel = reinterpret_cast<Block*>(end + amount - HEADER);
    sentinel->sizeAndFlags = 0;
    heap->sentinel = sentinel;
    SetSize(block, amount);
    Release(heap, block);
    return true;
}

// The size of the block that holds `size` bytes of data, or 0 if no heap could.
size_t BlockSize(size_t size) {
    if (size > (static_cast<size_t>(1) << (sizeof(void*) >= 8 ? 40 : 30))) {
        return 0;
    }
    size_t block = AlignUp(size, ALIGNMENT) + HEADER;
    return block < MINIMUM_BLOCK ? MINIMUM_BLOCK : block;
}

void* Allocate(Heap* heap, size_t size, size_t alignment) {
    if (alignment < ALIGNMENT) {
        alignment = ALIGNMENT;
    }
    if ((alignment & (alignment - 1)) != 0) {
        Fatal("allocation alignment %zu is not a power of two", alignment);
    }
    size_t need = BlockSize(size);
    if (need == 0 || BlockSize(alignment) == 0) {
        return nullptr;
    }
    // A larger alignment may need a free block's worth of padding in front.
    size_t search = alignment > ALIGNMENT ? need + alignment + MINIMUM_BLOCK : need;
    Block* block = Find(heap, search);
    if (block == nullptr && Grow(heap, search)) {
        block = Find(heap, search);
    }
    if (block == nullptr) {
        // Out of room: what the small-size lists hold may join into something large enough.
        Flush(heap);
        block = Find(heap, search);
        if (block == nullptr && Grow(heap, search)) {
            block = Find(heap, search);
        }
    }
    if (block == nullptr || !Recommit(block, search)) {
        return nullptr;
    }
    const size_t holes = block->sizeAndFlags & HOLES;
    RemoveFree(heap, block);
    uintptr_t data = reinterpret_cast<uintptr_t>(block->data());
    uintptr_t aligned = AlignUp(data, alignment);
    if (aligned != data) {
        if (aligned - data < MINIMUM_BLOCK) {
            aligned = AlignUp(data + MINIMUM_BLOCK, alignment);
        }
        size_t gap = aligned - data;
        size_t rest = block->size() - gap;
        Block* front = block;
        block = reinterpret_cast<Block*>(reinterpret_cast<uint8_t*>(front) + gap);
        block->previous = front;
        SetSize(block, rest);
        front->sizeAndFlags = gap | holes;
        AddFree(heap, front);
    }
    block->sizeAndFlags &= ~HOLES;
    Trim(heap, block, need, holes);
    return block->data();
}

bool IsValidBlock(const Heap* heap, const void* address, Block** outBlock) {
    if (heap == nullptr || address == nullptr || reinterpret_cast<uintptr_t>(address) < HEADER) {
        return false;
    }
    const uint8_t* bytes = static_cast<const uint8_t*>(address) - HEADER;
    Block* block = reinterpret_cast<Block*>(const_cast<uint8_t*>(bytes));
    if (bytes < heap->first || bytes >= heap->limit || (reinterpret_cast<uintptr_t>(address) & (ALIGNMENT - 1)) != 0 ||
        (block->sizeAndFlags & (FREE | CACHED)) != 0) {
        return false;
    }
    const size_t sz = block->size();
    if (sz < MINIMUM_BLOCK || sz > static_cast<size_t>(heap->limit - bytes) || block->next()->previous != block) {
        return false;
    }
    *outBlock = block;
    return true;
}

Block* BlockOf(const Heap* heap, const void* address) {
    Block* block = nullptr;
    if (IsValidBlock(heap, address, &block)) {
        return block;
    }
    const uint8_t* bytes = static_cast<const uint8_t*>(address) - HEADER;
    block = reinterpret_cast<Block*>(const_cast<uint8_t*>(bytes));
    const size_t flags = (bytes >= heap->first && bytes < heap->limit) ? block->sizeAndFlags : 0;
    const void* nextPrev = (bytes >= heap->first && bytes < heap->limit && block->size() >= MINIMUM_BLOCK &&
                            bytes + block->size() <= heap->limit)
                               ? block->next()->previous
                               : nullptr;
    Fatal("%p is not an allocated block of this heap (flags=0x%zx nextPrev=%p block=%p)", address, flags, nextPrev, block);
}

Heap* GetHeap(const unsigned char* state, bool initialized) {
    if (!initialized) {
        Fatal("allocator used before Initialize");
    }
    // The class is byte-aligned, so the pointer is copied out.
    Heap* heap;
    memcpy(&heap, state + 7, sizeof(heap));
    return heap;
}

// Builds a heap over [base, end), both aligned, with `limit` as far as it may grow.
Heap* Build(uint8_t* base, uint8_t* end, uint8_t* limit) {
    Heap* heap = new (base) Heap();
    heap->first = reinterpret_cast<uint8_t*>(AlignUp(reinterpret_cast<uintptr_t>(base + sizeof(Heap)), ALIGNMENT));
    heap->limit = limit;
    heap->sentinel = reinterpret_cast<Block*>(end - HEADER);
    heap->sentinel->sizeAndFlags = 0;
    Block* block = reinterpret_cast<Block*>(heap->first);
    block->previous = nullptr;
    SetSize(block, reinterpret_cast<uint8_t*>(heap->sentinel) - heap->first);
    AddFree(heap, block);
    size_t share = static_cast<size_t>(limit - base) / 256;
    heap->classLimit = share < CLASS_LIMIT ? share : CLASS_LIMIT;
    return heap;
}

}  // namespace

namespace nn {
namespace mem {

StandardAllocator::StandardAllocator() : m_Initialized(false), m_State() {}

void StandardAllocator::Initialize(void* address, size_t size) { Initialize(address, size, false); }

void StandardAllocator::Initialize(void* address, size_t size, bool /*enableThreadCache*/) {
    if (m_Initialized) {
        Fatal("allocator initialised twice");
    }
    Heap* heap;
    const size_t overhead = sizeof(Heap) + alignof(Heap) + 2 * ALIGNMENT + MINIMUM_BLOCK + HEADER;
    if (address != nullptr) {
        uintptr_t base = AlignUp(reinterpret_cast<uintptr_t>(address), alignof(Heap));
        uintptr_t end = (reinterpret_cast<uintptr_t>(address) + size) & ~(ALIGNMENT - 1);
        if (size < overhead) {
            Fatal("%zu bytes are too few for an allocator", size);
        }
        heap = Build(reinterpret_cast<uint8_t*>(base), reinterpret_cast<uint8_t*>(end),
                     reinterpret_cast<uint8_t*>(end));
    } else {
        // No block: the game's root heap, sized like the console's whole address space.
        size_t reserve = size < LARGEST_RESERVATION ? AlignUp(size, COMMIT_STEP) : LARGEST_RESERVATION;
        if (reserve < COMMIT_STEP) {
            reserve = COMMIT_STEP;
        }
        void* base = pce::platform::Reserve(reserve);
        while (base == nullptr && reserve / 2 >= SMALLEST_RESERVATION) {
            reserve /= 2;
            base = pce::platform::Reserve(reserve);
        }
        if (base == nullptr || !pce::platform::Commit(base, COMMIT_STEP)) {
            Fatal("cannot reserve %zu bytes for the heap", reserve);
        }
        uint8_t* bytes = static_cast<uint8_t*>(base);
        s_RootBegin = bytes;
        s_RootEnd = bytes + reserve;
        heap = Build(bytes, bytes + COMMIT_STEP, bytes + reserve);
        heap->reservation = base;
        heap->reservationSize = reserve;
    }
    memcpy(m_State + 7, &heap, sizeof(heap));
    m_Initialized = true;
}

void StandardAllocator::Finalize() {
    Heap* heap = GetHeap(m_State, m_Initialized);
    // A caller's block is left untouched: at exit it may already have been freed.
    if (heap->reservation != nullptr) {
        void* base = heap->reservation;
        size_t size = heap->reservationSize;
        if (base == s_RootBegin) {
            s_RootBegin = nullptr;
            s_RootEnd = nullptr;
        }
        heap->~Heap();
        pce::platform::Release(base, size);
    }
    m_Initialized = false;
}

// There is no thread cache to give back.
void StandardAllocator::CleanUpManagementArea() const {}

void* StandardAllocator::Allocate(size_t size) { return Allocate(size, ALIGNMENT); }

void* StandardAllocator::Allocate(size_t size, size_t alignment) {
    Heap* heap = GetHeap(m_State, m_Initialized);
    size_t need = BlockSize(size);
    if (alignment <= ALIGNMENT && need != 0 && need <= LARGEST_CACHED) {
        SizeClass& sizeClass = heap->classes[ClassOf(need)];
        std::lock_guard<std::mutex> lock(sizeClass.mutex);
        Block* block = sizeClass.blocks;
        if (block != nullptr) {
            sizeClass.blocks = block->nextFree;
            sizeClass.bytes -= block->size() - HEADER;
            block->sizeAndFlags &= ~CACHED;
            return block->data();
        }
    }
    std::lock_guard<std::mutex> lock(heap->mutex);
    return ::Allocate(heap, size, alignment);
}

void StandardAllocator::Free(void* address) {
    if (address == nullptr) {
        return;
    }
    Heap* heap = GetHeap(m_State, m_Initialized);
#ifdef __APPLE__
    if (IsExternalMallocPointer(heap, address)) {
        free(address);
        return;
    }
#endif
    Block* block = nullptr;
    if (IsValidBlock(heap, address, &block)) {
        size_t size = block->size();
        if (size <= LARGEST_CACHED) {
            SizeClass& sizeClass = heap->classes[ClassOf(size)];
            std::lock_guard<std::mutex> lock(sizeClass.mutex);
            if (sizeClass.bytes < heap->classLimit) {
                block->sizeAndFlags |= CACHED;
                block->nextFree = sizeClass.blocks;
                sizeClass.blocks = block;
                sizeClass.bytes += size - HEADER;
                return;
            }
        }
    }
    std::lock_guard<std::mutex> lock(heap->mutex);
    block = BlockOf(heap, address);
    ReleaseAndReturn(heap, block);
}

// A block that moves is aligned to 16 only.
void* StandardAllocator::Reallocate(void* address, size_t newSize) {
    if (address == nullptr) {
        return Allocate(newSize);
    }
    if (newSize == 0) {
        Free(address);
        return nullptr;
    }
    Heap* heap = GetHeap(m_State, m_Initialized);
#ifdef __APPLE__
    if (IsExternalMallocPointer(heap, address)) {
        return realloc(address, newSize);
    }
#endif
    std::lock_guard<std::mutex> lock(heap->mutex);
    Block* block = BlockOf(heap, address);
    size_t need = BlockSize(newSize);
    if (need == 0) {
        return nullptr;
    }
    if (need > block->size()) {
        Block* next = block->next();
        if (next->isFree() && block->size() + next->size() >= need && Recommit(next, need - block->size())) {
            size_t holes = next->sizeAndFlags & HOLES;
            RemoveFree(heap, next);
            SetSize(block, block->size() + next->size());
            Trim(heap, block, need, holes);
            return address;
        } else {
            void* moved = ::Allocate(heap, newSize, ALIGNMENT);
            if (moved != nullptr) {
                memcpy(moved, address, block->size() - HEADER);
                ReleaseAndReturn(heap, block);
            }
            return moved;
        }
    }
    Trim(heap, block, need, 0);
    return address;
}

size_t StandardAllocator::GetSizeOf(const void* address) const {
    Heap* heap = GetHeap(m_State, m_Initialized);
#ifdef __APPLE__
    if (IsExternalMallocPointer(heap, address)) {
        return malloc_size(address);
    }
#endif
    return BlockOf(heap, address)->size() - HEADER;
}

size_t StandardAllocator::GetTotalFreeSize() const {
    Heap* heap = GetHeap(m_State, m_Initialized);
    std::lock_guard<std::mutex> lock(heap->mutex);
    size_t cached = 0;
    for (SizeClass& sizeClass : heap->classes) {
        std::lock_guard<std::mutex> classLock(sizeClass.mutex);
        cached += sizeClass.bytes;
    }
    return heap->freeBytes + cached + (heap->limit - (reinterpret_cast<uint8_t*>(heap->sentinel) + HEADER));
}

size_t StandardAllocator::GetAllocatableSize() const {
    Heap* heap = GetHeap(m_State, m_Initialized);
    std::lock_guard<std::mutex> lock(heap->mutex);
    Flush(heap);
    size_t largest = 0;
    if (heap->firstBits != 0) {
        int first = Log2(heap->firstBits);
        int second = Log2(heap->secondBits[first]);
        for (Block* block = heap->lists[first][second]; block != nullptr; block = block->nextFree) {
            if (block->size() > largest) {
                largest = block->size();
            }
        }
    }
    // What the free end of the heap could become once the rest is committed.
    size_t room = heap->limit - (reinterpret_cast<uint8_t*>(heap->sentinel) + HEADER);
    Block* last = heap->sentinel->previous;
    size_t tail = room + (last != nullptr && last->isFree() ? last->size() : 0);
    if (tail > largest) {
        largest = tail;
    }
    return largest >= MINIMUM_BLOCK ? largest - HEADER : 0;
}

#if ENCORE
bool StandardAllocator::Contains(const void* address) const {
    if (!m_Initialized || address == nullptr) {
        return false;
    }
    Heap* heap = nullptr;
    memcpy(&heap, m_State + 7, sizeof(heap));
    const uint8_t* bytes = static_cast<const uint8_t*>(address);
    return heap != nullptr && bytes >= heap->first && bytes < heap->limit;
}
#endif

}  // namespace mem
}  // namespace nn
