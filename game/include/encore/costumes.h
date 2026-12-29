#pragma once
// Mario's costumes (features/wardrobe_costumes).

namespace wld {
namespace base {
class Model;
}  // namespace base
}  // namespace wld

/** The world has moved everybody for this frame, and the scenes are not updated yet: the costumes follow Mario. */
void pce_UpdateCostumes();
/** `model` is being deleted; a costume on it goes with it. */
void pce_ForgetWearer(const wld::base::Model* model);
