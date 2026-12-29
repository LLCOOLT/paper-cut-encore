#include "port/superluigi.h"
#include "linked_paper_look.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "disc_files.h"
#include "linked_sprite.h"
#include "linked_figure.h"
#include "linked_members.h"
#include "framework/kit.h"
#include "../gc_scripts/luigi_moves.h"
#include "wld/btl/battle.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/model.h"
#include "wld/btl/unit/parts.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "port/anim_recipe.h"

namespace linked {
namespace {

using math::Vec3;

#include "pm64_goombario_recipe.inc"
#include "pm64_kooper_recipe.inc"
#include "pm64_bombette_recipe.inc"
#include "pm64_parakarry_recipe.inc"
#include "pm64_watt_recipe.inc"
#include "pm64_sushie_recipe.inc"
#include "pm64_lakilester_recipe.inc"
#include "pm64_bow_recipe.inc"
#include "luigi_patty_recipe.inc"

const PortRecipe* const RECIPES[] = {&kPm64GoombarioRecipe, &kPm64KooperRecipe, &kPm64BombetteRecipe,    &kPm64ParakarryRecipe,
                                     &kPm64WattRecipe,      &kPm64SushieRecipe, &kPm64LakilesterRecipe, &kPm64BowRecipe};

std::string s_Pose;

// ----- the ring that he flings, and himself where he waits to be asked -----

struct {
    int colour = -1;
    Vec3 at{0.0f, 0.0f, 0.0f};
} s_Ring;

/** A flat ring in that colour, seen a little from above. */
std::shared_ptr<const Picture> GetRingPicture(int colour) {
    static std::shared_ptr<const Picture> s_Pictures[9];
    std::shared_ptr<const Picture>& picture = s_Pictures[std::clamp(colour, 0, 8)];
    if (picture == nullptr) {
        // The bun, then the layers under it, as they lie in his stack.
        static const uint8_t COLOURS[9][3] = {{222, 160, 82}, {214, 58, 44}, {120, 70, 40}, {104, 176, 62}, {244, 204, 74}, {236, 236, 224}, {232, 128, 52}, {92, 140, 206}, {186, 92, 168}};
        const int WIDTH = 96, HEIGHT = 40;
        std::vector<uint8_t> rgba(WIDTH * HEIGHT * 4, 0);
        for (int y = 0; y < HEIGHT; y++) {
            for (int x = 0; x < WIDTH; x++) {
                const float dx = (x + 0.5f - WIDTH / 2) / (WIDTH / 2), dy = (y + 0.5f - HEIGHT / 2) / (HEIGHT / 2), far = dx * dx + dy * dy;
                if (far < 1.0f && (colour == 0 || far > 0.3f)) {
                    const float shade = far > 0.86f || (colour != 0 && far < 0.38f) ? 0.45f : 1.0f - 0.25f * dy;
                    for (int i = 0; i < 3; i++) {
                        rgba[(y * WIDTH + x) * 4 + i] = static_cast<uint8_t>(std::min(COLOURS[colour][i] * shade, 255.0f));
                    }
                    rgba[(y * WIDTH + x) * 4 + 3] = 255;
                }
            }
        }
        picture = MakePicture(rgba.data(), WIDTH, HEIGHT, WIDTH / 2, HEIGHT / 2, 4.0f / WIDTH, true);
    }
    return picture;
}

void ShowPatty() {
    static StandIn& s_Paper = *new StandIn(true);
    static bool s_IsShown = false;
    auto* const work = wld::btl::g_BattleWork;
    wld::btl::unit::BTLUNIT* const unit = work != nullptr && work->m_Active ? work->getParty() : nullptr;
    wld::base::Model* const model = GetBody(unit);
    if (unit == nullptr) {
        s_Ring.colour = -1;
        s_Pose.clear();
    }
    if (s_Ring.colour >= 0 && model != nullptr) {
        s_Paper.Stand(model, GetRingPicture(s_Ring.colour), s_Ring.at * wld::btl::ui::g_DispScale, 1.0f);
        s_IsShown = true;
    } else if (s_IsShown) {
        s_Paper.Stand(nullptr, nullptr, Vec3(0.0f, 0.0f, 0.0f), 1.0f);
        s_IsShown = false;
    }

    static Actor& s_Waits = *new Actor(false);
    wld::fld::npc::Npc* const npc = pce::features::IsInGame() && wld::fld::npc::g_Manager != nullptr ? wld::fld::npc::g_Manager->find("luigi_waits_6") : nullptr;
    wld::base::Model* const waiting = npc != nullptr ? npc->m_ModelLoads.m_Model.get() : nullptr;
    Figure* const figure = waiting != nullptr ? GetPatty() : nullptr;
    View view;
    view.size = PAPER_SIZE;
    s_Waits.Update(waiting, figure, figure != nullptr ? FindPaperAnim(figure, GetDoing(waiting)) : -1, 1.0f, view);
}
AfterWorld s_Patty(ShowPatty);

}  // namespace

bool HasPatty() { return HasDisc() && HasDiscFile("a/c_lp_hannya"); }

Figure* GetPatty() {
    if (!HasDisc()) {
        return nullptr;
    }
    Figure& figure = Figure::GetMade(kLuigiPattyRecipe);
    return figure.IsReady() ? &figure : nullptr;
}

const char* GetPattyPose() { return s_Pose.empty() ? nullptr : s_Pose.c_str(); }

Figure* GetPaperLook(int partner) {
    if (partner < 1 || partner > static_cast<int>(std::size(RECIPES)) || GetSetting("pm64_paper_look", 0, 0, 1) == 0 || !HasDisc()) {
        return nullptr;
    }
    Figure& figure = Figure::GetMade(*RECIPES[partner - 1]);
    return figure.IsReady() ? &figure : nullptr;
}

int FindPaperAnim(Figure* figure, Doing doing) {
    // The first of these that he has.
    static const char* const NAMES[][3] = {
        {"S_1"},        {"W_1"},        {"R_1", "W_1"}, {"J_1"},        {"F_1", "J_1"}, {"T_1"},        {"D_1"}, {"Y_1", "T_1"}, {"A_1", "A_2"},
        {"D_2"},        {"X_1", "D_1"}, {"X_1"},        {"N_1"},        {"Z_2", "D_3"}, {"G_1"},        {"Y_1", "T_1"}, {"T_1"}, {"D_1"},
    };
    static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == DOING_BURN + 1, "one for each");
    for (const char* const name : NAMES[doing]) {
        const int anim = name != nullptr ? figure->FindAnim(name) : -1;
        if (anim >= 0) {
            return anim;
        }
    }
    return figure->FindAnim("S_1");
}

}  // namespace linked

extern "C" {
void luigiHostPose(const char* name) { linked::s_Pose = name != nullptr ? name : ""; }
void luigiHostRing(int colour, const float at[3]) {
    linked::s_Ring.colour = colour;
    if (colour >= 0) {
        linked::s_Ring.at = math::Vec3(at[0], at[1], at[2] + 1.0f);
    }
}
}
