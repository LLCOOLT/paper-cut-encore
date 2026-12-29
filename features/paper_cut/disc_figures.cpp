// "Original characters": everyone as the GameCube disc's flat figures. A figure is posed and drawn into a picture by Paper Cut's code
// (linked_figure.h), and the picture stands in the character's place as paper (linked_paper.h); who he is, how he moves and what
// he does stays this game's.
//
// This game asks for most motions by the names that they had in the GameCube game ("KNP_W_1"), so the figure plays the one that the
// character is asked for. When a figure has none of that name, he stands, talks, walks or runs by the table of kinds; a shape
// that only this game has (Mario as a plane, say) stays this game's.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "disc_files.h"
#include "field_numbers.h"
#include "framework/kit.h"
#include "linked_figure.h"
#include "linked_sprite.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/model.h"
#include "wld/btl/unit/parts.h"
#include "wld/chr/chr.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace linked {
namespace {

using namespace pce;

const struct Kind {
    const char* name;
    const char* file;
    const char *stand, *talk, *walk, *run;
} KINDS[] = {
#include "disc_kinds.inc"
};
const struct Enemy {
    int number;
    const char* label;
    const char* file;
    const char* stand;
} ENEMIES[] = {
#include "disc_enemies.inc"
};

bool IsTraced() {
    static const bool s_IsTraced = getenv("PCE_DISC_TRACE") != nullptr;
    return s_IsTraced;
}

const Kind* FindKind(const char* name) {
    static const auto& s_Kinds = *[] {
        auto* const kinds = new std::map<std::string, const Kind*>;
        for (const Kind& kind : KINDS) {
            kinds->emplace(kind.name, &kind);
        }
        return kinds;
    }();
    const auto found = name != nullptr ? s_Kinds.find(name) : s_Kinds.end();
    return found != s_Kinds.end() ? found->second : nullptr;
}

const Enemy* FindEnemy(int number) {
    for (const Enemy& enemy : ENEMIES) {
        if (enemy.number == number) {
            return &enemy;
        }
    }
    return nullptr;
}

/** Whoever has a figure now. */
struct Shown {
    explicit Shown(bool isBattle) : actor(isBattle) {}
    Actor actor;
    unsigned turn = 0;
    std::string traced;
};
std::map<const wld::base::Model*, std::unique_ptr<Shown>>& s_Shown = *new std::map<const wld::base::Model*, std::unique_ptr<Shown>>;
unsigned s_Turn = 0;

struct Motions {
    const char *stand, *talk, *walk, *run;
};

/**
 * What this game's own motions, which had no name in the GameCube game, are nearest to there: by a part of the clip's name, the
 * letter and number of the original's. Its letters mean the same for nearly everyone (its fighters' tables of poses): S stands, N
 * sleeps, Y is weak, K and X are confused, Q guards, D is hurt, I is shocked, A attacks.
 */
const struct Nearest {
    const char* part;
    const char* marios[3];
    const char* others[4];
} NEAREST[] = {
    {"Think", {"C_3"}, {"S_1"}},
    {"Trampl", {"J_1D", "J_1B"}, {"J_1B", "A_1"}},
    {"FightA2", {"J_1A", "J_1B"}, {"S_1"}},
    {"Sleep", {"N_5", "N_2"}, {"N_1"}},
    {"Dizzy", {"Z_10", "X_1"}, {"K_1", "X_1", "Y_1"}},
    {"Confu", {"X_1"}, {"K_1", "X_1"}},
    {"Tired", {"S_3"}, {"Y_1", "D_2"}},
    {"Guard", {"B_2"}, {"Q_1", "G_1"}},
    {"Appeal", {"N_8"}, {"A_1", "O_1", "T_1"}},
    {"Item", {"I_1"}, {"I_1"}},
    {"Win", {"V_2", "V_1"}, {"V_1", "O_1", "T_1"}},
    {"Victory", {"V_2", "V_1"}, {"V_1", "O_1", "T_1"}},
    {"Happy", {"V_2", "V_1"}, {"V_1", "O_1", "T_1"}},
    {"Joy", {"V_2", "V_1"}, {"V_1", "O_1", "T_1"}},
    {"Burn", {"D_6"}, {"I_1", "D_1"}},
    {"Fire", {"D_6"}, {"I_1", "D_1"}},
    {"Surprise", {"O_1"}, {"O_1", "I_1"}},
    {"Damage", {"D_1"}, {"D_1"}},
    {"Bound", {"D_2"}, {"D_1"}},
    {"Crash", {"D_2"}, {"D_1"}},
    {"Dead", {"D_2", "D_1"}, {"D_1"}},
    {"Land", {"J_1D"}, {"S_1"}},
    {"JumpB", {"J_1C"}, {"J_1C", "J_1B", "R_1"}},
    {"Fall", {"J_1C"}, {"J_1C", "J_1B", "R_1"}},
    {"Jump", {"J_1B"}, {"J_1B", "J_1A", "R_1", "W_1"}},
    {"Attack", {"A_1A"}, {"A_1", "A_1A", "A_2"}},
};

/** The motion and the figure that has it: the GameCube game keeps Mario's in several files. */
struct Found {
    Figure* figure = nullptr;
    int motion = -1;
};

/**
 * Which of the motions is played. This game's tables name each of a character's motions by what it is ("静止") and by its name in the
 * GameCube game ("KNP_S_1") alike, so the one that plays now is looked up among them by its own name here.
 */
Found FindMotion(const std::vector<Figure*>& figures, const wld::chr::ModelCtrl& control, const char* playing, const Motions& motions, const char* ending, Doing doing) {
    Found found;
    const auto find = [&](const std::string& name) {
        for (size_t i = 0; !name.empty() && found.motion < 0 && i < figures.size(); i++) {
            found.motion = figures[i]->FindAnim((name + ending).c_str());
            found.figure = figures[i];
        }
        return found.motion >= 0;
    };
    if (!control.m_AnimeNames.empty() && find(control.m_AnimeNames[0])) {
        return found;
    }
    const auto entry = std::find_if(control.m_Motions.begin(), control.m_Motions.end(), [&](const auto& one) { return one.name == control.m_MotionName; });
    for (int turn = 0; entry != control.m_Motions.end() && turn < 6; turn++) {
        for (const auto& clip : entry->styles[static_cast<size_t>((control.m_ModelStyle + turn) % 6)]) {
            if (clip.name == playing && find(clip.key)) {
                return found;
            }
        }
    }
    // "KUR_S_1": what stands before the letter is the character's.
    const std::string stand = motions.stand != nullptr ? motions.stand : "";
    const size_t number = stand.rfind('_'), letter = number != std::string::npos && number > 0 ? stand.rfind('_', number - 1) : std::string::npos;
    const std::string own = letter != std::string::npos ? stand.substr(0, letter + 1) : "";
    for (const Nearest& nearest : NEAREST) {
        if (strstr(playing, nearest.part) == nullptr) {
            continue;
        }
        for (const char* const name : nearest.others) {
            if (name != nullptr && own != "M_" && find(own + name)) {
                return found;
            }
        }
        for (const char* const name : nearest.marios) {
            if (name != nullptr && own == "M_" && find(own + name)) {
                return found;
            }
        }
        break;
    }
    const char* const other = doing == DOING_TALK ? motions.talk : doing == DOING_WALK ? motions.walk : doing == DOING_RUN ? motions.run : motions.stand;
    if ((other == nullptr || !find(other)) && !stand.empty()) {
        find(stand);
    }
    return found;
}

void Show(wld::chr::ModelCtrl& control, bool isBattle, const std::vector<std::string>& files, const Motions& motions, const char* who, const char* ending = "") {
    wld::base::Model* const model = control.m_Model.get();
    if (model == nullptr || files.empty() || files[0].empty()) {
        return;
    }
    std::unique_ptr<Shown>& shown = s_Shown[model];
    if (shown == nullptr) {
        shown = std::make_unique<Shown>(isBattle);
    }
    shown->turn = s_Turn;
    std::vector<Figure*> figures;
    bool isReady = !shown->actor.IsTaken(model);
    for (const std::string& file : files) {
        Figure& figure = Figure::GetDisc(file);
        if (figure.IsReady()) {
            figures.push_back(&figure);
        } else {
            isReady = isReady && file != files[0];
        }
    }
    const char* const playing = GetAnimeName(model);
    const Found found = isReady ? FindMotion(figures, control, playing, motions, ending, GetDoing(model)) : Found();
    if (IsTraced()) {
        const std::string now = std::string(who) + " " + (control.m_MotionSource != nullptr ? control.m_MotionSource->id : "?") + " " + control.m_MotionName + " " +
                                (control.m_AnimeNames.empty() ? "" : control.m_AnimeNames[0]) + " (" + playing + ") style " + std::to_string(control.m_ModelStyle) + ": " +
                                files[0] + " " + (found.motion >= 0 ? found.figure->GetAnimName(found.motion) : isReady ? "none" : "not ready");
        if (now != shown->traced) {
            shown->traced = now;
            fprintf(stderr, "[gc figure] %s\n", now.c_str());
        }
    }
    // This game's rooms and people are a fifth of the GameCube game's lengths; `size` counts from Mario's height in linked_figure.cpp.
    View view;
    view.size = 0.2f * 21.8f / 4.0f;
    shown->actor.Update(model, found.motion >= 0 ? found.figure : nullptr, found.motion, 2.0f, view);
}

const int PARTNER_YOSHI = 4;
const Motions MARIO = {"M_S_1", "M_I_2", "M_W_1", "M_R_1"};

/** The emblem that Mario wears gives him other figures, and so does his back: "a" has what he does in rooms, "b" in battle, "e" in scenes. */
std::vector<std::string> GetMario(bool isBack, bool isBattle) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const std::string emblem = pouch.isLWEmblemEquipped() ? "_wl" : pouch.isWEmblemEquipped() ? "_w" : pouch.equipCheckBadge("ITEM_BADGE_SUPER_EMBLEM_L") > 0 ? "_l" : "";
    if (isBack) {
        return {"a_mario" + (emblem.empty() ? "_" : emblem) + "r"};
    }
    return {(isBattle ? "b_mario" : "a_mario") + emblem, (isBattle ? "a_mario" : "b_mario") + emblem, "e_mario" + emblem};
}

