#pragma once
// What a message of a room is made of. Its ciphers are Paper Cut's own (extern/paper_cut/src/common/online_seal_pc.c).

#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace pce {
namespace online {

typedef std::vector<uint8_t> Bytes;

}  // namespace online
}  // namespace pce
