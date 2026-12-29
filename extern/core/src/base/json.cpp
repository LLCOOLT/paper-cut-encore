#include "pcc/json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <utility>

namespace pcc {
namespace json {
namespace {

const int MAX_DEPTH = 64;

struct Parser {
    const char* p;
    const char* end;
    std::string error;

    void SkipSpace() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
            p++;
        }
    }

    bool Fail(const char* what) {
        if (error.empty()) {
            error = what;
        }
        return false;
    }

    static void AddUtf8(std::string& out, unsigned c) {
        if (c < 0x80) {
            out += char(c);
        } else if (c < 0x800) {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += char(0xE0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        } else {
            out += char(0xF0 | (c >> 18));
            out += char(0x80 | ((c >> 12) & 0x3F));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    }

    bool ReadHex4(unsigned& c) {
        c = 0;
        if (end - p < 4) {
            return Fail("bad \\u escape");
        }
        for (int i = 0; i < 4; i++, p++) {
            const char h = *p;
            c <<= 4;
            if (h >= '0' && h <= '9') {
                c |= h - '0';
            } else if (h >= 'a' && h <= 'f') {
                c |= h - 'a' + 10;
            } else if (h >= 'A' && h <= 'F') {
                c |= h - 'A' + 10;
            } else {
                return Fail("bad \\u escape");
            }
        }
        return true;
    }

    bool ReadString(std::string& out) {
        p++;  // "
        while (p < end && *p != '"') {
            if (*p != '\\') {
                out += *p++;
                continue;
            }
            if (++p >= end) {
                break;
            }
            const char e = *p++;
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    unsigned c;
                    if (!ReadHex4(c)) {
                        return false;
                    }
                    if (c >= 0xD800 && c < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                        unsigned lo;
                        p += 2;
                        if (!ReadHex4(lo)) {
                            return false;
                        }
                        if (lo >= 0xDC00 && lo < 0xE000) {
                            c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
                        } else {
                            // a high surrogate with no low one after it: U+FFFD for it, the second escape as itself
                            // (combining them gave a wrong character or one past U+10FFFF)
                            AddUtf8(out, 0xFFFD);
                            c = lo;
                        }
                    }
                    AddUtf8(out, c);
                    break;
                }
                default: out += e; break;
            }
        }
        if (p >= end) {
            return Fail("unterminated string");
        }
        p++;
        return true;
    }

    bool ReadObject(Json& v, int depth) {
        v.type = Json::Object;
        p++;
        SkipSpace();
        if (p < end && *p == '}') {
            p++;
            return true;
        }
        for (;;) {
            SkipSpace();
            if (p >= end || *p != '"') {
                return Fail("expected a key");
            }
            std::string key;
            if (!ReadString(key)) {
                return false;
            }
            SkipSpace();
            if (p >= end || *p != ':') {
                return Fail("expected ':'");
            }
            p++;
            v.fields.push_back({std::move(key), Json()});
            if (!ReadValue(v.fields.back().second, depth + 1)) {
                return false;
            }
            SkipSpace();
            if (p < end && *p == ',') {
                p++;
                continue;
            }
            if (p < end && *p == '}') {
                p++;
                return true;
            }
            return Fail("expected ',' or '}'");
        }
    }

    bool ReadArray(Json& v, int depth) {
        v.type = Json::Array;
        p++;
        SkipSpace();
        if (p < end && *p == ']') {
            p++;
            return true;
        }
        for (;;) {
            v.items.emplace_back();
            if (!ReadValue(v.items.back(), depth + 1)) {
                return false;
            }
            SkipSpace();
            if (p < end && *p == ',') {
                p++;
                continue;
            }
            if (p < end && *p == ']') {
                p++;
                return true;
            }
            return Fail("expected ',' or ']'");
        }
    }

