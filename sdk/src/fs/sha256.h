#pragma once
#include <stddef.h>
#include <stdint.h>

namespace pce {
namespace fs {

/** SHA-256 (FIPS 180-4). */
void GetSha256(const uint8_t* data, size_t size, uint8_t hash[32]);

}  // namespace fs
}  // namespace pce
