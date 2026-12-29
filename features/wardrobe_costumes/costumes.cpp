// Mario's costumes: parts of an enemy's model on his hat or his body.
//
// A costume is the enemy's own model, of which only the named pieces show. It plays no animation: without one a paper
// character stands as it was put together, and its pieces have their first pictures. It is a model of its own in the scene
// of the wearer's, and goes with him (figure.h).
//
// Which there are, which one is chosen and what is said of a new one are Paper Cut's (port/costume.h). Here is what each is made
// of in this game, and what brings it.
//
// Where it sits needs no table of places for each pose. Every piece of a paper character hangs on a bone of its own, in
// the bone's axes, so the costume is fastened to the bone of the hat or the body at the middle of that piece and goes along
// with whatever the animation does. While that piece is hidden, such as in poses drawn as one picture, for a plane, a roll
// or the swinging hammer, the costume is hidden too.
//
// Lengths are those of the characters' models, in which Mario is about 4 high. They all face to the left (-x), and what is
// nearer to the viewer has the larger z.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "encore/costumes.h"
#include "encore/menu_costume.h"
#include "encore/features.h"
#if __has_include("encore/play_as.h")
#include "encore/play_as.h"
#endif
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "gfx/anim/anim_set.h"
#include "gfx/model_translucent_renderer.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/pera_chara.h"
#include "gfx/srt.h"
#include "math/matrix.h"
#include "nn/gfx/gfx_ResTexture.h"
#include "paper_cut/linked_paper.h"
#include "port/costume.h"
#include "port/luigi.h"
#include "port/replay.h"
#include "pouch/switch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/model.h"
#include "wld/btl/unit/parts.h"
#include "wld/chr/chr.h"
#include "wardrobe/stage.h"
#include "wardrobe_costumes/backs.h"
#include "wardrobe_costumes/figure.h"
#include "wld/fld/player/player.h"

using namespace pce::features;

