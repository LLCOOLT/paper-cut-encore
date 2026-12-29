// The second screen (companion.h): the snapshot of the game that Paper Cut's code reads (port/companion.h), and what a touch there has
// the game do. That goes by the game's own ways: its script for another partner, its window for an item, its Start menu.
#include <stdio.h>
#include <string.h>

#include <deque>
#include <mutex>
#include <string>

#include "battle_info/names.h"
#include "journal_quests.h"  // before hud.h, whose pce::gfx its header would take for the game's

#include "as/context.h"
#include "as/manager.h"
#include "as/string.h"
#include "companion.h"
#include "controllers_item_wheel.h"
#include "coop/coop.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "list_window/list_window.h"
#include "mode_kit/kit.h"
#include "port/area_maps.h"
#include "port/companion.h"
#include "port/companion_menu.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/places.h"
#include "shared/shared.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/monosiri.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"
#include "ui/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/fld/constants.h"
#include "wld/fld/item/data.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

extern "C" int portCollectiblesHere(int* pieces, int* piecesTotal, int* sprites, int* spritesTotal);

namespace pce {
namespace companion {
namespace {

using ::wld::btl::g_BattleWork;
using ::wld::btl::unit::BTLUNIT;

const int FILL_FRAMES = 3;    // from one snapshot to the next
const int WAIT_FRAMES = 45;   // a wish waits so long for Mario: a second and a half

std::mutex s_Lock;               // the presenters have threads of their own
PortCompanionSnapshot s_Shown;   // under the lock
bool s_IsWanted = false;         // by another reader (portCompanionWant)

void Copy(char* out, size_t size, const std::string& text) {
    snprintf(out, size, "%s", text.c_str());
    // (never half a letter)
    size_t length = strlen(out);
    if (length < text.size()) {
        while (length > 0 && (static_cast<unsigned char>(text[length]) & 0xc0) == 0x80) {
            length--;
        }
        out[length] = '\0';
    }
}
void CopyGame(char* out, size_t size, const char* label) { Copy(out, size, label != nullptr ? shared::ToUtf8(hud::GetGameText(label)) : std::string()); }

void FillParty(PortCompanionSnapshot* s, const ::ui::hud::StatusValues& values) {
    // The partners' numbers in Paper Cut are the GameCube game's.
    static const int NUMBERS[pouch::PARTY_COUNT] = {0, 1, 2, 3, 4, 5, 6, 7};
    pouch::PouchData& p = *pouch::g_PouchData;
    PortCompanionMember& mario = s->members[s->memberCount++];
    mario.hp = values.hp;
    mario.maxHp = values.maxHp;
    CopyGame(mario.name, sizeof(mario.name), "btl_un_mario");
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        const pouch::PouchParty& party = p.party[id];
        if (!party.joined) {
            continue;
        }
        PortCompanionMember& member = s->members[s->memberCount++];
        const bool isOut = values.partyId == id;
        member.id = NUMBERS[id];
        member.hp = isOut ? values.partyHp : party.hp;
        member.maxHp = isOut ? values.partyMaxHp : party.maxHp;
        member.rank = party.lv;
        member.out = isOut ? 1 : party.away ? -1 : 0;
        CopyGame(member.name, sizeof(member.name), p.getPartyName(id));
    }
}

void FillBag(PortCompanionSnapshot* s) {
    pouch::PouchData& p = *pouch::g_PouchData;
    for (int slot = 0; slot < pouch::HAVE_ITEM_COUNT && s->itemCount < PORT_COMPANION_ITEMS; slot++) {
        const ::wld::fld::item::ItemData* const data = ::wld::fld::item::GetData(p.haveItems[slot].c_str());
        if (data == nullptr || p.haveItems[slot] == pouch::ITEM_NULL) {
            continue;
        }
        PortCompanionItem& item = s->items[s->itemCount++];
        item.id = slot;
        item.hp = data->hpGain;
        item.fp = data->fpGain;
        item.usable = data->statField;
        CopyGame(item.name, sizeof(item.name), data->labelName);
    }
    for (int slot = 0; slot < pouch::BADGE_COUNT; slot++) {
        const ::wld::fld::item::ItemData* const data = ::wld::fld::item::GetData(p.equipBadges[slot].c_str());
        if (data == nullptr || p.equipBadges[slot] == pouch::ITEM_NULL) {
            continue;
        }
        s->badgeTotal++;
        char name[PORT_COMPANION_NAME];
        CopyGame(name, sizeof(name), data->labelName);
        int i = 0;
        while (i < s->badgeCount && strcmp(s->badges[i].name, name) != 0) {
            i++;
        }
        if (i < s->badgeCount) {
            s->badges[i].count++;
        } else if (s->badgeCount < PORT_COMPANION_BADGES) {
            PortCompanionBadge& badge = s->badges[s->badgeCount++];
            badge.id = slot;
            badge.count = 1;
            badge.bp = data->needBp;
            memcpy(badge.name, name, sizeof(name));
        }
    }
}

void FillPlace(PortCompanionSnapshot* s) {
    const std::string map = pouch::g_PouchData->mapName;
    const std::string area = shared::ToUtf8(shared::GetGameAreaName(map));
    Copy(s->area, sizeof(s->area), area.empty() ? shared::GetAreaName(map) : area);
    Copy(s->map, sizeof(s->map), map);
    Copy(s->hint, sizeof(s->hint), journal_quests::GetNextStep());
    portCollectiblesHere(&s->pieces, &s->piecesTotal, &s->sprites, &s->spritesTotal);
    portAreaMapBuild(nullptr, &s->areaMap);
    ::wld::fld::player::Player* const mario = features::GetPlayer();
    if (s->scene != 1 || mario == nullptr) {
        return;
    }
    const auto add = [s](const math::Vec3& at, int kind) {
        if (s->dotCount >= PORT_COMPANION_DOTS) {
            return;
        }
        PortCompanionDot& dot = s->dots[s->dotCount++];
        dot = {at.get_x(), at.get_z(), kind};
        for (int i = 0; i < 2; i++) {
            const float place = i == 0 ? dot.x : dot.z;
            s->boxMin[i] = s->dotCount == 1 || place < s->boxMin[i] ? place : s->boxMin[i];
            s->boxMax[i] = s->dotCount == 1 || place > s->boxMax[i] ? place : s->boxMax[i];
        }
    };
    add(mario->m_Position, 0);
    if (mario->m_Party != nullptr) {
        add(mario->m_Party->m_Position, 1);
    }
    if (::wld::fld::npc::g_Manager != nullptr) {
        for (const ::wld::fld::npc::Npc* npc : ::wld::fld::npc::g_Manager->getNpcList()) {
            if (npc != nullptr) {
                add(npc->m_Position, npc->m_BattleSetData.m_Group != nullptr ? 3 : 2);
            }
        }
    }
}

void FillBattle(PortCompanionSnapshot* s) {
    s->orderActive = -1;
    if (!hud::IsInBattle() || g_BattleWork == nullptr) {
        return;
    }
    s->turn = g_BattleWork->m_Turn;
    const auto isThere = [](BTLUNIT* unit) {
        return unit != nullptr && !battle_info::IsDead(unit) && (unit->m_Attribute & (::wld::btl::unit::UNITATTR_Corpse | ::wld::btl::unit::UNITATTR_DispOff)) == 0;
    };
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        const ::ui::hud::MonosiriData* const data = unit != nullptr ? ::ui::hud::GetMonosiriData(unit->m_Kind.c_str()) : nullptr;
        if (!isThere(unit) || unit->m_Belong != ::wld::btl::unit::BTL_BELONG_MONSTER || data == nullptr || data->name == nullptr ||
            s->enemyCount >= PORT_COMPANION_ENEMIES) {
            continue;
        }
        PortCompanionEnemy& enemy = s->enemies[s->enemyCount++];
        enemy.unitId = unit->m_Id;
        enemy.known = ::ui::hud::IsMonosiriDone(unit);
        enemy.hpShown = battle_info::IsHpShown(unit);
        enemy.hp = unit->m_Hp;
        enemy.maxHp = unit->m_MaxHp;
        enemy.defense = data->defense < 888 ? data->defense : 0;
        enemy.acting = unit->m_Id == g_BattleWork->m_AttackUnitId;
        Copy(enemy.name, sizeof(enemy.name), shared::ToUtf8(battle_info::GetUnitName(unit)));
        if (enemy.known) {
            CopyGame(enemy.text, sizeof(enemy.text), data->logText != nullptr ? data->logText : data->tattle);
        }
    }
    for (const s32 id : g_BattleWork->m_UnitOrder) {
        if (id == -1 || s->orderCount >= PORT_COMPANION_ORDER) {
            break;
        }
        BTLUNIT* const unit = g_BattleWork->getUnit(id);
        const std::u16string name = isThere(unit) ? battle_info::GetUnitName(unit) : std::u16string();
        if (name.empty()) {
            continue;
        }
        s->orderActive = id == g_BattleWork->m_AttackUnitId ? s->orderCount : s->orderActive;
        Copy(s->order[s->orderCount++], sizeof(s->order[0]), shared::ToUtf8(name));
    }
}

void Fill() {
    static PortCompanionSnapshot s_Work;
    PortCompanionSnapshot* const s = &s_Work;
    const unsigned serial = s->serial + 1;
    memset(static_cast<void*>(s), 0, sizeof(*s));
    s->serial = serial;
    s->orderActive = -1;
    if (hud::IsInGame() && pouch::g_PouchData != nullptr) {
        const pouch::PouchData& p = *pouch::g_PouchData;
        ::ui::hud::StatusValues values;
        ::ui::hud::GetStatusValues(&values);
        s->scene = hud::IsInBattle() ? 2 : 1;
        s->fieldReady = list_window::GetFreePlayer() != nullptr;
        s->level = p.level;
        s->starPoints = values.starPoint;
        s->coins = values.coin;
        s->starPieces = p.starPiece;
        s->shineSprites = p.superCoin;
        s->fp = values.fp;
        s->maxFp = values.maxFp;
        s->bp = p.unallocatedBp;
        s->maxBp = p.maxBp;
        s->sp = values.ap;
        s->maxSp = values.maxAp;
        static const char* const STARS[7] = {"ITEM_KEY_DIAMOND_STAR", "ITEM_KEY_EMERALDSTAR", "ITEM_KEY_GOLD_STAR", "ITEM_KEY_RUBYSTAR",
                                             "ITEM_KEY_SAPPHIRESTAR", "ITEM_KEY_GARNETSTAR", "ITEM_KEY_CRYSTAL_STAR"};
        for (int i = 0; i < 7; i++) {
            s->crystalStars |= (p.starStones >> (pouch::STARSTONE_2 + i) & 1) << i;
            Copy(s->crystalNames[i], sizeof(s->crystalNames[i]), modes::GetItemName(STARS[i]));
        }
        Copy(s->coinName, sizeof(s->coinName), modes::GetItemName("ITEM_USE_COIN"));
        Copy(s->pieceName, sizeof(s->pieceName), modes::GetItemName("ITEM_USE_STARPIECE"));
        Copy(s->spriteName, sizeof(s->spriteName), modes::GetItemName("ITEM_KEY_POWERUP"));
        FillParty(s, values);
        FillBag(s);
        FillPlace(s);
        FillBattle(s);
    }
    std::lock_guard<std::mutex> lock(s_Lock);
    s_Shown = *s;
}

// ---------------------------------------------------------------------------------------------------------------------
// What the page asks for
// ---------------------------------------------------------------------------------------------------------------------

struct Asked {
    Wish wish;
    int value, target, frames;
};
std::deque<Asked> s_Asked;  // under the lock

bool s_IsLogWanted = false;  // the menu's Tattle Log, as soon as the Journal is there

/** One wish while Mario is free. False: it can't be done at all. */
bool Grant(const Asked& asked) {
    pouch::PouchData& p = *pouch::g_PouchData;
    switch (asked.wish) {
    case WISH_PARTNER: {
        const s32 id = asked.value;
        const bool isThere = id > 0 && id < pouch::PARTY_COUNT && p.party[id].joined && !p.party[id].away;
        if (!isThere || id == p.followingParty || coop::IsCompanion(id) || p.side != pouch::SIDE_MARIO) {
            return false;
        }
        fprintf(stderr, "[companion] partner %d\n", static_cast<int>(id));
        // (the script of the Start menu's own choice, as features/coop/actions.cpp starts it)
        as::ContextHandle context = as::g_Manager->createNamedContext("ui_party_change", as::ScriptHandle(), "void party::ui_party_change()", 0,
                                                                      ::wld::fld::RUN_CTRL_MENU, as::CONTEXT_MAIN_THREAD);
        if (as::Context* const script = context.get()) {
            script->m_LocalWork[0] = as::string(::wld::fld::party::g_PartyNames[id]);
            as::g_Manager->executeContext(context);
        }
        list_window::TakePlayer();
        return true;
    }
    case WISH_ITEM:
        fprintf(stderr, "[companion] item %d for %s\n", asked.value, asked.target != 0 ? "the partner" : "Mario");
        return paper_cut::UseItemOf(asked.value, asked.target);
    case WISH_BADGE:
        if (asked.value < 0 || asked.value >= pouch::BADGE_COUNT || !p.unequipBadgeIndex(asked.value)) {
            return false;
        }
        fprintf(stderr, "[companion] badge %d taken off\n", asked.value);
        ::ui::hud::winBadgeOffSe();
        p.reviseMarioParam();
        p.revisePartyParam();
        return true;
    case WISH_MENU:
        if (features::GetPlayer() == nullptr || !::ui::hud::winCanOpen()) {  // (between two rooms there is no Mario to show)
            return false;
        }
        fprintf(stderr, "[companion] the Start menu, page %d\n", asked.value);
        SetMenuAway(true);
        s_IsLogWanted = asked.target != 0;
        ::ui::g_Manager->openMenu(asked.value >= 0 ? asked.value : ::ui::hud::g_WinWork.openPage);
        return true;
    }
    return false;
}

void GrantNext() {
    Asked asked;
    {
        std::lock_guard<std::mutex> lock(s_Lock);
        if (s_Asked.empty()) {
            return;
        }
        asked = s_Asked.front();
        if (s_Asked.front().frames > 0 && list_window::GetFreePlayer() == nullptr) {
            s_Asked.front().frames--;
            return;
        }
        s_Asked.pop_front();
    }
    if (!hud::IsInGame() || pouch::g_PouchData == nullptr) {
        return;
    }
    if (list_window::GetFreePlayer() == nullptr || !Grant(asked)) {
        fprintf(stderr, "[companion] refused\n");
        shared::ShowNotice(features::ToWide(portTr("Not now.")));
    }
}

/** From the Journal's first page on to its Tattle Log, as the player would. */
void OpenLog() {
    using namespace ::ui::hud;
    if (!s_IsLogWanted || g_WinWork.openStep == WIN_OPEN_STEP_CLOSED) {
        return;
    }
    static int s_Frames = 0;
    if (g_WinWork.openStep != WIN_OPEN_STEP_RUN || g_WinWork.state != WIN_STATE_MENU + WIN_MENU_LOG || g_WinWork.logState != WIN_LOG_STATE_PAGES) {
        s_Frames = 0;
        return;
    }
    if (++s_Frames < 10) {
        return;
    }
    s_Frames = 0;
    s_IsLogWanted = false;
    for (size_t i = 0; i < sizeof(g_WinWork.logTexts) / sizeof(g_WinWork.logTexts[0]); i++) {
        if (g_WinWork.logTexts[i].page == WIN_LOG_PAGE_ENEMY && g_WinWork.logTexts[i].enabled) {
            g_WinWork.logCursor = static_cast<s32>(i);
            portCompanionMenuButton(PORT_COMPANION_BUTTON_A);
        }
    }
}

features::EachFrame s_Frame([] {
    static int s_Clock = 0;
    if ((IsShowing() || s_IsWanted) && ++s_Clock >= FILL_FRAMES) {
        s_Clock = 0;
        Fill();
    }
    GrantNext();
    OpenLog();
});

}  // namespace

