// Paper Mario 64's partners and the Pixls in the places of Mario's partners: how they look on the field and in battle. Who stands where is
// linked_members.cpp; their moves are their own (gc_moves.cpp), and what those do to their
// look is drawn here. What they do on the field is linked_field.cpp's.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#include "port/play_as_text.h"
#include "port/superluigi.h"
#include "../gc_scripts/pm64_host.h"
#include "coop/coop.h"
#include "framework/kit.h"
#include "linked_field.h"
#include "linked_figure.h"
#include "linked_members.h"
#include "linked_paper_look.h"
#include "linked_sprite.h"
#include "linked_time.h"
#include "port/pixl.h"
#include "pouch/pouch.h"
#include "port/pm64_partner_rows.h"
#include "port/spm.h"
#include "math/angle.h"
#include "wld/base/model.h"
#include "wld/cam/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace linked {

int GetBattleRow(Doing doing) {
    switch (doing) {
        case DOING_TIRED: return B_LOW;
        case DOING_DEAD: return B_KO;
        case DOING_STILL: return B_STILL;
        case DOING_SLEEP: return B_SLEEP;
        case DOING_DIZZY: return B_DIZZY;
        case DOING_GUARD: return B_GUARD;
        case DOING_APPEAL: return B_APPEAL;
        case DOING_ITEM: return B_ITEM;
        case DOING_BURN: return B_BURNHURT;
        default: return static_cast<int>(doing);
    }
}

View GetPixlView(Figure* figure, int pixl) {
    View view;
    if (pixl == PIXL_TIPPI || pixl == PIXL_TIPTRON) {
        // A butterfly in the round, not paper: turned so that her wings are seen.
        view.turn = 220.0f;
        view.tip = 30.0f;
    }
    // He floats: his middle this high at least.
    float bottom, top;
    figure->GetHeights(&bottom, &top);
    view.lift = std::max(0.0f, 17.0f - (bottom + top) * 0.5f);
    return view;
}

namespace {

using wld::btl::g_BattleWork;

int GetFieldRow(Doing doing) {
    // The first ones are in one order with the table.
    switch (doing) {
        case DOING_TIRED: case DOING_DEAD: case DOING_BURN: return A_HURT;
        case DOING_APPEAL: case DOING_ITEM: return A_GLAD;
        case DOING_STILL: case DOING_SLEEP: case DOING_DIZZY: case DOING_GUARD: return A_IDLE;
        default: return static_cast<int>(doing);
    }
}

static_assert(static_cast<int>(A_MOVE) == DOING_ACT && static_cast<int>(B_MOVE) == DOING_ACT && static_cast<int>(A_TALK) == DOING_TALK,
              "the tables' order");

/** The Pixl's animation for what the partner does: the first of these that his model has. */
int FindPixlAnim(Figure* figure, int pixl, Doing doing) {
    static const char* const NAMES[][3] = {
        {"S_1"},        {"W_1"},        {"R_1", "W_1"}, {"W_1"},        {"W_1"},        {"T_1"}, {"S_1"}, {"O_2", "T_1"}, {"A_1", "O_1", "W_1"},
        {"S_1"},        {"S_1"},        {"S_1"},        {"N_1", "S_1"}, {"S_1"},        {"S_1"}, {"O_2", "T_1"}, {"T_1"}, {"S_1"},
    };
    static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == DOING_BURN + 1, "one for each");
    if (doing == DOING_IDLE && (pixl == PIXL_TIPPI || pixl == PIXL_TIPTRON)) {
        // (her S_1 holds the wings still)
        const int hover = figure->FindAnim("S_2");
        if (hover >= 0) {
            return hover;
        }
    }
    for (const char* const name : NAMES[doing]) {
        const int anim = name != nullptr ? figure->FindAnim(name) : -1;
        if (anim >= 0) {
            return anim;
        }
        if (doing == DOING_ACT) {
            // Their own moves have names like "A_1B".
            for (int i = 0; i < figure->GetAnimCount(); i++) {
                if (strncmp(figure->GetAnimName(i), "A_", 2) == 0) {
                    return i;
                }
            }
        }
    }
    return figure->FindAnim("S_1");
}

const float LENGTH = 4.0f / 21.8f;  // one of the GameCube game's lengths in the characters' own (linked_figure.cpp)

