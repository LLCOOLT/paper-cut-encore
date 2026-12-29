// Split screen, and player 2's own window (split.h). The field's camera asks it each frame; features/stereo_3d draws the picture twice
// and moves the cameras with it.
#include "split.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "coop.h"
#include "encore/coop.h"
#include "encore/picture_events.h"
#include "encore/split_half.h"
#include "framework/kit.h"
#include "free_camera/free_camera.h"
#include "gfx/cam/viewproj.h"
#include "gfx/camera.h"
#include "gfx/command_buffer.h"
#include "gfx/frame_buffer.h"
#include "gfx/manager.h"
#include "gfx/screen_space_obj.h"
#include "gfx/texture.h"
#include "mirror/mirror.h"
#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_Nvn.h"
#include "nn/gfx/gfx_State.h"
#include "paper_cut/online_rows.h"
#include "port/p2_window.h"
#include "port/split_rule.h"
#include "port/stereo_eyes.h"
#include "port/view.h"
#include "wide_picture/wide_picture.h"
#include "wld/cam/road_camera.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

extern "C" int portStateSyncOn(void);

namespace sys {
extern u32 g_Counter;
}  // namespace sys

namespace pce {
namespace split {
namespace {

const paper_cut::Row s_Split("split_screen", 0);
const paper_cut::Row s_Window("p2_window", 0);

const f32 UNIT = 0.1f;          // one of Paper Cut's lengths in this world
const f32 RAISED = 1.0f;        // of the point whose floor tells the road camera where it is
const f32 HEAD = 4.4f;          // from a character's feet to its head
const f32 FIT_SHARE = 0.7f;     // of the picture's half that a group may fill, as the co-op's camera has it
const f32 WIDE_FROM = 1.4f;     // a picture of this shape is split side by side
const int STEPS = 2;            // of Paper Cut's sixtieths in a frame

PortSplitRule s_Rule;
PortSplitSpring s_Way[3];      // from Mario's view to the others'
bool s_HasWindowView = false;  // somebody walks whom the window follows
f32 s_Across[2][2];            // where whom each view follows is in it before it is moved into its half: across and up, -1 to 1
u32 s_Frame = 0;               // the last one in which the camera followed Mario
u32 s_NewestOff = 0;

bool IsOnline() { return portStateSyncOn() != 0; }
bool IsWindowWanted() { return s_Window != 0 && !IsOnline(); }
/** Player 2's own window goes before the split. */
bool IsSplitWanted() { return s_Split != 0 && s_Window == 0 && !IsOnline(); }

/** Not with two eyes, and not while somebody else has the camera. */
bool CanDraw() { return portStereoMode() == PORT_STEREO_OFF && !free_camera::IsMoved() && portPhotoOn() == 0; }

/** The camera follows Mario in the field: a script that holds it makes it one picture. */
bool IsFollowed() {
    return s_Frame != 0 && sys::g_Counter - s_Frame <= 2 && ::wld::fld::g_Manager != nullptr && !::wld::fld::g_Manager->isBattle();
}

// --- The others' own road camera ---
// It keeps to the room's ends as Mario's does, which a view that only stands as far from his as they do would not.

::wld::cam::RoadCamera s_Road;
u32 s_RoadFrame = 0;
f32 s_RoadWay[3];  // from what Mario's looks at to what theirs does

bool HasRoad() { return s_RoadFrame == sys::g_Counter; }

int GetWalkers(f32 (*places)[3]) {
    int count = 0;
    for (int player = 1; player < coop::PLAYER_COUNT; player++) {
        if (coop::IsWalking(player) && coop::GetPlace(player, places[count])) {
            count++;
        }
    }
    return count;
}

/** The second view goes after its players, or after what their road camera looks at. */
void FollowOthers(const PortSplitView& view) {
    f32 want[3] = {0.0f, 0.0f, 0.0f};
    for (int k = 0; k < 3; k++) {
        for (int i = 0; i < view.count; i++) {
            want[k] += (view.pts[i][k] - view.lead[k]) / static_cast<f32>(view.count);
        }
        if (HasRoad()) {
            want[k] = s_RoadWay[k];
        }
    }
    for (int i = 0; i < STEPS && view.count > 0; i++) {
        portSplitFollow(s_Way, want);
    }
}

/** Finds s_Across. */
void Aim(const PortSplitView& view) {
    f32 way[3], length = 0.0f;
    for (int k = 0; k < 3; k++) {
        way[k] = view.at[k] - view.eye[k];
        length += way[k] * way[k];
    }
    length = sqrtf(length);
    const f32 flat = hypotf(way[0], way[2]);
    if (length < UNIT || flat < 0.001f || view.count == 0) {
        return;
    }
    const f32 right[3] = {-way[2] / flat, 0.0f, way[0] / flat};
    const f32 up[3] = {-way[1] * way[0] / (flat * length), flat / length, -way[1] * way[2] / (flat * length)};
    for (int which = 0; which < 2; which++) {
        f32 across = 0.0f, high = 0.0f, depth = 0.0f;
        for (int k = 0; k < 3; k++) {
            f32 place = view.lead[k];
            if (which == 1) {
                place = -s_Way[k].x;
                for (int i = 0; i < view.count; i++) {
                    place += view.pts[i][k] / static_cast<f32>(view.count);
                }
            }
            const f32 from = place + (k == 1 ? HEAD * 0.5f : 0.0f) - view.eye[k];
            across += from * right[k];
            high += from * up[k];
            depth += from * way[k] / length;
        }
        if (depth > UNIT) {
            s_Across[which][0] = across / (depth * view.tanX);
            s_Across[which][1] = high / (depth * view.tanY);
        }
    }
}

void StepSplit(const PortSplitView& view) {
    for (int i = 0; i < STEPS; i++) {
        switch (portSplitRuleStep(&s_Rule, &view)) {
            case PORT_SPLIT_PARTS:
                std::fill(std::begin(s_Way), std::end(s_Way), PortSplitSpring());  // the second view starts as the picture
                fprintf(stderr, "[split] the screen splits: %s\n", s_Rule.vertical ? "side by side" : "top and bottom");
                break;
            case PORT_SPLIT_MEETS: fprintf(stderr, "[split] together again: the views come back to one\n"); break;
            case PORT_SPLIT_JOINED: fprintf(stderr, "[split] the views merge\n"); break;
            default: break;
        }
    }
    if (GetAmount() > 0.0f) {
        FollowOthers(view);
    }
    Aim(view);
}

void StepWindow(const PortSplitView& view) {
    s_HasWindowView = view.count > 0;
    FollowOthers(view);
}

// --- The line between the views ---

const char LINE_NAME[] = "PceSplitLine";
const s32 LINE_PRIORITY = 0xd3;  // of the last pass over the scene, "PreHUD": the display is drawn over the line
const f32 LINE_SHARE = 4.0f / 480.0f;  // of the picture's height

/** A dark strip across the finished scene, as broad as the picture is split. */
class LinePass : public ::gfx::ScreenSpaceObj {
public:
    explicit LinePass(::gfx::Manager& manager) : ScreenSpaceObj(manager, InitArg(0)) {}

