#pragma once

namespace pce {
namespace os {

// Runs the slot destructors for the thread that is ending.
void RunTlsDestructors();

}  // namespace os
}  // namespace pce
