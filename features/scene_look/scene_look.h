#pragma once
// Hands Paper Cut's Remaster (remaster.h), the time of day (day_night) and the characters' sunglasses (fun, paper_pose) to the pass over the finished scene
// (pce/look.h). The world's drawing calls it once the scene has its shown colours, before everything two-dimensional.

namespace gfx {
class CommandBuffer;
}

namespace pce {
namespace scene_look {

void Draw(::gfx::CommandBuffer& buffer);

}  // namespace scene_look
}  // namespace pce