/** The letters by which Paper Cut's own table names what the partner does (his poses there: "PNK_S_1"). */
const char* GetPoseName(Doing doing) {
    switch (doing) {
        case DOING_WALK: return "W_1";
        case DOING_RUN: return "R_1";
        case DOING_JUMP: return "J_1A";
        case DOING_FALL: return "J_1B";
        case DOING_TALK: return "T_1";
        case DOING_HURT: case DOING_BURN: return "D_1";
        case DOING_GLAD: case DOING_APPEAL: case DOING_ITEM: return "Y_1";
        case DOING_ACT: return "A_1";
        case DOING_SLEEP: return "N_1";
        default: return "S_1";
    }
}

/**
 * The picture as a move turns, stretches and shifts it: Paper Cut's transform over the model, whose lengths are the GameCube game's. Turned
 * in the picture's plane; round the upright axis the figure itself is drawn turned (`view`).
 */
std::shared_ptr<const Picture> Transform(Figure* figure, int anim, float frame, const View& view, const float mtx[3][4]) {
    const auto plain = figure->GetPicture(anim, frame, view);
    if (plain == nullptr) {
        return nullptr;
    }
    const float unit = LENGTH;
    std::shared_ptr<const Picture> picture = plain;
    if (fabsf(mtx[0][1]) > 0.02f || fabsf(mtx[1][0]) > 0.02f) {
        // Rolled: every pixel of the new picture looks up where it was.
        float pixel = 0.0f;
        const auto image = figure->GetImage(anim, frame, view, &pixel);
        const float det = mtx[0][0] * mtx[1][1] - mtx[0][1] * mtx[1][0];
        if (image == nullptr || fabsf(det) < 1e-4f) {
            return nullptr;
        }
        const float middle = image->footY + view.lift * unit / pixel;  // the model's own zero, from the lower edge
        const float reach = std::max(std::max(image->footX, image->width - image->footX), std::max(middle, image->height - middle));
        const float grow = std::max(hypotf(mtx[0][0], mtx[1][0]), hypotf(mtx[0][1], mtx[1][1]));
        const int half = std::min(static_cast<int>(reach * 1.42f * std::max(grow, 0.1f)) + 2, 1024), size = 2 * half;
        std::vector<uint8_t> rgba(static_cast<size_t>(size) * size * 4);
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                const float toX = x + 0.5f - half, toY = half - y - 0.5f;
                const float fromX = (mtx[1][1] * toX - mtx[0][1] * toY) / det + image->footX;
                const float fromY = image->height - ((mtx[0][0] * toY - mtx[1][0] * toX) / det + middle);
                const int px = static_cast<int>(floorf(fromX)), py = static_cast<int>(floorf(fromY));
                if (px >= 0 && py >= 0 && px < image->width && py < image->height) {
                    memcpy(&rgba[(static_cast<size_t>(y) * size + x) * 4], &image->rgba[(static_cast<size_t>(py) * image->width + px) * 4], 4);
                }
            }
        }
        picture = MakePicture(rgba.data(), size, size, half, half - view.lift * unit / pixel, pixel, false);
        if (picture == nullptr) {
            return nullptr;
        }
    }
    auto moved = std::make_shared<Picture>(*picture);
    const float lift = view.lift * unit;
    if (picture == plain) {
        moved->left *= mtx[0][0], moved->right *= mtx[0][0];
        moved->bottom = lift + (moved->bottom - lift) * mtx[1][1];
        moved->top = lift + (moved->top - lift) * mtx[1][1];
    }
    moved->left += mtx[0][3] * unit, moved->right += mtx[0][3] * unit;
    moved->bottom += mtx[1][3] * unit, moved->top += mtx[1][3] * unit;
    return moved;
}

/** A Pixl in battle, with what his moves put on him. */
class Fighter {
public:
    Fighter() : m_StandIn(true) {}

