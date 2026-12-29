#pragma once
// Changes to how the paper characters stand, for the eye only: big heads, spinning, bending. The game's own bones,
// positions and hits stay as they are.
//
// The model class hands its bones to the GPU in one place (DefaultObj::calcModelWorld). A Changer there moves the
// finished world matrices of the bones first, and puts the game's own back at the end of the function. So shadows,
// reflections and outlines follow by themselves, and nothing can add up from frame to frame.
//
// The characters are flat pictures on bones ("Lct_PrBaseY_Face", "B_Head", "EyeL"): the parts of a head are found by the
// names of their bones. A character without such a bone (most Bob-ombs and Boos) is all head, or has none.

#include <vector>

#include "math/vector.h"

namespace gfx {
namespace models {
class DefaultObj;
}
}  // namespace gfx

namespace pce {
namespace pose {

/** Holds the model's bones in their changed places as long as it lives. */
class Changer {
public:
    explicit Changer(::gfx::models::DefaultObj& model);
    ~Changer();
    Changer(const Changer&) = delete;
    Changer& operator=(const Changer&) = delete;

private:
    ::gfx::models::DefaultObj* m_Model = nullptr;  // null: nothing was changed
    std::vector<float> m_Saved;
};

/** Chaos mode's changes for the moment, beside those of the options. */
struct Request {
    bool heads = false;
    bool thin = false;   // seen from the front as narrow as a sheet is thick
    bool spins = false;
};
void SetRequest(const Request& request);

/** Where a character's eyes are in the world, as a flat box. */
struct Eyes {
    math::Vec3 center;
    math::Vec3 right, up;  // half the width and half the height
    math::Vec3 front;      // out of the picture, length 1
};
/** The eyes of all characters seen in this frame and the one before (while the option that needs them is on). */
std::vector<Eyes> GetEyes();

}  // namespace pose
}  // namespace pce
