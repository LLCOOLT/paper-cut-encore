#pragma once
// Unpacks "deflate" data (RFC 1951), which zips from Android and from other programs hold. The zips made here are not
// packed.

#include <stddef.h>
#include <stdint.h>

#include <functional>

namespace pcc {
namespace saves {

/** Gives up to `size` bytes; 0: no more. */
using Input = std::function<size_t(uint8_t* bytes, size_t size)>;
/** Takes bytes; false: stop. */
using Sink = std::function<bool(const uint8_t* bytes, size_t size)>;

enum InflateResult { INFLATE_GOOD, INFLATE_CUT_SHORT, INFLATE_DAMAGED, INFLATE_STOPPED /* by the sink */ };

InflateResult Inflate(const Input& input, const Sink& sink);

}  // namespace saves
}  // namespace pcc
