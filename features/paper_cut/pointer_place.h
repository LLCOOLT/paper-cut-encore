#pragma once
// Where the mouse or a finger last was on the picture, for what is pointed at outside the menus (controllers_menu.cpp). It takes
// nothing away from a list, which asks for its own.

namespace pce {
namespace paper_cut {

struct PointerPlace {
    float x, y;         // 0 to 1, from the picture's top left corner
    int moves, clicks;  // how many there have been; the same as before: nothing new
};
PointerPlace GetPointerPlace();

}  // namespace paper_cut
}  // namespace pce
