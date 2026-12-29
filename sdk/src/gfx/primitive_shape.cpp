// nn::gfx::util's shapes: only the cone, the one the game makes (the volume of a spot light).

#include <math.h>
#include <string.h>

#include "nn/gfx/util/gfx_PrimitiveShape.h"

namespace nn {
namespace gfx {
namespace util {

/** What is behind the reserved bytes of a PrimitiveShape, after the pointer to the virtual functions. */
struct ShapeLayout {
    void* functions;
    int32_t format;
    int32_t topology;
    int32_t vertexCount;
    int32_t indexCount;
};
static const ShapeLayout& View(const PrimitiveShape* shape) { return *reinterpret_cast<const ShapeLayout*>(shape); }

PrimitiveShape::~PrimitiveShape() {}

ptrdiff_t PrimitiveShape::GetVertexStride() const {
    // The position; the normal and the texture coordinates are never asked for.
    return 3 * sizeof(float);
}
ptrdiff_t PrimitiveShape::GetVertexBufferSize() const { return View(this).vertexCount * GetVertexStride(); }
ptrdiff_t PrimitiveShape::GetIndexBufferSize() const { return View(this).indexCount * ptrdiff_t(sizeof(uint16_t)); }
PrimitiveTopology PrimitiveShape::GetPrimitiveTopology() const { return static_cast<PrimitiveTopology>(View(this).topology); }
IndexFormat PrimitiveShape::GetIndexFormat() const { return IndexFormat_Uint16; }
int PrimitiveShape::GetIndexCount() const { return View(this).indexCount; }

ConeShape::ConeShape(PrimitiveShapeFormat format, PrimitiveTopology topology, s32 divisions) : m_DivCount(divisions) {
    ShapeLayout& shape = *reinterpret_cast<ShapeLayout*>(static_cast<PrimitiveShape*>(this));
    shape.format = format;
    shape.topology = topology;
    // The ring, the middle of the base, the tip; a triangle of the side and one of the base for each slice.
    shape.vertexCount = divisions + 2;
    shape.indexCount = divisions * 6;
}
ConeShape::~ConeShape() {}

void PrimitiveShape::Calculate(void* vertexMemory, ptrdiff_t, void* indexMemory, ptrdiff_t) {
    const int divisions = View(this).vertexCount - 2;
    float* vertices = static_cast<float*>(vertexMemory);
    uint16_t* indices = static_cast<uint16_t*>(indexMemory);
    for (int i = 0; i < divisions; i++) {
        const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(divisions);
        const float vertex[3] = {cosf(angle), 0.0f, sinf(angle)};
        memcpy(vertices + i * 3, vertex, sizeof(vertex));
    }
    const uint16_t base = static_cast<uint16_t>(divisions), tip = static_cast<uint16_t>(divisions + 1);
    const float ends[6] = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
    memcpy(vertices + divisions * 3, ends, sizeof(ends));
    for (int i = 0; i < divisions; i++) {
        const uint16_t a = static_cast<uint16_t>(i), b = static_cast<uint16_t>((i + 1) % divisions);
        // Counter-clockwise seen from outside.
        const uint16_t triangles[6] = {b, a, tip, a, b, base};
        memcpy(indices + i * 6, triangles, sizeof(triangles));
    }
}

}  // namespace util
}  // namespace gfx
}  // namespace nn
