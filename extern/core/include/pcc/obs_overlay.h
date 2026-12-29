#pragma once
// Shared local HTTP server for the OBS browser-source overlay (input, timer, splits, run).
// Engine-neutral: the game supplies a JSON state snapshot; nothing here touches game headers or OS socket headers.

#include <string>

namespace pcc {
namespace obs {

/** Starts serving the overlay page and /state.json on `port`.
 *  When `forNetwork` is false, binds to loopback and rejects non-local Host headers. */
bool Start(int port, bool forNetwork);

/** Stops the server thread if running. */
void Stop();

bool IsRunning();

/** Replaces the JSON object served at /state.json (thread-safe). Ignored if too large. */
void SetState(const char* json);

/** Returns the loopback URL (e.g. "http://127.0.0.1:18934/"). */
std::string GetLocalUrl(int port);

/** Returns the LAN URL using GetOwnAddress() when available, or empty if unavailable. */
std::string GetNetworkUrl(int port);

/** The built-in HTML overlay page. */
const char* GetPageHtml();

}  // namespace obs
}  // namespace pcc
