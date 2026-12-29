#pragma once
// The bytes of an answer on their way to the caller, the same for https and the local network: the size limit, the
// progress and a cancel are here, so that a client only moves bytes.

#include "pcc/http.h"

namespace pcc {

class Transfer : public http::Receiver {
public:
    Transfer(const http::Sink& sink, uint64_t maxBytes, http::Progress* progress)
        : mSink(sink), mMaxBytes(maxBytes), mProgress(progress) {}

    void SetStatus(int status) override { mStatus = status; }
    void SetTotal(uint64_t total) override;
    bool Take(const uint8_t* data, size_t size) override;

    int GetStatus() const { return mStatus; }
    uint64_t GetDone() const { return mDone; }
    /** Asked to stop; Take then says so too. */
    bool IsCancelled();
    /** Why Take said stop, in plain words; empty: it didn't. */
    const std::string& GetReason() const { return mReason; }

private:
    const http::Sink& mSink;
    uint64_t mMaxBytes;
    http::Progress* mProgress;
    uint64_t mDone = 0;
    int mStatus = 0;
    std::string mReason;
};

/** Adds every chunk to `out`. */
http::Sink MakeCollector(std::vector<uint8_t>* out);

/** Printable ASCII without spaces, quotes or anything else that ends a word or a string on a command line. */
bool IsPlainUrl(const std::string& url);

}  // namespace pcc
