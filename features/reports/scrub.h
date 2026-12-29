#pragma once
// Takes out of a text what says who the player is.

#include <string>

namespace pce {
namespace reports {

/** The text without the player's folder, account, computer's name and network addresses. */
std::string Scrub(std::string text);

}  // namespace reports
}  // namespace pce