    bool ReadValue(Json& v, int depth) {
        if (depth > MAX_DEPTH) {
            return Fail("nested too deeply");
        }
        SkipSpace();
        if (p >= end) {
            return Fail("unexpected end");
        }
        if (*p == '{') {
            return ReadObject(v, depth);
        }
        if (*p == '[') {
            return ReadArray(v, depth);
        }
        if (*p == '"') {
            v.type = Json::String;
            return ReadString(v.s);
        }
        for (const char* lit : {"true", "false", "null"}) {
            const size_t len = strlen(lit);
            if (size_t(end - p) >= len && memcmp(p, lit, len) == 0) {
                p += len;
                v.type = lit[0] == 'n' ? Json::Null : Json::Bool;
                v.b = lit[0] == 't';
                return true;
            }
        }
        char* after = nullptr;
        const std::string rest(p, std::min<size_t>(end - p, 64));
        v.n = strtod(rest.c_str(), &after);
        if (after == rest.c_str()) {
            return Fail("unexpected character");
        }
        // (strtod also reads nan, inf and 1e999, which JSON has no such numbers for: a NaN would pass every range
        // check after it)
        if (!isfinite(v.n)) {
            return Fail("a number out of range");
        }
        v.type = Json::Number;
        p += after - rest.c_str();
        return true;
    }
};

void Write(std::string& out, const Json& v) {
    switch (v.type) {
        case Json::Null: out += "null"; break;
        case Json::Bool: out += v.b ? "true" : "false"; break;
        case Json::Number: {
            char buf[32];
            if (fabs(v.n) < 9e18 && v.n == double(int64_t(v.n))) {
                snprintf(buf, sizeof(buf), "%lld", (long long)v.n);
            } else {
                snprintf(buf, sizeof(buf), "%.17g", v.n);
            }
            out += buf;
            break;
        }
        case Json::String: Quote(&out, v.s); break;
        case Json::Array:
            out += '[';
            for (size_t i = 0; i < v.items.size(); i++) {
                if (i > 0) {
                    out += ',';
                }
                Write(out, v.items[i]);
            }
            out += ']';
            break;
        case Json::Object:
            out += '{';
            for (size_t i = 0; i < v.fields.size(); i++) {
                if (i > 0) {
                    out += ',';
                }
                Quote(&out, v.fields[i].first);
                out += ':';
                Write(out, v.fields[i].second);
            }
            out += '}';
            break;
    }
}

}  // namespace

const Json* Json::Get(const char* key) const {
    for (const Field& field : fields) {
        if (field.first == key) {
            return &field.second;
        }
    }
    return nullptr;
}

std::string Json::GetString(const char* key) const {
    const Json* v = Get(key);
    return v != nullptr && v->type == String ? v->s : std::string();
}

bool Parse(const char* text, size_t size, Json* out, std::string* error) {
    *out = Json();
    if (size == 0) {
        *error = "unexpected end";
        return false;
    }
    Parser parser{text, text + size, {}};
    if (size >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) {
        parser.p += 3;  // UTF-8 BOM
    }
    if (!parser.ReadValue(*out, 0)) {
        *error = parser.error;
        return false;
    }
    parser.SkipSpace();
    if (parser.p != parser.end) {
        *error = "text after the end";
        return false;
    }
    return true;
}

bool Parse(const std::string& text, Json* out, std::string* error) {
    return Parse(text.data(), text.size(), out, error);
}

bool Parse(const std::vector<uint8_t>& text, Json* out, std::string* error) {
    return Parse(reinterpret_cast<const char*>(text.data()), text.size(), out, error);
}

std::string Dump(const Json& value) {
    std::string out;
    Write(out, value);
    return out;
}

void Quote(std::string* out, const std::string& text) {
    *out += '"';
    for (const unsigned char c : text) {
        if (c == '"' || c == '\\') {
            *out += '\\';
            *out += char(c);
        } else if (c < 0x20) {
            char buf[8];
            snprintf(buf, sizeof(buf), "\\u%04x", c);
            *out += buf;
        } else {
            *out += char(c);
        }
    }
    *out += '"';
}

Json MakeNumber(double n) {
    Json v;
    v.type = Json::Number;
    v.n = n;
    return v;
}

Json MakeString(std::string s) {
    Json v;
    v.type = Json::String;
    v.s = std::move(s);
    return v;
}

Json MakeBool(bool b) {
    Json v;
    v.type = Json::Bool;
    v.b = b;
    return v;
}

Json MakeArray(std::vector<Json> items) {
    Json v;
    v.type = Json::Array;
    v.items = std::move(items);
    return v;
}

Json MakeObject(std::vector<Field> fields) {
    Json v;
    v.type = Json::Object;
    v.fields = std::move(fields);
    return v;
}

}  // namespace json
}  // namespace pcc
