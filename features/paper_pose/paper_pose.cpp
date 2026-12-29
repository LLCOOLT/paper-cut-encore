#include "paper_pose/paper_pose.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <mutex>
#include <string_view>
#include <unordered_map>

#include "encore/features.h"
#include "gfx/camera.h"
#include "gfx/models/default_obj.h"
#include "gfx/scene_obj.h"
#include "peach_hair/peach_hair.h"
#include "paper_cut/comfort_setting.h"
#include "sys/system.h"

namespace pce {
namespace pose {

namespace {

typedef nn::util::MatrixRowMajor4x3fType Mtx;  // val[0..2]: where the axes go, val[3]: the place
typedef float32x4_t Vec;

/** Heads get nearly twice as big. */
const f32 HEAD_SCALE = 1.8f;
/** What is left of the width of thin paper. */
const f32 THIN_SCALE = 0.12f;
/** The game's frames, 30 in a second, in a turn of the spinning paper: two seconds. */
const u32 SPIN_FRAMES = 60;

f32 Dot(Vec a, Vec b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec Scale(Vec a, f32 f) { return vmulq_n_f32(a, f); }
Vec Unit(Vec a) {
    const f32 length = sqrtf(Dot(a, a));
    return length > 1e-6f ? Scale(a, 1.0f / length) : vdupq_n_f32(0.0f);
}
f32 Clamp(f32 v, f32 low, f32 high) { return v < low ? low : v > high ? high : v; }

/** The bends of a paper character, each on a spring. */
struct Bend {
    f32 leanX = 0.0f, leanZ = 0.0f, leanSpeedX = 0.0f, leanSpeedZ = 0.0f;  // sideways per unit of height
    f32 squash = 0.0f, squashSpeed = 0.0f;
    f32 flutter = 0.0f, flutterSpeed = 0.0f;
    f32 fall = 0.0f;
};

/** What is kept of a model from frame to frame. */
struct State {
    u32 frame = 0;  // when it was last seen
    const void* skeleton = nullptr;
    int shapeCount = 0;
    // The head: its topmost bones, and all bones on them.
    std::vector<int> headTops;
    std::vector<bool> inHead;
    std::vector<int> faceShapes;  // the shapes whose lower end is the neck
    std::vector<int> eyeShapes;
    bool hasNeck = false;
    f32 neck[3] = {};  // in the space of the first head bone
    // The movement.
    f32 place[3] = {};
    f32 yaw = 0.0f;
    Bend bend;
    bool hasEyes = false;
    Eyes eyes;
};

std::mutex s_Mutex;  // models are placed by several threads at once
std::unordered_map<const void*, State> s_States;
Request s_Request;

bool Contains(std::string_view name, const char* part) { return name.find(part) != std::string_view::npos; }

bool IsHeadName(std::string_view name) {
    return (Contains(name, "Head") || Contains(name, "Face")) && !Contains(name, "Parts") && !Contains(name, "Shadow") &&
           !Contains(name, "Bubble") && !Contains(name, "band");
}

/** "EyeL", "B_EyeR_A", "Eye_1", not "Eyebrow". */
bool IsEyeName(std::string_view name) {
    if (name.substr(0, 2) == "B_") {
        name.remove_prefix(2);
    }
    if (name.substr(0, 3) != "Eye") {
        return false;
    }
    return name.size() == 3 || strchr("LR_0123456789", name[3]) != nullptr;
}

void FindParts(State& state, const nn::g3d::ModelObj& model) {
    const nn::g3d::ResSkeleton& skeleton = *model.GetSkeleton()->GetResource();
    const int count = skeleton.GetBoneCount();
    state.headTops.clear();
    state.faceShapes.clear();
    state.eyeShapes.clear();
    state.inHead.assign(count, false);
    state.hasNeck = false;
    for (int i = 0; i < count; i++) {
        const nn::g3d::ResBone& bone = *skeleton.GetBone(i);
        const int parent = bone.GetParentIndex();
        if (parent < i && state.inHead[parent]) {
            state.inHead[i] = true;
        } else if (IsHeadName(bone.GetName())) {
            state.inHead[i] = true;
            state.headTops.push_back(i);
        }
    }
    for (int i = 0; i < model.GetShapeCount(); i++) {
        const nn::g3d::ShapeObj& shape = *model.GetShape(i);
        const int bone = shape.GetResource()->GetBoneIndex();
        if (!shape.IsRigidBody() || bone >= count) {
            continue;
        }
        const char* name = skeleton.GetBone(bone)->GetName();
        if (state.inHead[bone] && IsHeadName(name)) {
            state.faceShapes.push_back(i);
        } else if (IsEyeName(name)) {
            state.eyeShapes.push_back(i);
        }
    }
}

/** The shape's box in the world: its middle and half its size. False: the game has not worked it out. */
bool GetBox(const nn::g3d::ShapeObj& shape, Vec* center, Vec* half) {
    const nn::g3d::Aabb* boxes = shape.GetSubMeshBoundingArray();
    if (boxes == nullptr || shape.GetSubMeshCount() == 0) {
        return false;
    }
    Vec low = boxes[0].min._v, high = boxes[0].max._v;
    for (int i = 1; i < shape.GetSubMeshCount(); i++) {
        low = vminq_f32(low, boxes[i].min._v);
        high = vmaxq_f32(high, boxes[i].max._v);
    }
    *center = Scale(vaddq_f32(low, high), 0.5f);
    *half = Scale(vsubq_f32(high, low), 0.5f);
    return half[0][0] + half[0][1] > 1e-4f && half[0][0] + half[0][1] < 1e5f;
}

/** How far a box reaches along a direction. */
f32 GetReach(Vec half, Vec axis) { return fabsf(axis[0]) * half[0] + fabsf(axis[1]) * half[1] + fabsf(axis[2]) * half[2]; }

/** Finds the neck: the middle of the lower end of the face, a little way in. */
void FindNeck(State& state, const nn::g3d::ModelObj& model, const Mtx& head) {
    const Vec up = Unit(head._m.val[1]);
    f32 bottom = 1e9f, top = -1e9f;
    Vec middle = vdupq_n_f32(0.0f);
    int found = 0;
    for (int i : state.faceShapes) {
        Vec center, half;
        if (GetBox(*model.GetShape(i), &center, &half)) {
            const f32 at = Dot(center, up), reach = GetReach(half, up);
            bottom = std::min(bottom, at - reach);
            top = std::max(top, at + reach);
            middle = vaddq_f32(middle, center);
            found++;
        }
    }
    if (found == 0) {
        return;
    }
    middle = Scale(middle, 1.0f / found);
    const Vec neck = vaddq_f32(middle, Scale(up, bottom + (top - bottom) * 0.08f - Dot(middle, up)));
    const Vec away = vsubq_f32(neck, head._m.val[3]);
    for (int k = 0; k < 3; k++) {
        const Vec axis = head._m.val[k];
        const f32 square = Dot(axis, axis);
        state.neck[k] = square > 1e-9f ? Dot(away, axis) / square : 0.0f;
    }
    state.hasNeck = true;
}

/**
 * Makes the head bigger from the neck up. The depth of its sheets stays, so that they lie before and behind the body as
 * they did.
 */
void GrowHead(State& state, const nn::g3d::ModelObj& model, Mtx* worlds) {
    if (state.headTops.empty()) {
        return;
    }
    const Mtx& head = worlds[state.headTops[0]];
    if (!state.hasNeck) {
        FindNeck(state, model, head);
        if (!state.hasNeck) {
            return;
        }
    }
    Vec neck = head._m.val[3];
    for (int k = 0; k < 3; k++) {
        neck = vfmaq_n_f32(neck, head._m.val[k], state.neck[k]);
    }
    const Vec front = Unit(head._m.val[2]);
    const f32 more = HEAD_SCALE - 1.0f;
    for (size_t i = 0; i < state.inHead.size(); i++) {
        if (!state.inHead[i]) {
            continue;
        }
        for (int k = 0; k < 4; k++) {
            Vec& row = worlds[i]._m.val[k];
            const Vec away = k == 3 ? vsubq_f32(row, neck) : row;
            row = vaddq_f32(row, Scale(vsubq_f32(away, Scale(front, Dot(away, front))), more));
        }
    }
}

/** Turns all bones about the upright line through `feet`. */
void Turn(Mtx* worlds, int count, Vec feet, f32 angle) {
    const f32 c = cosf(angle), s = sinf(angle);
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < 4; k++) {
            Vec& row = worlds[i]._m.val[k];
            const f32 baseX = k == 3 ? feet[0] : 0.0f, baseZ = k == 3 ? feet[2] : 0.0f;
            const f32 x = row[0] - baseX, z = row[2] - baseZ;
            row[0] = baseX + c * x + s * z;
            row[2] = baseZ - s * x + c * z;
        }
    }
}

/** Narrows all bones towards the upright line through `feet`, along `side`, the paper's own width. */
void Narrow(Mtx* worlds, int count, Vec feet, Vec side) {
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < 4; k++) {
            Vec& row = worlds[i]._m.val[k];
            const Vec away = k == 3 ? vsubq_f32(row, feet) : row;
            row = vsubq_f32(row, Scale(side, Dot(away, side) * (1.0f - THIN_SCALE)));
        }
    }
}