    /** False: Paper Cut's tables have nothing for this moment, and he looks as on the field. */
    bool Update(wld::base::Model* model, Figure* figure, int place, Doing doing, View view) {
        const char* name = nullptr;
        int fx = 0, isOwn = 0;
        if (model == nullptr || pixlAnimFor(place, 1, GetPoseName(doing), &name, &fx, &isOwn) == 0) {
            Leave(model);
            return false;
        }
        const int anim = figure->FindAnim(name);
        if (anim < 0) {
            Leave(model);
            return false;
        }
        if (m_Anim != anim || m_Figure != figure) {
            m_Anim = anim;
            m_Figure = figure;
            m_Frame = 0.0f;
        } else {
            m_Frame += (isOwn != 0 ? 1.0f : PORT_SPM_PIXL_LOOP_RATE) * GetTimeStep();
        }
        if (isOwn == 2 && m_Frame >= figure->GetLength(anim)) {
            m_Frame = std::max(figure->GetLength(anim) - 0.1f, 0.0f);
            pixlAnimEnded(place, 1);
        }
        float mtx[3][4];
        if (pixlLookMtx(place, 1, fx, mtx) != 0) {
            // (a turn round the upright axis alone is left of the matrix as this)
            const float width = hypotf(mtx[0][0], mtx[2][0]);
            if (fabsf(mtx[2][0]) > 0.02f && width > 0.01f) {
                view.turn += atan2f(-mtx[2][0], mtx[0][0]) * 57.29578f;
                mtx[0][0] = width;
            }
            m_StandIn.Update(model, Transform(figure, anim, m_Frame, view, mtx));
        } else {
            m_StandIn.Update(model, figure->GetPicture(anim, m_Frame, view));
        }
        m_IsShown = true;
        return true;
    }
    void Leave(wld::base::Model* model) {
        if (m_IsShown) {
            m_StandIn.Update(model, nullptr);
            m_IsShown = false;
        }
    }

private:
    StandIn m_StandIn;
    Figure* m_Figure = nullptr;
    int m_Anim = -1;
    float m_Frame = 0.0f;
    bool m_IsShown = false;
};

/** How long one of the characters' lengths is in the battle's scene now. */
float GetLength(wld::base::Model* body) {
    if (body == nullptr) {
        return 1.0f;
    }
    const float* const across = reinterpret_cast<const float*>(&body->getSrt().m_WorldMatrix._m);
    return sqrtf(across[4] * across[4] + across[5] * across[5] + across[6] * across[6]);
}

/** The models that a move plays at a place: an explosion, a glint. */
class Effects {
public:
    int Add(const char* model, const char* anim, const float place[3], float size) {
        for (int i = 0; i < COUNT; i++) {
            Effect& effect = m_Effects[i];
            if (!effect.isOn) {
                effect.isOn = true;
                effect.isKept = false;
                effect.figure = &Figure::GetSpm(model);
                effect.anim = anim != nullptr ? anim : "";
                effect.frame = 0.0f;
                effect.size = size;
                Move(i, place);
                return i;
            }
        }
        return -1;
    }
    void Move(int i, const float place[3]) {
        if (i >= 0 && i < COUNT) {
            memcpy(m_Effects[i].place, place, sizeof(m_Effects[i].place));
        }
    }
    void End(int i) {
        if (i >= 0 && i < COUNT) {
            m_Effects[i].isOn = false;
        }
    }
    void Keep(int i) {
        if (i >= 0 && i < COUNT) {
            m_Effects[i].isKept = true;
        }
    }
    /** `beside`: whose scene they are shown in; null outside of battles, where there are none. */
    void Update(wld::base::Model* beside) {
        for (Effect& effect : m_Effects) {
            effect.isOn = effect.isOn && beside != nullptr;
            std::shared_ptr<const Picture> picture;
            if (effect.isOn && effect.figure->IsReady()) {
                const int anim = effect.anim.empty() ? 0 : effect.figure->FindAnim(effect.anim.c_str());
                if (anim < 0 || (!effect.isKept && effect.frame >= effect.figure->GetLength(anim))) {
                    effect.isOn = false;
                } else {
                    View view;
                    view.size = effect.size;
                    picture = effect.figure->GetPicture(anim, effect.frame, view);
                }
                effect.frame += GetTimeStep();
            }
            if (picture == nullptr && !effect.isShown) {
                continue;
            }
            effect.isShown = picture != nullptr;
            effect.standIn.Stand(beside, picture, math::Vec3(effect.place[0], effect.place[1], effect.place[2]) * wld::btl::ui::g_DispScale,
                                 GetLength(beside));
        }
    }

private:
    static const int COUNT = 12;
    struct Effect {
        bool isOn = false, isKept = false, isShown = false;
        Figure* figure = nullptr;
        std::string anim;
        float frame = 0.0f, size = 1.0f;
        float place[3] = {};
        StandIn standIn{true};
    };
    Effect m_Effects[COUNT];
};
// (never deleted: the game may be gone first)
Effects& GetEffects() {
    static Effects& s_Effects = *new Effects();
    return s_Effects;
}

