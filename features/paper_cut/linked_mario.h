#pragma once
// What Mario does by the GameCube game's names of his animations (linked_mario.cpp).
#include <string>

namespace wld {
namespace base {
class Model;
}  // namespace base
}  // namespace wld

namespace linked {

/** "M_H_1A" for this game's animation of the hammer going up, say; also for who stands in Mario's place. */
std::string GetPose(const wld::base::Model* model, bool isBattle);

}  // namespace linked
