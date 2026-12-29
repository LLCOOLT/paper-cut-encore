// Mirror mode, Paper Cut's row "Mirror mode": the picture of the scene is turned round left to right once it is finished and before the flat layers
// (messages, menus, the battle's displays) are drawn over it. Whatever those layers place by a point of the world finds it
// on the other side (gfx::cam::Viewproj asks), and so does the left stick while Mario walks.
//
// A few models are drawn over the scene with the scene's own camera after this pass and the first flat layer ("fldPerspective2d",
// "btlPerspective2d"). While there are any, the picture is turned back for them and round again after them.
#include "mirror.h"

#include <string.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

#include "adventure_core/core.h"
#include "encore/adventure.h"
#include "framework/kit.h"
#include "gfx/command_buffer.h"
#include "gfx/frame_buffer.h"
#include "gfx/manager.h"
#include "gfx/element.h"
#include "gfx/scene_obj.h"
#include "gfx/screen_space_obj.h"
#include "gfx/texture.h"
#include "gfx/uniform_buffer.h"
#include "hid/manager.h"
#include "math/vector.h"
#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_Nvn.h"
#include "nn/gfx/gfx_Texture.h"
#include "port/free_camera.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace {

using namespace pce;

const char NAME[] = "PceMirror";
// That of the last pass over the scene, "PreHUD": among equals the one added later is drawn later.
const s32 PRIORITY = 0xd3;
const char NAME_BACK[] = "PceMirrorBack", NAME_AGAIN[] = "PceMirrorAgain";
const s32 PRIORITY_BACK = 0xdf, PRIORITY_AGAIN = 0xe1;  // around that of those models

bool s_IsMirrored = false;  // for this frame

/** Whether models are drawn over the scene with its own camera in this picture. */
bool HasModelsOver() {
    if (g_Wld == nullptr || g_Wld->m_GfxObj == nullptr) {
        return false;
    }
    for (const wld::GfxObj::Scene& scene : g_Wld->m_GfxObj->m_Scenes) {
        const auto* const over = static_cast<const gfx::SceneObj*>(scene.m_SubScene);
        if (over == nullptr || !over->m_IsShown || over->m_ElementManager == nullptr) {
            continue;
        }
        const gfx::element::Manager& all = *over->m_ElementManager;
        for (s32 i = 0; i < all.m_ElementCount; i++) {
            if ((all.m_Elements[i].m_CollectType & gfx::element::COLLECT_PERSPECTIVE_2D) != 0) {
                return true;
            }
        }
    }
    return false;
}

/** Turns the finished picture of the scene round by way of a texture of its own. */
class MirrorPass : public gfx::ScreenSpaceObj {
public:
    MirrorPass(gfx::Manager& manager, bool isForModelsOver) : ScreenSpaceObj(manager, InitArg(0)), m_IsForModelsOver(isForModelsOver) {
        const std::shared_ptr<gfx::FrameBuffer> frame = manager.m_SceneFrameBuffer;
        m_Copy.initialize(frame->m_Width, frame->m_Height, frame->m_Colors[0]->m_Info->GetImageFormat(), nullptr,
                          std::function<void(nn::gfx::SamplerInfo&)>());
    }
    ~MirrorPass() override { m_Copy.finalize(); }

    void calc() override {
        ScreenSpaceObj::calc();
        const std::shared_ptr<gfx::FrameBuffer> frame = m_Manager->m_SceneFrameBuffer;
        if (frame->m_Width != m_Copy.m_Width || frame->m_Height != m_Copy.m_Height) {
            m_Copy.resize(frame->m_Width, frame->m_Height);
        }
    }

    void draw(gfx::CommandBuffer& buffer) override {
        if (!s_IsMirrored || (m_IsForModelsOver && !HasModelsOver())) {
            return;
        }
        const std::shared_ptr<gfx::FrameBuffer> frame = m_Manager->m_SceneFrameBuffer;
        nn::gfx::Texture* scene = frame->m_Colors[0]->m_Texture.get();
        nn::gfx::Texture* copy = m_Copy.m_Texture->m_Texture.get();
        const int barrier = NVN_BARRIER_ORDER_FRAGMENTS_BIT | NVN_BARRIER_INVALIDATE_TEXTURE_BIT;
        nn::gfx::TextureCopyRegion whole;
        whole.SetDefault();
        whole.SetWidth(m_Copy.m_Width);
        whole.SetHeight(m_Copy.m_Height);
        // From the right edge towards the left.
        nn::gfx::TextureCopyRegion turned = whole;
        turned.SetOffsetU(m_Copy.m_Width);
        turned.SetWidth(-m_Copy.m_Width);
        nvnCommandBufferBarrier(buffer.currentNvn(), barrier);
        buffer.current().BlitImage(copy, turned, scene, whole, 0);
        nvnCommandBufferBarrier(buffer.currentNvn(), barrier);
        buffer.current().BlitImage(scene, whole, copy, whole, 0);
        nvnCommandBufferBarrier(buffer.currentNvn(), barrier);
    }

private:
    gfx::util::TextureSet m_Copy;
    bool m_IsForModelsOver;
};

void Update() {
    s_IsMirrored = portMirrorMode() != 0 && adventure::IsInGame();
    gfx::Manager* manager = gfx::g_Manager;
    if (!s_IsMirrored) {
        return;
    }
    if (manager->m_Renderer->findObj(NAME) == nullptr) {
        manager->m_Renderer->add(new MirrorPass(*manager, false), NAME, PRIORITY);
        manager->m_Renderer->add(new MirrorPass(*manager, true), NAME_BACK, PRIORITY_BACK);
        manager->m_Renderer->add(new MirrorPass(*manager, true), NAME_AGAIN, PRIORITY_AGAIN);
    }
    // Every room brings a "PreHUD" of its own, which would then be drawn after this pass and over what it did.
    std::vector<gfx::Renderer::Entry>& entries = manager->m_Renderer->m_Entries;
    const auto find = [&entries](const char* name) {
        return std::find_if(entries.begin(), entries.end(), [name](const gfx::Renderer::Entry& entry) { return strcmp(entry.m_Name, name) == 0; });
    };
    const auto own = find(NAME), last = find("PreHUD");
    if (own != entries.end() && last != entries.end() && own < last) {
        std::rotate(own, own + 1, last + 1);
    }
}
features::EachFrame s_Update(Update);

}  // namespace

bool pce::mirror::IsMirrored() { return s_IsMirrored; }

void pce::mirror::MakeReadable(math::Mtx43* place) {
    if (s_IsMirrored) {
        place->_m.val[0] = vnegq_f32(place->_m.val[0]);
    }
}

bool pce_MirrorScreenPos(math::Vec3* screen) {
    if (s_IsMirrored) {
        screen->set_x(-screen->get_x());
    }
    return true;
}

void pce_MirrorStick(u32* hold, f32 (&sticks)[4]) {
    if (!s_IsMirrored || !adventure::IsFieldFree()) {
        return;
    }
    sticks[0] = -sticks[0];
    const u32 left = *hold & hid::PAD_LS_LEFT;
    const u32 right = *hold & hid::PAD_LS_RIGHT;
    *hold &= ~(hid::PAD_LS_LEFT | hid::PAD_LS_RIGHT);
    *hold |= (left != 0 ? hid::PAD_LS_RIGHT : 0) | (right != 0 ? hid::PAD_LS_LEFT : 0);
}