/** `place`: whose place he has in battle, 0 on the field. `isMarios`: Mario's own there, and no other player's companion. */
void UpdatePixl(Actor* actor, Fighter* fighter, wld::base::Model* model, int pixl, int place, bool isMarios) {
    if (model == nullptr || pixl == 0) {
        fighter->Leave(nullptr);
        actor->Update(nullptr, nullptr, -1, 0.0f, View());
        return;
    }
    Figure& figure = Figure::GetSpm(gPortPixlHosts[pixl - 1].file);
    if (!figure.IsReady()) {
        actor->Update(model, nullptr, -1, 0.0f, View());
        return;
    }
    const View view = GetPixlView(&figure, pixl);
    const Doing doing = GetDoing(model);
    if (place != 0 && fighter->Update(model, &figure, place, doing, view)) {
        return;
    }
    const char* const own = place == 0 && isMarios ? GetFieldAnim() : nullptr;
    if (const int anim = own != nullptr ? figure.FindAnim(own) : -1; anim >= 0) {
        math::Vec3 at;
        View low = view;
        low.lift = GetFieldPose(&at) == FIELD_UNDER_MARIO ? 0.0f : view.lift;  // (his feet are on her)
        actor->Update(model, &figure, anim, 1.0f, low);
        return;
    }
    actor->Update(model, &figure, FindPixlAnim(&figure, pixl, doing), doing == DOING_ACT ? 1.0f : PORT_SPM_PIXL_LOOP_RATE, view);
}

/** What a move of Paper Mario 64's partners draws beside him: the row over his own, a spiny in his hands, those he has thrown. */
class Beside {
public:
    void Update(wld::base::Model* model, int partner, const wld::btl::unit::BTLUNIT* unit) {
        int over = -1, thrown = -1, count = 0;
        float offset[3] = {}, places[PM64_THROWN][3];
        if (model != nullptr && unit != nullptr && partner != 0) {
            if (pm64MoveRow(unit->m_Id, &over, offset) < 0) {
                over = -1;
            }
            count = pm64MoveThrown(places, &thrown);
        }
        const math::Vec3 at = unit != nullptr ? unit->m_Position : math::Vec3(0.0f, 0.0f, 0.0f);
        Show(&m_Over, model, partner, over, math::Vec3(at.get_x() + offset[0], at.get_y() + offset[1], at.get_z() + offset[2] + 1.0f));
        for (int i = 0; i < PM64_THROWN; i++) {
            Show(&m_Thrown[i], model, partner, i < count ? thrown : -1,
                 i < count ? math::Vec3(places[i][0], places[i][1], places[i][2]) : math::Vec3(0.0f, 0.0f, 0.0f));
        }
    }

private:
    struct One {
        StandIn standIn{true};
        Pm64Anim anim = {};
        int row = -1;
    };
    static void Show(One* one, wld::base::Model* model, int partner, int row, const math::Vec3& place) {
        const Pm64Sprite* const sprite = row >= 0 && portPm64Linked() != PM64_NONE ? portPm64NpcSprite(gPm64PartnerWho[partner].sprite + 8) : nullptr;
        if (sprite == nullptr || row >= portPm64SpriteAnimCount(sprite)) {
            if (one->row >= 0) {
                one->standIn.Stand(model, nullptr, place, 1.0f);
            }
            one->row = -1;
            return;
        }
        if (one->row != row) {
            one->row = row;
            portPm64AnimStart(&one->anim, sprite, row);
        } else {
            portPm64AnimStep(&one->anim, GetTimeStep());
        }
        one->standIn.Stand(model, GetSpritePicture(one->anim), place * wld::btl::ui::g_DispScale, GetLength(model));
    }

    One m_Over, m_Thrown[PM64_THROWN];
};

/** The ways in which a friend is drawn. One is let go before the other begins: both hide the partner's own model. */
class Friend {
public:
    explicit Friend(bool isBattle) : m_IsBattle(isBattle), m_Sprite(isBattle), m_Pixl(isBattle), m_Paper(isBattle) {}

