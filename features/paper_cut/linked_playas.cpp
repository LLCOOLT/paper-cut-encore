// Luigi, Peach and Bowser of Play as from Super Paper Mario's models (the setting "spm_playas"), read from the player's own disc.
// Paper Cut's recipes make Mario's animations on them (extern/paper_cut/src/common/spm_playas_make_pc.c), and they stand as paper
// in the place of whom the player is, in the field and in battle.
#include <stdio.h>
#include <string.h>

#include <memory>
#include <string>
#include <vector>

#include "encore/menu_costume.h"
#include "framework/kit.h"
#include "gfx/models/default_obj.h"
#include "gfx/shape.h"
#include "gfx/srt.h"
#include "linked_figure.h"
#include "linked_mario.h"
#include "linked_members.h"
#include "linked_paper.h"
#include "linked_sprite.h"
#include "linked_time.h"
#include "port/cosmetics.h"
#include "port/costume.h"
#include "port/ui_kit.h"
#include "port/luigi.h"
#include "port/peach_hair.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/spm_playas_make.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wardrobe/skins.h"
#include "wardrobe_costumes/figure.h"
#include "wld/base/model.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/player/player.h"

namespace linked {
namespace {

using namespace pce;

void Show(Actor* actor, wld::base::Model* model, int who, bool isBattle) {
    if (model == nullptr || who == 0) {
        actor->Update(model, nullptr, -1, 1.0f, View());
        return;
    }
    Figure& figure = Figure::GetSpm(portSpmPlayAsName(who));
    if (!figure.IsReady()) {
        actor->Update(model, nullptr, -1, 1.0f, View());
        return;
    }
    const std::string pose = GetPose(model, isBattle);
    int anim = isBattle ? figure.FindAnim((pose + "@b").c_str()) : -1;
    anim = anim >= 0 ? anim : figure.FindAnim(pose.c_str());
    // (what the recipes lack: he stands)
    View view;
    view.size = portSpmPlayAsScale(who);
    actor->Update(model, &figure, anim >= 0 ? anim : figure.FindAnim("M_S_1"), 1.0f, view);
}

/** That game's models have nothing of the Wardrobe: with a costume, a colour, a skin or the ponytail the usual figure comes back. */
bool IsPlain(int who) {
    const char* const NAMES[] = {"mario", "luigi", "peach", "bowser"};
    if (portCostumeCurrent() != 0 || (who == PORT_PLAY_AS_PEACH && portPeachPonytailOn()) || pce::wardrobe::GetSkin(NAMES[who]) != nullptr) {
        return false;
    }
    for (int slot = 0; slot < portCosmeticsSlotCount(); slot++) {
        // (a line's Auto, its default, is the game's own line)
        if (portCosmeticsSlotPick(slot) == who && portCosmeticsChoice(slot) != 0 && portCosmeticsChoice(slot) != PORT_COSMETIC_AUTO) {
            return false;
        }
    }
    return true;
}

/** The first time that one of them is seen, a notice says it. */
void Tell() {
    const int QUIET = 90, SHOWN = 360;
    static int* const s_Told = portSettingsDeclare("spm_playas_told", 0, 0, 1);
    static int s_Quiet = 0, s_Left = 0;
    if (s_Left == 0) {
        s_Quiet = *s_Told == 0 && features::IsFieldFree() && Figure::GetSpm(portSpmPlayAsName(portPlayAs())).IsReady() ? s_Quiet + 1 : 0;
        if (s_Quiet < QUIET) {
            return;
        }
        *s_Told = 1;
        portSettingsSaveSoon();
        s_Left = SHOWN;
        s_Quiet = 0;
        fprintf(stderr, "[spm-playas] the notice is shown\n");
    }
    s_Left--;
    // ("Mario" there becomes the name of who is played, as in all of Paper Cut's own texts.)
    portUiPostNotice("spm_playas", PORT_UI_AT_TOP, 0,
                     (std::string(portTrGame("Mario now moves as in your Super Paper Mario.")) + " " +
                      portTrGame("Its sprites: Settings, Adventure, Style and hero, Play as.")).c_str());
}

/** The one on the Start menu's first page: there he is only a render object in the menus' scene, and stands. */
struct MenuPaper {
    pce::wardrobe::Figure figure;
    PaperPiece paper;
    gfx::models::DefaultObj* hero;
    std::vector<bool> wereShown = {};  // his own pieces
    float frame = 0.0f;
};
std::unique_ptr<MenuPaper>& GetMenuPaper() {
    static auto& s_Paper = *new std::unique_ptr<MenuPaper>;
    return s_Paper;
}

/** `hasHero`: his own figure is still there, and shows again. */
void DropMenuPaper(bool hasHero) {
    std::unique_ptr<MenuPaper>& paper = GetMenuPaper();
    if (paper != nullptr && hasHero) {
        for (size_t i = 0; i < paper->wereShown.size() && i < paper->hero->m_Shapes.size(); i++) {
            paper->hero->m_Shapes[i]->m_Visible = paper->wereShown[i];
        }
    }
    paper.reset();
}

void ShowInMenu(int who) {
    std::unique_ptr<MenuPaper>& paper = GetMenuPaper();
    gfx::SceneObj* scene = nullptr;
    gfx::models::DefaultObj* const hero = pce_GetMenuHero(&scene);
    Figure* const figure = who != 0 && hero != nullptr ? &Figure::GetSpm(portSpmPlayAsName(who)) : nullptr;
    const int anim = figure != nullptr && figure->IsReady() ? figure->FindAnim("M_S_1") : -1;
    // (while the page is out of sight its figure stays, and what stands in for it goes)
    if (anim < 0 || (paper != nullptr && paper->hero != hero)) {
        if (who != 0 && paper != nullptr && hero == nullptr) {
            paper->figure.show(false);
            return;
        }
        // (the figure of a page that is out of sight is there until pce_ForgetMenuPaper)
        DropMenuPaper(paper != nullptr && (hero == nullptr || paper->hero == hero));
        if (anim < 0) {
            return;
        }
    }
    if (paper == nullptr) {
        paper.reset(new MenuPaper{{scene, std::vector<std::string>{PAPER_FILE}}, {}, hero});
    }
    if (paper->figure.build()) {
        paper->paper = PaperPiece();
    }
    View view;
    view.size = portSpmPlayAsScale(who);
    const std::shared_ptr<const Picture> picture = figure->GetPicture(anim, paper->frame, view);
    const float step = GetTimeStep();
    paper->frame += step > 0.0f ? step : 2.0f;  // (the world stands still while the menu is open)
    math::Vec3 scale, move;
    // (until the paper is there, his own figure stands)
    if (paper->figure.getModel() == nullptr || picture == nullptr ||
        !paper->paper.Put(pce::wardrobe::GetObj(paper->figure.getModel(), 0), picture, &scale, &move)) {
        return;
    }
    for (size_t i = 0; i < hero->m_Shapes.size(); i++) {
        if (i >= paper->wereShown.size()) {
            paper->wereShown.push_back(hero->m_Shapes[i]->m_Visible);
        }
        hero->m_Shapes[i]->m_Visible = false;
    }
    paper->figure.show(true);
    paper->figure.setPlace(math::Mtx43::MakeScale(scale) * math::Mtx43::MakeTranslation(move) * math::Mtx43(hero->m_Srt->m_WorldMatrix._m));
}

AfterWorld s_World([] {
    static Actor& s_Field = *new Actor(false);  // (never deleted: the game may be gone first)
    static Actor& s_Battle = *new Actor(true);
    static bool s_IsShown = false;
    const bool isOn = GetSetting("spm_playas", 0, 0, 1) != 0 && portSpmLinked() != 0 && portSpmPlayAsName(portPlayAs()) != nullptr && IsPlain(portPlayAs());
    if (!isOn && !s_IsShown) {
        return;
    }
    s_IsShown = isOn;
    if (isOn) {
        Tell();
    }
    const int who = isOn ? portPlayAs() : 0;
    wld::btl::unit::BTLUNIT* const unit = wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->m_Active ? wld::btl::g_BattleWork->getMario() : nullptr;
    Show(&s_Battle, GetBody(unit), who, true);
    wld::fld::player::Player* const player = features::IsInGame() && unit == nullptr ? features::GetPlayer() : nullptr;
    const bool isMario = pouch::g_PouchData != nullptr && pouch::g_PouchData->side == pouch::SIDE_MARIO;
    Show(&s_Field, player != nullptr && isMario ? player->m_ModelLoads.m_Model.get() : nullptr, who, false);
    ShowInMenu(who);
});

}  // namespace

void ForgetMenuPaper() { DropMenuPaper(false); }

}  // namespace linked

void pce_ForgetMenuPaper() { linked::ForgetMenuPaper(); }
