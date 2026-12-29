#include "clips.h"
#include "figure.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "../../sdk/src/g3d/anim_curve.h"
#include "encore/play_as_anims.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "nn/g3d/g3d_ResFile.h"
#include "../paper_cut/linked_paper.h"
#include "parasol_picture.h"
#include "recipes.h"
#include "rigs.h"
#include "wld/base/model.h"

namespace pce {
namespace play_as_anims {
namespace {

using namespace nn::g3d::layout;
using nn::g3d::ResFile;

/** A change of places in the plane of the paper: x' = a x + c y + tx, y' = b x + d y + ty. */
struct Plane {
    f32 a = 1.0f, b = 0.0f, c = 0.0f, d = 1.0f, tx = 0.0f, ty = 0.0f;
};
Plane operator*(const Plane& l, const Plane& r) {
    return {l.a * r.a + l.c * r.b, l.b * r.a + l.d * r.b, l.a * r.c + l.c * r.d, l.b * r.c + l.d * r.d,
            l.a * r.tx + l.c * r.ty + l.tx, l.b * r.tx + l.d * r.ty + l.ty};
}
Plane Move(f32 x, f32 y) { return {1.0f, 0.0f, 0.0f, 1.0f, x, y}; }
Plane TurnAndScale(f32 radians, f32 sx, f32 sy) {
    const f32 s = sinf(radians), c = cosf(radians);
    return {c * sx, s * sx, -s * sy, c * sy, 0.0f, 0.0f};
}
Plane Invert(const Plane& m) {
    const f32 det = m.a * m.d - m.b * m.c;
    const f32 f = fabsf(det) > 1.0e-6f ? 1.0f / det : 0.0f;
    Plane r = {m.d * f, -m.b * f, -m.c * f, m.a * f, 0.0f, 0.0f};
    r.tx = -(r.a * m.tx + r.c * m.ty);
    r.ty = -(r.b * m.tx + r.d * m.ty);
    return r;
}

/** Where a bone is from its parent. */
struct Place {
    f32 scale[3];
    f32 rotate[3];
    f32 translate[3];
    Plane getPlane() const {
        Plane m = TurnAndScale(rotate[2], scale[0], scale[1]);
        m.tx = translate[0];
        m.ty = translate[1];
        return m;
    }
};

/** A model as it stands: the bones, which of them are seen, and the texture of each material. */
struct Stand {
    struct Bone {
        const nn::util::BinString* name;
        s32 parent;
        Place place;
        Plane world;
        bool isShown;
    };
    struct Look {
        const nn::util::BinString* material;
        const nn::util::BinString* sampler;
        std::string texture;
    };
    std::vector<Bone> bones;
    std::vector<Look> looks;
    s32 find(const char* name) const {
        for (size_t i = 0; i < bones.size(); i++) {
            if (strcmp(bones[i].name->chars, name) == 0) {
                return static_cast<s32>(i);
            }
        }
        return -1;
    }
};

const FileRes& GetFile(const ResFile* file) { return *reinterpret_cast<const FileRes*>(file); }
template <class T>
const T* FindAnim(const FileRes& file, int kind, const char* name) {
    const T* anims = static_cast<const T*>(file.anims[kind * 2]);
    for (int i = 0; i < file.animCounts[kind]; i++) {
        if (strcmp(anims[i].name->chars, name) == 0) {
            return &anims[i];
        }
    }
    return nullptr;
}

/** Where an animated bone, which has all three parts of its base, is at `frame`. */
Place ReadPlace(const BoneAnimRes& bone, f32 frame) {
    // The values where BoneResult has them in anim_model.cpp: size, place and turn.
    f32 values[12] = {0.0f, bone.base[0], bone.base[1], bone.base[2], bone.base[7], bone.base[8], bone.base[9], 0.0f,
                      bone.base[3], bone.base[4], bone.base[5], 0.0f};
    for (int i = 0; i < bone.curveCount; i++) {
        if (bone.curves[i].targetOffset < sizeof(values)) {
            values[bone.curves[i].targetOffset / 4] = EvaluateFloat(bone.curves[i], frame, nullptr);
        }
    }
    Place place;
    for (int i = 0; i < 3; i++) {
        place.scale[i] = values[1 + i];
        place.translate[i] = values[4 + i];
        place.rotate[i] = values[8 + i];
    }
    return place;
}

bool ReadStand(ResFile* file, const nn::g3d::ResModel* model, const char* name, Stand* out) {
    const FileRes& res = GetFile(file);
    const SkeletonRes& skeleton = As<const SkeletonRes>(*model->GetSkeleton());
    const SkeletalAnimRes* pose = FindAnim<SkeletalAnimRes>(res, 0, name);
    if (pose == nullptr) {
        return false;
    }
    const bool isQuaternion = (skeleton.flag & BoneFlag_RotateModeMask) == 0;
    for (int i = 0; i < skeleton.boneCount; i++) {
        const BoneRes& bone = skeleton.bones[i];
        Stand::Bone to = {bone.name, bone.parent != UnboundIndex ? bone.parent : -1, {}, {}, (bone.flag & BoneFlag_Visible) != 0};
        memcpy(to.place.scale, bone.scale, sizeof(to.place.scale));
        memcpy(to.place.translate, bone.translate, sizeof(to.place.translate));
        to.place.rotate[2] = isQuaternion ? 2.0f * atan2f(bone.rotate[2], bone.rotate[3]) : bone.rotate[2];
        out->bones.push_back(to);
    }
    for (int i = 0; i < pose->boneAnimCount; i++) {
        const BoneAnimRes& bone = pose->boneAnims[i];
        const s32 index = out->find(bone.name->chars);
        const u32 all = BaseFlag_Scale | BaseFlag_Rotate | BaseFlag_Translate;
        if (index < 0 || bone.base == nullptr || (bone.flag & all) != all) {
            continue;
        }
        out->bones[index].place = ReadPlace(bone, 0.0f);
    }
    for (Stand::Bone& bone : out->bones) {
        bone.world = bone.parent >= 0 ? out->bones[bone.parent].world * bone.place.getPlane() : bone.place.getPlane();
    }
    if (const BoneVisibilityAnimRes* shown = FindAnim<BoneVisibilityAnimRes>(res, 2, name)) {
        for (int i = 0; i < shown->boneAnimCount; i++) {
            const s32 index = out->find(shown->names[i]->chars);
            if (index >= 0) {
                out->bones[index].isShown = (shown->base[i / 32] >> (i % 32) & 1) != 0;
            }
        }
        for (int i = 0; i < shown->curveCount; i++) {
            const s32 index = out->find(shown->names[shown->curves[i].targetOffset]->chars);
            if (index >= 0) {
                out->bones[index].isShown = EvaluateInt(shown->curves[i], 0.0f, nullptr) != 0;
            }
        }
    }
    if (const MaterialAnimRes* looks = FindAnim<MaterialAnimRes>(res, 1, name)) {
        for (int i = 0; i < looks->materialCount; i++) {
            const PerMaterialAnimRes& material = looks->materials[i];
            for (int j = 0; j < material.patternCount; j++) {
                const PatternAnimRes& pattern = material.patterns[j];
                const s32 texture = pattern.curve >= 0 ? EvaluateInt(material.curves[pattern.curve], 0.0f, nullptr)
                                    : pattern.constant >= 0 ? static_cast<s32>(material.constants[pattern.constant].value)
                                                            : -1;
                if (texture >= 0 && texture < looks->textureCount) {
                    out->looks.push_back({material.name, pattern.name, looks->textureNames[texture]->chars});
                }
            }
        }
    }
    return true;
}

/** What an animation of ours is made of, for as long as a model plays it. */
struct Clip {
    FileRes file;
    SkeletalAnimRes skeletal;
    BoneVisibilityAnimRes visibility;
    MaterialAnimRes material;
    std::vector<BoneAnimRes> bones;
    std::vector<CurveRes> curves;
    std::vector<PerMaterialAnimRes> materials;
    std::vector<PatternAnimRes> patterns;
    std::vector<CurveRes> pictureCurves;
    std::vector<CurveRes> shownCurves;
    std::vector<u16> skeletalBind, visibilityBind, materialBind;
    std::vector<const nn::util::BinString*> shownNames;
    std::vector<u32> shownBase;
    std::vector<const nn::gfx::TextureView*> views;
    std::vector<nn::gfx::DescriptorSlot> slots;
    std::vector<const nn::util::BinString*> textureNames;
    std::vector<std::unique_ptr<std::vector<f32>>> numbers;
    std::vector<std::unique_ptr<std::vector<s16>>> choices;
    std::vector<std::unique_ptr<std::vector<u32>>> bits;
    std::vector<u16> nameData;
    s32 parasol = -1;  // the hammer's rank whose parasol is on its plane
};
// By the model it plays on and its name
std::map<std::pair<const gfx::models::DefaultObj*, std::string>, std::unique_ptr<Clip>> s_Clips;
// Those of deleted models, and when: the last frame that shows one may still be on its way.
std::vector<std::pair<std::chrono::steady_clock::time_point, std::unique_ptr<Clip>>> s_Old;
std::mutex s_Mutex;

const u16 BakedFloat = CurveType_BakedFloat << 4;             // a value a frame
const u16 BakedInt = CurveType_BakedInt << 4 | 1 << 2;        // the same, 16-bit
const u16 BakedBool = CurveType_BakedBool << 4;

/** A clip of `frames` + 1 poses, each asked for with `getPlace` and so on; `loops`: the last is the first again. */
class Builder {
public:
    Builder(ResFile* file, const Stand& stand, s32 length, bool loops) : m_Clip(new Clip()), m_Stand(stand), m_Count(length + 1), m_Loops(loops) {
        memcpy(static_cast<void*>(&m_Clip->file), file, sizeof(FileRes));
        m_Clip->bones.reserve(stand.bones.size());
        m_Clip->curves.reserve(stand.bones.size() * 9);
    }
    /** The places of a bone, one for each frame. */
    void addBone(s32 bone, const std::vector<Place>& places) {
        BoneAnimRes anim = {};
        anim.name = m_Stand.bones[bone].name;
        anim.curves = m_Clip->curves.data() + m_Clip->curves.size();
        anim.flag = BaseFlag_Scale | BaseFlag_Rotate | BaseFlag_Translate;
        anim.beginRotate = 3;
        anim.beginTranslate = 7;
        anim.beginCurve = static_cast<u32>(m_Clip->curves.size());
        const Place& first = places[0];
        anim.base = keepNumbers({first.scale[0], first.scale[1], first.scale[2], first.rotate[0], first.rotate[1], first.rotate[2], 1.0f,
                                 first.translate[0], first.translate[1], first.translate[2]});
        const struct {
            u32 target;
            f32 (*get)(const Place&);
        } channels[] = {
            {0x04, [](const Place& p) { return p.scale[0]; }},     {0x08, [](const Place& p) { return p.scale[1]; }},
            {0x28, [](const Place& p) { return p.rotate[2]; }},    {0x10, [](const Place& p) { return p.translate[0]; }},
            {0x14, [](const Place& p) { return p.translate[1]; }}, {0x18, [](const Place& p) { return p.translate[2]; }},
            {0x20, [](const Place& p) { return p.rotate[0]; }},    {0x24, [](const Place& p) { return p.rotate[1]; }},
        };
        for (const auto& channel : channels) {
            std::vector<f32> values;
            bool changes = false;
            for (const Place& place : places) {
                values.push_back(channel.get(place));
                changes = changes || values.back() != values.front();
            }
            if (changes) {
                CurveRes curve = makeCurve(BakedFloat, channel.target);
                curve.f.scale = 1.0f;
                curve.keys = keepNumbers(std::move(values));
                m_Clip->curves.push_back(curve);
                anim.curveCount++;
            }
        }
        m_Clip->bones.push_back(anim);
    }
    /** The bones that are seen: `isShown[bone]`, or by the frame in `changing`. */
    void setShown(const std::vector<bool>& isShown, const std::map<s32, std::vector<bool>>& changing) {
        m_Clip->shownBase.assign((isShown.size() + 31) / 32, 0);
        for (size_t i = 0; i < isShown.size(); i++) {
            m_Clip->shownNames.push_back(m_Stand.bones[i].name);
            m_Clip->shownBase[i / 32] |= isShown[i] ? 1u << (i % 32) : 0;
        }
        for (const auto& [bone, frames] : changing) {
            m_Clip->bits.emplace_back(new std::vector<u32>((frames.size() + 31) / 32, 0));
            for (size_t i = 0; i < frames.size(); i++) {
                (*m_Clip->bits.back())[i / 32] |= frames[i] ? 1u << (i % 32) : 0;
            }
            CurveRes curve = makeCurve(BakedBool, static_cast<u32>(bone));
            curve.keys = m_Clip->bits.back()->data();
            m_Clip->shownCurves.push_back(curve);
        }
    }
    /** The textures of a material by the frame; the names are taken from `obj` or the file's own animations. */
    void addLook(gfx::models::DefaultObj* obj, const Stand::Look& look, const std::vector<std::string>& textures) {
        std::vector<s16> values;
        for (const std::string& texture : textures) {
            values.push_back(static_cast<s16>(findTexture(obj, texture)));
        }
        CurveRes curve = makeCurve(BakedInt, 0);
        curve.i.scale = 1;
        m_Clip->choices.emplace_back(new std::vector<s16>(std::move(values)));
        curve.keys = m_Clip->choices.back()->data();
        m_Clip->pictureCurves.push_back(curve);
        PatternAnimRes pattern = {};
        pattern.name = look.sampler;
        pattern.constant = -1;
        m_Clip->patterns.push_back(pattern);
        PerMaterialAnimRes material = {};
        material.name = look.material;
        material.visibilityCurve = material.visibilityConstant = -1;
        material.patternCount = material.curveCount = 1;
        m_Clip->materials.push_back(material);
    }
    std::unique_ptr<Clip> finish(const nn::g3d::ResModel* model) {
        Clip& clip = *m_Clip;
        const u32 flag = 1u << 12 | (m_Loops ? static_cast<u32>(AnimFlag_Loop) : 0u);
        clip.skeletal = {};
        clip.skeletal.flag = flag;
        clip.skeletal.name = clip.skeletal.path = m_Stand.bones[0].name;
        clip.skeletal.boneAnims = clip.bones.data();
        clip.skeletal.frameCount = m_Count - 1;
        clip.skeletal.curveCount = static_cast<s32>(clip.curves.size());
        clip.skeletal.boneAnimCount = static_cast<u16>(clip.bones.size());
        clip.skeletalBind.resize(clip.bones.size() + 1);
        clip.skeletal.bindTable = clip.skeletalBind.data();
        clip.visibility = {};
        clip.visibility.flag = flag;
        clip.visibility.name = clip.visibility.path = m_Stand.bones[0].name;
        clip.visibility.names = clip.shownNames.data();
        clip.visibility.base = clip.shownBase.data();
        clip.visibility.curves = clip.shownCurves.data();
        clip.visibility.frameCount = m_Count - 1;
        clip.visibility.boneAnimCount = static_cast<u16>(clip.shownNames.size());
        clip.visibility.curveCount = static_cast<u16>(clip.shownCurves.size());
        clip.visibilityBind.resize(clip.shownNames.size() + 1);
        clip.visibility.bindTable = clip.visibilityBind.data();
        for (size_t i = 0; i < clip.materials.size(); i++) {
            clip.materials[i].patterns = &clip.patterns[i];
            clip.materials[i].curves = &clip.pictureCurves[i];
        }
        clip.material = {};
        clip.material.flag = flag;
        clip.material.name = clip.material.path = m_Stand.bones[0].name;
        clip.material.materials = clip.materials.data();
        clip.material.textures = clip.views.data();
        clip.material.textureNames = clip.textureNames.data();
        clip.material.textureSlots = clip.slots.data();
        clip.material.frameCount = m_Count - 1;
        clip.material.materialCount = clip.material.curveCount = clip.material.patternCount = static_cast<u16>(clip.materials.size());
        clip.material.textureCount = static_cast<u16>(clip.views.size());
        clip.materialBind.resize(clip.materials.size() + 1);
        clip.material.bindTable = clip.materialBind.data();
        void* anims[] = {&clip.skeletal, &clip.material, &clip.visibility};
        for (int i = 0; i < 3; i++) {
            clip.file.anims[i * 2] = anims[i];
            clip.file.animCounts[i] = 1;
        }
        // The names are found in the model once, here.
        reinterpret_cast<nn::g3d::ResSkeletalAnim*>(&clip.skeletal)->PreBind(model->GetSkeleton());
        reinterpret_cast<nn::g3d::ResBoneVisibilityAnim*>(&clip.visibility)->PreBind(model);
        reinterpret_cast<nn::g3d::ResMaterialAnim*>(&clip.material)->PreBind(model);
        return std::move(m_Clip);
    }

private:
    const f32* keepNumbers(std::vector<f32> values) {
        m_Clip->numbers.emplace_back(new std::vector<f32>(std::move(values)));
        return m_Clip->numbers.back()->data();
    }
    CurveRes makeCurve(u16 flag, u32 target) const {
        CurveRes curve = {};
        curve.flag = flag;
        curve.keyCount = static_cast<u16>(m_Count);
        curve.targetOffset = target;
        curve.endFrame = static_cast<f32>(m_Count - 1);
        return curve;
    }
    s32 findTexture(gfx::models::DefaultObj* obj, const std::string& name) {
        for (size_t i = 0; i < m_Clip->textureNames.size(); i++) {
            if (name == m_Clip->textureNames[i]->chars) {
                return static_cast<s32>(i);
            }
        }
        // (The file's own animations name every picture the model has.)
        const FileRes& file = GetFile(obj->m_G3dFile);
        const MaterialAnimRes* anims = static_cast<const MaterialAnimRes*>(file.anims[2]);
        for (int i = 0; i < file.animCounts[1]; i++) {
            for (int j = 0; j < anims[i].textureCount; j++) {
                if (name != anims[i].textureNames[j]->chars) {
                    continue;
                }
                const nn::g3d::TextureRef found = obj->findTexture(name.c_str());
                const bool isFound = found.pTextureView != nullptr && found.descriptorSlot.IsValid();
                m_Clip->textureNames.push_back(anims[i].textureNames[j]);
                m_Clip->views.push_back(isFound ? found.pTextureView : anims[i].textures[j]);
                m_Clip->slots.push_back(isFound ? found.descriptorSlot : anims[i].textureSlots[j]);
                return static_cast<s32>(m_Clip->views.size()) - 1;
            }
        }
        return 0x7fff;  // none: the one before stays
    }