/** One step of the springs, of a 60th of a second, in which the character moved and turned by so much. */
void Step(Bend& bend, f32 x, f32 y, f32 z, f32 turn, f32 strength) {
    // Leaning: the top stays behind the feet, and sways on when they stop.
    f32 toX = -x * 0.035f * strength, toZ = -z * 0.035f * strength;
    const f32 length = sqrtf(toX * toX + toZ * toZ), most = 0.3f * strength;
    if (length > most) {
        toX *= most / length;
        toZ *= most / length;
    }
    bend.leanSpeedX += (toX - bend.leanX) * 0.22f - bend.leanSpeedX * 0.3f;
    bend.leanSpeedZ += (toZ - bend.leanZ) * 0.22f - bend.leanSpeedZ * 0.3f;
    bend.leanX += bend.leanSpeedX;
    bend.leanZ += bend.leanSpeedZ;
    // A fast fall that ends squashes.
    if (bend.fall < -3.0f && y > -0.5f) {
        bend.squashSpeed += std::min((-bend.fall - 3.0f) * 0.03f, 0.2f) * strength;
    }
    bend.squashSpeed += -bend.squash * 0.3f - bend.squashSpeed * 0.28f;
    bend.squash = Clamp(bend.squash + bend.squashSpeed, -0.25f, 0.3f);
    // A quick turn makes the sheet flutter to and from the camera.
    bend.flutterSpeed += Clamp(turn, -60.0f, 60.0f) * 0.0025f * strength;
    bend.flutterSpeed += -bend.flutter * 0.25f - bend.flutterSpeed * 0.25f;
    bend.flutter = Clamp(bend.flutter + bend.flutterSpeed, -0.3f, 0.3f);
    bend.fall = y;
}

