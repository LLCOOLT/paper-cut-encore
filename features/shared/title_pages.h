#pragma once
// Pages that show on the title screen too, where no file is loaded.

#include <functional>

#include "../framework/kit.h"

namespace pce {
namespace shared {

/** The title screen is up. */
bool IsTitleUp();
/** Runs what opens pages. While the title screen is up they show there, those of the framework (kit.h) too. */
void Run(const std::function<void()>& action);
/** For the framework: takes the page for the title. False: none are shown there now. */
bool TakeForTitle(const features::Page& page);
bool IsOnTitle();

}  // namespace shared
}  // namespace pce