const struct Partner {
    const char* file;
    Motions motions;
} PARTNERS[] = {
    {"", {}},
    {"c_pkr", {"PKR_S_1", "PKR_T_1", "PKR_W_1", "PKR_R_1"}},
    {"c_pnk", {"PNK_S_1", "PNK_T_1", "PNK_W_1", "PNK_R_1"}},
    {"c_bomt_n", {"S_1", "T_1", "W_1", "R_1"}},
    {"c_babyyoshi", {"PYS_S_1", "PYS_T_1", "PYS_W_1", "PYS_R_1"}},
    {"c_windy", {"PWD_S_1", "PWD_T_1", "PWD_W_1", "PWD_R_1"}},
    {"c_vivian", {"PTR_S_1", "PTR_T_1", "PTR_W_1", "PTR_R_1"}},
    {"c_tyutyu", {"PCH_S_1", "PCH_T_1", "PCH_W_1", "PCH_R_1"}},
};

void ShowPartner(wld::chr::ModelCtrl& control, bool isBattle, int place) {
    if (place < 1 || place > 7) {
        return;
    }
    std::string file = PARTNERS[place].file;
    if (place == PARTNER_YOSHI) {
        const int color = pouch::g_PouchData->party[PARTNER_YOSHI].color;
        file += color > 0 && color < 7 ? std::to_string(color + 1) : "";  // (a figure for each of his colours)
    }
    Show(control, isBattle, {file}, PARTNERS[place].motions, "partner");
}

