// Mario as Paper Mario 64 draws him, from the linked ROM (the Wardrobe's row, setting "pm64_mario_look"). Paper Cut's table says
// which of that game's animations each of his has (extern/paper_cut/src/common/pm64_player_pc.c), by the GameCube game's names;
// Paper Cut's characters know those of this game's (play_as_anims/rigs.h). The picture stands in his model's place, turned and
// pressed as the table wants it.
#include "linked_mario.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>

#include "battle_kit/battle_kit.h"
#include "framework/kit.h"
#include "linked_members.h"
#include "linked_paper.h"
#include "linked_spin.h"
#include "linked_sprite.h"
#include "linked_time.h"
#include "play_as_anims/rigs.h"
#include "port/costume.h"
#include "port/luigi.h"
#include "port/pm64.h"
#include "port/pm64_mario_now.h"
#include "port/pm64_media.h"
#include "port/pm64_partner_rows.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "wld/base/model.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"

namespace linked {

using namespace pce;

std::string GetPose(const wld::base::Model* model, bool isBattle) {
    const char* name = GetAnimeName(model);
    if (strncmp(name, "N_", 2) == 0) {
        name += 2;
    }
    play_as_anims::Choice choice = {};
    if (play_as_anims::Choose("LUG", false, isBattle, name, &choice) && choice.recipe != nullptr) {
        const char* const end = strchr(choice.recipe, '@');
        return end != nullptr ? std::string(choice.recipe, end) : choice.recipe;
    }
    // (what every character has of his own there)
    switch (GetDoing(model)) {
        case DOING_WALK: return "M_W_1";
        case DOING_RUN: return "M_R_1";
        case DOING_JUMP: return "M_J_1B";
        case DOING_FALL: return "M_J_1C";
        case DOING_TALK: return "M_I_2";
        case DOING_HURT: case DOING_BURN: return "M_D_1";
        case DOING_GLAD: return "M_V_2";
        case DOING_TIRED: return "M_S_3";
        case DOING_DEAD: return "M_D_2";
        case DOING_STILL: return isBattle ? "M_Z_10" : "M_Z_1";
        case DOING_SLEEP: return isBattle ? "M_N_5" : "M_N_5A";
        case DOING_DIZZY: return "M_X_1";
        case DOING_GUARD: return isBattle ? "M_B_2" : "M_S_1";
        case DOING_ITEM: return "M_I_1";
        default: return "M_S_1";
    }
}

namespace {

Pm64MarioNow s_Now = {.hp = 1.0f};
float s_Clock = 0.0f;

/** The sprite turned by `degrees` (positive: backwards, he looks to the left) about `middle`, a part of his height. */
std::shared_ptr<const Picture> GetTurned(const Pm64Anim& anim, float degrees, float middle) {
    SpriteImage image;
    if (!ComposeSprite(anim, false, &image) || image.width <= 0 || image.height <= 0) {
        return nullptr;
    }
    const float angle = -degrees * 3.14159265f / 180.0f, s = sinf(angle), c = cosf(angle);
    const float centerX = image.footX, centerY = image.footY + (static_cast<float>(image.height) - image.footY) * middle;
    const int half = static_cast<int>(hypotf(static_cast<float>(image.width), static_cast<float>(image.height))) + 2, size = 2 * half;
    std::vector<uint8_t> rgba(static_cast<size_t>(size) * size * 4);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            const float toX = static_cast<float>(x - half) + 0.5f, toY = static_cast<float>(half - y) - 0.5f;
            const int fromX = static_cast<int>(floorf(c * toX + s * toY + centerX));
            const int fromY = image.height - 1 - static_cast<int>(floorf(-s * toX + c * toY + centerY));
            if (fromX >= 0 && fromY >= 0 && fromX < image.width && fromY < image.height) {
                memcpy(&rgba[(static_cast<size_t>(y) * size + x) * 4], &image.rgba[(static_cast<size_t>(fromY) * image.width + fromX) * 4], 4);
            }
        }
    }
    return MakePicture(rgba.data(), size, size, static_cast<float>(half), static_cast<float>(half) - (centerY - image.footY),
                       GetSpritePixel() / static_cast<float>(image.fine), true);
}