/** Bends the character by how it moved and turned since the frame before. */
void Move(State& state, Vec feet, f32 yaw, f32 strength, bool isNew) {
    // The springs were made for 60 steps in a second and for the GameCube version's rooms; the game has 30 frames, and its
    // rooms are a tenth of the size.
    const f32 unit = 10.0f * 0.5f;
    f32 x = (feet[0] - state.place[0]) * unit, y = (feet[1] - state.place[1]) * unit, z = (feet[2] - state.place[2]) * unit;
    f32 turn = yaw - state.yaw;
    turn = (turn - 360.0f * floorf(turn / 360.0f + 0.5f)) * 0.5f;
    if (isNew || x * x + y * y + z * z > 40.0f * 40.0f) {
        // Not seen before, or put somewhere else: nothing to bend from.
        state.bend = Bend();
        x = y = z = turn = 0.0f;
    }
    Step(state.bend, x, y, z, turn, strength);
    Step(state.bend, x, y, z, turn, strength);
    state.yaw = yaw;
}

void Apply(const Bend& bend, Mtx* worlds, int count, Vec feet, const ::gfx::Camera* camera) {
    // The camera's look along the ground.
    f32 lookX = 0.0f, lookZ = -1.0f;
    if (camera != nullptr) {
        const Mtx& view = camera->m_ViewMtx;
        const f32 x = -view._m.val[0][2], z = -view._m.val[2][2], length = sqrtf(x * x + z * z);
        if (length > 1e-3f) {
            lookX = x / length;
            lookZ = z / length;
        }
    }
    const f32 slantX = bend.leanX + bend.flutter * lookX, slantZ = bend.leanZ + bend.flutter * lookZ;
    const f32 wide = bend.squash * 0.5f;
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < 4; k++) {
            Vec& row = worlds[i]._m.val[k];
            const Vec away = k == 3 ? vsubq_f32(row, feet) : row;
            const Vec by = {away[0] * wide + away[1] * slantX, -away[1] * bend.squash, away[2] * wide + away[1] * slantZ, 0.0f};
            row = vaddq_f32(row, by);
        }
    }
}

