#pragma once

#include <string>

namespace pce {
namespace kitchen {

/**
 * Zess T. takes the ingredients (`second` is empty for a dish of one), cooks them and hands the dish over. False: she isn't
 * here.
 */
bool PlayScene(const std::string& first, const std::string& second);

}  // namespace kitchen
}  // namespace pce