namespace {

using gfx::models::DefaultObj;
using math::Mtx43;
using math::Vec3;
using pce::wardrobe::Figure;
using pce::wardrobe::GetObj;
using wld::base::Model;

const float IN_FRONT = 0.3f;  // nearer to the viewer than any piece of the wearers, and the same behind them
const float FLAT = 0.3f;      // how much of its own depth a costume keeps

const Vec3 NOWHERE(0.0f, 0.0f, 0.0f);

enum Slot { ON_HAT, ON_BODY };

struct Place {
    float scale, x, y;  // of its middle, from the middle of the hat or the body; x: towards his back
};

struct Costume {
    const char* tattles[2];  // it is earned with one of them
    const char* file;
    const char* pieces;  // their bones, with a space after each
    // The one worn by who shows us his back; null: the same.
    const char* backFile;
    const char* backPieces;
    Slot slot;
    bool isInFront;  // of who shows us his front
    bool isShell;    // Bowser has one already
    Place front, back;
    // A picture of its back made by us (backs.h), on the Boo's sheet.
    pce::wardrobe::Back made = pce::wardrobe::BACK_NONE;
    Place madePlace = {};
};

// In Paper Cut's order.
const Costume COSTUMES[] = {
    {{"NOKONOKO", "NOKONOKO_FIGHTER"}, "NOKY", "Shell ", nullptr, nullptr, ON_BODY, false, true,
     {1.0f, 0.9f, 0.2f}, {1.1f, 0.1f, 0.25f}, pce::wardrobe::BACK_KOOPA,
     {0.9f, 0.1f, 0.2f}},
    {{"PATAPATA", "PATAPATA_FIGHTER"}, "PATY", "Wing_L Wing_R ", "KURPT", "WingL WingR ", ON_BODY, false, false,
     {0.85f, 1.0f, 1.0f}, {1.15f, 0.1f, 0.6f}},
    {{"TOGEKURI", "HYPER_TOGEKURI"}, "KURTG", "Needle ", nullptr, nullptr, ON_HAT, true, false,
     {1.15f, 0.0f, 0.6f}, {1.15f, 0.05f, 0.6f}},
    {{"PATAKURI", "HYPER_PATAKURI"}, "KURPT", "WingL WingR ", nullptr, nullptr, ON_BODY, false, false,
     {0.95f, 0.1f, 0.7f}, {0.9f, 0.1f, 0.5f}},
    {{"TERESA", nullptr}, "TRS", "PoseAnm ", nullptr, nullptr, ON_HAT, true, false,
     {1.85f, 0.1f, -0.45f}, {1.85f, 0.1f, -0.45f}, pce::wardrobe::BACK_BOO,
     {1.85f, 0.1f, -0.45f}},
    {{"GUNDAN_ZAKO", nullptr}, "GDNN", "Head Neck_A Neck_B Neck_C EyeL EyeR Eye_A ", "GDNN_Back",
     "Head_Back Neck_Back ", ON_HAT, true, false, {1.2f, 0.05f, -0.3f}, {1.2f, 0.05f, -0.25f}},
    {{"BOMHEI", "HEAVY_BOM"}, "BOM", "Spring ", nullptr, nullptr, ON_BODY, false, false,
     {0.95f, 1.2f, 0.2f}, {0.95f, 0.4f, 0.2f}, pce::wardrobe::BACK_KEY,
     {0.55f, 0.05f, 0.2f}},
    {{"MET", nullptr}, "MET", "Body_C ", nullptr, nullptr, ON_BODY, false, true,
     {1.05f, 0.9f, 0.2f}, {1.1f, 0.1f, 0.25f}, pce::wardrobe::BACK_BUZZY,
     {0.9f, 0.1f, 0.2f}},
    {{"TOGEZO", nullptr}, "TGZ", "Shell ", nullptr, nullptr, ON_BODY, false, true,
     {0.95f, 0.9f, 0.3f}, {1.0f, 0.1f, 0.35f}, pce::wardrobe::BACK_SPINY,
     {0.95f, 0.1f, 0.4f}},
};
const int COSTUME_COUNT = sizeof(COSTUMES) / sizeof(COSTUMES[0]);
static_assert(COSTUME_COUNT == PORT_COSTUMES, "each of Paper Cut's has its pieces here");
// The Boo grins with the first of its pictures; this one is quieter.
const char BOO_FILE[] = "TRS";
const char BOO_PIECE[] = "PoseAnm ";
const char BOO_PICTURE[] = "PoseAnm.001";
const char BOO_QUIET[] = "PoseAnm.015";

/** How a model of a wearer takes costumes. */
struct Wearer {
    const char* file;
    const char* hats[2];  // bones; the first that shows counts
    const char* body;
    enum Side { FRONT, BACK, BY_ANIME } side;  // BY_ANIME: the animation's name says it
    float scale;
    float hatY;      // added to a costume on the hat
    float bodyX, bodyY;  // added to one on the body; x only to those that stand out at the back
    bool isBowser;
};
const Wearer WEARERS[] = {
    {"MAR", {"Cap_2", "Cap_back"}, "Body_1", Wearer::FRONT, 1.0f, 0.0f, 0.0f, 0.0f, false},
    {"MAR_Front", {"Cap_2", "Cap_back"}, "Body_1", Wearer::FRONT, 1.0f, 0.0f, 0.0f, 0.0f, false},
    {"MAR_Back", {"Cap_back", "Cap_2"}, "Body_1", Wearer::BACK, 1.0f, 0.0f, 0.0f, 0.0f, false},
    // Here the head is one piece with the cap.
    {"MAR_HammerFB", {"Face", nullptr}, "Body", Wearer::BY_ANIME, 1.0f, 0.4f, 0.0f, 0.0f, false},
    // Those who take Mario's place with "Play as".
    {"LUG", {"Cap", nullptr}, "Body", Wearer::FRONT, 1.0f, 0.0f, 0.0f, 0.0f, false},
    {"PCH", {"Hair_A", nullptr}, "Body", Wearer::FRONT, 1.1f, 0.0f, 0.45f, -0.2f, false},
    {"PCH_Back", {"Hair_Back_A", nullptr}, "Body_Back", Wearer::BACK, 1.1f, 0.0f, 0.0f, -0.2f, false},
    {"KPA", {"Head", nullptr}, "Shell", Wearer::FRONT, 1.5f, 0.0f, 0.3f, 0.0f, true},
    {"KPA_Back", {"Head", nullptr}, "Shell_Back", Wearer::BACK, 1.5f, 0.0f, 0.3f, 0.0f, true},
};

struct Box {
    Vec3 min, max;
    Vec3 getMiddle() const { return (min + max) * 0.5f; }
};

/** A costume on one wearer. */
struct Worn {
    int costume;
    Figure figure;   // its render objects: the front's file, then the back's
    Vec3 middles[2];  // of the pieces, in the costume's model
    Mtx43 fastened;   // the costume from the wearer, as last seen
};
enum { IN_FIELD, IN_BATTLE, ON_STAGE, WORN_COUNT };
std::unique_ptr<Worn> s_Worn[WORN_COUNT];

/** The index of the shape on the bone `bone`, or -1. Each piece of a paper character has a bone of its own. */
int FindShape(const DefaultObj* obj, const char* bone, size_t length) {
    const nn::g3d::ModelObj& model = obj->m_G3dModel;
    const nn::g3d::ResSkeleton* skeleton = model.GetSkeleton()->GetResource();
    const int index = skeleton->FindBoneIndex(std::string(bone, length).c_str());
    for (int i = 0; index >= 0 && i < model.GetShapeCount(); i++) {
        if (model.GetShape(i)->GetResource()->GetBoneIndex() == index) {
            return i;
        }
    }
    return -1;
}

/**
 * Around the shape, in the axes of its bone: as the model's file has it, a middle and how far it reaches from there. (The
 * boxes of the shape itself are where it stood at the last picture, and a model just made has none yet.)
 */
Box GetBox(DefaultObj* obj, int shape) {
    const size_t BOUNDS = 0x38;  // in nn::g3d::ResShape: a box for each submesh of the first mesh, then the one around all
    const nn::g3d::ResShape* res = obj->m_G3dModel.GetShape(shape)->GetResource();
    const float* bounds;
    memcpy(&bounds, reinterpret_cast<const char*>(res) + BOUNDS, sizeof(bounds));
    if (bounds == nullptr) {
        return {NOWHERE, NOWHERE};
    }
    const float* whole = bounds + 6 * res->GetSubMeshCount();
    const Vec3 middle(whole[0], whole[1], whole[2]), reach(whole[3], whole[4], whole[5]);
    return {middle - reach, middle + reach};
}

/** Where the bone is in the model as it was put together. None of the pieces used here is turned or scaled in it. */
Vec3 GetPlaceInModel(const DefaultObj* obj, int bone) {
    const nn::g3d::ResSkeleton* skeleton = obj->m_G3dModel.GetSkeleton()->GetResource();
    Vec3 place = NOWHERE;
    while (bone >= 0 && bone < skeleton->GetBoneCount()) {
        const nn::g3d::ResBone* res = skeleton->GetBone(bone);
        const nn::util::Float3& move = res->GetTranslate();
        place += Vec3(move.x, move.y, move.z);
        bone = res->GetParentIndex();
    }
    return place;
}

/** Leaves only the listed pieces of the render object. Returns the middle of them all. */
Vec3 ShowPieces(DefaultObj* obj, const char* pieces) {
    for (const auto& shape : obj->m_Shapes) {
        shape->m_Visible = false;
    }
    Box all = {Vec3(1e9f, 1e9f, 1e9f), Vec3(-1e9f, -1e9f, -1e9f)};
    for (const char* piece = pieces; *piece != '\0';) {
        const char* end = strchr(piece, ' ');
        const int shape = FindShape(obj, piece, static_cast<size_t>(end - piece));
        piece = end + 1;
        if (shape < 0) {
            continue;
        }
        obj->m_Shapes[static_cast<size_t>(shape)]->m_Visible = true;
        const Box box = GetBox(obj, shape);
        const Vec3 place = GetPlaceInModel(obj, obj->m_G3dModel.GetShape(shape)->GetResource()->GetBoneIndex());
        all.min._v = vminq_f32(all.min._v, vaddq_f32(box.min._v, place._v));
        all.max._v = vmaxq_f32(all.max._v, vaddq_f32(box.max._v, place._v));
    }
    return all.min.get_x() <= all.max.get_x() ? all.getMiddle() : NOWHERE;
}

/** Gives the materials that have the picture `from` of the model's file the picture `to` of it. */
void ChangePicture(DefaultObj* obj, const char* from, const char* to) {
    const nn::g3d::ResDic* files = obj->m_G3dFile->GetExternalFileDic();
    const int file = files != nullptr ? files->FindIndex((std::string(obj->m_G3dFile->GetName()) + ".bntx").c_str()) : -1;
    if (file < 0) {
        return;
    }
    nn::gfx::ResTextureFile* pictures = nn::gfx::ResTextureFile::ResCast(obj->m_G3dFile->GetExternalFile(file)->pData);
    const int index = pictures->FindTextureIndex(to);
    if (index < 0) {
        return;
    }
    nn::gfx::ResTexture* picture = pictures->GetResTexture(index);
    nn::g3d::TextureRef ref;
    ref.descriptorSlot = picture->GetUserDescriptorSlot();
    ref.pTextureView = picture->GetTextureView();
    for (int i = 0; i < obj->m_G3dModel.GetMaterialCount(); i++) {
        nn::g3d::MaterialObj* material = obj->m_G3dModel.GetMaterial(i);
        for (int j = 0; j < material->GetResource()->GetTextureCount(); j++) {
            if (strcmp(material->GetResource()->GetTextureName(j), from) == 0) {
                material->SetTexture(j, ref);
            }
        }
    }
}

/** The look of the wearer's paper: turned, grey, gold, the white back, its shadows, how see-through it is. */
void CopyPaper(DefaultObj* to, const DefaultObj* from) {
    to->m_CastShadow = from->m_CastShadow;
    to->m_CastOmniShadow = from->m_CastOmniShadow;
    to->m_DisplayType = from->m_DisplayType;
    to->m_RenderPass = from->m_RenderPass;
    to->m_MenuDrawMode = from->m_MenuDrawMode;
    const auto component = from->m_Components.find(gfx::ModelTranslucentComponent::KIND);
    if (component != from->m_Components.end() && component->second != nullptr) {
        to->setTranslucentOpacity(static_cast<const gfx::ModelTranslucentComponent*>(component->second)->m_Ctrl->m_Opacity);
    }
    if (!to->isPeraChara() || !from->isPeraChara()) {
        return;
    }
    auto* paper = static_cast<gfx::models::PeraChara*>(to);
    const auto* own = static_cast<const gfx::models::PeraChara*>(from);
    paper->m_IsFlipped = own->m_IsFlipped;
    paper->m_ShowsWhiteBack = own->m_ShowsWhiteBack;
    paper->m_UsesWhiteBackValue = own->m_UsesWhiteBackValue;
    paper->m_WhiteBackValue = own->m_WhiteBackValue;
    paper->m_Param0f = own->m_Param0f;
    memcpy(paper->m_YFlipBits, own->m_YFlipBits, sizeof(paper->m_YFlipBits));
}

/** `matrix` turned round. False for one that squeezes everything flat. */
bool Invert(const Mtx43& matrix, Mtx43* inverse) {
    float m[4][3];
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 3; j++) {
            m[i][j] = matrix._m.val[i][j];
        }
    }
    const float a = m[1][1] * m[2][2] - m[1][2] * m[2][1], b = m[1][2] * m[2][0] - m[1][0] * m[2][2],
                c = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    const float whole = m[0][0] * a + m[0][1] * b + m[0][2] * c;
    if (!(fabsf(whole) > 1e-6f)) {
        return false;
    }
    const float r[3][3] = {
        {a / whole, (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / whole, (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / whole},
        {b / whole, (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / whole, (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / whole},
        {c / whole, (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / whole, (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / whole},
    };
    const float* move = m[3];
    *inverse = Mtx43(r[0][0], r[0][1], r[0][2], r[1][0], r[1][1], r[1][2], r[2][0], r[2][1], r[2][2],
                     -(move[0] * r[0][0] + move[1] * r[1][0] + move[2] * r[2][0]),
                     -(move[0] * r[0][1] + move[1] * r[1][1] + move[2] * r[2][1]),
                     -(move[0] * r[0][2] + move[1] * r[1][2] + move[2] * r[2][2]));
    return true;
}

/** Puts the built costume on the figure `shown`, which stands at `place`. False: it doesn't show on what that shows now. */
bool FitTo(Worn& worn, DefaultObj* shown, const nn::util::MatrixRowMajor4x3fType& place);

/** The same on the wearer. */
bool Fit(Worn& worn, Model* wearer, bool isOnStage) {
    if (worn.figure.getModel() == nullptr || !wearer->m_Visible || !wearer->hasCurrentObj()) {
        return false;
    }
    // Only Mario's own models: in some chapters the player is somebody else.
    DefaultObj* shown = wearer->getObj();
    if (!isOnStage && strncmp(shown->m_G3dFile->GetName(), "MAR", 3) != 0) {
        return false;
    }
    wearer->getSrt().update();
    nn::util::MatrixRowMajor4x3fType place = wearer->getSrt().m_WorldMatrix;
#if __has_include("encore/play_as.h")
    const pce_Look look = pce_GetLook(wearer);
    if (look.obj != 0 && GetObj(wearer, look.obj) != nullptr) {
        shown = GetObj(wearer, look.obj);
        place = pce_PlaceLook(look, place);
    }
#endif
    return FitTo(worn, shown, place);
}

bool FitTo(Worn& worn, DefaultObj* shown, const nn::util::MatrixRowMajor4x3fType& place) {
    const Costume& costume = COSTUMES[worn.costume];
    Model* model = worn.figure.getModel();
    const Wearer* fit = nullptr;
    for (const Wearer& known : WEARERS) {
        if (strcmp(known.file, shown->m_G3dFile->GetName()) == 0) {
            fit = &known;
        }
    }
    if (fit == nullptr || (fit->isBowser && costume.isShell)) {
        return false;
    }
    bool isBack = fit->side == Wearer::BACK;
    if (fit->side == Wearer::BY_ANIME) {
        const gfx::ModelAnim* anime = shown->m_AnimSet->getAnime(0);
        isBack = anime != nullptr && strstr(anime->m_Name, "Back") != nullptr;
    }

    // The bone it hangs on.
    const char* const bones[2] = {costume.slot == ON_HAT ? fit->hats[0] : fit->body, costume.slot == ON_HAT ? fit->hats[1] : nullptr};
    int shape = -1;
    for (const char* bone : bones) {
        const int found = bone != nullptr && shape < 0 ? FindShape(shown, bone, strlen(bone)) : -1;
        if (found >= 0 && shown->m_G3dModel.IsBoneVisible(shown->m_G3dModel.GetShape(found)->GetResource())) {
            shape = found;
        }
    }
    if (shape < 0) {
        return false;
    }

    // The pose is the one of the last update, so it is taken together with the place that one had. The place is new.
    Mtx43 inverse;
    if (Invert(Mtx43(shown->m_Srt->m_WorldMatrix._m), &inverse)) {
        const int bone = shown->m_G3dModel.GetShape(shape)->GetResource()->GetBoneIndex();
        const Mtx43 pose(shown->m_G3dModel.GetSkeleton()->GetWorldMtxArray()[bone]._m);
        const bool isOnBowsersShell = fit->isBowser && costume.slot == ON_BODY;
        const bool isInFront = isBack || costume.isInFront || isOnBowsersShell;
        const bool isOther = isBack && GetObj(model, 1) != nullptr;
        const Place& at = isOther && costume.backFile == nullptr ? costume.madePlace : isBack || isOnBowsersShell ? costume.back : costume.front;
        Vec3 move = GetBox(shown, shape).getMiddle();
        move += Vec3(at.x * fit->scale, at.y * fit->scale, isInFront ? IN_FRONT : -IN_FRONT);
        if (costume.slot == ON_HAT) {
            move += Vec3(0.0f, fit->hatY, 0.0f);
        } else {
            // A pair of wings with its middle on his back stays there.
            move += Vec3(at.x > 0.5f || fit->isBowser ? fit->bodyX : 0.0f, fit->bodyY, 0.0f);
        }
        const float scale = at.scale * fit->scale;
        worn.fastened = Mtx43::MakeTranslation(-worn.middles[isOther]) * Mtx43::MakeScale(Vec3(scale, scale, scale * FLAT)) *
                        Mtx43::MakeTranslation(move) * pose * inverse;
        model->m_CurrentObj = isOther;
    }
    DefaultObj* obj = GetObj(model, model->m_CurrentObj);
    if (obj == nullptr) {
        return false;
    }
    CopyPaper(obj, shown);
    worn.figure.setPlace(worn.fastened * Mtx43(place._m));
    return true;
}

void Update(int where, Model* wearer) {
    const int number = portCostumeCurrent() - 1;
    const bool isWanted = wearer != nullptr && portCostumeUnlocked(number) && portCostumeFits(number);
    std::unique_ptr<Worn>& worn = s_Worn[where];
    if (worn != nullptr && (!isWanted || worn->costume != number || worn->figure.isGone() || worn->figure.getHost() != wearer)) {
        worn.reset();
    }
    if (!isWanted) {
        return;
    }
    const Costume& costume = COSTUMES[number];
    if (worn == nullptr) {
        std::vector<std::string> files = {costume.file};
        if (costume.backFile != nullptr) {
            files.push_back(costume.backFile);
        } else if (pce::wardrobe::GetBackPicture(costume.made) != nullptr) {
            files.push_back(BOO_FILE);
        }
        worn.reset(new Worn{number, {wearer, files, where == IN_BATTLE}, {NOWHERE, NOWHERE}, Mtx43::Identity()});
    }
    if (worn->figure.build()) {
        const char* const pieces[2] = {costume.pieces, costume.backPieces != nullptr ? costume.backPieces : BOO_PIECE};
        for (size_t i = 0; i < 2; i++) {
            if (DefaultObj* obj = GetObj(worn->figure.getModel(), i)) {
                worn->middles[i] = ShowPieces(obj, pieces[i]);
                const auto made = i == 1 ? pce::wardrobe::GetBackPicture(costume.made) : nullptr;
                if (made != nullptr) {
                    linked::SetTexture(obj, BOO_PICTURE, *made);
                } else {
                    ChangePicture(obj, BOO_PICTURE, BOO_QUIET);
                }
            }
        }
    }
    worn->figure.show(Fit(*worn, wearer, where == ON_STAGE));
}

std::unique_ptr<Worn> s_WornInMenu;

/** Mario on the Start menu's first page, or who is played: only a render object in the menus' scene. */
void UpdateMenu() {
    const int number = portCostumeCurrent() - 1;
    gfx::SceneObj* scene = nullptr;
    DefaultObj* const hero = pce_GetMenuHero(&scene);
    const bool isWanted = hero != nullptr && portCostumeUnlocked(number) && portCostumeFits(number);
    if (s_WornInMenu != nullptr && (!isWanted || s_WornInMenu->costume != number)) {
        s_WornInMenu.reset();
    }
    if (!isWanted) {
        return;
    }
    const Costume& costume = COSTUMES[number];
    if (s_WornInMenu == nullptr) {
        s_WornInMenu.reset(new Worn{number, {scene, std::vector<std::string>{costume.file}}, {NOWHERE, NOWHERE}, Mtx43::Identity()});
    }
    if (s_WornInMenu->figure.build()) {
        if (DefaultObj* const obj = GetObj(s_WornInMenu->figure.getModel(), 0)) {
            s_WornInMenu->middles[0] = ShowPieces(obj, costume.pieces);
            ChangePicture(obj, BOO_PICTURE, BOO_QUIET);
        }
    }
    s_WornInMenu->figure.show(s_WornInMenu->figure.getModel() != nullptr && FitTo(*s_WornInMenu, hero, hero->m_Srt->m_WorldMatrix));
}

Model* GetFieldMario() {
    auto* player = GetPlayer();
    return player != nullptr ? player->m_ModelLoads.m_Model.get() : nullptr;
}

Model* GetBattleMario() {
    wld::btl::BattleWork* work = wld::btl::g_BattleWork;
    wld::btl::unit::BTLUNIT* mario = work != nullptr && work->m_Active ? work->getMario() : nullptr;
    wld::btl::unit::UNITPARTS* body = mario != nullptr ? mario->findBodyParts() : nullptr;
    wld::btl::unit::Model* model = body != nullptr ? body->m_Model.get() : nullptr;
    return model != nullptr ? model->m_ModelLoads.m_Model.get() : nullptr;
}

/** Says when a tattle has brought a costume. */
EachFrame s_News([] {
    static PortCostumeNews s_Known = {0, -2, 0};
    static int s_Frame = 0;
    if (++s_Frame % 30 == 0) {
        // The number of the file stands for how often one was loaded: what another file had is no news.
        const auto* pouch = save::g_Manager != nullptr ? save::g_Manager->m_Pouch : nullptr;
        portCostumeNews(&s_Known, IsInGame(), IsFieldFree(), pouch != nullptr ? pouch->m_Slot : -1);
    }
});

}  // namespace

void pce_UpdateCostumes() {
    Update(IN_FIELD, GetFieldMario());
    Update(IN_BATTLE, GetBattleMario());
    Update(ON_STAGE, pce::wardrobe::GetPlayerOnStage());
    UpdateMenu();
}

void pce_ForgetMenuHero() {
    s_WornInMenu.reset();
    pce_ForgetMenuPaper();
}

extern "C" {

int portCostumeUnlocked(int i) {
    if (i < 0 || i >= COSTUME_COUNT || !IsInGame() || pouch::g_Switch == nullptr) {
        return 0;
    }
    if (getenv("TTYD_COSTUMES_ALL") != nullptr) {
        return 1;
    }
    for (const char* kind : COSTUMES[i].tattles) {
        if (kind != nullptr && pouch::g_Switch->getGswf(("GSWF_BTL_MONOSIRI_UNITKIND_ENEMY_" + std::string(kind)).c_str())) {
            return 1;
        }
    }
    return 0;
}

int portCostumeFits(int i) { return i >= 0 && i < COSTUME_COUNT && !(COSTUMES[i].isShell && portPlayAs() == PORT_PLAY_AS_BOWSER); }

}  // extern "C"
