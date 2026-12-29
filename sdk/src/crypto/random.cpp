// Randomness from the system.

#include <stdlib.h>

#include "nn/crypto/crypto_Aes256Gcm.h"

#ifdef _WIN32
#include <windows.h>

#include <ntsecapi.h>  // RtlGenRandom, in advapi32
#elif defined(__linux__)
#include <errno.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace nn {
namespace crypto {

// There is no way to report a failure, and weak bytes must not be used instead.
void GenerateCryptographicallyRandomBytes(void* buffer, size_t size) {
    unsigned char* out = static_cast<unsigned char*>(buffer);
#ifdef _WIN32
    while (size != 0) {
        const ULONG step = size > 0x40000000 ? 0x40000000 : static_cast<ULONG>(size);
        if (!RtlGenRandom(out, step)) {
            abort();
        }
        out += step;
        size -= step;
    }
#elif defined(__linux__)
    // Android too. The system call is there on kernels older than the C library's function.
    while (size != 0) {
        const long got = syscall(SYS_getrandom, out, size, 0);
        if (got < 0 && errno == EINTR) {
            continue;
        }
        if (got <= 0) {
            abort();
        }
        out += got;
        size -= got;
    }
#else
    arc4random_buf(out, size);
#endif
}

}  // namespace crypto
}  // namespace nn