    /** `unit`: his number in a battle. */
    void Update(wld::base::Model* model, int place, int unit = -1, bool isMarios = true) {
        const int partner = model != nullptr ? GetWornPm64(place) : 0, pixl = model != nullptr ? GetWornPixl(place) : 0;
        if (pixl != 0) {
            m_Sprite.Update(nullptr, -1, 0);
            LeavePaper();
            UpdatePixl(&m_Pixl, &m_Fighter, model, pixl, m_IsBattle ? place : 0, isMarios);
            return;
        }
        UpdatePixl(&m_Pixl, &m_Fighter, nullptr, 0, 0, isMarios);
        if (partner == 0) {
            m_Sprite.Update(nullptr, -1, 0);
            Figure* const patty = model != nullptr && GetWornLuigi(place) == PORT_SL_FRIEND_PATTY ? GetPatty() : nullptr;
            if (patty != nullptr) {
                const char* const pose = m_IsBattle ? GetPattyPose() : isMarios && pce::features::GetPlayer() != nullptr && pce::features::GetPlayer()->isYoshiRide() ? "F_2" : nullptr;
                const int named = pose != nullptr ? patty->FindAnim(pose) : -1;
                View view;
                view.size = PAPER_SIZE;
                m_Paper.Update(model, patty, named >= 0 ? named : FindPaperAnim(patty, GetDoing(model)), 1.0f, view);
                m_HasPaper = true;
                return;
            }
            LeavePaper();
            return;
        }
        const Doing doing = GetDoing(model);
        int over = -1;
        float offset[3] = {};
        // (a move of his own says which row it has him in)
        const int row = m_IsBattle ? pm64MoveRow(unit, &over, offset) : -1;
        if (Figure* const paper = GetPaperLook(partner)) {
            m_Sprite.Update(nullptr, -1, 0);
            View view;
            view.size = PAPER_SIZE;
            m_Paper.Update(model, paper, FindPaperAnim(paper, row >= 0 ? DOING_ACT : doing), 1.0f, view);
            m_HasPaper = true;
            return;
        }
        LeavePaper();
        if (row >= 0) {
            m_Sprite.Update(model, gPm64PartnerWho[partner].sprite + 8, row);
        } else if (m_IsBattle || doing == DOING_SLEEP) {  // (only the battle's sprite can sleep)
            m_Sprite.Update(model, gPm64PartnerWho[partner].sprite + 8, gPm64PartnerBattleRows[partner][GetBattleRow(doing)]);
        } else {
            m_Sprite.Update(model, gPm64PartnerWho[partner].sprite, gPm64PartnerAnims[partner][0][GetFieldRow(doing)]);
        }
    }

private:
    void LeavePaper() {
        if (m_HasPaper) {
            m_Paper.Update(nullptr, nullptr, -1, 1.0f, View());
            m_HasPaper = false;
        }
    }

    bool m_IsBattle, m_HasPaper = false;
    Sprite m_Sprite;
    Actor m_Pixl, m_Paper;
    Fighter m_Fighter;
};

/** The character is drawn there in this frame, wherever he walks. */
void PutAt(wld::base::Model* model, const math::Vec3& place) {
    model->getSrt().update();
    math::Mtx43 world(model->getSrt().m_WorldMatrix._m);
    world.set_axis_w(place);
    nn::util::MatrixRowMajor4x3fType matrix;
    matrix._m = world._m;
    model->getSrt().setWorldMatrix(matrix);
}

// ---- Tippi by the one who is told of ----

struct {
    bool isOn = false, isBusy = false;
    int frames = 0;
    math::Vec3 feet{0.0f, 0.0f, 0.0f}, way{0.0f, 0.0f, 0.0f};  // `way`: how far she is from her own place
    float height = 0.0f;
} s_Tattled;

