#pragma once
// The launcher over a game that stands still: pce/launcher.h.

#include "launch.h"

namespace pce {
namespace host {

/** What the game was started with, for the launcher that comes back later. Before the game starts. */
void KeepLaunch(const Launch& launch);

}  // namespace host
}  // namespace pce
