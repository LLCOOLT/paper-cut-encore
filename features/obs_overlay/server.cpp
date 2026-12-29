#include "server.h"

#include "pcc/obs_overlay.h"

namespace pce {
namespace overlay {

bool StartServer(int port, bool forNetwork) { return pcc::obs::Start(port, forNetwork); }
void StopServer() { pcc::obs::Stop(); }
void SetState(const char* json) { pcc::obs::SetState(json); }

}  // namespace overlay
}  // namespace pce