    void draw(::gfx::CommandBuffer& buffer) override {
        if (GetKind() != KIND_HALVES) {
            return;
        }
        const std::shared_ptr<::gfx::FrameBuffer> frame = m_Manager->m_SceneFrameBuffer;
        const s32 width = frame->m_Width, height = frame->m_Height;
        const s32 half = std::max(1, static_cast<s32>(static_cast<f32>(height) * LINE_SHARE * 0.5f * GetAmount() + 0.5f));
        frame->setRenderTargets(buffer);
        nn::gfx::ViewportScissorState& state = m_States[m_Index ^= 1];
        nn::gfx::ViewportScissorState::Data* data = state.ToData();
        data->viewport[0] = data->viewport[1] = 0.0f;
        data->viewport[2] = static_cast<f32>(width);
        data->viewport[3] = static_cast<f32>(height);
        data->depthRange[0] = 0.0;
        data->depthRange[1] = 1.0;
        data->scissor[0] = IsSideBySide() ? width / 2 - half : 0;
        data->scissor[1] = IsSideBySide() ? 0 : height / 2 - half;
        data->scissor[2] = IsSideBySide() ? half * 2 : width;
        data->scissor[3] = IsSideBySide() ? height : half * 2;
        buffer.current().SetViewportScissorState(&state);
        // (the target that is bound, within the rectangle; clearing a view would be all of it)
        static const f32 DARK[4] = {0.063f, 0.063f, 0.094f, 1.0f};
        nvnCommandBufferClearColor(buffer.currentNvn(), 0, DARK, 0xf);
        m_Manager->setScreenViewport(buffer);
    }

private:
    nn::gfx::ViewportScissorState m_States[2];
    int m_Index = 0;
};

/** Every room brings a "PreHUD" of its own, which has to be drawn before the line. */
void PutLine() {
    if (GetKind() != KIND_HALVES || ::gfx::g_Manager == nullptr) {
        return;
    }
    ::gfx::Renderer* const renderer = ::gfx::g_Manager->m_Renderer;
    if (renderer->findObj(LINE_NAME) == nullptr) {
        renderer->add(new LinePass(*::gfx::g_Manager), LINE_NAME, LINE_PRIORITY);
    }
    std::vector<::gfx::Renderer::Entry>& entries = renderer->m_Entries;
    const auto find = [&entries](const char* name) {
        return std::find_if(entries.begin(), entries.end(), [name](const ::gfx::Renderer::Entry& entry) { return strcmp(entry.m_Name, name) == 0; });
    };
    const auto own = find(LINE_NAME), last = find("PreHUD");
    if (own != entries.end() && last != entries.end() && own < last) {
        std::rotate(own, own + 1, last + 1);
    }
}

features::EachFrame s_EachFrame([] {
    if (!IsFollowed() || !IsSplitWanted()) {
        // A battle, another room, a script's camera or the row turned off: one picture at once.
        if (s_Rule.s.x > 0.0f || s_Rule.want != 0) {
            fprintf(stderr, "[split] one picture\n");
            portSplitRuleOff(&s_Rule);
        }
    }
    if (!IsFollowed() || !IsWindowWanted()) {
        s_HasWindowView = false;
        if (!IsSplitWanted()) {
            std::fill(std::begin(s_Way), std::end(s_Way), PortSplitSpring());
        }
    }
    PutLine();
});

::gfx::Camera* GetFieldCamera() {
    return g_Wld != nullptr && g_Wld->m_GfxObj != nullptr ? g_Wld->m_GfxObj->getCamera3d() : nullptr;
}

/** The picture's shift on the screen for `view`, before mirror mode turns it round. */
f32 GetPictureShift(int view) {
    // Whom the view follows gets into the middle of its half. Where a room's end holds the camera they are beside the middle of the
    // whole picture; the half then shows them as near to its own as it can without showing more than the whole picture had.
    const f32 middle = std::clamp(s_Across[view][IsSideBySide() ? 0 : 1], -0.5f, 0.5f);
    return GetAmount() * (0.5f * GetSide(view) - middle);
}

}  // namespace

bool LetsRoam() { return IsSplitWanted() || IsWindowWanted(); }

f32 Follow(const f32* at, const f32* eye, f32 tanX, f32 tanY) {
    if (!LetsRoam() || coop::GetMario() == nullptr) {
        return 1.0f;
    }
    s_Frame = sys::g_Counter;
    tanX *= wide_picture::GetWidth();
    tanY *= wide_picture::GetHeight();
    const math::Vec3 mario = coop::GetMario()->m_Position;
    const f32 lead[3] = {mario.get_x(), mario.get_y(), mario.get_z()};
    f32 places[coop::PLAYER_COUNT][3];
    PortSplitView view = {};
    view.lead = lead;
    view.pts = places;
    view.count = GetWalkers(places);
    std::copy(eye, eye + 3, view.eye);
    std::copy(at, at + 3, view.at);
    view.pulledBack = 1.0f;
    view.tanX = tanX;
    view.tanY = tanY;
    view.share = FIT_SHARE;
    view.head = HEAD;
    view.unit = UNIT;
    view.wide = tanX > tanY * WIDE_FROM;
    view.follows = view.count > 0 && coop::IsFieldFree();
    if (IsWindowWanted()) {
        StepWindow(view);
        return s_HasWindowView ? 0.0f : 1.0f;
    }
    StepSplit(view);
    return 1.0f - GetAmount();
}

Kind GetKind() {
    if (!IsFollowed() || !CanDraw()) {
        return KIND_NONE;
    }
    if (IsWindowWanted()) {
        return s_HasWindowView ? KIND_WINDOW : KIND_NONE;
    }
    return IsSplitWanted() && s_Rule.s.x > 0.0f ? KIND_HALVES : KIND_NONE;
}

f32 GetAmount() { return std::clamp(s_Rule.s.x, 0.0f, 1.0f); }
bool IsSideBySide() { return s_Rule.vertical != 0; }
f32 GetSide(int view) { return static_cast<f32>(view == 0 ? -s_Rule.sideB : s_Rule.sideB); }

math::Vec3 GetOffset(int view) {
    if (view == 0) {
        return math::Vec3(0.0f, 0.0f, 0.0f);
    }
    const f32 amount = IsWindowWanted() ? 1.0f : GetAmount();
    return math::Vec3(s_Way[0].x * amount, s_Way[1].x * amount, s_Way[2].x * amount);
}

void MoveCamera(const ::gfx::Camera& camera, const math::Mtx43& game, int view, math::Mtx43* viewMtx, math::Mtx44* projection) {
    // Only those that stand where the field's camera does; a backdrop with a camera of its own is the same in both parts.
    for (int row = 0; row < 4; row++) {
        for (int i = 0; i < 3; i++) {
            if (fabsf(camera.m_ViewMtx._m.val[row][i] - game._m.val[row][i]) > 0.001f) {
                return;
            }
        }
    }
    const math::Vec3 way = GetOffset(view);
    const float32x4x4_t& m = game._m;
    float32x4_t place = m.val[3];
    for (int i = 0; i < 3; i++) {
        place[i] -= way.get_x() * m.val[0][i] + way.get_y() * m.val[1][i] + way.get_z() * m.val[2][i];
    }
    viewMtx->_m.val[3] = place;
    if (GetKind() != KIND_HALVES) {
        return;
    }
    // The picture into the middle of its half. The view looks along -z, so the skew has to go by -z too.
    const f32 shift = GetPictureShift(view) * (IsSideBySide() && mirror::IsMirrored() ? -1.0f : 1.0f);
    math::Vec4 skew = projection->get_axis_z();
    if (IsSideBySide()) {
        skew.set_x(skew.get_x() - shift);
    } else {
        skew.set_y(skew.get_y() - shift);
    }
    projection->set_axis_z(skew);
}

bool GetScreenPos(int view, const math::Vec3& world, math::Vec3* screen) {
    ::gfx::Camera* const camera = GetFieldCamera();
    if (camera == nullptr || !camera->calcScreenPos(screen, world - GetOffset(view))) {
        return false;
    }
    // (in the screen's units, of which a picture of another shape has more than from -1 to 1)
    const f32 edge = IsSideBySide() ? wide_picture::GetWidth() : wide_picture::GetHeight();
    const f32 shift = GetPictureShift(view) * edge;
    f32 across;
    if (IsSideBySide()) {
        across = screen->get_x() + shift;
        screen->set_x(across);
    } else {
        across = screen->get_y() + shift;
        screen->set_y(across);
    }
    const f32 side = across * GetSide(view);
    return GetAmount() < 0.5f || (side > -0.02f && side < edge);
}

}  // namespace split
}  // namespace pce

