// nn::nlib::msgpack's JSON reader: one value of the stream becomes a tree of MpObjects. Only JSON (format 0) is read.
//
// A tree's blocks: the root, then for each string its characters (with a NUL, which the game relies on), and for each
// array or map one block of the list header followed by the elements. All from malloc.

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <new>
#include <string>
#include <vector>

#include "nn/nlib/MemoryStream.h"
#include "nn/nlib/msgpack/JsonStreamParser.h"
#include "nn/nlib/msgpack/MpObject.h"

extern "C" [[noreturn]] void pce_missing(const char* what);

namespace {

using nn::nlib::msgpack::MpObject;
using nn::nlib::msgpack::MpObjectKv;

enum Error {
    ERROR_NONE = 0,
    ERROR_SYNTAX = 1,
    ERROR_END = 2,  // the text stops early
    ERROR_DEPTH = 3,
    ERROR_SIZE = 4,
    ERROR_MEMORY = 5,
    ERROR_STATE = 6,  // not opened
};

// Deeper nesting than this would risk the stack, whatever the settings allow.
const size_t DEPTH_LIMIT = 512;

struct Impl {
    size_t maxArray = 0x2000, maxMap = 0x8000, maxDepth = 0x10;
    const char* text = nullptr;
    size_t size = 0;
    size_t at = 0;
};

void ReleaseData(MpObject* object);

struct Parser {
    Impl& in;
    int error = ERROR_NONE;

    bool Fail(int code) {
        if (error == ERROR_NONE) {
            error = code;
        }
        return false;
    }
    bool End() const { return in.at >= in.size || in.text[in.at] == '\0'; }
    void Space() {
        while (in.at < in.size && (in.text[in.at] == ' ' || in.text[in.at] == '\t' || in.text[in.at] == '\n' ||
                                   in.text[in.at] == '\r')) {
            in.at++;
        }
    }
    bool Peek(char* c) {
        Space();
        if (End()) {
            return Fail(ERROR_END);
        }
        *c = in.text[in.at];
        return true;
    }
    bool Expect(char wanted) {
        char c;
        if (!Peek(&c)) {
            return false;
        }
        if (c != wanted) {
            return Fail(ERROR_SYNTAX);
        }
        in.at++;
        return true;
    }
    bool Word(const char* word) {
        size_t length = strlen(word);
        if (in.size - in.at < length || memcmp(in.text + in.at, word, length) != 0) {
            return Fail(ERROR_SYNTAX);
        }
        in.at += length;
        return true;
    }

    bool Hex4(uint32_t* value) {
        *value = 0;
        for (int i = 0; i < 4; i++) {
            if (in.at >= in.size) {
                return Fail(ERROR_END);
            }
            char c = in.text[in.at++];
            int digit = c >= '0' && c <= '9'   ? c - '0'
                        : c >= 'a' && c <= 'f' ? c - 'a' + 10
                        : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                               : -1;
            if (digit < 0) {
                return Fail(ERROR_SYNTAX);
            }
            *value = *value * 16 + digit;
        }
        return true;
    }

