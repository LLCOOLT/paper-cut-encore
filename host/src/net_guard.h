#pragma once

namespace pce {
namespace host {

/** Whether this is a test run, which reaches nothing but this computer. */
bool IsKeptHere();
/** How often another place was refused, and how often this computer was connected to. */
int CountRefused();
int CountAllowed();

}  // namespace host
}  // namespace pce
