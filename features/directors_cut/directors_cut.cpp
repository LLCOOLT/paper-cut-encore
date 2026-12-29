// Director's Cut: what the game's code and data still have but never use, put back. It is Paper Cut's mode with this version's own
// remains: four badges, the second set of Boggly Woods' enemies, and three battles that no enemy leads to.
#include "directors_cut.h"

#include <imgui.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>

#include <random>

#include "encore/directors_cut.h"
#include "encore/features.h"
#include "encore/steady.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "framework/mode.h"
#include "new_items/items.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace pce {
namespace directors_cut {
namespace {

using wld::btl::data::BattleGroupData;

bool IsOn() { return pce_GetOption("directors_cut.on") != 0 && !features::IsModeOn(); }

// The battle system knows these four by name and has their moves, but there are no such items (Triple Dip is one that nothing gives).
// So three get rows under the game's own names: a move looks its badge up there. Names, texts and prices are Paper Cut's.
const struct CutBadge {
    const char* id;
    const char* grant;  // the item of the game it stands for; null: it is the badge itself
    const char* look;
    const char* label;
    const char* name;
    const char* text;
    s32 bp;
    s32 price;
} BADGES[] = {
    {"ITEM_BADGE_SUPER_CHARGE", nullptr, "ITEM_BADGE_CHARGE", "DIRECTORS_CUT_SUPER_CHARGE", "Super Charge",
     "Wear this to use Super Charge. The first badge builds up as much as Charge, each further one twice as much. A move cut from the original game.", 2, 80},
    {"ITEM_BADGE_SUPER_CHARGE_P", nullptr, "ITEM_BADGE_CHARGE_P", "DIRECTORS_CUT_SUPER_CHARGE_P", "Super Charge P",
     "Wear this to let your partner use Super Charge, which builds up more than Charge once several are worn. A move cut from the original "
     "game.",
     2, 80},
    {"PCE_CUT_TRIPLE_DIP", "ITEM_BADGE_3KAI_ITEM", "ITEM_BADGE_3KAI_ITEM", "DIRECTORS_CUT_TRIPLE_DIP", "Triple Dip",
     "Wear this to use three items in one turn. It costs 8 FP. Cut from the original game, where only two Double Dips gave it.", 3, 200},
    {"ITEM_BADGE_NANIKA_LUCKY_P", nullptr, "ITEM_BADGE_NANIKA_LUCKY", "DIRECTORS_CUT_LUCKY_START_P", "Lucky Start P",
     "Wear this to give your partner a lucky bonus at the start of each battle. Cut from the original game.", 2, 100},
};

// Boggly Woods' enemies have two battles each, and this switch chooses: the badge it is named after never set it.
const char WOODS_FLAG[] = "GSWF_GOT_A_JISHIN_HAMMER_BADGE_IN_WIN_02";

// Battles in the areas' data that no enemy names, and the battle of a like enemy in the same area that can turn into each.
const struct {
    const char* from;
    const char* cut;
} BATTLES[] = {
    {"tik_20_02_off_1", "tik_20_03_off_1"},
    {"dou_03_02_off_01", "dou_03_01_off_01"},
    {"aji_01_02_off_1", "aji_09_01_off_1"},
};

const struct {
    const char* title;
    const char* text;
} PAGES[] = {
    {"Boggly Woods' other enemies",
     "Boggly Woods has a second set of enemy groups in its data, chosen by a flag nothing in the game ever sets. With Director's Cut "
     "its field enemies draw from that set."},
    {"Three lost battles",
     "The Rogueport sewers, Pirate's Grotto and the X-Naut Fortress each have a battle in their data that no enemy leads to: three "
     "Spanias, a Bill Blaster with a Bulky Bob-omb, and four X-Nauts with a scientist. With Director's Cut an enemy of the same area "
     "sometimes does."},
};

const BattleGroupData* FindGroup(const char* name) {
    wld::res::ResElf* file = wld::btl::data::g_DisposRes.get() != nullptr ? wld::btl::data::g_DisposRes.getAs<wld::res::ResElf>() : nullptr;
    const BattleGroupData* group =
        file != nullptr ? static_cast<const BattleGroupData*>(file->m_File->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
    for (; group != nullptr && group->name != nullptr; group++) {
        if (strcmp(group->name, name) == 0) {
            return group;
        }
    }
    return nullptr;
}

std::u16string Translate(const char* english) { return features::ToWide(portTr(english)); }

void OpenJournal() {
    game_ui::ListPage page;
    page.title = [] { return Translate("Director's Cut journal"); };
    page.rows = [] {
        std::vector<game_ui::ListRow> rows;
        for (const CutBadge& badge : BADGES) {
            rows.push_back({Translate(badge.name), u"", Translate(badge.text), [] {}});
        }
        for (const auto& entry : PAGES) {
            rows.push_back({Translate(entry.title), u"", Translate(entry.text), [] {}});
        }
        return rows;
    };
    game_ui::OpenList(page);
}
features::OnButton s_Journal("directors_cut.journal", OpenJournal);

/** Its rows in Settings > Modes, where Paper Cut has them; the text says what is restored here. */
const bool s_IsRowThere = [] {
    portSettingsDeclare("directors_cut", 0, 0, 1);
    portSettingsAddToggle("Modes", "Director's Cut",
                          "Content the game still has but never uses, put back: cut badges sold for coins in Rogueport's plaza, Boggly Woods' other "
                          "enemies and three battles nothing starts. Each has a page in the Director's Cut journal below. Its enemies and battles from "
                          "the next room.",
                          PORT_SETTING_CHANGES_PLAY | PORT_SETTING_CHANGES_SAVES, "directors_cut",
                          "director's cut directors restored unused cut content badges enemies super charge triple dip lucky start");
    static const PortPauseForm s_Form = {"Modes", "Director's Cut journal",
                                         [](PortPauseRow* out, int max) {
                                             int count = 0;
                                             const auto add = [&](const char* name, const char* text) {
                                                 if (count < max) {
                                                     out[count++] = portPauseRow(name, text, nullptr, count);
                                                 }
                                             };
                                             for (const CutBadge& badge : BADGES) {
                                                 add(badge.name, badge.text);
                                             }
                                             for (const auto& entry : PAGES) {
                                                 add(entry.title, entry.text);
                                             }
                                             return count;
                                         },
                                         [](int, int) -> const char* { return nullptr; }};
    portSettingsAddSection("Modes", "Director's Cut journal", nullptr, 0,
                           [](int) {
                               for (const CutBadge& badge : BADGES) {
                                   ImGui::TextWrapped("%s: %s", portTr(badge.name), portTr(badge.text));
                               }
                               for (const auto& entry : PAGES) {
                                   ImGui::TextWrapped("%s: %s", portTr(entry.title), portTr(entry.text));
                               }
                           },
                           "director's cut journal restored unused cut content");
    portPauseAddForm(&s_Form);
    return true;
}();

}  // namespace

void AddBadges() {
    for (const CutBadge& badge : BADGES) {
        std::vector<std::string> grants;
        if (badge.grant != nullptr) {
            grants.push_back(badge.grant);
        }
        new_items::PutBadge({badge.id, badge.look, badge.label, grants, badge.bp, badge.price});
    }
}

void WriteTexts() {
    for (const CutBadge& badge : BADGES) {
        features::SetText(badge.label, Translate(badge.name));
        features::SetText(std::string(badge.label) + "_ABOUT", Translate(badge.text));
    }
    // The move's name is in the game's texts, but not what it does.
    features::SetText("btl_hlp_cmd_operation_super_charge", Translate("Builds up attack power. With several badges, more than Charge."));
}

std::vector<std::string> GetStock() {
    std::vector<std::string> stock;
    for (const CutBadge& badge : BADGES) {
        if (IsOn() && pouch::g_PouchData != nullptr && pouch::g_PouchData->checkItem(badge.id) == 0) {
            stock.push_back(badge.id);
        }
    }
    return stock;
}

bool IsOffered(const char* item) {
    return IsOn() && std::any_of(std::begin(BADGES), std::end(BADGES), [item](const CutBadge& badge) { return strcmp(badge.id, item) == 0; });
}

}  // namespace directors_cut
}  // namespace pce

bool pce_IsCutBattleFlag(const char* flag) {
    using namespace pce::directors_cut;
    return strcmp(flag, WOODS_FLAG) == 0 && IsOn();
}

const wld::btl::data::BattleGroupData* pce_RestoreBattleGroup(const wld::btl::data::BattleGroupData* group) {
    using namespace pce::directors_cut;
    if (!IsOn()) {
        return group;
    }
    // Its own numbers, so that the game's stay as they are.
    static std::minstd_rand s_Random(std::random_device{}());
    for (const auto& battle : BATTLES) {
        if (strcmp(group->name, battle.from) == 0 && (pce_GetSeed(static_cast<u32>(s_Random())) >> 8) % 2 == 0) {
            const BattleGroupData* const cut = FindGroup(battle.cut);
            if (cut != nullptr) {
                fprintf(stderr, "[directors_cut] %s instead of %s\n", battle.cut, battle.from);
                return cut;
            }
        }
    }
    return group;
}
