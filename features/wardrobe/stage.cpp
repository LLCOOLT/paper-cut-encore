// The character on the Wardrobe page. It is a figure of its own in the scene of the menus, made of the files that the game's menu
// takes for the same character, so what is painted on those pictures shows on it at once.
#include "wardrobe/stage.h"

#include <string.h>

#include <memory>
#include <string>

#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "gfx/anim/anim_set.h"
#include "gfx/manager.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/pera_chara.h"
#include "math/matrix.h"
#include "port/gold_look.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "ui/ui.h"
#include "wardrobe_costumes/figure.h"
#include "wld/base/model.h"
#include "wld/chr/chr.h"
#include "wld/chr/pera_model.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"
#include "wld/res/manager.h"

namespace pce {
namespace wardrobe {
namespace {

using math::Mtx43;
using math::Vec3;

const char STANDS[] = "N_WaitA1";
const int FRAMES_KEPT = 3;  // without a word he goes

struct Wish {
    int who = STAGE_NOBODY;
    float x = 0.0f, y = 0.0f, size = 0.0f, depth = 0.0f;
} s_Wish;
int s_Waited = FRAMES_KEPT;
std::unique_ptr<Figure> s_Figure;
std::string s_File;

/** The file of the menu's model with this name. */
const char* FindFile(const char* name) {
    auto* elf = g_Wld->m_UiData.getAs<wld::res::ResElf>();
    if (elf == nullptr || elf->m_File == nullptr) {
        return nullptr;
    }
    const auto* data = static_cast<const ui::UIModelData*>(elf->m_File->getSymbol("wld::fld::data::s_uiModelData"));
    for (; data != nullptr && data->m_Name != nullptr; data++) {
        if (strcmp(data->m_Name, name) == 0) {
            return data->m_File;
        }
    }
    return nullptr;
}

const char* GetFile(int who) {
    static const char* const PICKS[] = {"MAR", "LUG", "PCH", "KPA"};
    static const char* const PARTNERS[] = {"", "Christine", "Nokotaro", "Barrel", "Yoshi", "Cloud", "Vivian", "Chuchulina"};
    static const char* const YOSHIS[] = {"", "R", "B", "O", "P", "BL", "W"};
    if (who == STAGE_PEACH) {
        return "PCH";
    }
    if (who == STAGE_PLAYER) {
        const int pick = portPlayAs();
        return PICKS[pick >= 0 && pick < 4 ? pick : 0];
    }
    if (who < 0 || who > 7) {
        return nullptr;
    }
    std::string name = std::string("Menu_Chr_Party_") + PARTNERS[who];
    if (who == pouch::PARTY_YOSHI) {
        const int colour = pouch::g_PouchData->party[who].color;
        name += YOSHIS[colour >= 0 && colour < 7 ? colour : 0];
    }
    return FindFile(name.c_str());
}

void Clear() {
    s_Figure.reset();
    s_File.clear();
}

game_ui::SceneEnd s_SceneEnd([] { Clear(); });  // the figure goes before the scene that it stands in

void Update() {
    if (++s_Waited > FRAMES_KEPT) {
        s_Wish.who = STAGE_NOBODY;
    }
    const char* file = s_Wish.who != STAGE_NOBODY && features::IsInGame() && pouch::g_PouchData != nullptr ? GetFile(s_Wish.who) : nullptr;
    if (file == nullptr) {
        Clear();
        return;
    }
    if (s_Figure == nullptr || s_File != file) {
        Clear();
        s_File = file;
        s_Figure.reset(new Figure(g_Wld->m_GfxObj->m_Scenes[0].m_SceneObj2d, {s_File}));
        return;
    }
    if (s_Figure->build()) {
        gfx::models::DefaultObj* obj = GetObj(s_Figure->getModel(), 0);
        if (obj != nullptr) {
            obj->m_MenuDrawMode = gfx::models::DefaultObj::MENU_DRAW_MODE;
            obj->enablePeraShadow(false);  // there is no floor
            if (obj->isPeraChara()) {
                static_cast<gfx::models::PeraChara*>(obj)->m_YFlipBits[7] = true;  // as in the menu: no light falls on him
            }
            if (obj->m_AnimSet->hasAnime(STANDS)) {
                obj->m_AnimSet->play(STANDS, 0, 0);
            }
        }
    }
    if (s_Figure->getModel() == nullptr) {
        return;
    }
    if (s_Wish.who == STAGE_PLAYER) {
        wld::chr::pera_model::SetEffectEnable(s_Figure->getLoads(), gfx::models::PeraChara::EFFECT_TYPE_GOLD, portGoldLookOn() != 0);
    }
    // He looks towards the rows: turned as the game turns them.
    const float size = s_Wish.size;
    s_Figure->setPlace(Mtx43(-size, 0.0f, 0.0f, 0.0f, size, 0.0f, 0.0f, 0.0f, size, s_Wish.x - 960.0f, 540.0f - s_Wish.y, s_Wish.depth));
    s_Figure->show(true);
}
features::EachFrame s_Update(Update);

}  // namespace

void ShowOnStage(int who, float x, float y, float size, float depth) {
    s_Wish.who = who;
    s_Wish.x = x;
    s_Wish.y = y;
    s_Wish.size = size;
    s_Wish.depth = depth;
    s_Waited = 0;
}

const std::string& GetFileOnStage() { return s_File; }

wld::base::Model* GetPlayerOnStage() { return s_Wish.who == STAGE_PLAYER && s_Figure != nullptr ? s_Figure->getModel() : nullptr; }

wld::chr::ModelCtrl* GetControlOnStage(int* who) {
    *who = s_Figure != nullptr && s_Figure->getModel() != nullptr ? s_Wish.who : static_cast<int>(STAGE_NOBODY);
    return *who != STAGE_NOBODY ? s_Figure->getLoads() : nullptr;
}

}  // namespace wardrobe
}  // namespace pce
