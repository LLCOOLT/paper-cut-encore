// A click or a tap on the field, on somebody who talks or something that the A Button looks at: Mario walks up to it, and A is
// pressed once he is there.
#pragma once

namespace pce {
namespace field_click {

/** Starts the walk to what is at this place of the hud's layer (1920 by 1080); false when there is nothing. */
bool Start(float x, float y);

}  // namespace field_click
}  // namespace pce