/** How much farther behind and higher than beside Mario a Pixl floats, for the one who plays his part. */
math::Vec3 GetPixlRoom(const wld::fld::player::Player* mario, const wld::fld::party::Party* party) {
    const int who = portPlayAs();
    const float back = who == PORT_PLAY_AS_PEACH ? 0.8f : who == PORT_PLAY_AS_BOWSER ? 4.4f : 0.0f;
    const float up = who == PORT_PLAY_AS_PEACH || who == PORT_PLAY_AS_LUIGI ? 0.5f : who == PORT_PLAY_AS_BOWSER ? 2.0f : 0.0f;
    const math::Vec3 between = party->m_Position - mario->m_Position;
    const math::Vec3 away(between.get_x(), 0.0f, between.get_z());
    const float far = away.Length();
    // (never while he is at his work, which is done where he is)
    const bool isFree = pce::features::IsFieldFree() && !wld::fld::player::Player::isRunning(party->m_Command);
    return !isFree || up == 0.0f || far < 0.1f ? math::Vec3(0.0f, 0.0f, 0.0f) : away * (back / far) + math::Vec3(0.0f, up, 0.0f);
}

/** Over there while the words are up, and back again. */
void FloatToTattled(const wld::fld::player::Player* mario, wld::fld::party::Party* party) {
    wld::base::Model* const model = party->m_ModelLoads.m_Model.get();
    const int pixl = GetWornPixl(party->m_PartyMemberType);
    if (pixl != PIXL_TIPPI && pixl != PIXL_TIPTRON) {
        s_Tattled.isOn = false;
    }
    if (model == nullptr || pixl == 0) {
        s_Tattled.way = math::Vec3(0.0f, 0.0f, 0.0f);
        return;
    }
    if (s_Tattled.isOn) {
        // (the words come a moment after she has been asked)
        s_Tattled.isBusy = s_Tattled.isBusy || !pce::features::IsFieldFree();
        s_Tattled.frames++;
        s_Tattled.isOn = s_Tattled.frames < (s_Tattled.isBusy ? 3600 : 60) && !(s_Tattled.isBusy && pce::features::IsFieldFree());
    }
    math::Vec3 goal = GetPixlRoom(mario, party);
    if (s_Tattled.isOn) {
        // Beside his head, on Mario's side, and a little before him.
        math::Vec3 beside(1.4f, s_Tattled.height + 1.5f, 1.0f);
        const math::Vec3 to = mario->m_Position - s_Tattled.feet;
        const float turn = wld::cam::GetCamera()->m_View->m_RotDeg._v[1];
        math::Vec3 seen = to;
        math::RotateDir(seen, turn);
        beside = math::Vec3(seen.get_x() < 0.0f ? -1.4f : 1.4f, beside.get_y(), beside.get_z());
        math::RotateDir(beside, -turn);
        goal = s_Tattled.feet + beside - party->m_Position;
    }
    s_Tattled.way = s_Tattled.way + (goal - s_Tattled.way) * 0.12f;
    if (s_Tattled.way.Length() > 0.05f) {
        PutAt(model, party->m_Position + s_Tattled.way);
    }
}

/**
 * On Yoshi's ride the game has the two change places: Mario's figure shows the Yoshi, and the partner's shows Mario, who is bound to
 * the saddle. Whoever has the Yoshi's place is then seen in Mario's figure.
 */
bool IsRidden(const wld::fld::player::Player* player, const wld::fld::party::Party* party) {
    return player != nullptr && party != nullptr && player->isYoshiRide() && party->m_PartyMemberType == pouch::PARTY_YOSHI &&
           GetWorn(pouch::PARTY_YOSHI) != pouch::PARTY_YOSHI;
}

const float BUN = 1.7f;  // so much higher than on the Yoshi's saddle Mario sits on Patty's bun

