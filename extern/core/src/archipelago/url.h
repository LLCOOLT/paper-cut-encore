#pragma once

#include <string>

namespace pcc {
namespace archipelago {

struct Url {
    bool isSecure = false;
    std::string host, path = "/";
    int port = 0;
};

/** Reads ws://host:port/path or wss://...; false: `error` says why not. */
bool ParseUrl(const std::string& text, Url* out, std::string* error);

}  // namespace archipelago
}  // namespace pcc
