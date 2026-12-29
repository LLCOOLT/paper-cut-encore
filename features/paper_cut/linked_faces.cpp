// The faces of the friends who stand in the partners' places (linked_members.h): in the status bar, on the partners' wheel and,
// as whole figures, on the Start menu's Party tab.
//
// The bar and the wheel have one icon model for all partners, whose animation picks the picture. For a friend the animation is
// taken off and a picture made from his own game's put there. On the Party tab he is a sheet of paper on the same place of the
// layout as the partner, whose own pieces are hidden. The look of a character pack (character_packs.h) stands there in the same
// ways, also for Mario.
#include <stdlib.h>
#include <string.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "brothers/brothers.h"
#include "character_packs.h"
#include "encore/linked.h"
#include "encore/pilot_battle.h"
#include "framework/kit.h"
#include "game_pictures.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "gfx/scene_obj.h"
#include "linked_face_icon.h"
#include "linked_figure.h"
#include "linked_members.h"
#include "linked_paper_look.h"
#include "port/superluigi.h"
#include "linked_paper.h"
#include "port/char_pack.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/pm64_partner_rows.h"
#include "port/pixl.h"
#include "port/spm.h"
#include "pouch/pouch.h"
#include "ui/hud/hud.h"
#include "ui/hud/win_model.h"
#include "ui/layer.h"
#include "ui/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"