// (never deleted: the game may be gone first)
void ShowOnField() {
    static Friend& s_Friend = *new Friend(false);
    wld::fld::player::Player* const player = pce::features::GetPlayer();
    wld::fld::party::Party* const party = player != nullptr ? player->m_Party : nullptr;
    math::Vec3 at;
    const FieldPose pose = party != nullptr ? GetFieldPose(&at) : FIELD_OWN;
    const bool isRidden = IsRidden(player, party);
    if (isRidden) {
        wld::base::Model* const seated = party->m_ModelLoads.m_Model.get();
        if (pose == FIELD_OVER_MARIO) {  // (he is carried: below the one who flies)
            PutAt(player->m_ModelLoads.m_Model.get(), at);
            PutAt(seated, player->m_Position);
        } else if (seated != nullptr && GetWornLuigi(party->m_PartyMemberType) == PORT_SL_FRIEND_PATTY) {
            seated->getSrt().update();
            const math::Mtx43 world(seated->getSrt().m_WorldMatrix._m);
            PutAt(seated, world.get_axis_w() + math::Vec3(0.0f, BUN, 0.0f));
        }
    } else if (wld::base::Model* const model = pose != FIELD_OWN ? party->m_ModelLoads.m_Model.get() : nullptr) {
        // (just behind Mario, or before him when he carries him)
        math::Vec3 back(0.0f, 0.0f, pose == FIELD_OVER_MARIO ? -0.1f : 0.1f);
        math::RotateDir(back, -wld::cam::GetCamera()->m_View->m_RotDeg._v[1]);
        party->m_Position = at + back;
        model->m_Visible = true;
        PutAt(model, at + back);
    } else if (party != nullptr) {
        FloatToTattled(player, party);
    }
    s_Friend.Update(isRidden ? player->m_ModelLoads.m_Model.get() : party != nullptr ? party->m_ModelLoads.m_Model.get() : nullptr,
                    party != nullptr ? party->m_PartyMemberType : 0);
    // The companions of the other players.
    static Friend* const s_Others[pce::coop::PLAYER_COUNT] = {nullptr, new Friend(false), new Friend(false), new Friend(false)};
    for (int i = 1; i < pce::coop::PLAYER_COUNT; i++) {
        wld::fld::party::Party* const other = player != nullptr && pce::coop::GetCompanion(i) != 0 ? pce::coop::GetPartnerOf(i) : nullptr;
        const bool isOwn = other != nullptr && other != party;
        s_Others[i]->Update(isOwn ? other->m_ModelLoads.m_Model.get() : nullptr, isOwn ? other->m_PartyMemberType : 0, -1, false);
    }
}

void ShowInBattle() {
    static Friend* s_Friends[pouch::PARTY_COUNT] = {};  // by place: with four fighters there are more than one
    wld::btl::unit::BTLUNIT* const unit = g_BattleWork != nullptr && g_BattleWork->m_Active ? g_BattleWork->getParty() : nullptr;
    const int place = unit != nullptr ? g_BattleWork->getPartyId(unit->m_Kind) : 0;
    wld::btl::unit::BTLUNIT* fighters[pouch::PARTY_COUNT] = {};
    if (place > 0 && place < pouch::PARTY_COUNT) {
        fighters[place] = unit;
    }
    for (int i = 0; unit != nullptr && i < static_cast<int>(std::size(g_BattleWork->m_Units)); i++) {
        wld::btl::unit::BTLUNIT* const other = g_BattleWork->m_Units[i];
        const bool isAlly = other != nullptr && (pce::coop::IsFighter(other) || pce::coop::IsWaitingPartner(other));
        const int id = isAlly ? g_BattleWork->getPartyId(other->m_Kind) : 0;
        if (id > 0 && id < pouch::PARTY_COUNT && fighters[id] == nullptr) {
            fighters[id] = other;
        }
    }
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        if (s_Friends[id] == nullptr) {
            s_Friends[id] = new Friend(true);
        }
        s_Friends[id]->Update(GetBody(fighters[id]), fighters[id] != nullptr ? id : 0, fighters[id] != nullptr ? fighters[id]->m_Id : -1);
    }
    static Beside& s_Beside = *new Beside();
    s_Beside.Update(GetBody(unit), place != 0 ? GetWornPm64(place) : 0, unit);
    GetEffects().Update(GetBody(unit));
}

AfterWorld s_Field(ShowOnField);
AfterWorld s_Battle(ShowInBattle);

}  // namespace

void ShowTattled(float x, float y, float z, float height) {
    s_Tattled.isOn = true;
    s_Tattled.isBusy = false;
    s_Tattled.frames = 0;
    s_Tattled.feet = math::Vec3(x, y, z);
    s_Tattled.height = height;
}

}  // namespace linked

extern "C" {
int pixlFxModel(const char* model, const char* anim, const float place[3], float size, float) { return linked::GetEffects().Add(model, anim, place, size); }
void pixlFxModelMove(int handle, const float place[3]) { linked::GetEffects().Move(handle, place); }
void pixlFxModelEnd(int handle) { linked::GetEffects().End(handle); }
void pixlFxModelKeep(int handle) { linked::GetEffects().Keep(handle); }
}
