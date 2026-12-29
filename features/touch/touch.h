#pragma once

namespace pce {
namespace touch {

/** The option touch.show, in the order of its choices. */
enum Show { SHOW_NEVER, SHOW_WHEN_TOUCHED, SHOW_ALWAYS };

/** One frame: whether the player wants the on-screen controls, and the row that begins to move them. */
void Update();

}  // namespace touch
}  // namespace pce
