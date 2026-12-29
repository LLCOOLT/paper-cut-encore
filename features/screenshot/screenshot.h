#pragma once

#include <string>

namespace pce {
namespace screenshot {

/** Saves the picture a few frames from now, once what is open now is gone from it. */
void Request();
bool IsPending();
/** For three seconds after a picture: 1 saved, -1 failed. Else 0. */
int GetResult();
/** A copy of the picture for the system: Photos on an iPhone, the folder Pictures on a computer. False: there is none now. */
bool GiveToSystem(const std::string& file);

}  // namespace screenshot
}  // namespace pce
