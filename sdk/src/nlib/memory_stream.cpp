// nn::nlib's memory streams: the parser reads the bytes and the generator writes them directly.

#include "nn/nlib/MemoryStream.h"

#include <string.h>

namespace nn {
namespace nlib {

InputStream::~InputStream() {}
OutputStream::~OutputStream() {}
MemoryInputStream::~MemoryInputStream() {}

// pad_18 holds the buffer and its size; the generator counts in m_Written.
MemoryOutputStream::MemoryOutputStream(void* buffer, size_t size) : m_Pos(0), m_Written(0), pad_18() {
    memcpy(pad_18, &buffer, sizeof(buffer));
    memcpy(pad_18 + sizeof(buffer), &size, sizeof(size));
}
MemoryOutputStream::~MemoryOutputStream() {}

}  // namespace nlib
}  // namespace nn