/** The sprite as he spins: darker the more he turns his edge, as that game shades him. */
std::shared_ptr<const Picture> GetShaded(const Pm64Anim& anim, float facing) {
    SpriteImage image;
    if (!ComposeSprite(anim, false, &image) || image.width <= 0 || image.height <= 0) {
        return nullptr;
    }
    const float half = fmodf(fabsf(facing), 180.0f), off = std::min(half, 180.0f - half);
    const int light = std::max(255 - static_cast<int>(off / 25.0f) * 60, 100);
    for (size_t i = 0; i < image.rgba.size(); i++) {
        image.rgba[i] = i % 4 == 3 ? image.rgba[i] : static_cast<uint8_t>(image.rgba[i] * light / 255);
    }
    return MakePicture(image.rgba.data(), image.width, image.height, image.footX, image.footY, GetSpritePixel() / static_cast<float>(image.fine), true);
}

class Look {
public:
    explicit Look(bool isBattle) : m_StandIn(isBattle), m_After(isBattle), m_IsBattle(isBattle) {}

    void Update(wld::base::Model* model) {
        if (model == nullptr || portPm64MarioLookOn() == 0) {
            Leave(model);
            return;
        }
        const std::string pose = GetPose(model, m_IsBattle);
        m_Frames = pose == m_Pose ? m_Frames + GetTimeStep() : 0.0f;
        m_Pose = pose;
        int number = 0;
        Pm64LookMove move = {.sx = 1.0f, .sy = 1.0f};
        int row = portPm64MarioLookAnimMove(pose.c_str(), m_IsBattle, static_cast<int>(m_Frames), &number, &move);
        const bool isSpinning = !m_IsBattle && IsSpinning();
        if (isSpinning) {
            move = {.sx = 1.0f, .sy = 1.0f};
            number = 1;
            row = GetSpinRow();
        }
        const Pm64Sprite* const sprite = portPm64PlayerSprite(number);
        if (sprite == nullptr || row < 0 || row >= portPm64SpriteAnimCount(sprite)) {
            Leave(model);
            return;
        }
        if (sprite != m_Sprite || row != m_Row || m_Frames == 0.0f) {
            m_Sprite = sprite;
            m_Row = row;
            portPm64AnimStart(&m_Anim, sprite, row);
            if (move.from > 0) {
                portPm64AnimStep(&m_Anim, static_cast<float>(move.from));
            }
        } else {
            portPm64AnimStep(&m_Anim, GetTimeStep());
        }
        Pm64Anim colored = m_Anim;
        const int palette = portPm64MarioLookPalette();
        for (int i = 0; palette >= 0 && i < colored.count; i++) {
            colored.part[i].palette = palette;
        }
        const float turned = move.roll != 0.0f ? move.roll : move.tip;
        const float facing = isSpinning ? features::GetPlayer()->m_2ndRot.get_y() : 0.0f;
        std::shared_ptr<const Picture> picture = isSpinning ? GetShaded(colored, facing)
                                                 : turned != 0.0f ? GetTurned(colored, turned, move.roll != 0.0f ? 0.5f : 0.0f) : GetSpritePicture(colored, true);
        const float spin = cosf(move.spin * 3.14159265f / 180.0f);
        if (picture != nullptr && (move.sx != 1.0f || move.sy != 1.0f || move.lift != 0.0f || spin != 1.0f)) {
            auto pressed = std::make_shared<Picture>(*picture);
            pressed->left *= move.sx * spin, pressed->right *= move.sx * spin;
            pressed->bottom = pressed->bottom * move.sy + move.lift * GetSpritePixel();
            pressed->top = pressed->top * move.sy + move.lift * GetSpritePixel();
            picture = pressed;
        }
        m_StandIn.Update(model, picture);
        m_IsShown = true;
        // His afterimage, a quarter seen: as he was a frame of that game's (two of this one's) before.
        model->getSrt().update();
        const math::Mtx43 place(model->getSrt().m_WorldMatrix._m);
        if (isSpinning && m_Spun >= 2 && model->m_Visible) {
            m_After.Stand(model, picture, m_Places[0], 0.25f);
        } else {
            m_After.Update(nullptr, nullptr);
        }
        m_Spun = isSpinning ? m_Spun + 1 : 0;
        m_Places[0] = m_Places[1], m_Places[1] = place;
    }

private:
    void Leave(wld::base::Model* model) {
        if (m_IsShown) {
            m_StandIn.Update(model, nullptr);
            m_After.Update(nullptr, nullptr);
            m_IsShown = false;
            m_Spun = 0;
        }
        m_Sprite = nullptr;
        m_Pose.clear();
    }

