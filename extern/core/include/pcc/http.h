#pragma once
// HTTPS requests with what each system has, so no library comes along: WinHTTP on Windows, curl on macOS and Linux. On a
// phone or in a browser the game brings the client (Transport). Only https:// addresses, and redirects only to https://.
// Each call blocks until the transfer ends: make it from a thread of its own, never the one that draws.

#include <stddef.h>
#include <stdint.h>

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace pcc {
namespace http {

/** A transfer's progress, read from another thread while it runs. */
struct Progress {
    std::atomic<uint64_t> done{0};     // bytes
    std::atomic<uint64_t> total{0};    // 0: unknown. The caller may set what it expects; the server's length replaces it
    std::atomic<bool> cancel{false};  // set from another thread: stops at the next chunk
};

/** Takes each chunk of the body as it arrives; false stops the transfer (a write that failed). */
using Sink = std::function<bool(const uint8_t* data, size_t size)>;

struct Options {
    std::string agent = "paper-cut-core";  // the program's name, for the server; some refuse a request without one
    std::string accept;                    // an Accept header; empty: none
    /** For tests: "http://127.0.0.1:PORT", a stand-in for a server. Addresses under it are fetched without TLS; nothing
     *  else ever is. */
    std::string localBase;
};

/** An address these calls take: https://, a host, printable ASCII without spaces or quotes (curl gets it on a command
 *  line); or one under `localBase`. */
bool IsUrl(const std::string& url, const std::string& localBase = std::string());

/** The body of `url`, chunk by chunk, into `sink`: at most `maxBytes` (more is an error). False: `error` says why in
 *  plain words, also for a status other than 200. `progress` may be null. */
bool Get(const std::string& url, const Sink& sink, uint64_t maxBytes, const Options& options, Progress* progress,
         std::string* error);

/** The whole body of `url` (a small document: a release's details). */
bool Fetch(const std::string& url, std::vector<uint8_t>* out, uint64_t maxBytes, const Options& options,
           std::string* error);

/** Sends `body` to `url`. True: an answer came, whatever its `status`, with its body in `out`. */
bool Post(const std::string& url, const std::string& body, const std::string& contentType, std::vector<uint8_t>* out,
          uint64_t maxBytes, const Options& options, int* status, std::string* error);

// --- a client of the game's own: NSURLSession on iOS, HttpURLConnection on Android, fetch in a browser ---

struct Request {
    std::string url, agent;
    std::string accept;                 // empty: none
    const std::string* body = nullptr;  // of a POST; nullptr: a GET
    std::string contentType;
    bool isLocal = false;  // http://127.0.0.1 is meant (Options::localBase); else only https is allowed, redirects too
};

/** Where a Transport puts what it gets. It watches over the size limit, the progress and a cancel. */
class Receiver {
public:
    virtual ~Receiver() = default;
    /** The answer's status, for a POST. */
    virtual void SetStatus(int status) = 0;
    /** The body's length, when the server says it; 0 changes nothing. */
    virtual void SetTotal(uint64_t total) = 0;
    /** The next chunk. False: stop the transfer. */
    virtual bool Take(const uint8_t* data, size_t size) = 0;
};

/** Makes the request and waits for its end. A GET fails for any status but 200; a POST takes every answer. False:
 *  `error` says why, or stays empty. Any thread may call it, also two at once. */
using Transport = bool (*)(const Request& request, Receiver* receiver, std::string* error);

/** The client of every request from now on; nullptr, as at the start: the system's (above). */
void SetTransport(Transport transport);

}  // namespace http
}  // namespace pcc
