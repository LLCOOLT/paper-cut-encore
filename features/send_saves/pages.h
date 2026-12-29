#pragma once
// What the pages of "Send saves" and "Receive saves" ask of the sending itself (send_saves.cpp).

#include <string>

namespace pce {
namespace send_saves {

/** The address where the saves can be fetched now; empty when none are sent. */
std::string GetAddress();
void StartSending();
void StopSending();
void CopyAddress();
/** Fetches the saves from this address; the player chooses what they replace once they are there. */
void Fetch(const std::string& address);
bool IsFetching();

/** The address as a QR code, in the full page. */
void DrawCode();

}  // namespace send_saves
}  // namespace pce
