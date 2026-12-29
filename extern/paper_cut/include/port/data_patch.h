// A mod's patches (docs/MODDING.md "patches/"): one "target = value" a line, '#' starting a comment. How a line is read and
// how a value becomes the bytes of a field, the same in every game with mods; which tables there are and where they lie is
// each game's own.
//   target  a table, then fields and indexes: itemDataTable[ITEM_MUSHROOM].sell_price, unitdata_Mario.maxHp; [*] is every one
//   value   a whole number (12, -3, 0x1F), a number (1.5), a constant (ITEM_MUSHROOM), true/false, or "text"
#pragma once

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace port_patch {

struct Value {
  enum { Int, Real, Text } type = Int;
  long long i = 0;
  double f = 0;
  std::string s;
};

using Constant = std::function<bool(const std::string& name, long long& value)>;

inline bool parseValue(const std::string& text, Value& v, std::string& why, const Constant& constant) {
  if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
    v.type = Value::Text;
    for (size_t k = 1; k + 1 < text.size(); k++) {
      if (text[k] == '\\' && k + 2 < text.size()) {
        const char e = text[++k];
        v.s += e == 'n' ? '\n' : e;
      } else {
        v.s += text[k];
      }
    }
    return true;
  }
  if (text == "true" || text == "false") {
    v.i = text == "true";
    return true;
  }
  if (constant && constant(text, v.i)) {
    return true;
  }
  char* end = nullptr;
  errno = 0;
  const long long i = strtoll(text.c_str(), &end, 0);
  if (end != text.c_str() && *end == '\0' && errno == 0) {
    v.i = i;
    return true;
  }
  const double f = strtod(text.c_str(), &end);
  if (end != text.c_str() && *end == '\0') {
    v.type = Value::Real;
    v.f = f;
    return true;
  }
  why = "\"" + text + "\" is not a number, \"text\" or a known constant";
  return false;
}

// Splits "a[1].b[*]" into names and indexes ("" for none).
inline bool parseTarget(const std::string& text, std::vector<std::pair<std::string, std::string>>& parts) {
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find_first_of(".[", at);
    std::string name = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
    std::string index;
    at = end == std::string::npos ? text.size() : end;
    if (at < text.size() && text[at] == '[') {
      const size_t close = text.find(']', at);
      if (close == std::string::npos) {
        return false;
      }
      index = text.substr(at + 1, close - at - 1);
      at = close + 1;
      if (index.empty()) {
        return false;
      }
    }
    if (name.empty()) {
      return false;
    }
    parts.emplace_back(name, index);
    if (at < text.size()) {
      if (text[at] != '.') {
        return false;
      }
      at++;
    }
  }
  return !parts.empty();
}

// The elements an index names, of count: [all] for "*".
inline bool resolveIndex(const std::string& index, int count, std::vector<int>& out, std::string& why,
                         const Constant& constant) {
  out.clear();
  if (index.empty()) {
    if (count != 1) {
      why = "needs an index (0 to " + std::to_string(count - 1) + ", or *)";
      return false;
    }
    out.push_back(0);
    return true;
  }
  if (index == "*") {
    for (int i = 0; i < count; i++) {
      out.push_back(i);
    }
    return true;
  }
  Value v;
  if (!parseValue(index, v, why, constant) || v.type != Value::Int) {
    why = "index " + index + " is not a number or a known constant";
    return false;
  }
  if (v.i < 0 || v.i >= count) {
    why = "index " + index + " is past the end (" + std::to_string(count) + ")";
    return false;
  }
  out.push_back(int(v.i));
  return true;
}

// A whole number as the bytes of a field of size bytes; false with why where it doesn't fit.
inline bool encodeInt(const Value& v, bool isSigned, size_t size, uint8_t (&bytes)[8], std::string& why) {
  if (v.type != Value::Int) {
    why = "needs a whole number";
    return false;
  }
  if (size == 0 || size > 8) {
    why = "can't be changed by a patch (a whole number of " + std::to_string(size) + " bytes)";
    return false;
  }
  const int bits = int(size * 8);
  const bool fits = !isSigned ? v.i >= 0 && (bits >= 64 || v.i < (1LL << bits))
                              : bits >= 64 || (v.i >= -(1LL << (bits - 1)) && v.i < (1LL << (bits - 1)));
  // An unsigned field also takes a negative value's bits (e.g. -1 for 0xFFFF).
  // (64 bits: any negative value, without shifting into the sign bit)
  if (!fits && !(!isSigned && v.i < 0 && (bits >= 64 || v.i >= -(1LL << (bits - 1))))) {
    why = std::to_string(v.i) + " does not fit in " + std::to_string(size) + " byte(s)";
    return false;
  }
  const unsigned long long u = static_cast<unsigned long long>(v.i);
  for (size_t b = 0; b < size; b++) {
    bytes[b] = uint8_t(u >> (8 * b)); // little-endian hosts (every target the port builds for)
  }
  return true;
}

// A number as a float or a double.
inline bool encodeReal(const Value& v, size_t size, uint8_t (&bytes)[8], std::string& why) {
  if (v.type == Value::Text) {
    why = "needs a number";
    return false;
  }
  const double d = v.type == Value::Real ? v.f : double(v.i);
  if (!std::isfinite(d) || (size == sizeof(float) && std::fabs(d) > 3.4e38)) {
    why = "needs a finite number"; // ("inf", "nan" or past a float: the game's maths would spread it)
    return false;
  }
  if (size != sizeof(float) && size != sizeof(double)) {
    why = "can't be changed by a patch (a number of " + std::to_string(size) + " bytes)";
    return false;
  }
  if (size == sizeof(float)) {
    const float f = float(d);
    memcpy(bytes, &f, sizeof(f));
  } else {
    memcpy(bytes, &d, sizeof(d));
  }
  return true;
}

struct Line {
  int number = 0; // in the file, from 1
  bool ok = false;
  std::string target, value; // the target without its spaces
};

// The lines of a patches file that say something; one without a '=' has ok false.
inline std::vector<Line> readLines(const std::string& text) {
  std::vector<Line> out;
  const auto trim = [](const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r");
    const size_t e = s.find_last_not_of(" \t\r");
    return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
  };
  int number = 0;
  size_t at = 0;
  while (at < text.size()) {
    size_t eol = text.find('\n', at);
    if (eol == std::string::npos) {
      eol = text.size();
    }
    std::string line = text.substr(at, eol - at);
    at = eol + 1;
    number++;
    // '#' outside quotes starts a comment
    bool quoted = false;
    for (size_t k = 0; k < line.size(); k++) {
      if (line[k] == '"') {
        quoted = !quoted;
      } else if (line[k] == '#' && !quoted) {
        line.resize(k);
        break;
      }
    }
    line = trim(line);
    if (line.empty()) {
      continue;
    }
    Line l;
    l.number = number;
    const size_t eq = line.find('=');
    if (eq != std::string::npos) {
      l.ok = true;
      l.target = trim(line.substr(0, eq));
      l.target.erase(std::remove(l.target.begin(), l.target.end(), ' '), l.target.end());
      l.value = trim(line.substr(eq + 1));
    }
    out.push_back(std::move(l));
  }
  return out;
}

} // namespace port_patch