namespace linked {

namespace {

const int SIZE = FACE_SIZE;  // of a face, in pixels
const int PACK_FIRST = 10000;  // a character pack in the place of a friend's number

// ---- The faces ----

unsigned Read32(const uint8_t* p) { return unsigned(p[0]) << 24 | unsigned(p[1]) << 16 | unsigned(p[2]) << 8 | p[3]; }

/** The Pixl's icon in his game's menus, 64 by 64 at most. */
bool ReadPixlIcon(int pixl, uint8_t* rgba, int* width, int* height) {
    static const short NUMBERS[] = {151, 152, 153, 154, 159, 162, 155, 158, 156, 160, 161, 157, 151};
    static uint8_t* s_File = nullptr;
    static size_t s_Size = 0;
    if (s_File == nullptr) {
        s_File = static_cast<uint8_t*>(portSpmLoad("wicon.tpl", 4u << 20, &s_Size));
    }
    const unsigned number = NUMBERS[pixl - 1], RGB5A3 = 5;
    if (s_File == nullptr || s_Size < 12 || Read32(s_File) != 0x0020af30u || number >= Read32(s_File + 4)) {
        return false;
    }
    const size_t entry = size_t(Read32(s_File + 8)) + number * 8;
    const size_t head = entry + 8 <= s_Size ? Read32(s_File + entry) : s_Size;
    if (head + 12 > s_Size) {
        return false;
    }
    *height = s_File[head] << 8 | s_File[head + 1];
    *width = s_File[head + 2] << 8 | s_File[head + 3];
    const size_t data = Read32(s_File + head + 8);
    if (*width <= 0 || *height <= 0 || *width > 64 || *height > 64 || Read32(s_File + head + 4) != RGB5A3 || data >= s_Size ||
        s_Size - data < size_t((*width + 3) / 4 * 4) * ((*height + 3) / 4 * 4) * 2) {
        return false;
    }
    return portPm64DecodeTexture(s_File + data, RGB5A3, *width, *height, rgba) != 0;
}

/** A part of one of Luigi's partners: a picture of his model, and where its upper left corner lies. */
struct Part {
    const char* name;
    short left, top;
};
struct LuigisPartner {
    const char* file;
    short width, height;
    float tall;  // in the lengths of a character
    Part parts[9];
};
// The game has no icon of them, but the pieces of paper that they are made of: laid on each other from back to front.
const LuigisPartner LUIGIS[] = {
    {"GESK", 326, 372, 4.2f, {{"Body.001", 0, 0}}},
    {"BOMC", 236, 286, 3.4f,
     {{"Stem.001", 92, 0}, {"FootR", 112, 178}, {"Body", 10, 46}, {"FootL.001", 14, 166}, {"EyeL.001", 42, 112}, {"EyeR.001", 88, 112}}},
    {"METT", 260, 280, 3.6f,
     {{"Wrench.001", 118, 0}, {"Hand_B.001", 150, 206}, {"Body_A", 58, 120}, {"Body_B", 56, 74}, {"Face.001", 0, 112}, {"Eye_B", 22, 142},
      {"Eye_A.001", 18, 146}, {"Hand_A.001", 42, 208}}},
    {"RKG", 250, 276, 4.0f, {{"Petals.001", 0, 0}, {"Face.001", 62, 54}, {"EyeL.001", 76, 96}, {"EyeR.001", 116, 96}, {"Mouth.001", 97, 136}}},
    {"SKR", 234, 250, 3.2f, {{"Body.001", 0, 0}, {"EyeL.001", 26, 118}, {"EyeR.001", 100, 122}, {"Nose_B", 56, 146}, {"Nose_A.001", 56, 146}}},
};

/** Null for others, and when the file lacks a part. */
const LuigisPartner* PutTogether(int member, std::vector<uint8_t>* rgba) {
    const int number = member - PORT_MEMBER_LUIGI_FIRST;
    if (number + 1 == PORT_SL_FRIEND_PATTY) {
        static LuigisPartner s_Patty = {};  // his figure as he stands
        float pixel = 0.0f;
        Figure* const figure = GetPatty();
        const auto image = figure != nullptr ? figure->GetImage(FindPaperAnim(figure, DOING_IDLE), 0.0f, View(), &pixel) : nullptr;
        if (image == nullptr) {
            return nullptr;
        }
        *rgba = image->rgba;
        s_Patty.width = static_cast<short>(image->width), s_Patty.height = static_cast<short>(image->height);
        s_Patty.tall = image->height * pixel * PAPER_SIZE;
        return &s_Patty;
    }
    if (number < 0 || number >= static_cast<int>(sizeof(LUIGIS) / sizeof(LUIGIS[0]))) {
        return nullptr;
    }
    const LuigisPartner& one = LUIGIS[number];
    rgba->assign(static_cast<size_t>(one.width) * one.height * 4, 0);
    for (const Part& part : one.parts) {
        if (part.name == nullptr) {
            break;
        }
        int width = 0, height = 0;
        const std::string name = std::string("/character/pera/") + one.file + "/" + part.name;
        const auto pixels = pce::paper_cut::GetIconByName(name.c_str(), 512, &width, &height);
        if (pixels == nullptr) {
            return nullptr;
        }
        for (int y = 0; y < height && part.top + y < one.height; y++) {
            for (int x = 0; x < width && part.left + x < one.width; x++) {
                const uint8_t* const from = &(*pixels)[(static_cast<size_t>(y) * width + x) * 4];
                uint8_t* const to = &(*rgba)[(static_cast<size_t>(part.top + y) * one.width + part.left + x) * 4];
                const int over = from[3] * 255, under = to[3] * (255 - from[3]), all = over + under;
                for (int i = 0; i < 3 && all > 0; i++) {
                    to[i] = static_cast<uint8_t>((from[i] * over + to[i] * under + all / 2) / all);
                }
                to[3] = static_cast<uint8_t>((all + 127) / 255);
            }
        }
    }
    return &one;
}

bool MakeFace(int member, bool isGlad, uint8_t* rgba) {
    if (member >= PACK_FIRST) {
        std::vector<uint8_t> face;
        if (isGlad || !ReadPackFace(member - PACK_FIRST, &face)) {
            return false;
        }
        memcpy(rgba, face.data(), face.size());
        return true;
    }
    if (member < PORT_MEMBER_PIXL_FIRST) {
        return portPm64StickerFaceOf(member - PORT_MEMBER_PM64_FIRST + 1, isGlad, SIZE, rgba) != 0;
    }
    if (member >= PORT_MEMBER_LUIGI_FIRST) {
        std::vector<uint8_t> whole;
        const LuigisPartner* const one = PutTogether(member, &whole);
        return one != nullptr && portStickerFromPicture(whole.data(), one->width, one->height, SIZE, rgba) != 0;
    }
    uint8_t icon[64 * 64 * 4];
    int width = 0, height = 0;
    const int pixl = member - PORT_MEMBER_PIXL_FIRST + 1;
    if (!ReadPixlIcon(pixl, icon, &width, &height)) {
        return false;
    }
    if (pixl == PIXL_TIPTRON) {  // (he has none of his own: Tippi's, of metal)
        for (int i = 0; i < width * height; i++) {
            uint8_t* const p = icon + i * 4;
            const int light = (p[0] * 3 + p[1] * 6 + p[2]) / 10;
            p[0] = p[1] = static_cast<uint8_t>(light * 9 / 10);
            p[2] = static_cast<uint8_t>(light < 235 ? light + 20 : 255);
        }
    }
    return portStickerFromPicture(icon, width, height, SIZE, rgba) != 0;
}

/** Null when he has none. They are kept as long as the same games are linked. */
std::shared_ptr<const Picture> GetFace(int member, bool isGlad) {
    static std::map<int, std::shared_ptr<const Picture>>& s_Faces = *new std::map<int, std::shared_ptr<const Picture>>;
    static unsigned s_Generation = portPm64Generation();
    if (s_Generation != portPm64Generation()) {
        s_Generation = portPm64Generation();
        s_Faces.clear();
    }
    const auto known = s_Faces.find(member * 2 + isGlad);
    if (known != s_Faces.end()) {
        return known->second;
    }
    std::vector<uint8_t> rgba(SIZE * SIZE * 4);
    std::shared_ptr<const Picture> face;
    if (MakeFace(member, isGlad, rgba.data())) {
        face = MakePicture(rgba.data(), SIZE, SIZE, 0.0f, 0.0f, 1.0f, false);
    }
    if (face == nullptr && member - PORT_MEMBER_LUIGI_FIRST + 1 == PORT_SL_FRIEND_PATTY) {
        return nullptr;  // (his figure is still being read)
    }
    s_Faces[member * 2 + isGlad] = face;
    return face;
}

/** Whoever has a picture of his own there. Place 0 is Mario's. */
int GetFriend(int place) {
    if (const int pack = GetWornPack(place); pack >= 0) {
        return PACK_FIRST + pack;
    }
    const int member = place >= 1 && place < pouch::PARTY_COUNT ? GetWorn(place) : 0;
    return member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_COUNT ? member : 0;
}

/** An icon model that shows a friend. */
struct Icon {
    ui::BindModel* model = nullptr;
    int member = 0;
};

/** True while the friend's face is there. `begins`: the partner's own animation, for when she is back. */
bool PutFace(Icon* icon, ui::Layer& layer, const char* part, int channel, const char* begins, int member) {
    ui::BindModel* const model = layer.findPartModel(part);
    if (model == nullptr) {
        *icon = Icon();
        return false;
    }
    if (icon->model != model) {
        icon->model = model;
        icon->member = 0;
    }
    const std::shared_ptr<const Picture> face = member != 0 ? GetFace(member, false) : nullptr;
    if (face == nullptr) {
        if (icon->member != 0) {
            layer.playPartAnim(part, begins, channel, true, false, true);
            icon->member = 0;
        }
        return false;
    }
    if (icon->member != member || model->m_Obj->m_AnimSet->m_Anims[channel].get() != nullptr) {
        layer.removeAnime(part, channel);
        SetMaterialTextures(model->m_Obj, "Mt_Icon", *face);
        if (const std::shared_ptr<const Picture> glad = GetFace(member, true)) {
            SetMaterialTextures(model->m_Obj, "Mt_Icon_Smile", *glad);
        }
        icon->member = member;
    }
    return true;
}

}  // namespace

bool ReadFace(int member, std::vector<uint8_t>* rgba) {
    rgba->assign(SIZE * SIZE * 4, 0);
    return member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_COUNT && MakeFace(member, false, rgba->data());
}

bool PutFigureOnIcon(gfx::models::DefaultObj* icon, Figure& figure, int anim) {
    static std::map<std::pair<const Figure*, int>, std::shared_ptr<const Picture>>& s_Pictures =
        *new std::map<std::pair<const Figure*, int>, std::shared_ptr<const Picture>>;
    if (icon == nullptr || !figure.IsReady()) {
        return false;
    }
    std::shared_ptr<const Picture>& picture = s_Pictures[{&figure, anim}];
    if (picture == nullptr) {
        float pixel;
        const std::shared_ptr<const SpriteImage> image = figure.GetImage(std::max(anim, 0), 0.0f, View(), &pixel);
        std::vector<uint8_t> rgba(SIZE * SIZE * 4);
        if (image == nullptr || portStickerFromPictureFill(image->rgba.data(), image->width, image->height, SIZE, 0.84f, rgba.data()) == 0) {
            return false;
        }
        picture = MakePicture(rgba.data(), SIZE, SIZE, 0.0f, 0.0f, 1.0f, false);
    }
    if (picture == nullptr) {
        return false;
    }
    SetMaterialTextures(icon, "Mt_Icon", *picture);
    return true;
}
bool PutFaceOnIcon(gfx::models::DefaultObj* icon, int member) {
    const std::shared_ptr<const Picture> face = member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_COUNT ? GetFace(member, false) : nullptr;
    if (icon == nullptr || face == nullptr) {
        return false;
    }
    SetMaterialTextures(icon, "Mt_Icon", *face);
    return true;
}

bool PutSpriteOnIcon(gfx::models::DefaultObj* icon, int sprite, int palette, int row) {
    static std::map<std::vector<int>, std::shared_ptr<const Picture>>& s_Pictures = *new std::map<std::vector<int>, std::shared_ptr<const Picture>>;
    if (icon == nullptr || portPm64Linked() == PM64_NONE) {
        return false;
    }
    const std::vector<int> key = {static_cast<int>(portPm64Generation()), sprite, palette, row};
    auto known = s_Pictures.find(key);
    if (known == s_Pictures.end()) {
        std::shared_ptr<const Picture> picture;
        const Pm64Sprite* const its = portPm64NpcSprite(sprite);
        if (its != nullptr && row >= 0 && row < portPm64SpriteAnimCount(its)) {
            Pm64Anim anim = {};
            portPm64AnimStart(&anim, its, row);
            for (int i = 0; i < anim.count; i++) {
                anim.part[i].palette = palette >= 0 && anim.part[i].palette < 0 ? palette : anim.part[i].palette;
            }
            SpriteImage image;
            std::vector<uint8_t> rgba(SIZE * SIZE * 4);
            if (ComposeSprite(anim, false, &image) && portStickerFromPictureFill(image.rgba.data(), image.width, image.height, SIZE, 0.84f, rgba.data()) != 0) {
                picture = MakePicture(rgba.data(), SIZE, SIZE, 0.0f, 0.0f, 1.0f, false);
            }
        }
        known = s_Pictures.emplace(key, picture).first;
    }
    if (known->second == nullptr) {
        return false;
    }
    SetMaterialTextures(icon, "Mt_Icon", *known->second);
    return true;
}

namespace {

// ---- The Party tab ----

/** One who is shown there instead of the partner. */
struct MenuFriend {
    ui::Layer layer;
    PaperPiece paper;
    Pm64Anim anim = {};
    int member = 0;
    float frame = 0.0f;
    bool isWalking = false, isUsed = false;
    std::vector<bool> wereShown;
};
MenuFriend* s_MenuFriends = nullptr;  // by place, Mario's first; never deleted, as the menu's own

/** The pieces of the partner herself. */
void ShowOwn(MenuFriend* one, ui::Layer& own, bool isShown) {
    if (own.m_Model == nullptr) {
        one->wereShown.clear();
        return;
    }
    auto& shapes = own.m_Model->m_Obj->m_Shapes;
    if (isShown) {
        for (size_t i = 0; i < one->wereShown.size() && i < shapes.size(); i++) {
            shapes[i]->m_Visible = one->wereShown[i];
        }
        one->wereShown.clear();
        return;
    }
    if (one->wereShown.empty()) {
        for (const auto& shape : shapes) {
            one->wereShown.push_back(shape->m_Visible);
        }
    }
    for (const auto& shape : shapes) {
        shape->m_Visible = false;
    }
}

std::shared_ptr<const Picture> GetMenuPicture(MenuFriend* one, int place, int member, bool isWalking) {
    const bool isNew = one->member != member || one->isWalking != isWalking;
    one->member = member;
    one->isWalking = isWalking;
    if (member >= PACK_FIRST) {
        one->frame = isNew ? 0.0f : one->frame + 2.0f;  // (its motions count 60 in a second)
        return GetPackMenuPicture(member - PACK_FIRST, place, isWalking, one->frame);
    }
    if (member >= PORT_MEMBER_LUIGI_FIRST) {
        static std::map<int, std::shared_ptr<const Picture>>& s_Whole = *new std::map<int, std::shared_ptr<const Picture>>;
        const auto known = s_Whole.find(member);
        if (known != s_Whole.end()) {
            return known->second;
        }
        std::vector<uint8_t> whole;
        const LuigisPartner* const him = PutTogether(member, &whole);
        const std::shared_ptr<const Picture> picture =
            him != nullptr ? MakePicture(whole.data(), him->width, him->height, him->width * 0.5f, 0.0f, him->tall / him->height, true) : nullptr;
        if (picture != nullptr || member - PORT_MEMBER_LUIGI_FIRST + 1 != PORT_SL_FRIEND_PATTY) {
            s_Whole[member] = picture;
        }
        return picture;
    }
    if (member < PORT_MEMBER_PIXL_FIRST) {
        const int partner = member - PORT_MEMBER_PM64_FIRST + 1;
        const Pm64Sprite* const sprite = portPm64NpcSprite(gPm64PartnerWho[partner].sprite);
        if (sprite == nullptr) {
            return nullptr;
        }
        if (isNew) {
            portPm64AnimStart(&one->anim, sprite, gPm64PartnerAnims[partner][0][isWalking ? A_WALK : A_IDLE]);
        } else {
            portPm64AnimStep(&one->anim, 1.0f);
        }
        return GetSpritePicture(one->anim);
    }
    const int pixl = member - PORT_MEMBER_PIXL_FIRST + 1;
    Figure& figure = Figure::GetSpm(gPortPixlHosts[pixl - 1].file);
    if (!figure.IsReady()) {
        return nullptr;
    }
    int anim = figure.FindAnim(isWalking ? "W_1" : pixl == PIXL_TIPPI || pixl == PIXL_TIPTRON ? "S_2" : "S_1");
    if (anim < 0) {
        anim = figure.FindAnim("S_1");
    }
    if (anim < 0) {
        return nullptr;
    }
    one->frame = isNew ? 0.0f : one->frame + PORT_SPM_PIXL_LOOP_RATE;
    return figure.GetPicture(anim, one->frame, GetPixlView(&figure, pixl));
}

void UpdateMenu() {
    if (s_MenuFriends == nullptr) {
        return;
    }
    for (int place = 0; place < pouch::PARTY_COUNT; place++) {
        MenuFriend& one = s_MenuFriends[place];
        ui::Layer& own = place == 0 ? ui::hud::g_WinModel.m_MarioChr : ui::hud::g_WinModel.m_PartyChrs[place];
        if (!one.isUsed || own.m_Model == nullptr) {
            continue;
        }
        const int member = GetFriend(place);
        const gfx::ModelAnim* const anim = own.m_Model->m_Obj->m_AnimSet->m_Anims[0].get();
        const bool isWalking = anim != nullptr && strstr(anim->m_Name, "Walk") != nullptr;
        const std::shared_ptr<const Picture> picture = member != 0 && one.layer.m_Model != nullptr ? GetMenuPicture(&one, place, member, isWalking) : nullptr;
        math::Vec3 scale, move;
        if (picture == nullptr || !one.paper.Put(one.layer.m_Model->m_Obj, picture, &scale, &move)) {
            if (one.layer.m_Model != nullptr) {
                one.layer.hide();
            }
            if (!one.wereShown.empty()) {
                ShowOwn(&one, own, true);
            }
            continue;
        }
        ShowOwn(&one, own, false);
        one.layer.m_Model->m_Scale = float32x4_t{scale.get_x(), scale.get_y(), scale.get_z(), 0.0f};
        one.layer.m_Model->m_Translate = float32x4_t{move.get_x(), move.get_y(), move.get_z(), 0.0f};
        if (own.isShown()) {
            one.layer.show();
        } else {
            one.layer.hide();
        }
    }
}

// ---- The frame ----

void UpdateBar() {
    static Icon s_Icon, s_Marios;
    ui::Layer* const status = ui::g_Manager != nullptr ? ui::g_Manager->findBind("Info_Status") : nullptr;
    if (status == nullptr || status->m_Parts.empty() || pouch::g_PouchData == nullptr) {
        s_Icon = s_Marios = Icon();
        return;
    }
    if (!pce::brothers::IsLuigiActive()) {  // (his head is there then: hud_size/more_bars.cpp)
        const bool isMario = pouch::g_PouchData->side == pouch::SIDE_MARIO;
        PutFace(&s_Marios, *status, "Lct_Hp_MAR", 2, "Unit_Status_Hp_Icon", isMario ? GetFriend(0) : 0);
    }
    int place = pouch::g_PouchData->followingParty;
    if (pce_IsBattleOn()) {
        const wld::btl::unit::BTLUNIT* const party = wld::btl::g_BattleWork->getParty();
        place = party != nullptr ? wld::btl::g_BattleWork->getPartyId(party->m_Kind) : 0;
    }
    PutFace(&s_Icon, *status, "Lct_Hp_Party", 2, "Unit_Status_Hp_Icon", GetFriend(place));
}

pce::features::EachFrame s_Frame([] {
    UpdateBar();
    UpdateMenu();
});

}  // namespace

}  // namespace linked