/** Finds the box around the eyes that are shown, and moves it as their bones were moved. */
void FindEyes(State& state, const gfx::models::DefaultObj& owner, const Mtx* before, const Mtx* after) {
    const nn::g3d::ModelObj& model = owner.m_G3dModel;
    state.hasEyes = false;
    Vec low = vdupq_n_f32(1e9f), high = vdupq_n_f32(-1e9f);  // in the axes of the first eye's bone
    int bone = -1;
    Vec axes[3];
    for (int i : state.eyeShapes) {
        const nn::g3d::ShapeObj& shape = *model.GetShape(i);
        const int at = shape.GetResource()->GetBoneIndex();
        Vec center, half;
        // (a character of another game may stand in his place: then none of his own shapes show)
        const bool isShown = static_cast<size_t>(i) < owner.m_Shapes.size() && owner.m_Shapes[i]->m_Visible;
        if (!isShown || !model.IsBoneVisible(at) || !GetBox(shape, &center, &half)) {
            continue;
        }
        if (bone < 0) {
            bone = at;
            for (int k = 0; k < 3; k++) {
                axes[k] = Unit(before[bone]._m.val[k]);
            }
        }
        const Vec away = vsubq_f32(center, before[bone]._m.val[3]);
        for (int k = 0; k < 3; k++) {
            const f32 middle = Dot(away, axes[k]), reach = GetReach(half, axes[k]);
            low[k] = std::min(low[k], middle - reach);
            high[k] = std::max(high[k], middle + reach);
        }
    }
    if (bone < 0) {
        return;
    }
    const Vec middle = Scale(vaddq_f32(low, high), 0.5f), half = Scale(vsubq_f32(high, low), 0.5f);
    Vec moved[3];
    for (int k = 0; k < 3; k++) {
        const Vec from = before[bone]._m.val[k];
        const f32 length = sqrtf(Dot(from, from));
        if (length < 1e-6f) {
            return;  // the eyes are made vanish by their size
        }
        moved[k] = Scale(after[bone]._m.val[k], 1.0f / length);
    }
    Eyes& eyes = state.eyes;
    Vec center = after[bone]._m.val[3];
    for (int k = 0; k < 3; k++) {
        center = vfmaq_n_f32(center, moved[k], middle[k]);
    }
    eyes.center = math::Vec3(center);
    eyes.right = math::Vec3(Scale(moved[0], half[0]));
    eyes.up = math::Vec3(Scale(moved[1], half[1]));
    eyes.front = math::Vec3(Unit(moved[2]));
    state.hasEyes = true;
}

/** Forgets the models that are gone. */
void CleanUp(u32 frame) {
    static u32 s_Last = 0;
    if (frame - s_Last < 600) {
        return;
    }
    s_Last = frame;
    for (auto it = s_States.begin(); it != s_States.end();) {
        it = frame - it->second.frame > 600 ? s_States.erase(it) : std::next(it);
    }
}

}  // namespace

