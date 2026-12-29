#pragma once
// What the calculation needs of the drawing half of the library.

#include "emitter.h"

namespace nn {
namespace vfx {
namespace detail {

SystemGraphics* CreateSystemGraphics(SystemWork* work);
void DestroySystemGraphics(SystemWork* work, SystemGraphics* graphics);
/** The next frame's part of the GPU buffer. */
void BeginGraphicsFrame(SystemWork* work);

/** Finds or makes the samplers for a newly entered file. */
void PrepareSamplers(SystemWork* work, const ResourceFile& resource);

/** Whether the emitter's shader reads a copy of the colours, or of the depth, drawn so far. */
bool UsesSceneColor(const EmitterFile& file);
bool UsesSceneDepth(const EmitterFile& file);

template <typename Function>
void ForEachDrawn(const EmitterWork& emitter, const Function& function) {
    if (emitter.IsVisible() && !emitter.IsCulled() && emitter.GetParticles().count > 0) {
        function(emitter);
    }
    for (const EmitterWork* child = emitter.GetFirstChild(); child != nullptr; child = child->GetNext()) {
        ForEachDrawn(*child, function);
    }
}

/** Calls `function` for every emitter of `set` that has something to draw, in the file's order. */
template <typename Function>
void ForEachDrawn(const EmitterSetWork& set, const Function& function) {
    for (s32 i = 0; i < set.m_CreatedEmitterCount; i++) {
        if (const EmitterWork* emitter = set.GetEmitter(i)) {
            ForEachDrawn(*emitter, function);
        }
    }
}

}  // namespace detail
}  // namespace vfx
}  // namespace nn