void Ask(Wish wish, int value, int target) {
    std::lock_guard<std::mutex> lock(s_Lock);
    if (s_Asked.size() < 8) {
        s_Asked.push_back({wish, value, target, WAIT_FRAMES});
    }
}

}  // namespace companion
}  // namespace pce

extern "C" {

void portCompanionWant(int want) { pce::companion::s_IsWanted = want != 0; }

void portCompanionCopy(PortCompanionSnapshot* out) {
    std::lock_guard<std::mutex> lock(pce::companion::s_Lock);
    *out = pce::companion::s_Shown;
}

/** From a presenter with panels of its own (Android's, before the first picture). */
void portCompanionTap(int kind, int arg, int target) {
    using namespace pce::companion;
    switch (kind) {
    case PORT_COMPANION_TAP_ITEM:
    case PORT_COMPANION_TAP_ITEM_ON: {
        // (counted without the bag's empty places)
        PortCompanionSnapshot now;
        portCompanionCopy(&now);
        if (arg >= 0 && arg < now.itemCount) {
            Ask(WISH_ITEM, now.items[arg].id, target != 0);
        }
        break;
    }
    case PORT_COMPANION_TAP_PARTNER: Ask(WISH_PARTNER, arg); break;
    default: break;  // (the others are sent by Paper Cut's own Start menu there)
    }
}

}  // extern "C"