void ShowField() {
    if (wld::fld::npc::g_Manager != nullptr) {
        for (wld::fld::npc::Npc* const npc : wld::fld::npc::g_Manager->getNpcList()) {
            if (const Kind* const kind = FindKind(npc->m_ModelLoads.m_MotionSource != nullptr ? npc->m_ModelLoads.m_MotionSource->id : nullptr)) {
                Show(npc->m_ModelLoads, false, {kind->file}, {kind->stand, kind->talk, kind->walk, kind->run}, "npc");
            }
        }
    }
    wld::fld::player::Player* const player = features::GetPlayer();
    if (player == nullptr) {
        return;
    }
    // (Peach and Bowser, whom he plays now and then, stay this game's)
    if (player->m_ModelLoads.m_MotionSource != nullptr && strcmp(player->m_ModelLoads.m_MotionSource->id, "P_MAR") == 0) {
        const bool isBack = player->m_ModelLoads.m_ModelStyle % 2 != 0;
        Show(player->m_ModelLoads, false, GetMario(isBack, false), MARIO, "Mario", isBack ? "R" : "");
    }
    if (player->m_Party != nullptr) {
        ShowPartner(player->m_Party->m_ModelLoads, false, player->m_Party->m_PartyMemberType);
    }
}

void ShowBattle() {
    for (wld::btl::unit::BTLUNIT* const unit : wld::btl::g_BattleWork->m_Units) {
        wld::btl::unit::UNITPARTS* const part = unit != nullptr ? unit->findBodyParts() : nullptr;
        wld::btl::unit::Model* const model = part != nullptr ? part->m_Model.get() : nullptr;
        if (model == nullptr) {
            continue;
        }
        const Enemy* const enemy = FindEnemy(field::GetEnemyNumber(unit->m_Kind.c_str()));
        if (unit == wld::btl::g_BattleWork->getMario()) {
            Show(model->m_ModelLoads, true, GetMario(false, true), MARIO, "Mario");
        } else if (unit == wld::btl::g_BattleWork->getParty()) {
            ShowPartner(model->m_ModelLoads, true, wld::btl::g_BattleWork->getPartyId(unit->m_Kind));
        } else if (enemy != nullptr) {
            Show(model->m_ModelLoads, true, {enemy->file}, {enemy->stand, nullptr, nullptr, nullptr}, unit->m_Kind.c_str());
        } else if (IsTraced()) {
            fprintf(stderr, "[gc figure] %s: no figure is known\n", unit->m_Kind.c_str());
        }
    }
}

void Update() {
    s_Turn++;
    if (IsOriginal("disc_figures") && features::IsInGame()) {
        if (wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->m_Active) {
            ShowBattle();
        } else {
            ShowField();
        }
    }
    for (auto it = s_Shown.begin(); it != s_Shown.end();) {
        it = it->second->turn != s_Turn ? s_Shown.erase(it) : std::next(it);  // (he gets his own look back)
    }
}
AfterWorld s_Drawn(Update);

const bool s_IsAdded = [] {
    portSettingsDeclare("disc_figures", 1, 0, 1);
    portSettingsAddToggle("Graphics", "Original characters", "Mario, partners, everyone you meet and the enemies as the GameCube game's paper figures.",
                          0, "disc_figures", "gamecube original characters figures models enemies partners mario");
    portSettingsSetShown("disc_figures", [] { return HasDisc() ? 1 : 0; });
    portSettingsSetInsideOnly("Original characters", "Original look");
    return true;
}();

}  // namespace
}  // namespace linked
