#pragma once
// A small JSON reader and writer: objects, arrays, strings, numbers and literals.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace pcc {
namespace json {

struct Field;

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> items;
    // (not std::pair<std::string, Json>: a pair of a type still being defined is one libstdc++ refuses to instantiate)
    std::vector<Field> fields;  // in the text's order

    /** An object's member; nullptr: there is none. */
    const Json* Get(const char* key) const;
    /** An object's string member; empty when there is none, or it is no string. */
    std::string GetString(const char* key) const;
};

struct Field {
    std::string first;  // the key; named as a pair's
    Json second;
};

/** Reads the whole text into `out`, a new Json. False: `error` says why, and `out` may hold a part. */
bool Parse(const char* text, size_t size, Json* out, std::string* error);
bool Parse(const std::string& text, Json* out, std::string* error);
bool Parse(const std::vector<uint8_t>& text, Json* out, std::string* error);

/** The value as text, without spaces or line ends. */
std::string Dump(const Json& value);
/** Adds the text to `out` as a JSON string, with its quotes. */
void Quote(std::string* out, const std::string& text);

Json MakeNumber(double n);
Json MakeString(std::string s);
Json MakeBool(bool b);
Json MakeArray(std::vector<Json> items = {});
Json MakeObject(std::vector<Field> fields = {});

}  // namespace json
}  // namespace pcc
