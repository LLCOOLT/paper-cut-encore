#pragma once
// The file being played as a table of named values: the game's own description of its save data (pouch/serialize.h) read
// with an archive of ours. A table can be sent, compared with another, and written back whole or in part.

#include <string.h>

#include <cmath>
#include <map>
#include <string>
#include <type_traits>

#include "net/bytes.h"
#include "pouch/serialize.h"

namespace pce {
namespace online {

/** Names are the keys of the save data, joined by this character; it is in none of them. */
const char FIELD_SEPARATOR = '\x1f';
typedef std::map<std::string, std::string> Fields;

/** Walks through the values. As a reader it collects them; as a writer it sets those that the table has. */
class FieldArchive {
public:
    FieldArchive(Fields* fields, bool isWriting) : m_Fields(fields), m_IsWriting(isWriting) {}

    template <class T>
    FieldArchive& operator&(save::data::NameValue<T>&& field) {
        go(field.name(), *field.m_Value);
        return *this;
    }

private:
    template <class T>
    void go(const std::string& name, T& value) {
        const size_t size = m_Path.size();
        if (size != 0) {
            m_Path += FIELD_SEPARATOR;
        }
        m_Path += name;
        visit(value);
        m_Path.resize(size);
    }

    void raw(void* value, size_t size) {
        if (!m_IsWriting) {
            (*m_Fields)[m_Path].assign(static_cast<const char*>(value), size);
            return;
        }
        const auto it = m_Fields->find(m_Path);
        if (it != m_Fields->end() && it->second.size() == size) {
            memcpy(value, it->second.data(), size);
        }
    }

    template <class String>
    void visitString(String& value) {
        if (!m_IsWriting) {
            (*m_Fields)[m_Path].assign(value.data(), value.size());
            return;
        }
        const auto it = m_Fields->find(m_Path);
        if (it != m_Fields->end()) {
            // (up to a zero, if there is one: the game reads its texts as C texts)
            value.assign(it->second.data(), strnlen(it->second.data(), it->second.size()));
        }
    }
    void visit(std::string& value) { visitString(value); }
    void visit(pouch::detail::string& value) { visitString(value); }

    // A text in an array of characters is one value.
    template <size_t N>
    void visit(char (&value)[N]) {
        raw(value, N);
        value[N - 1] = m_IsWriting ? '\0' : value[N - 1];
    }
    template <class T, size_t N>
    void visit(T (&value)[N]) {
        for (size_t i = 0; i < N; i++) {
            go(std::to_string(i), value[i]);
        }
    }
    template <class K, class V>
    void visit(pouch::detail::unordered_map<K, V>& value) {
        if (!m_IsWriting) {
            for (auto& one : value) {
                go(std::string(one.first.data(), one.first.size()), one.second);
            }
            return;
        }
        // The keys that the table names, also those that are not there yet.
        const std::string start = m_Path + FIELD_SEPARATOR;
        for (auto it = m_Fields->lower_bound(start);
             it != m_Fields->end() && it->first.compare(0, start.size(), start) == 0;) {
            const std::string key =
                it->first.substr(start.size(), it->first.find(FIELD_SEPARATOR, start.size()) - start.size());
            go(key, value[K(key.data(), key.size())]);
            // On to the first name with another key.
            it = m_Fields->lower_bound(start + key + static_cast<char>(FIELD_SEPARATOR + 1));
        }
    }
    void visit(pouch::detail::vector<u32>& value) {
        // Hashes of the texts read: the list as a whole.
        if (!m_IsWriting) {
            (*m_Fields)[m_Path].assign(reinterpret_cast<const char*>(value.data()), value.size() * sizeof(u32));
            return;
        }
        const auto it = m_Fields->find(m_Path);
        if (it != m_Fields->end() && it->second.size() % sizeof(u32) == 0) {
            value.resize(it->second.size() / sizeof(u32));
            memcpy(value.data(), it->second.data(), it->second.size());
        }
    }
    template <class T>
    void visit(T& value) {
        if constexpr (std::is_arithmetic<T>::value || std::is_enum<T>::value) {
            const T before = value;
            raw(&value, sizeof(T));
            if constexpr (std::is_same<T, bool>::value) {
                // Read as a byte: any other number than 0 and 1 is no bool.
                u8 byte;
                memcpy(&byte, &value, 1);
                value = byte != 0;
            } else if constexpr (std::is_floating_point<T>::value) {
                value = m_IsWriting && !std::isfinite(value) ? before : value;
            }
            (void)before;
        } else {
            value.serialize(*this);
        }
    }

    Fields* m_Fields;
    const bool m_IsWriting;
    std::string m_Path;
};

/** All values of the pouch and the story's flags. */
Fields ReadFields();
void WriteFields(Fields fields);
Bytes PackFields(const Fields& fields);
bool UnpackFields(Reader* reader, Fields* fields);

}  // namespace online
}  // namespace pce