    StandIn m_StandIn, m_After;
    int m_Spun = 0;             // frames of the spin so far
    math::Mtx43 m_Places[2];    // where he was, two frames ago and one
    bool m_IsBattle, m_IsShown = false;
    std::string m_Pose;
    float m_Frames = 0.0f;
    Pm64Anim m_Anim = {};
    const Pm64Sprite* m_Sprite = nullptr;
    int m_Row = -1;
};

wld::btl::unit::BTLUNIT* GetFighter() {
    return wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->m_Active ? wld::btl::g_BattleWork->getMario() : nullptr;
}

/** What Paper Cut's table asks about him (port/pm64_mario_now.h). */
void ReadNow(const wld::base::Model* fighter) {
    s_Clock += GetTimeStep();
    s_Now = {.hp = 1.0f};
    s_Now.clock = static_cast<unsigned>(s_Clock);
    wld::btl::unit::BTLUNIT* const unit = GetFighter();
    if (unit == nullptr) {
        return;
    }
    const auto& status = unit->m_Status;
    s_Now.isDizzy = status.m_GuruguruTurn != 0 || status.m_ConfusionTurn != 0;
    s_Now.isFrozen = status.m_FreezeTurn != 0;
    s_Now.isBurnt = strstr(GetAnimeName(fighter), "Fire") != nullptr || strstr(GetAnimeName(fighter), "Burn") != nullptr;
    s_Now.isAtMenu = strstr(GetAnimeName(fighter), "Think") != nullptr;
    s_Now.isGuarding = strstr(GetAnimeName(fighter), "Guard") != nullptr;
    s_Now.hp = unit->m_MaxHp > 0 ? std::clamp(static_cast<float>(unit->m_Hp) / static_cast<float>(unit->m_MaxHp), 0.0f, 1.0f) : 1.0f;
}

AfterWorld s_World([] {
    static Look& s_Field = *new Look(false);  // (never deleted: the game may be gone first)
    static Look& s_Battle = *new Look(true);
    wld::btl::unit::BTLUNIT* const unit = GetFighter();
    wld::base::Model* const fighter = GetBody(unit);
    ReadNow(fighter);
    s_Battle.Update(fighter);
    wld::fld::player::Player* const player = features::IsInGame() && unit == nullptr ? features::GetPlayer() : nullptr;
    const bool isMario = pouch::g_PouchData != nullptr && pouch::g_PouchData->side == pouch::SIDE_MARIO;
    s_Field.Update(player != nullptr && isMario ? player->m_ModelLoads.m_Model.get() : nullptr);
});

}  // namespace
}  // namespace linked

extern "C" {

int portPm64MarioLookOn(void) {
    return linked::GetSetting("pm64_mario_look", 0, 0, 1) != 0 && portPm64Linked() != PM64_NONE && portPlayAs() == PORT_PLAY_AS_MARIO;
}
void portPm64MarioLookSet(int on) {
    int* const setting = portSettingsDeclare("pm64_mario_look", 0, 0, 1);
    if (setting != nullptr) {
        *setting = on != 0;
        portSettingsSave();
    }
}

const Pm64MarioNow* portPm64MarioNow(void) { return &linked::s_Now; }

float portPm64MarioHeightPx(void) {
    const Pm64Sprite* const sprite = portPm64PlayerSprite(PM64_PLAYER_MARIO1);
    return sprite != nullptr ? portPm64SpriteHeight(sprite, portPm64MarioAnim("M_S_1")) : 0.0f;
}

}  // extern "C"
