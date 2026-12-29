#include "url.h"

#include <stdlib.h>

namespace pcc {
namespace archipelago {
namespace {

bool ParsePort(const std::string& text, int* port, std::string* error) {
    if (text.empty() || text.size() > 5 || text.find_first_not_of("0123456789") != std::string::npos) {
        *error = "invalid port";
        return false;
    }
    *port = atoi(text.c_str());
    return true;
}

/** No spaces and no control characters: they would end the request's line. */
bool IsPlain(const std::string& text) {
    for (const unsigned char c : text) {
        if (c <= 0x20 || c == 0x7F) {
            return false;
        }
    }
    return true;
}

}  // namespace

bool ParseUrl(const std::string& text, Url* out, std::string* error) {
    std::string rest;
    if (text.rfind("wss://", 0) == 0) {
        out->isSecure = true;
        rest = text.substr(6);
    } else if (text.rfind("ws://", 0) == 0) {
        rest = text.substr(5);
    } else {
        *error = "not a ws:// or wss:// address";
        return false;
    }
    const size_t slash = rest.find('/');
    if (slash != std::string::npos) {
        out->path = rest.substr(slash);
        rest = rest.substr(0, slash);
    }
    out->port = out->isSecure ? 443 : 80;
    size_t colon;
    if (!rest.empty() && rest[0] == '[') {
        const size_t close = rest.find(']');
        if (close == std::string::npos) {
            *error = "invalid IPv6 host";
            return false;
        }
        out->host = rest.substr(1, close - 1);
        colon = close + 1 < rest.size() ? close + 1 : std::string::npos;
        if (colon != std::string::npos && rest[colon] != ':') {
            *error = "invalid port";
            return false;
        }
    } else {
        colon = rest.rfind(':');
        out->host = rest.substr(0, colon);
    }
    if (colon != std::string::npos && !ParsePort(rest.substr(colon + 1), &out->port, error)) {
        return false;
    }
    if (out->host.empty() || out->port < 1 || out->port > 65535) {
        *error = "no host";
        return false;
    }
    if (!IsPlain(out->host)) {
        *error = "invalid host";
        return false;
    }
    if (!IsPlain(out->path)) {
        *error = "invalid path";
        return false;
    }
    return true;
}

}  // namespace archipelago
}  // namespace pcc