static const pce::paper_cut::Setting s_Physics("paper_physics");

void SetRequest(const Request& request) { s_Request = request; }

Changer::Changer(::gfx::models::DefaultObj& model) {
    peach_hair::Dress(model);
    const Request request = s_Request;
    const bool heads = pce_GetOption("fun.big_heads") != 0 || request.heads,
               spins = pce_GetOption("fun.spinning_paper") != 0 || request.spins;
    const bool needsEyes = pce_GetOption("fun.cool_mode") != 0;
    const s32 physics = s_Physics.Get();
    if ((!heads && !spins && !request.thin && !needsEyes && physics == 0) || !model.isPeraChara() || model.m_Scene == nullptr) {
        return;
    }
    // The characters of the field and of battles, not the small pictures in windows and menus.
    if (strcmp(model.m_Scene->m_Name, "fldScene3d") != 0 && strcmp(model.m_Scene->m_Name, "btlScene3d") != 0) {
        return;
    }
    const nn::g3d::ModelObj& object = model.m_G3dModel;
    const nn::g3d::SkeletonObj& skeleton = *object.GetSkeleton();
    Mtx* worlds = const_cast<Mtx*>(skeleton.GetWorldMtxArray());
    const int count = skeleton.GetBoneCount();
    if (worlds == nullptr || count == 0) {
        return;
    }
    const u32 frame = sys::g_Counter;
    State* found;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        CleanUp(frame);
        found = &s_States[&model];  // stays where it is; only this call uses it until the next frame
    }
    State& state = *found;
    const bool isNew = state.skeleton != skeleton.GetResource() || state.inHead.size() != static_cast<size_t>(count) ||
                       state.shapeCount != object.GetShapeCount() || frame - state.frame > 4;
    if (isNew) {
        FindParts(state, object);
        state.skeleton = skeleton.GetResource();
        state.shapeCount = object.GetShapeCount();
    }
    m_Saved.resize(size_t(count) * sizeof(Mtx) / sizeof(float));
    memcpy(m_Saved.data(), worlds, size_t(count) * sizeof(Mtx));
    m_Model = &model;

    const Vec feet = worlds[0]._m.val[3];
    if (physics != 0 && (isNew || state.frame != frame)) {
        const Vec side = worlds[count > 1 ? 1 : 0]._m.val[0];
        Move(state, feet, atan2f(-side[2], side[0]) * 57.29578f, physics == 1 ? 1.0f : 2.0f, isNew);
    }
    for (int k = 0; k < 3; k++) {
        state.place[k] = feet[k];
    }
    state.frame = frame;
    if (heads) {
        GrowHead(state, object, worlds);
    }
    if (physics != 0) {
        Apply(state.bend, worlds, count, feet, model.m_Scene->m_Camera);
    }
    if (request.thin) {
        Narrow(worlds, count, feet, Unit(worlds[count > 1 ? 1 : 0]._m.val[0]));
    }
    if (spins) {
        Turn(worlds, count, feet, static_cast<f32>(frame % SPIN_FRAMES) * (6.2831853f / SPIN_FRAMES));
    }
    state.hasEyes = false;
    // The field's characters are still moved while a battle shows instead of them.
    if (needsEyes && !model.isHidden() && !model.m_Scene->isHidden()) {
        FindEyes(state, model, reinterpret_cast<const Mtx*>(m_Saved.data()), worlds);
    }
}

Changer::~Changer() {
    if (m_Model != nullptr) {
        memcpy(const_cast<Mtx*>(m_Model->m_G3dModel.GetSkeleton()->GetWorldMtxArray()), m_Saved.data(),
               m_Saved.size() * sizeof(float));
    }
}

std::vector<Eyes> GetEyes() {
    std::vector<Eyes> result;
    std::lock_guard<std::mutex> lock(s_Mutex);
    for (const auto& entry : s_States) {
        if (entry.second.hasEyes && sys::g_Counter - entry.second.frame <= 1) {
            result.push_back(entry.second.eyes);
        }
    }
    return result;
}

}  // namespace pose
}  // namespace pce