void pce_PutWheelFace(ui::Layer& layer, const char* part, s32 place) {
    static linked::Icon s_Icons[pouch::PARTY_COUNT];
    if (place >= 1 && place < pouch::PARTY_COUNT &&
        !linked::PutFace(&s_Icons[place], layer, part, 0, "Info_PartyChange_Icon_Type", linked::GetFriend(place)) &&
        s_Icons[place].member == 0) {
        // The partner's own picture again, as the wheel sets it when it opens.
        const u8 color = pouch::g_PouchData->party[place].color;
        layer.setPartAnimFrame(part, 0, static_cast<f32>(place == pouch::PARTY_YOSHI && color != 0 ? color + 6 : place - 1));
    }
}

void pce_OpenMenuFriends(ui::Layer& menu, ui::SceneNode* root, gfx::SceneObj* scene) {
    using namespace linked;
    if (!HasPm64Partners() && !HasPixls() && !HasLuigisPartners() && portCharPackCount() == 0) {
        return;
    }
    if (s_MenuFriends == nullptr) {
        s_MenuFriends = new MenuFriend[pouch::PARTY_COUNT];
    }
    for (int place = 0; place < pouch::PARTY_COUNT; place++) {
        MenuFriend& one = s_MenuFriends[place];
        one.wereShown.clear();
        one.paper = PaperPiece();
        one.member = 0;
        one.isUsed = true;
        one.layer.setup("Menu_Chr_Mario", root, scene, false);
        if (place == 0) {
            ui::hud::g_WinModel.m_Menus[ui::hud::WIN_MENU_MARIO].attach("Lct_MAR", &one.layer);
        } else {
            menu.attach(ui::hud::g_WinPartyLocators[place], &one.layer);
        }
        ui::Layer* const layer = &one.layer;
        layer->setOnLoaded([layer] {
            layer->hide();
            layer->m_Model->m_Obj->m_MenuDrawMode = gfx::models::DefaultObj::MENU_DRAW_MODE;
        });
    }
}

void pce_CloseMenuFriends() {
    using namespace linked;
    for (int place = 0; s_MenuFriends != nullptr && place < pouch::PARTY_COUNT; place++) {
        if (s_MenuFriends[place].isUsed) {
            s_MenuFriends[place].layer.finalize();
            s_MenuFriends[place].isUsed = false;
        }
    }
}

bool pce_IsMenuFriend(const ui::Layer* layer) {
    for (int place = 0; linked::s_MenuFriends != nullptr && place < pouch::PARTY_COUNT; place++) {
        if (layer == &linked::s_MenuFriends[place].layer) {
            return true;
        }
    }
    return false;
}