    std::unique_ptr<Clip> m_Clip;
    const Stand& m_Stand;
    s32 m_Count;
    bool m_Loops;
};

/** A recipe at a frame, with the parts that are known by the points of their drawings. */
void Evaluate(const Recipe& recipe, f32 frame, const Rig& rig, Moment* moment) {
    recipe.evaluate(frame, moment);
    for (int i = 0; i < rig.sheetCount; i++) {
        const Sheet& sheet = rig.sheets[i];
        f32 restX = 0.0f, restY = 0.0f, middleX = 0.0f, middleY = 0.0f;
        std::vector<f32> x, y;
        for (int j = 0; j < sheet.pointCount; j++) {
            const Sheet::Point& point = sheet.points[j];
            const size_t at = static_cast<size_t>(point.number) * 2;
            const bool isMoved = at + 1 < moment->points.size();
            x.push_back(point.x + (isMoved ? moment->points[at] : 0.0f));
            y.push_back(point.y + (isMoved ? moment->points[at + 1] : 0.0f));
            restX += point.x / sheet.pointCount;
            restY += point.y / sheet.pointCount;
            middleX += x[j] / sheet.pointCount;
            middleY += y[j] / sheet.pointCount;
        }
        // The two directions, across and up, that come nearest to where all the points have gone.
        f32 xx = 0.0f, xy = 0.0f, yy = 0.0f, sums[4] = {};
        for (int j = 0; j < sheet.pointCount; j++) {
            const f32 u = sheet.points[j].x - restX, v = sheet.points[j].y - restY;
            xx += u * u;
            xy += u * v;
            yy += v * v;
            sums[0] += u * x[j];
            sums[1] += u * y[j];
            sums[2] += v * x[j];
            sums[3] += v * y[j];
        }
        const f32 det = xx * yy - xy * xy;
        const f32 acrossX = (sums[0] * yy - sums[2] * xy) / det, acrossY = (sums[1] * yy - sums[3] * xy) / det;
        const f32 upX = (sums[2] * xx - sums[0] * xy) / det, upY = (sums[3] * xx - sums[1] * xy) / det;
        // What leans to a side turns that way.
        const f32 turn = atan2f(-upX, upY), u = sheet.x - restX, v = sheet.y - restY;
        Change& change = moment->parts[sheet.number];
        change = {};
        change.x = middleX + u * acrossX + v * upX - sheet.x;
        change.y = middleY + u * acrossY + v * upY - sheet.y;
        change.sx = acrossX * cosf(turn) + acrossY * sinf(turn);
        change.sy = sqrtf(upX * upX + upY * upY);
        change.turn = turn * 180.0f / 3.14159265f;
    }
}

/** Where the parts of a rig have gone, from where they are at rest. */
struct Motion {
    Motion(const Rig& rig, const Stand& stand) : m_Rig(rig), m_Changes(static_cast<size_t>(rig.partCount)) {
        for (int i = 0; i < rig.partCount; i++) {
            const s32 bone = stand.find(rig.parts[i].at);
            const Plane place = bone >= 0 ? stand.bones[bone].world : Plane();
            m_PivotX.push_back(place.tx + rig.parts[i].x);
            m_PivotY.push_back(place.ty + rig.parts[i].y);
        }
    }
    Plane getChange(const Change& change, f32 x, f32 y) const {
        return Move(x + change.x / m_Rig.unit, y + change.y / m_Rig.unit) *
               TurnAndScale(change.turn * 3.14159265f / 180.0f, change.sx, change.sy) * Move(-x, -y);
    }
    void set(const Moment& moment) {
        for (int i = 0; i < m_Rig.partCount; i++) {
            const Part& part = m_Rig.parts[i];
            const Plane own = getChange(moment.parts[part.number], m_PivotX[i], m_PivotY[i]);
            m_Changes[i] = part.parent >= 0 ? m_Changes[part.parent] * own : own;
        }
    }
    const Rig& m_Rig;
    std::vector<Plane> m_Changes;
    std::vector<f32> m_PivotX, m_PivotY;
};

/** `to` as a size, a turn and a place; what is slanted in it goes. */
Place Split(const Plane& to, const Place& like) {
    Place place = like;
    const f32 width = sqrtf(to.a * to.a + to.b * to.b), height = sqrtf(to.c * to.c + to.d * to.d);
    // By the longer side: a part that is squashed flat still has a direction.
    const f32 det = to.a * to.d - to.b * to.c;
    if (width >= height) {
        place.rotate[2] = atan2f(to.b, to.a);
        place.scale[0] = width;
        place.scale[1] = width > 0.0f ? det / width : 0.0f;
    } else {
        place.rotate[2] = atan2f(-to.c, to.d);
        place.scale[1] = height;
        place.scale[0] = det / height;
    }
    place.translate[0] = to.tx;
    place.translate[1] = to.ty;
    return place;
}

/** Turns that go on where the last one was: the frames between two are straight lines. */
void Unwind(std::vector<Place>& places) {
    for (size_t i = 1; i < places.size(); i++) {
        const f32 full = 6.28318531f;
        places[i].rotate[2] -= full * roundf((places[i].rotate[2] - places[i - 1].rotate[2]) / full);
    }
}

bool Holds(const Drawing& drawing, const Moment& moment) {
    switch (drawing.kind) {
    case Drawing::PICTURE:
        return static_cast<u32>(drawing.number) < moment.pictures.size() && (moment.pictures[drawing.number] & 0xff) == drawing.value;
    case Drawing::SHOWN:
        return moment.shown[drawing.number] > 0;
    case Drawing::SQUASHED:
        return fabsf(moment.parts[drawing.number].sy) * 100.0f < drawing.value;
    default:
        return drawing.value > 0 ? moment.parts[drawing.number].turn >= drawing.value : moment.parts[drawing.number].turn <= drawing.value;
    }
}

Moment MakeMoment(const Rig& rig) {
    Moment moment;
    moment.parts.resize(rig.numberCount);
    moment.shown.resize(rig.numberCount);
    moment.pictures.resize(rig.slotCount);
    return moment;
}

const nn::g3d::ResModel* GetModel(gfx::models::DefaultObj* obj) {
    return static_cast<nn::g3d::ModelObj*>(obj->getG3dModel())->GetResource();
}

/** What Mario's whole paper does in the animation that carries the character along. */
struct Carrier {
    std::vector<Place> places;  // of his bone "Base", one a frame; empty: nobody is carried
    bool loops = false;
    f32 lift = 0.0f;            // how much higher the character is on it
};

Carrier ReadCarrier(const Order& order, const Rig& rig, const Recipe& recipe, const Stand& stand) {
    Carrier carrier;
    const SkeletalAnimRes* anim =
        order.carry != Choice::STANDS && order.own != nullptr ? FindAnim<SkeletalAnimRes>(GetFile(order.own->m_ResFile), 0, order.own->m_Name) : nullptr;
    for (int i = 0; anim != nullptr && i < anim->boneAnimCount; i++) {
        const BoneAnimRes& bone = anim->boneAnims[i];
        if (strcmp(bone.name->chars, "Base") != 0 || bone.base == nullptr) {
            continue;
        }
        for (s32 frame = 0; frame <= anim->frameCount; frame++) {
            Place place = ReadPlace(bone, static_cast<f32>(frame));
            for (f32& value : place.translate) {
                value /= order.scale;
            }
            carrier.places.push_back(place);
        }
        carrier.loops = (anim->flag & AnimFlag_Loop) != 0;
    }
    if (carrier.places.empty()) {
        return carrier;
    }
    if (order.carry == Choice::TUCKED) {
        carrier.lift = -carrier.places[0].translate[1];
    } else if (order.carry == Choice::HANGS) {
        // Mario's hands are this far above the bone while he holds on to a rod.
        const f32 HandHeight = 4.7f / order.scale;
        Moment moment = MakeMoment(rig);
        Motion motion(rig, stand);
        Evaluate(recipe, 0.0f, rig, &moment);
        motion.set(moment);
        const s32 hand = stand.find(rig.grip.bone);
        if (hand >= 0) {
            carrier.lift = HandHeight - (motion.m_Changes[rig.grip.hand] * stand.bones[hand].world).ty;
        }
    }
    return carrier;
}

/** The recipe's frame at `frame` of a carrier's. */
f32 GetFrame(const Recipe& recipe, Choice::How how, s32 frame) {
    const s32 length = recipe.getLength();
    if (how == Choice::END || how == Choice::BEGIN || length <= 0) {
        return how == Choice::END ? static_cast<f32>(length) : 0.0f;
    }
    return static_cast<f32>(recipe.loops() ? frame % length : (frame < length ? frame : length));
}

/** The place of the bone "Base" in the model: all the others are on it. */
Place GetBase(const Place& rest, const Carrier& carrier, size_t frame) {
    if (carrier.places.empty()) {
        return rest;
    }
    // (Mario's own is a little bigger than his bones, as the others' are.)
    Place place = carrier.places[frame];
    for (int i = 0; i < 3; i++) {
        place.scale[i] = rest.scale[i];
    }
    return place;
}

std::unique_ptr<Clip> Build(gfx::models::DefaultObj* obj, const Rig& rig, const Recipe& recipe, const Stand& stand, const Order& order) {
    const Carrier carrier = ReadCarrier(order, rig, recipe, stand);
    const bool isCarried = !carrier.places.empty();
    const s32 length = isCarried ? static_cast<s32>(carrier.places.size()) - 1 : recipe.getLength();
    const Plane lift = Move(0.0f, carrier.lift - order.drop);
    const s32 base = stand.find("Base");
    Moment moment = MakeMoment(rig);
    Motion motion(rig, stand);
    std::vector<std::vector<Place>> places(stand.bones.size());
    std::vector<std::vector<std::string>> textures(stand.looks.size());
    std::vector<s32> partOf(stand.bones.size(), -1);
    for (int i = 0; i < rig.followCount; i++) {
        const s32 bone = stand.find(rig.follows[i].bone);
        if (bone >= 0) {
            partOf[bone] = rig.follows[i].part;
        }
    }
    std::vector<Plane> worlds(stand.bones.size());
    std::map<s32, std::vector<bool>> changing;
    for (s32 frame = 0; frame <= length; frame++) {
        Evaluate(recipe, isCarried ? GetFrame(recipe, order.how, frame) : static_cast<f32>(frame), rig, &moment);
        motion.set(moment);
        for (size_t i = 0; i < stand.bones.size(); i++) {
            const Stand::Bone& bone = stand.bones[i];
            const Plane parent = bone.parent >= 0 ? worlds[bone.parent] : Plane();
            if (rig.hides && bone.isShown) {
                // (A bone's picture hangs on the bone below the one that is moved.)
                bool isSeen = true;
                const s32 part = partOf[i] >= 0 || bone.parent < 0 ? partOf[i] : partOf[bone.parent];
                for (s32 p = part; p >= 0; p = rig.parts[p].parent) {
                    isSeen = isSeen && moment.shown[rig.parts[p].number] >= 0;
                }
                changing[static_cast<s32>(i)].push_back(isSeen);
            }
            if (partOf[i] < 0) {
                worlds[i] = parent * bone.place.getPlane();
                places[i].push_back(static_cast<s32>(i) == base ? GetBase(bone.place, carrier, frame) : bone.place);
                continue;
            }
            const Place place = Split(Invert(parent) * lift * motion.m_Changes[partOf[i]] * bone.world, bone.place);
            worlds[i] = parent * place.getPlane();
            places[i].push_back(place);
        }
        for (size_t i = 0; i < stand.looks.size(); i++) {
            const char* texture = stand.looks[i].texture.c_str();
            for (int j = 0; j < rig.drawingCount; j++) {
                if (strcmp(rig.drawings[j].material, stand.looks[i].material->chars) == 0 && Holds(rig.drawings[j], moment)) {
                    texture = rig.drawings[j].texture;
                }
            }
            textures[i].push_back(texture);
        }
    }
    Builder builder(obj->m_G3dFile, stand, length, isCarried ? carrier.loops : recipe.loops());
    std::vector<bool> isShown;
    for (size_t i = 0; i < stand.bones.size(); i++) {
        Unwind(places[i]);
        builder.addBone(static_cast<s32>(i), places[i]);
        isShown.push_back(stand.bones[i].isShown);
    }
    builder.setShown(isShown, changing);
    for (size_t i = 0; i < stand.looks.size(); i++) {
        builder.addLook(obj, stand.looks[i], textures[i]);
    }
    return builder.finish(GetModel(obj));
}

/** The hammer's drawings in the recipes, in this game: wooden, Super and Ultra, each still, in two blurs, and small. */
const char* GetHammerTexture(s32 drawing) {
    static const char* const kTextures[] = {"MAR_Hammer.001", "MAR_Hammer.003", "MAR_Hammer.003", "MAR_Hammer.004",
                                            "MAR_Hammer.005", "MAR_Hammer.006", "MAR_Hammer.006", "MAR_Hammer.008",
                                            "MAR_Hammer.009", "MAR_Hammer.010", "MAR_Hammer.010", "MAR_Hammer.012"};
    return drawing >= 0 && drawing < static_cast<s32>(sizeof(kTextures) / sizeof(kTextures[0])) ? kTextures[drawing] : kTextures[0];
}

std::unique_ptr<Clip> BuildHammer(gfx::models::DefaultObj* hammer, const Rig& rig, const Recipe& recipe, const Stand& stand, const Order& order) {
    Stand own;
    if (!ReadStand(hammer->m_G3dFile, GetModel(hammer), "N_HammerStopA1", &own)) {
        return nullptr;
    }
    const s32 handle = own.find("Hammer"), head = own.find("Hammer_1"), hand = stand.find(rig.grip.bone);
    if (handle < 0 || head < 0 || hand < 0) {
        return nullptr;
    }
    const s32 length = recipe.getLength();
    Moment moment = MakeMoment(rig);
    Motion motion(rig, stand);
    std::vector<std::vector<Place>> places(own.bones.size());
    std::vector<bool> isSeen;
    std::vector<std::string> textures;
    const bool isParasol = strncmp(order.file, "PCH", 3) == 0;
    s32 rank = 0;
    const f32 x = stand.bones[hand].world.tx + rig.grip.x, y = stand.bones[hand].world.ty + rig.grip.y;
    // The end of its handle, which is above the bone, goes into the fist.
    const f32 GripHeight = isParasol ? PARASOL_GRIP_HEIGHT : 0.62f, scale = rig.grip.scale * (isParasol ? PARASOL_SCALE : 1.0f);
    bool isEverSeen = false;
    for (s32 frame = 0; frame <= length; frame++) {
        Evaluate(recipe, static_cast<f32>(frame), rig, &moment);
        motion.set(moment);
        const Change& change = moment.parts[rig.grip.number];
        const Plane world = Move(0.0f, -order.drop) * motion.m_Changes[rig.grip.hand] * motion.getChange(change, x, y) * Move(x, y) *
                            TurnAndScale(0.0f, scale, scale) * Move(0.0f, -GripHeight);
        for (size_t i = 0; i < own.bones.size(); i++) {
            const Stand::Bone& bone = own.bones[i];
            const Plane parent = bone.parent >= 0 ? own.bones[bone.parent].world : Plane();
            places[i].push_back(static_cast<s32>(i) == handle ? Split(Invert(parent) * world, bone.place) : bone.place);
        }
        isSeen.push_back(moment.shown[rig.grip.number] > 0);
        isEverSeen = isEverSeen || isSeen.back();
        textures.push_back(GetHammerTexture(moment.pictures[rig.grip.slot]));
        rank = isSeen.back() ? moment.pictures[rig.grip.slot] / 4 : rank;
    }
    if (!isEverSeen) {
        return nullptr;
    }
    Builder builder(hammer->m_G3dFile, own, length, recipe.loops());
    for (size_t i = 0; i < own.bones.size(); i++) {
        Unwind(places[i]);
        builder.addBone(static_cast<s32>(i), places[i]);
    }
    builder.setShown(std::vector<bool>(own.bones.size(), false), {{head, isSeen}});
    for (const Stand::Look& look : own.looks) {
        if (strcmp(look.material->chars, "Mt_Hammer") == 0 && !isParasol) {
            builder.addLook(hammer, look, textures);
        }
    }
    std::unique_ptr<Clip> clip = builder.finish(GetModel(hammer));
    clip->parasol = isParasol ? rank : -1;
    return clip;
}

/** The parasol as the hammer stands while it is thrown: its middle where the hammer's is. */
std::unique_ptr<Clip> BuildThrownParasol(gfx::models::DefaultObj* hammer, s32 rank) {
    Stand own;
    if (!ReadStand(hammer->m_G3dFile, GetModel(hammer), "N_HammerStopA1", &own)) {
        return nullptr;
    }
    const s32 handle = own.find("Hammer"), head = own.find("Hammer_1");
    if (handle < 0 || head < 0) {
        return nullptr;
    }
    const f32 MIDDLE = 1.45f;
    Builder builder(hammer->m_G3dFile, own, 1, true);
    std::vector<bool> isShown(own.bones.size(), false);
    isShown[head] = rank >= 0;
    for (size_t i = 0; i < own.bones.size(); i++) {
        const Stand::Bone& bone = own.bones[i];
        const Plane parent = bone.parent >= 0 ? own.bones[bone.parent].world : Plane();
        const Plane larger = bone.world * Move(0.0f, MIDDLE) * TurnAndScale(0.0f, PARASOL_SCALE, PARASOL_SCALE) * Move(0.0f, -MIDDLE);
        const Place place = static_cast<s32>(i) == handle ? Split(Invert(parent) * larger, bone.place) : bone.place;
        builder.addBone(static_cast<s32>(i), {place, place});
    }
    builder.setShown(isShown, {});
    std::unique_ptr<Clip> clip = builder.finish(GetModel(hammer));
    clip->parasol = rank;
    return clip;
}

/** Without an animation of its pictures the plane keeps the one that is put on it here. */
void PutParasol(gfx::models::DefaultObj* hammer, const Clip& clip) {
    const linked::Picture* const picture = clip.parasol >= 0 ? GetParasolPicture(clip.parasol) : nullptr;
    if (picture != nullptr) {
        linked::SetMaterialTextures(hammer, "Mt_Hammer", *picture);
    }
}

/** Puts `clip` on channel 0, as ModelAnimSet::play does with an animation of the model's file. */
gfx::ModelAnim* PlayClip(gfx::models::DefaultObj* obj, Clip* clip, const char* name) {
    gfx::ModelAnimSet* set = obj->m_AnimSet;
    static_cast<nn::g3d::ModelObj*>(set->m_ModelObj)->GetSkeleton()->ClearLocalMtx();
    if (set->m_Anims[0] != nullptr) {
        set->m_Anims[0]->unbind();
        set->m_Anims[0].reset();
    }
    gfx::ModelAnim::CreateArg arg = {set, obj, set->m_ModelObj, reinterpret_cast<ResFile*>(&clip->file), name, 0, 0, 0, -1, -1};
    set->m_Alphas[0] = 1.0f;
    set->m_Anims[0].reset(new gfx::ModelAnim(arg));
    // (Its boxes would be those of the file's first animation.)
    set->m_Anims[0]->m_CollectBoxIndex = -1;
    if (obj->m_BoundingType == gfx::models::DefaultObj::BOUNDING_TYPE_DEFAULT) {
        obj->m_LocatorChanged = true;
    }
    return set->m_Anims[0].get();
}

}  // namespace

gfx::ModelAnim* Play(gfx::models::DefaultObj* obj, const Order& order) {
    const Rig* rig = GetRig(order.file, order.isBackRecipe);
    const Recipe* recipe = rig != nullptr ? GetPack(rig->pack).find(order.recipe) : nullptr;
    if (recipe == nullptr) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    std::unique_ptr<Clip>& clip = s_Clips[{obj, order.name}];
    if (clip == nullptr) {
        Stand stand;
        if (!ReadStand(obj->m_G3dFile, GetModel(obj), order.stand, &stand)) {
            return nullptr;
        }
        clip = Build(obj, *rig, *recipe, stand, order);
    }
    return PlayClip(obj, clip.get(), order.name);
}

bool PlayHammer(gfx::models::DefaultObj* hammer, gfx::models::DefaultObj* obj, const Order& order, const char* name) {
    const Rig* rig = GetRig(order.file, order.isBackRecipe);
    const Recipe* recipe = rig != nullptr ? GetPack(rig->pack).find(order.recipe) : nullptr;
    if (recipe == nullptr) {
        return false;
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    std::unique_ptr<Clip>& clip = s_Clips[{hammer, name}];
    Stand stand;
    if (clip == nullptr && ReadStand(obj->m_G3dFile, GetModel(obj), order.stand, &stand)) {
        clip = BuildHammer(hammer, *rig, *recipe, stand, order);
    }
    if (clip == nullptr || PlayClip(hammer, clip.get(), name) == nullptr) {
        return false;
    }
    PutParasol(hammer, *clip);
    return true;
}

bool PlayThrownParasol(gfx::models::DefaultObj* hammer, s32 rank) {
    static const char* const NAMES[] = {"Hthrown/0", "Hthrown/1", "Hthrown/2", "Hthrown/3"};
    const char* const name = NAMES[std::clamp<s32>(rank, -1, 2) + 1];
    const gfx::ModelAnim* const anim = hammer->m_AnimSet->getAnime(0);
    if (anim != nullptr && strcmp(anim->m_Name, name) == 0) {
        return true;
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    std::unique_ptr<Clip>& clip = s_Clips[{hammer, name}];
    if (clip == nullptr) {
        clip = BuildThrownParasol(hammer, rank);
    }
    if (clip == nullptr || PlayClip(hammer, clip.get(), name) == nullptr) {
        return false;
    }
    PutParasol(hammer, *clip);
    return true;
}

Figure MakeFigure(gfx::models::DefaultObj* obj, const char* file, const char* recipeName, const char* standName) {
    Figure figure;
    Stand stand;
    const nn::g3d::ResModel* model = GetModel(obj);
    if (!ReadStand(obj->m_G3dFile, model, standName, &stand)) {
        return figure;
    }
    std::vector<Plane> worlds;
    for (const Stand::Bone& bone : stand.bones) {
        worlds.push_back(bone.world);
    }
    const Rig* rig = GetRig(file, false);
    const Recipe* recipe = rig != nullptr && recipeName != nullptr ? GetPack(rig->pack).find(recipeName) : nullptr;
    if (recipe != nullptr) {
        Moment moment = MakeMoment(*rig);
        Motion motion(*rig, stand);
        Evaluate(*recipe, static_cast<f32>(recipe->getLength()), *rig, &moment);
        motion.set(moment);
        for (size_t i = 0; i < stand.bones.size(); i++) {
            const Stand::Bone& bone = stand.bones[i];
            worlds[i] = (bone.parent >= 0 ? worlds[bone.parent] : Plane()) * bone.place.getPlane();
            for (int j = 0; j < rig->followCount; j++) {
                if (strcmp(rig->follows[j].bone, bone.name->chars) == 0) {
                    worlds[i] = motion.m_Changes[rig->follows[j].part] * bone.world;
                }
            }
        }
        for (Stand::Look& look : stand.looks) {
            for (int j = 0; j < rig->drawingCount; j++) {
                if (strcmp(rig->drawings[j].material, look.material->chars) == 0 && Holds(rig->drawings[j], moment)) {
                    look.texture = rig->drawings[j].texture;
                }
            }
        }
    }
    const ModelRes& res = As<const ModelRes>(*model);
    const ShapeRes* shapes = reinterpret_cast<const ShapeRes*>(res.shapes);
    const MaterialRes* materials = reinterpret_cast<const MaterialRes*>(res.materials);
    for (int i = 0; i < res.shapeCount; i++) {
        const ShapeRes& shape = shapes[i];
        if (!stand.bones[shape.bone].isShown) {
            continue;
        }
        // Each part is a piece of paper that its picture covers, upright.
        const char* material = materials[shape.material].name->chars;
        std::string texture = materials[shape.material].textureCount > 0 ? materials[shape.material].textureNames[0]->chars : "";
        for (const Stand::Look& look : stand.looks) {
            texture = strcmp(look.material->chars, material) == 0 ? look.texture : texture;
        }
        f32 depth = shape.bounds->center[2];
        for (s32 bone = shape.bone; bone >= 0; bone = stand.bones[bone].parent) {
            depth += stand.bones[bone].place.translate[2];
        }
        const Plane& world = worlds[shape.bone];
        const f32 width = shape.bounds->extent[0], height = shape.bounds->extent[1];
        const Plane corner = world * Move(shape.bounds->center[0] - width, shape.bounds->center[1] + height);
        figure.pieces.push_back({texture, depth, corner.tx, corner.ty, world.a * 2.0f * width, world.b * 2.0f * width, -world.c * 2.0f * height,
                                 -world.d * 2.0f * height});
    }
    std::stable_sort(figure.pieces.begin(), figure.pieces.end(), [](const auto& a, const auto& b) { return a.depth < b.depth; });
    return figure;
}

}  // namespace play_as_anims
}  // namespace pce

void pce_ForgetLooks(const wld::base::Model* model) {
    using namespace pce::play_as_anims;
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto now = std::chrono::steady_clock::now();
    while (!s_Old.empty() && now - s_Old.front().first > std::chrono::seconds(10)) {
        s_Old.erase(s_Old.begin());
    }
    for (auto it = s_Clips.begin(); it != s_Clips.end();) {
        bool isOfModel = false;
        for (const auto& unit : model->m_Objs) {
            isOfModel = isOfModel || (unit != nullptr && unit->obj == it->first.first);
        }
        if (isOfModel) {
            s_Old.emplace_back(now, std::move(it->second));
        }
        it = isOfModel ? s_Clips.erase(it) : std::next(it);
    }
}