    static void AddUtf8(std::string& out, uint32_t c) {
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xc0 | c >> 6);
            out += static_cast<char>(0x80 | (c & 0x3f));
        } else if (c < 0x10000) {
            out += static_cast<char>(0xe0 | c >> 12);
            out += static_cast<char>(0x80 | (c >> 6 & 0x3f));
            out += static_cast<char>(0x80 | (c & 0x3f));
        } else {
            out += static_cast<char>(0xf0 | c >> 18);
            out += static_cast<char>(0x80 | (c >> 12 & 0x3f));
            out += static_cast<char>(0x80 | (c >> 6 & 0x3f));
            out += static_cast<char>(0x80 | (c & 0x3f));
        }
    }

    bool String(MpObject* object) {
        if (!Expect('"')) {
            return false;
        }
        std::string out;
        while (true) {
            if (in.at >= in.size) {
                return Fail(ERROR_END);
            }
            unsigned char c = in.text[in.at++];
            if (c == '"') {
                break;
            }
            if (c < 0x20) {
                return Fail(c == 0 ? ERROR_END : ERROR_SYNTAX);
            }
            if (c != '\\') {
                out += static_cast<char>(c);
                continue;
            }
            if (in.at >= in.size) {
                return Fail(ERROR_END);
            }
            char e = in.text[in.at++];
            switch (e) {
            case '"': case '\\': case '/': out += e; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                uint32_t code, low;
                if (!Hex4(&code)) {
                    return false;
                }
                if (code >= 0xdc00 && code < 0xe000) {
                    return Fail(ERROR_SYNTAX);
                }
                if (code >= 0xd800 && code < 0xdc00) {
                    if (!Word("\\u") || !Hex4(&low)) {
                        return false;
                    }
                    if (low < 0xdc00 || low >= 0xe000) {
                        return Fail(ERROR_SYNTAX);
                    }
                    code = 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00);
                }
                AddUtf8(out, code);
                break;
            }
            default: return Fail(ERROR_SYNTAX);
            }
        }
        char* copy = static_cast<char*>(malloc(out.size() + 1));
        if (copy == nullptr) {
            return Fail(ERROR_MEMORY);
        }
        memcpy(copy, out.c_str(), out.size() + 1);
        object->m_Type = MpObject::kString;
        object->m_Size = static_cast<uint32_t>(out.size());
        object->m_Via.str = copy;
        return true;
    }

    bool Digits() {
        size_t start = in.at;
        while (in.at < in.size && in.text[in.at] >= '0' && in.text[in.at] <= '9') {
            in.at++;
        }
        return in.at != start || Fail(ERROR_SYNTAX);
    }

    // An integer is an unsigned or signed 64-bit one; anything else, and integers beyond those, are doubles.
    bool Number(MpObject* object) {
        size_t start = in.at;
        bool negative = in.text[in.at] == '-';
        if (negative) {
            in.at++;
        }
        size_t first = in.at;
        if (!Digits() || (in.text[first] == '0' && in.at - first > 1)) {
            return Fail(ERROR_SYNTAX);
        }
        bool integer = true;
        if (in.at < in.size && in.text[in.at] == '.') {
            integer = false;
            in.at++;
            if (!Digits()) {
                return false;
            }
        }
        if (in.at < in.size && (in.text[in.at] == 'e' || in.text[in.at] == 'E')) {
            integer = false;
            in.at++;
            if (in.at < in.size && (in.text[in.at] == '+' || in.text[in.at] == '-')) {
                in.at++;
            }
            if (!Digits()) {
                return false;
            }
        }
        std::string token(in.text + start, in.at - start);
        if (integer) {
            errno = 0;
            if (!negative) {
                uint64_t value = strtoull(token.c_str(), nullptr, 10);
                if (errno == 0) {
                    object->m_Type = MpObject::kUint64;
                    object->m_Via.u64 = value;
                    return true;
                }
            } else {
                int64_t value = strtoll(token.c_str(), nullptr, 10);
                if (errno == 0) {
                    object->m_Type = value < 0 ? MpObject::kInt64 : MpObject::kUint64;
                    object->m_Via.i64 = value;
                    return true;
                }
            }
        }
        double value = strtod(token.c_str(), nullptr);
        if (value > 1.7976931348623157e308 || value < -1.7976931348623157e308) {
            return Fail(ERROR_SIZE);
        }
        object->m_Type = MpObject::kDouble;
        object->m_Via.f64 = value;
        return true;
    }

    // Puts the elements read into one block behind their list header.
    template <class T>
    bool Finish(MpObject* object, uint8_t type, const std::vector<T>& elements, uint32_t count) {
        typedef nn::nlib::Nlist<T> List;
        void* block = malloc(sizeof(List) + elements.size() * sizeof(T) + 1);
        if (block == nullptr) {
            return Fail(ERROR_MEMORY);
        }
        List* list = static_cast<List*>(block);
        list->m_FirstBlock = reinterpret_cast<T*>(list + 1);
        list->m_FirstCapacity = count;
        list->m_Size = count;
        list->m_Table = nullptr;
        if (!elements.empty()) {
            memcpy(list->m_FirstBlock, elements.data(), elements.size() * sizeof(T));
        }
        object->m_Type = type;
        object->m_Size = count;
        object->m_Via.u64 = 0;
        if (type == MpObject::kArray) {
            object->m_Via.array = static_cast<MpObject::ArrayType*>(block);
        } else {
            object->m_Via.map = static_cast<MpObject::MapType*>(block);
        }
        return true;
    }

    // Reads a value into `object`, which is all zeros. On failure nothing stays allocated.
    bool Value(MpObject* object, size_t depth) {
        char c;
        if (!Peek(&c)) {
            return false;
        }
        if (c == '"') {
            return String(object);
        }
        if (c == 't') {
            object->m_Type = MpObject::kBooleanTrue;
            return Word("true");
        }
        if (c == 'f') {
            object->m_Type = MpObject::kBoolean;
            return Word("false");
        }
        if (c == 'n') {
            return Word("null");  // type 0: no kind matches it
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return Number(object);
        }
        if (c != '[' && c != '{') {
            return Fail(ERROR_SYNTAX);
        }
        if (depth >= in.maxDepth || depth >= DEPTH_LIMIT) {
            return Fail(ERROR_DEPTH);
        }
        in.at++;
        return c == '[' ? Array(object, depth + 1) : Map(object, depth + 1);
    }

    bool Array(MpObject* object, size_t depth) {
        std::vector<MpObject> elements;
        char c;
        bool ok = Peek(&c);
        while (ok && c != ']') {
            if (elements.size() >= in.maxArray) {
                ok = Fail(ERROR_SIZE);
                break;
            }
            MpObject element = {};
            if (!(ok = Value(&element, depth))) {
                break;
            }
            elements.push_back(element);
            ok = Peek(&c);
            if (ok && c == ',') {
                in.at++;
                ok = Peek(&c) && (c != ']' || Fail(ERROR_SYNTAX));
            } else if (ok && c != ']') {
                ok = Fail(ERROR_SYNTAX);
            }
        }
        if (ok) {
            in.at++;
            ok = Finish(object, MpObject::kArray, elements, static_cast<uint32_t>(elements.size()));
        }
        if (!ok) {
            for (MpObject& element : elements) {
                ReleaseData(&element);
            }
        }
        return ok;
    }

    bool Map(MpObject* object, size_t depth) {
        std::vector<MpObjectKv> pairs;
        char c;
        bool ok = Peek(&c);
        while (ok && c != '}') {
            if (pairs.size() >= in.maxMap) {
                ok = Fail(ERROR_SIZE);
                break;
            }
            MpObjectKv pair = {};
            ok = String(&pair.first) && Expect(':') && Value(&pair.second, depth);
            if (!ok) {
                ReleaseData(&pair.first);
                break;
            }
            pairs.push_back(pair);
            ok = Peek(&c);
            if (ok && c == ',') {
                in.at++;
                ok = Peek(&c) && (c != '}' || Fail(ERROR_SYNTAX));
            } else if (ok && c != '}') {
                ok = Fail(ERROR_SYNTAX);
            }
        }
        if (ok) {
            in.at++;
            ok = Finish(object, MpObject::kMap, pairs, static_cast<uint32_t>(pairs.size()));
        }
        if (!ok) {
            for (MpObjectKv& pair : pairs) {
                ReleaseData(&pair.first);
                ReleaseData(&pair.second);
            }
        }
        return ok;
    }
};

