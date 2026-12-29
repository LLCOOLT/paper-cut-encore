#include "pcc/http.h"

#include <string.h>

#include "pcc/lan_http.h"
#include "system.h"
#include "transfer.h"

namespace pcc {

void Transfer::SetTotal(uint64_t total) {
    if (mProgress != nullptr && total > 0) {
        mProgress->total = total;
    }
}

bool Transfer::IsCancelled() {
    if (mProgress == nullptr || !mProgress->cancel) {
        return false;
    }
    mReason = "cancelled";
    return true;
}

bool Transfer::Take(const uint8_t* data, size_t size) {
    if (IsCancelled()) {
        return false;
    }
    if (size > mMaxBytes - mDone) {
        mReason = "larger than expected";
        return false;
    }
    if (size > 0 && !mSink(data, size)) {
        mReason = "can't be written to the disk (is it full?)";
        return false;
    }
    mDone += size;
    if (mProgress != nullptr) {
        mProgress->done = mDone;
    }
    return true;
}

http::Sink MakeCollector(std::vector<uint8_t>* out) {
    return [out](const uint8_t* data, size_t size) {
        out->insert(out->end(), data, data + size);
        return true;
    };
}

bool IsPlainUrl(const std::string& url) {
    if (url.size() > 2048) {
        return false;
    }
    for (const char c : url) {
        if (c <= ' ' || c >= 0x7F || strchr("'\"\\`<>", c) != nullptr) {
            return false;
        }
    }
    return true;
}

namespace http {
namespace {

const char* const LOCAL = "http://127.0.0.1:";

std::atomic<Transport> sTransport{nullptr};

bool StartsWith(const std::string& text, const std::string& start) { return text.compare(0, start.size(), start) == 0; }

/** Under `localBase`: with more digits or an "@" after it, the address is another server's. */
bool IsLocal(const std::string& url, const std::string& localBase) {
    if (!StartsWith(localBase, LOCAL) || !lan::IsThisComputer(localBase) || !StartsWith(url, localBase)) {
        return false;
    }
    const char next = url.c_str()[localBase.size()];
    return localBase.back() == '/' || next == '\0' || next == '/' || next == '?';
}

/** A header's value that can stand between single quotes on curl's command line. */
bool IsPlainHeader(const std::string& text) {
    for (const char c : text) {
        if (c < ' ' || c >= 0x7F || c == '\'' || c == '\\') {
            return false;
        }
    }
    return true;
}

bool Run(Request* request, const Options& options, Transfer* transfer, std::string* error) {
    if (!IsUrl(request->url, options.localBase)) {
        *error = "not an https:// address";
        return false;
    }
    request->isLocal = IsLocal(request->url, options.localBase);
    request->agent = options.agent;
    request->accept = options.accept;
    if (!IsPlainHeader(request->agent) || !IsPlainHeader(request->accept) || !IsPlainHeader(request->contentType)) {
        *error = "a header that can't be sent";
        return false;
    }
    std::string why;
    const Transport transport = sTransport;
    const bool ok = (transport != nullptr ? transport : SystemTransport)(*request, transfer, &why);
    if (!transfer->GetReason().empty()) {
        *error = transfer->GetReason();
        return false;
    }
    if (!ok) {
        *error = why.empty() ? "no answer" : why;
    }
    return ok;
}

}  // namespace

void SetTransport(Transport transport) { sTransport = transport; }

bool IsUrl(const std::string& url, const std::string& localBase) {
    const std::string scheme = IsLocal(url, localBase) ? "http://" : "https://";
    return StartsWith(url, scheme) && url.size() > scheme.size() && url[scheme.size()] != '/' && IsPlainUrl(url);
}

bool Get(const std::string& url, const Sink& sink, uint64_t maxBytes, const Options& options, Progress* progress,
         std::string* error) {
    Request request;
    request.url = url;
    Transfer transfer(sink, maxBytes, progress);
    return Run(&request, options, &transfer, error);
}

bool Fetch(const std::string& url, std::vector<uint8_t>* out, uint64_t maxBytes, const Options& options,
           std::string* error) {
    out->clear();
    return Get(url, MakeCollector(out), maxBytes, options, nullptr, error);
}

bool Post(const std::string& url, const std::string& body, const std::string& contentType, std::vector<uint8_t>* out,
          uint64_t maxBytes, const Options& options, int* status, std::string* error) {
    out->clear();
    *status = 0;
    Request request;
    request.url = url;
    request.body = &body;
    request.contentType = contentType.empty() ? "application/octet-stream" : contentType;
    const Sink sink = MakeCollector(out);
    Transfer transfer(sink, maxBytes, nullptr);
    if (!Run(&request, options, &transfer, error)) {
        return false;
    }
    if (transfer.GetStatus() <= 0) {
        *error = "no answer";
        return false;
    }
    *status = transfer.GetStatus();
    return true;
}

}  // namespace http
}  // namespace pcc
