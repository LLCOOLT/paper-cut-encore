// nn::nlib::msgpack's JSON writer, into a MemoryOutputStream. The text is compact; the settings' flags are ignored.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "nn/nlib/MemoryStream.h"
#include "nn/nlib/msgpack/JsonStreamGenerator.h"

extern "C" [[noreturn]] void pce_missing(const char* what);

namespace {

enum Error {
    ERROR_NONE = 0,
    ERROR_ORDER = 1,  // a call that makes no JSON where it is
    ERROR_FULL = 4,   // the buffer is too small
    ERROR_STATE = 6,  // not opened
};

struct Level {
    bool map;
    bool empty;
    bool keyWritten;
};

struct Impl {
    nn::nlib::MemoryOutputStream* stream = nullptr;
    char* buffer = nullptr;
    size_t capacity = 0;
    std::vector<Level> levels;
    bool done = false;  // the one value is complete
    int error = ERROR_NONE;

    void Put(const char* text, size_t length) {
        if (error != ERROR_NONE) {
            return;
        }
        if (stream == nullptr) {
            error = ERROR_STATE;
            return;
        }
        if (length > capacity - stream->m_Written) {
            error = ERROR_FULL;
            return;
        }
        memcpy(buffer + stream->m_Written, text, length);
        stream->m_Written += length;
    }
    void Put(const char* text) { Put(text, strlen(text)); }

    // What goes before a value; false when no value may come here.
    bool Before() {
        if (levels.empty()) {
            if (done) {
                error = ERROR_ORDER;
            }
            done = true;
        } else if (levels.back().map) {
            if (!levels.back().keyWritten) {
                error = ERROR_ORDER;
            }
            levels.back().keyWritten = false;
        } else {
            if (!levels.back().empty) {
                Put(",");
            }
            levels.back().empty = false;
        }
        return error == ERROR_NONE;
    }

    void Quoted(const char* str, size_t length) {
        std::string out = "\"";
        for (size_t i = 0; i < length; i++) {
            unsigned char c = str[i];
            if (c == '"' || c == '\\') {
                out += '\\';
                out += c;
            } else if (c < 0x20) {
                char escape[8];
                snprintf(escape, sizeof(escape), "\\u%04x", c);
                out += escape;
            } else {
                out += c;
            }
        }
        out += '"';
        Put(out.data(), out.size());
    }

    void Scalar(const char* text) {
        if (Before()) {
            Put(text);
        }
    }
    void Signed(long long value) {
        char text[32];
        snprintf(text, sizeof(text), "%lld", value);
        Scalar(text);
    }
    void Unsigned(unsigned long long value) {
        char text[32];
        snprintf(text, sizeof(text), "%llu", value);
        Scalar(text);
    }

    void Begin(bool map) {
        if (Before()) {
            Put(map ? "{" : "[");
            levels.push_back({map, true, false});
        }
    }
    void End(bool map) {
        if (error != ERROR_NONE) {
            return;
        }
        if (levels.empty() || levels.back().map != map || levels.back().keyWritten) {
            error = ERROR_ORDER;
            return;
        }
        levels.pop_back();
        Put(map ? "}" : "]");
    }
};

Impl* Get(nn::nlib::msgpack::JsonStreamGenerator* generator) {
    if (generator->m_Impl == nullptr) {
        generator->m_Impl = new Impl();
    }
    return static_cast<Impl*>(generator->m_Impl);
}

}  // namespace

namespace nn {
namespace nlib {
namespace msgpack {

JsonStreamGenerator::~JsonStreamGenerator() {
    delete static_cast<Impl*>(m_Impl);
    m_Impl = nullptr;
}

int JsonStreamGenerator::Init(const JsonStreamGeneratorSettings&) {
    Impl* impl = Get(this);
    *impl = Impl();
    return ERROR_NONE;
}

int JsonStreamGenerator::Open(OutputStream* stream) {
    MemoryOutputStream* memory = dynamic_cast<MemoryOutputStream*>(stream);
    if (memory == nullptr) {
        pce_missing("nn::nlib::msgpack::JsonStreamGenerator: a stream that is not in memory");
    }
    Impl* impl = Get(this);
    impl->stream = memory;
    memcpy(&impl->buffer, memory->pad_18, sizeof(impl->buffer));
    memcpy(&impl->capacity, memory->pad_18 + sizeof(impl->buffer), sizeof(impl->capacity));
    memory->m_Written = 0;
    return ERROR_NONE;
}

int JsonStreamGenerator::Close() {
    Impl* impl = Get(this);
    impl->stream = nullptr;
    return impl->error;
}

int JsonStreamGenerator::GetErrorValue() const {
    return m_Impl != nullptr ? static_cast<const Impl*>(m_Impl)->error : ERROR_STATE;
}

// Everything goes to the buffer as it is written.
bool JsonStreamGenerator::Flush() { return GetErrorValue() == ERROR_NONE; }

JsonStreamGenerator& JsonStreamGenerator::StartArray(size_t) {
    Get(this)->Begin(false);
    return *this;
}
JsonStreamGenerator& JsonStreamGenerator::StartMap(size_t) {
    Get(this)->Begin(true);
    return *this;
}
JsonStreamGenerator& JsonStreamGenerator::EndArray() {
    Get(this)->End(false);
    return *this;
}
JsonStreamGenerator& JsonStreamGenerator::EndMap() {
    Get(this)->End(true);
    return *this;
}

JsonStreamGenerator& JsonStreamGenerator::Key(const char* key, size_t length) {
    Impl* impl = Get(this);
    if (impl->levels.empty() || !impl->levels.back().map || impl->levels.back().keyWritten) {
        if (impl->error == ERROR_NONE) {
            impl->error = ERROR_ORDER;
        }
        return *this;
    }
    if (!impl->levels.back().empty) {
        impl->Put(",");
    }
    impl->levels.back().empty = false;
    impl->levels.back().keyWritten = true;
    impl->Quoted(key, length);
    impl->Put(":");
    return *this;
}

JsonStreamGenerator& JsonStreamGenerator::String(const char* str, size_t length) {
    Impl* impl = Get(this);
    if (impl->Before()) {
        impl->Quoted(str, length);
    }
    return *this;
}

JsonStreamGenerator& JsonStreamGenerator::Boolean(bool value) {
    Get(this)->Scalar(value ? "true" : "false");
    return *this;
}

#define NUMBER(NAME, TYPE, KIND)                          \
    JsonStreamGenerator& JsonStreamGenerator::NAME(TYPE value) { \
        Get(this)->KIND(value);                           \
        return *this;                                     \
    }
NUMBER(Int8, int8_t, Signed)
NUMBER(Int16, int16_t, Signed)
NUMBER(Int32, int32_t, Signed)
NUMBER(Int64, int64_t, Signed)
NUMBER(Uint8, uint8_t, Unsigned)
NUMBER(Uint16, uint16_t, Unsigned)
NUMBER(Uint32, uint32_t, Unsigned)
NUMBER(Uint64, uint64_t, Unsigned)
#undef NUMBER

JsonStreamGenerator& JsonStreamGenerator::Float(float value) {
    char text[48] = "null";  // JSON has no infinities: a reader keeps its value
    if (isfinite(value)) {
        snprintf(text, sizeof(text), "%.9g", value);
        // Marked as a fraction, so that it reads back as one.
        if (strpbrk(text, ".eE") == nullptr) {
            strcat(text, ".0");
        }
    }
    Get(this)->Scalar(text);
    return *this;
}

}  // namespace msgpack
}  // namespace nlib
}  // namespace nn
