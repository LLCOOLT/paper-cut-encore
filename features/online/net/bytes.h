#pragma once
// Messages as bytes: numbers with their lowest byte first, texts with their length in front.

#include <algorithm>
#include <string.h>

#include <string>
#include <type_traits>

#include "crypto.h"

namespace pce {
namespace online {

class Writer {
public:
    template <typename T>
    Writer& put(T value) {
        static_assert(!std::is_pointer<T>::value, "an address means nothing in another game");
        uint8_t raw[sizeof(T)];
        memcpy(raw, &value, sizeof(T));
        bytes.insert(bytes.end(), raw, raw + sizeof(T));
        return *this;
    }
    /** An array with all its values; by value it would be only the address of the first. */
    template <typename T, size_t COUNT>
    Writer& put(const T (&values)[COUNT]) {
        for (const T& value : values) {
            put(value);
        }
        return *this;
    }
    /** At most 255 bytes of it. */
    Writer& text(const std::string& value) {
        const size_t size = value.size() < 255 ? value.size() : 255;
        put(static_cast<uint8_t>(size));
        bytes.insert(bytes.end(), value.begin(), value.begin() + size);
        return *this;
    }
    Writer& block(const Bytes& value) {
        put(static_cast<uint32_t>(value.size()));
        bytes.insert(bytes.end(), value.begin(), value.end());
        return *this;
    }

    Bytes bytes;
};

/** Reads what a Writer wrote. Past the end it gives zeros and isGood is false: check once, after the last read. */
class Reader {
public:
    Reader(const uint8_t* data, size_t size) : m_Data(data), m_Left(size) {}
    explicit Reader(const Bytes& bytes) : Reader(bytes.data(), bytes.size()) {}

    template <typename T>
    T get() {
        T value = T();
        const uint8_t* from = skip(sizeof(T));
        if (from != nullptr) {
            memcpy(&value, from, sizeof(T));
        }
        return value;
    }
    /** Without a zero in it: half of the game would read such a text up to there, and the other half to its end. */
    std::string text() {
        const size_t size = get<uint8_t>();
        const uint8_t* from = skip(size);
        if (from != nullptr && std::find(from, from + size, static_cast<uint8_t>(0)) != from + size) {
            isGood = false;
            return std::string();
        }
        return from != nullptr ? std::string(from, from + size) : std::string();
    }
    Bytes block() {
        const size_t size = get<uint32_t>();
        const uint8_t* from = skip(size);
        return from != nullptr ? Bytes(from, from + size) : Bytes();
    }
    Bytes rest() {
        const size_t size = m_Left;
        const uint8_t* from = skip(size);
        return Bytes(from, from + size);
    }
    size_t left() const { return m_Left; }

    bool isGood = true;

private:
    const uint8_t* skip(size_t size) {
        if (size > m_Left) {
            isGood = false;
            m_Left = 0;
            return nullptr;
        }
        const uint8_t* from = m_Data;
        m_Data += size;
        m_Left -= size;
        return from;
    }

    const uint8_t* m_Data;
    size_t m_Left;
};

}  // namespace online
}  // namespace pce