using namespace pce;

void pce_CoopRoad(const wld::cam::RoadCamera& road, const wld::cam::RoadView& mario, f32 aspect, f32 near, f32 step) {
    using namespace pce::split;
    if (!LetsRoam() || s_RoadFrame == sys::g_Counter) {
        return;
    }
    f32 places[coop::PLAYER_COUNT][3];
    const int count = GetWalkers(places);
    if (count == 0) {
        return;
    }
    math::Vec3 middle(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < count; i++) {
        middle = middle + math::Vec3(places[i][0], places[i][1], places[i][2]) * (1.0f / static_cast<f32>(count));
    }
    if (s_Road.m_Data != road.m_Data || sys::g_Counter - s_RoadFrame > 2) {
        s_Road.copyState(road);
        s_Road.m_Snap = true;
    }
    s_RoadFrame = sys::g_Counter;
    const math::Vec3 probe = middle + math::Vec3(0.0f, RAISED, 0.0f);
    wld::cam::RoadView others;
    s_Road.calc(&middle, &probe, aspect, near, 0.0f, step, &others, true);
    for (int k = 0; k < 3; k++) {
        s_RoadWay[k] = others.m_At[k] - mario.m_At[k];
    }
}

void pce_NarrowToHalf(s32* left, s32* width) {
    // (the mirror turns the scene round after it is drawn, but not the display)
    if (!pce_IsViewSkewed() || !split::IsSideBySide() || split::GetAmount() < 1.0f || mirror::IsMirrored()) {
        return;
    }
    const s32 half = *width / 2, margin = *width / 16;
    *left += pce_IsSecondEye() ? *width - half - margin : 0;
    *width = half + margin;
}

void pce_WidenView(gfx::Camera* camera) {
    if (split::GetKind() == split::KIND_NONE || camera != split::GetFieldCamera()) {
        return;
    }
    const math::Vec3 way = split::GetOffset(1);
    camera->m_RenderView.Widen(way);
}

void pce_SplitScreenPos(gfx::Camera* camera, const math::Vec3& world, math::Vec3* screen) {
    if (split::GetKind() != split::KIND_HALVES || camera != split::GetFieldCamera()) {
        return;
    }
    // Mario's part, unless the place is only in the other one.
    math::Vec3 place;
    if (split::GetScreenPos(0, world, &place) || (split::GetAmount() > 0.5f && split::GetScreenPos(1, world, &place))) {
        *screen = place;
    } else {
        split::GetScreenPos(0, world, &place);
        *screen = place;
    }
}
