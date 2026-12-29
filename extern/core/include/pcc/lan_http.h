#pragma once
// Plain HTTP on the player's own network, for what https (pcc/http.h) can't reach: another device that sends its saves,
// a test's server on this computer. HTTP/1.0, one request a connection, no TLS. Each call blocks until it ends.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "pcc/http.h"

namespace pcc {
namespace lan {

/** "http://host:port/path" in its parts; false for anything else (https, no host, spaces or quotes). */
bool SplitUrl(const std::string& url, std::string* host, int* port, std::string* path);

/** Whether `url` is http:// on this computer: 127.0.0.1 or localhost. */
bool IsThisComputer(const std::string& url);

/** As http::Get. `agent`: the program's name. */
bool Get(const std::string& url, const http::Sink& sink, uint64_t maxBytes, const std::string& agent,
         http::Progress* progress, std::string* error);

/** The whole body of `url`. */
bool Fetch(const std::string& url, std::vector<uint8_t>* out, uint64_t maxBytes, const std::string& agent,
           std::string* error);

/** Random bytes from the system's generator, for a one-time address or key; false when there is none. */
bool GetRandomBytes(uint8_t* out, size_t size);

}  // namespace lan
}  // namespace pcc
