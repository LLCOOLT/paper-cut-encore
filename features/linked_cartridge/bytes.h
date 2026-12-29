#pragma once
// Bytes of a file that may be damaged: every read is checked. Numbers in cartridge files have their high byte first.

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <vector>

namespace pce {
namespace cartridge {

/** Memory of the system's: `new` belongs to the game, whose heaps have no room for a whole cartridge. */
template <typename T>
struct SystemMemory {
    typedef T value_type;
    SystemMemory() {}
    template <typename U>
    SystemMemory(const SystemMemory<U>&) {}
    T* allocate(size_t count) {
        void* memory = malloc(count * sizeof(T));
        if (memory == nullptr) {
            abort();
        }
        return static_cast<T*>(memory);
    }
    void deallocate(T* memory, size_t) { free(memory); }
    template <typename U>
    bool operator==(const SystemMemory<U>&) const { return true; }
    template <typename U>
    bool operator!=(const SystemMemory<U>&) const { return false; }
};
typedef std::vector<uint8_t, SystemMemory<uint8_t>> Bytes;

/** A part of a file. Reads outside it give 0; Has says beforehand whether something is there. */
class View {
public:
    View() {}
    View(const uint8_t* data, size_t size) : m_Data(data), m_Size(size) {}
    explicit View(const Bytes& bytes) : m_Data(bytes.data()), m_Size(bytes.size()) {}

    const uint8_t* data() const { return m_Data; }
    size_t size() const { return m_Size; }
    bool Has(size_t at, size_t count) const { return at <= m_Size && count <= m_Size - at; }
    uint8_t U8(size_t at) const { return Has(at, 1) ? m_Data[at] : 0; }
    uint16_t U16(size_t at) const { return Has(at, 2) ? static_cast<uint16_t>(m_Data[at] << 8 | m_Data[at + 1]) : 0; }
    int16_t S16(size_t at) const { return static_cast<int16_t>(U16(at)); }
    uint32_t U32(size_t at) const { return static_cast<uint32_t>(U16(at)) << 16 | (Has(at, 4) ? U16(at + 2) : 0); }
    /** The part from `at`, `count` bytes long; empty when it isn't all there. */
    View Part(size_t at, size_t count) const { return Has(at, count) ? View(m_Data + at, count) : View(); }

private:
    const uint8_t* m_Data = nullptr;
    size_t m_Size = 0;
};

}  // namespace cartridge
}  // namespace pce
