#pragma once
// A small web server on a thread of its own: HTTP/1.0, one request for each connection, GET only.

namespace pce {
namespace overlay {

/** Starts serving, or serves elsewhere. False: the port is taken. `forNetwork`: other devices may connect too. */
bool StartServer(int port, bool forNetwork);
void StopServer();
/** What /state.json answers from now on. */
void SetState(const char* json);

}  // namespace overlay
}  // namespace pce
