#pragma once
// Where the picture is for Paper Cut's code (controllers_layout.cpp).

struct PortLayout;

namespace pce {
namespace paper_cut {

/** portLayoutGet (port/layout.h): the hud's layer, which is the game's picture; 0 while the launcher is up. */
int GetLayout(PortLayout* layout);

}  // namespace paper_cut
}  // namespace pce