// Frees what an object holds outside itself.
void ReleaseData(MpObject* object) {
    switch (object->m_Type) {
    case MpObject::kString:
        free(object->m_Via.str);
        break;
    case MpObject::kArray: {
        MpObject::ArrayType* list = object->m_Via.array;
        for (uint32_t i = 0; list != nullptr && i < list->m_Size; i++) {
            ReleaseData(list->m_FirstBlock + i);
        }
        free(list);
        break;
    }
    case MpObject::kMap: {
        MpObject::MapType* list = object->m_Via.map;
        for (uint32_t i = 0; list != nullptr && i < list->m_Size; i++) {
            ReleaseData(&list->m_FirstBlock[i].first);
            ReleaseData(&list->m_FirstBlock[i].second);
        }
        free(list);
        break;
    }
    default:
        break;
    }
    object->m_Type = 0;
    object->m_Via.u64 = 0;
}

}  // namespace

namespace nn {
namespace nlib {
namespace msgpack {

void ReleaseMpObjectData(MpObject* object) {
    if (object != nullptr) {
        ReleaseData(object);
    }
}

void FreeMpObject(void* object) { free(object); }

MpObject::MapType::const_iterator MpObject::MapFinder::Find(const char* str, size_t length) const {
    const MapType* map = m_Object->m_Via.map;
    size_t i = 0;
    for (; i < map->size(); i++) {
        const MpObject& key = map->At(i)->first;
        if (key.IsString() && msgpack::GetSize(&key) == length && memcmp(GetString(&key), str, length) == 0) {
            break;
        }
    }
    MapType::const_iterator it = {map, i};
    return it;
}

int JsonStreamParser::Init(const JsonStreamParserSettings& settings) {
    if (settings.format != 0) {
        pce_missing("nn::nlib::msgpack::JsonStreamParser: a format other than JSON");
    }
    if (m_Impl == nullptr) {
        m_Impl = new Impl();
    }
    Impl* impl = static_cast<Impl*>(m_Impl);
    impl->maxArray = settings.max_array_size;
    impl->maxMap = settings.max_map_size;
    impl->maxDepth = settings.max_depth;
    m_Error = ERROR_NONE;
    return ERROR_NONE;
}

int JsonStreamParser::Open(InputStream* stream) {
    MemoryInputStream* memory = dynamic_cast<MemoryInputStream*>(stream);
    if (memory == nullptr) {
        pce_missing("nn::nlib::msgpack::JsonStreamParser: a stream that is not in memory");
    }
    Impl* impl = static_cast<Impl*>(m_Impl);
    if (impl == nullptr) {
        return m_Error = ERROR_STATE;
    }
    impl->text = static_cast<const char*>(memory->m_Buffer);
    impl->size = memory->m_Size;
    impl->at = 0;
    // A byte order mark is skipped.
    if (impl->size >= 3 && memcmp(impl->text, "\xef\xbb\xbf", 3) == 0) {
        impl->at = 3;
    }
    return m_Error = ERROR_NONE;
}

int JsonStreamParser::Close() {
    if (Impl* impl = static_cast<Impl*>(m_Impl)) {
        impl->text = nullptr;
        impl->size = 0;
        impl->at = 0;
    }
    return ERROR_NONE;
}

JsonStreamParser::~JsonStreamParser() {
    delete static_cast<Impl*>(m_Impl);
    m_Impl = nullptr;
}

MpObjectPtr JsonStreamParser::Parse(JsonStreamParser* parser, int* error) {
    MpObjectPtr result;
    Impl* impl = static_cast<Impl*>(parser->m_Impl);
    MpObject* root = static_cast<MpObject*>(calloc(1, sizeof(MpObject)));
    int code = ERROR_STATE;
    if (root != nullptr && impl != nullptr && impl->text != nullptr) {
        // What follows the value is not looked at: the game reads from buffers larger than the text.
        ::Parser reader{*impl};
        if (!reader.Value(root, 0)) {
            memset(root, 0, sizeof(*root));
        }
        code = reader.error;
        parser->m_Position.offset = impl->at;
    }
    parser->m_Error = code;
    if (error != nullptr) {
        *error = code;
    }
    // On an error the game still walks the result, so it gets an empty value and not a null one.
    result.reset(root);
    return result;
}

}  // namespace msgpack
}  // namespace nlib
}  // namespace nn
