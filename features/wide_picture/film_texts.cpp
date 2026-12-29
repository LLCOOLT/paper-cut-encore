// The texts over the opening film in a picture of another shape than 16:9.
//
// The film's layout and its texts are drawn with the fades' camera, which goes on covering the whole picture (wide_picture.cpp).
// The film keeps its shape inside its own layout (MovieDrawObj); the layouts beside it are made narrower or lower here.
#include <memory>

#include "encore/movie_shape.h"
#include "framework/kit.h"
#include "mov/manager.h"
#include "ui/hud/items.h"
#include "ui/layer.h"
#include "ui/manager.h"

namespace {

void KeepShape(ui::Layer& layer, f32 x, f32 y) {
    layer.m_Matrix = nn::util::MatrixRowMajor4x3f::ConstantIdentity;
    layer.m_Matrix._m.val[0] = vsetq_lane_f32(1.0f / x, layer.m_Matrix._m.val[0], 0);
    layer.m_Matrix._m.val[1] = vsetq_lane_f32(1.0f / y, layer.m_Matrix._m.val[1], 1);
}

pce::features::EachFrame s_FilmTexts([] {
    static bool s_IsShaped = false;
    f32 x, y;
    pce_GetPictureStretch(&x, &y);
    const bool isStretched = x != 1.0f || y != 1.0f;
    if ((!isStretched && !s_IsShaped) || mov::g_Manager == nullptr || ui::g_Manager == nullptr) {
        return;
    }
    // (the manager's own m_Target stays after the film, when another layout may have its place in memory)
    u64 target = 0;
    for (const std::unique_ptr<mov::Movie>& movie : mov::g_Manager->m_Movies) {
        target = movie->m_Param.m_Target != 0 ? movie->m_Param.m_Target : target;
    }
    if (target == 0) {
        return;
    }
    s_IsShaped = isStretched;
    // The film's layout is looked for before it is used: a script may have closed it.
    ui::hud::Model* film = nullptr;
    for (ui::hud::Item& item : ui::g_Manager->m_Items) {
        if (reinterpret_cast<u64>(&item) == target) {
            film = dynamic_cast<ui::hud::Model*>(&item);
        }
    }
    if (film == nullptr) {
        return;
    }
    for (ui::hud::Item& item : ui::g_Manager->m_Items) {
        ui::hud::Model* const model = dynamic_cast<ui::hud::Model*>(&item);
        if (model != nullptr && model != film && model->m_Layer.m_Scene == film->m_Layer.m_Scene) {
            KeepShape(model->m_Layer, x, y);
        }
    }
});

}  // namespace
