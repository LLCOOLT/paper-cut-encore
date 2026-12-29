#include "address.h"

#include "pcc/socket.h"
#include "pce/testing.h"

namespace pce {
namespace send_saves {

std::string GetOwnAddress() {
    const std::string address = pcc::GetOwnAddress();
    // (a test run is kept from the network, and can only send to its own computer)
    return address.empty() && testing::IsOn() ? "127.0.0.1" : address;
}

}  // namespace send_saves
}  // namespace pce
