// Desktop second-screen companion feature.
// Feeds tactical battle telemetry, tattle log notes, map radar, inventory/badges, and P2 co-op split view
// to host/src/companion_window.cpp. Gracefully inactive on single-screen iOS and Android.
#include <stdio.h>
#include <time.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "../../host/src/companion_window.h"
#include "../coop/coop.h"
#include "../framework/kit.h"
#include "../framework/settings.h"
#include "../mode_kit/kit.h"
#include "../shared/places.h"
#include "../shared/shared.h"
#include "encore/features.h"
#include "hud/hud.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace second_screen {
namespace {

enum ViewChoice { VIEW_AUTO, VIEW_TACTICAL, VIEW_TATTLE, VIEW_MAP, VIEW_INVENTORY, VIEW_COOP_SPLIT };

using pce::companion::Line;
using pce::companion::MapMarker;
using pce::companion::Panel;
using pce::companion::Snapshot;

bool s_LoggedUnsupported = false;
std::chrono::steady_clock::time_point s_NextUpdate = {};

std::string LookupItemName(const std::string& id) {
    if (id.empty() || id == "ITEM_NULL") {
        return "";
    }
    const wld::fld::item::ItemData* data = wld::fld::data::GetItemData(id.c_str());
    if (data != nullptr && data->labelName != nullptr) {
        const std::string name = shared::ToUtf8(hud::GetGameText(data->labelName));
        if (!name.empty()) {
            return name;
        }
    }
    return id;
}

std::string Shorten(const std::string& text, size_t maxLen) {
    std::string out;
    out.reserve(std::min(text.size(), maxLen));
    for (unsigned char c : text) {
        if (c == '\r' || c == '\n' || c == '\t') {
            out.push_back(' ');
        } else if (c >= 0x20) {
            out.push_back(static_cast<char>(c));
        }
        if (out.size() >= maxLen) {
            break;
        }
    }
    return out;
}

std::string GetPartnerDisplay(s32 partyId) {
    if (pouch::g_PouchData == nullptr || partyId <= 0 || partyId >= pouch::PARTY_COUNT) {
        return "None";
    }
    const char* nameLabel = pouch::g_PouchData->getPartyName(partyId);
    const std::string name = nameLabel != nullptr ? shared::ToUtf8(hud::GetGameText(nameLabel)) : "";
    return name.empty() ? ("Partner #" + std::to_string(partyId)) : name;
}

Panel BuildTacticalPanel() {
    Panel panel;
    panel.heading = "Tactical Battle View";
    if (!hud::IsInBattle() || wld::btl::g_BattleWork == nullptr) {
        panel.lines.push_back({"No active battle. Stand by on field.", 0xb8b0ccff, false});
        return panel;
    }
    panel.lines.push_back({"Turn " + std::to_string(wld::btl::g_BattleWork->m_Turn), 0xffe084ff, true});
    const wld::btl::unit::BTLUNIT* party = wld::btl::g_BattleWork->getParty();
    if (party != nullptr) {
        panel.lines.push_back(
            {"Partner: HP " + std::to_string(party->m_Hp) + "/" + std::to_string(party->m_MaxHp), 0x9ce0ffff, false});
    }
    int shown = 0;
    for (s32 i = 0; i < wld::btl::UNIT_MAX && shown < 10; i++) {
        const wld::btl::unit::BTLUNIT* unit = wld::btl::g_BattleWork->m_Units[i];
        if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER || unit->m_Hp <= 0) {
            continue;
        }
        std::string flags;
        if (unit->m_Status.m_SleepTurn > 0) flags += " [SLP]";
        if (unit->m_Status.m_StopTurn > 0) flags += " [STP]";
        if (unit->m_Status.m_FreezeTurn > 0) flags += " [FRZ]";
        if (unit->m_Status.m_GuruguruTurn > 0) flags += " [DIZ]";
        if (unit->m_Status.m_ConfusionTurn > 0) flags += " [CNF]";
        if (unit->m_Status.m_PoisonTurn > 0) flags += " [PSN]";
        if (unit->m_Status.m_FireTurn > 0) flags += " [BRN]";
        const std::string line = Shorten(unit->m_Kind, 22) + "  HP " + std::to_string(unit->m_Hp) + "/" +
                                 std::to_string(unit->m_MaxHp) + flags;
        panel.lines.push_back({line, unit->m_Hp * 3 <= unit->m_MaxHp ? 0xff9ea0ff : 0xfff8e8ff, false});
        shown++;
    }
    if (shown == 0) {
        panel.lines.push_back({"All enemies defeated.", 0x9ef5b8ff, false});
    }
    return panel;
}

Panel BuildTattlePanel() {
    Panel panel;
    panel.heading = "Tattle & Enemy Notes";
    const modes::Count count = modes::CountTattles();
    panel.lines.push_back(
        {"Tattle Log: " + std::to_string(count.have) + " / " + std::to_string(count.all), 0xffe084ff, true});
    if (hud::IsInBattle() && wld::btl::g_BattleWork != nullptr) {
        int shown = 0;
        for (s32 i = 0; i < wld::btl::UNIT_MAX && shown < 4; i++) {
            const wld::btl::unit::BTLUNIT* unit = wld::btl::g_BattleWork->m_Units[i];
            if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER || unit->m_Hp <= 0) {
                continue;
            }
            const bool known = modes::IsTattled(unit->m_Kind);
            const std::string ename = modes::GetEnemyName(unit->m_Kind);
            panel.lines.push_back({(ename.empty() ? unit->m_Kind : ename) + (known ? " [TATTLED]" : " [NEW]"),
                                   known ? 0x9ef5b8ff : 0xffc87aff, true});
            if (known) {
                const std::string note = Shorten(modes::GetEnemyText(unit->m_Kind), 62);
                if (!note.empty()) {
                    panel.lines.push_back({note, 0xd8d0ecff, false});
                }
            }
            shown++;
        }
    } else {
        int shown = 0;
        for (const modes::Enemy& enemy : modes::GetEnemies()) {
            if (!modes::IsTattled(enemy.kind)) {
                continue;
            }
            panel.lines.push_back({Shorten(enemy.name, 20) + "  HP " + std::to_string(enemy.hp) + " ATK " +
                                       std::to_string(enemy.attack) + " DEF " + std::to_string(enemy.defense),
                                   0xd8d0ecff, false});
            if (++shown >= 10) {
                break;
            }
        }
        if (shown == 0) {
            panel.lines.push_back({"Use Tattle in battle to record enemy entries.", 0xb8b0ccff, false});
        }
    }
    return panel;
}

Panel BuildInventoryPanel() {
    Panel panel;
    panel.heading = "Inventory & Badges";
    if (pouch::g_PouchData == nullptr) {
        panel.lines.push_back({"No save loaded.", 0xb8b0ccff, false});
        return panel;
    }
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    panel.lines.push_back({"Free BP: " + std::to_string(pouch.unallocatedBp) + " / " + std::to_string(pouch.maxBp),
                           0x9ce0ffff, true});
    int itemsShown = 0;
    for (int i = 0; i < pouch::HAVE_ITEM_COUNT && itemsShown < 6; i++) {
        const std::string name = LookupItemName(pouch.haveItems[i]);
        if (!name.empty()) {
            panel.lines.push_back({"Item: " + Shorten(name, 28), 0xfff8e8ff, false});
            itemsShown++;
        }
    }
    int badgesShown = 0;
    for (int i = 0; i < pouch::BADGE_COUNT && badgesShown < 6; i++) {
        const std::string name = LookupItemName(pouch.equipBadges[i]);
        if (!name.empty()) {
            panel.lines.push_back({"Badge: " + Shorten(name, 28), 0xffe084ff, false});
            badgesShown++;
        }
    }
    int keysShown = 0;
    for (int i = 0; i < pouch::KEY_ITEM_COUNT && keysShown < 3; i++) {
        const std::string name = LookupItemName(pouch.keyItems[i]);
        if (!name.empty()) {
            panel.lines.push_back({"Key: " + Shorten(name, 28), 0x9ef5b8ff, false});
            keysShown++;
        }
    }
    return panel;
}

Panel BuildMapPanel(Snapshot* outSnap) {
    Panel panel;
    panel.heading = "Area & Radar";
    if (pouch::g_PouchData == nullptr) {
        panel.lines.push_back({"Waiting for game session...", 0xb8b0ccff, false});
        return panel;
    }
    const std::string map = pouch::g_PouchData->mapName;
    const std::string area = shared::GetAreaName(map);
    const std::string chapter = shared::GetChapterName();
    if (!chapter.empty()) {
        panel.lines.push_back({chapter, 0xffe084ff, true});
    }
    panel.lines.push_back({"Area: " + (area.empty() ? map : area) + " (" + map + ")", 0xfff8e8ff, false});

    wld::fld::player::Player* mario = coop::GetMario();
    if (mario != nullptr) {
        outSnap->hasMapPos = true;
        outSnap->mapX = mario->m_Position.get_x();
        outSnap->mapZ = mario->m_Position.get_z();
        char coords[64] = {};
        snprintf(coords, sizeof(coords), "Pos: X %.1f  Y %.1f  Z %.1f", mario->m_Position.get_x(),
                 mario->m_Position.get_y(), mario->m_Position.get_z());
        panel.lines.push_back({coords, 0x9ce0ffff, false});
    }

    if (wld::fld::npc::g_Manager != nullptr) {
        int npcCount = 0;
        for (wld::fld::npc::Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
            if (npc == nullptr || npcCount >= 24) {
                continue;
            }
            const bool isBattleNpc = (npc->m_BattleSetData.m_Group != nullptr);
            outSnap->markers.push_back(
                {npc->m_Position.get_x(), npc->m_Position.get_z(), isBattleNpc ? 0xff9a44ff : 0x6ce588ff, npc->m_Name});
            npcCount++;
        }
        panel.lines.push_back({"Nearby actors: " + std::to_string(npcCount), 0xd8d0ecff, false});
    }

    for (int p = 1; p < coop::PLAYER_COUNT; p++) {
        f32 pos[3] = {};
        if (coop::IsPlaying(p) && coop::GetPlace(p, pos)) {
            outSnap->markers.push_back({pos[0], pos[2], coop::GetPlayerColor(p), "P" + std::to_string(p + 1)});
            panel.lines.push_back({std::to_string(p + 1) + "P: " + GetPartnerDisplay(coop::GetCompanion(p)),
                                   coop::GetPlayerColor(p), false});
        }
    }
    return panel;
}

Panel BuildCoopSplitP1Panel() {
    Panel panel;
    panel.heading = "P1 Mario (Split Tactical)";
    if (pouch::g_PouchData != nullptr) {
        const pouch::PouchData& p = *pouch::g_PouchData;
        panel.lines.push_back({"Lv " + std::to_string(p.level) + "  HP " + std::to_string(p.hp) + "/" +
                                   std::to_string(p.maxHp) + "  FP " + std::to_string(p.fp) + "/" +
                                   std::to_string(p.maxFp),
                               0xfff8e8ff, true});
        panel.lines.push_back({"Active Partner: " + GetPartnerDisplay(p.followingParty), 0x9ce0ffff, false});
    }
    if (hud::IsInBattle() && wld::btl::g_BattleWork != nullptr) {
        panel.lines.push_back(
            {"Turn " + std::to_string(wld::btl::g_BattleWork->m_Turn) +
                 "  Acting: P" + std::to_string(coop::GetTurnPlayer() + 1),
             0xffe084ff, true});
        int shown = 0;
        for (s32 i = 0; i < wld::btl::UNIT_MAX && shown < 5; i++) {
            const wld::btl::unit::BTLUNIT* unit = wld::btl::g_BattleWork->m_Units[i];
            if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER || unit->m_Hp <= 0) {
                continue;
            }
            panel.lines.push_back(
                {Shorten(unit->m_Kind, 20) + "  " + std::to_string(unit->m_Hp) + "/" + std::to_string(unit->m_MaxHp),
                 0xff9ea0ff, false});
            shown++;
        }
    } else {
        panel.lines.push_back({"Field mode — P1 leads exploration.", 0xb8b0ccff, false});
    }
    return panel;
}

Panel BuildCoopSplitP2Panel() {
    Panel panel;
    panel.heading = "P2-P4 Co-op Partners";
    int active = 0;
    for (int p = 1; p < coop::PLAYER_COUNT; p++) {
        if (!coop::IsPlaying(p)) {
            panel.lines.push_back({std::to_string(p + 1) + "P: Press + on controller to join", 0x8f87a6ff, false});
            continue;
        }
        active++;
        const s32 compId = coop::GetCompanion(p);
        const std::string partner =
            compId != 0 ? GetPartnerDisplay(compId) : GetPartnerDisplay(pouch::g_PouchData ? pouch::g_PouchData->followingParty : 0);
        panel.lines.push_back(
            {std::to_string(p + 1) + "P: " + partner + (coop::GetTurnPlayer() == p ? " [ACTING]" : ""),
             coop::GetPlayerColor(p), true});
        if (coop::HasOwnPartners()) {
            const coop::Stats st = coop::GetStats(p);
            panel.lines.push_back({"  Lv " + std::to_string(st.level) + "  HP " + std::to_string(st.hp) + "/" +
                                       std::to_string(st.maxHp) + "  FP " + std::to_string(st.fp) + "/" +
                                       std::to_string(st.maxFp) + "  BP " + std::to_string(st.bp),
                                   0xd8d0ecff, false});
        }
        if (coop::HasFighter(p)) {
            panel.lines.push_back({"  Four-fighters slot active", 0x9ef5b8ff, false});
        }
    }
    if (active == 0) {
        panel.lines.push_back({"No P2 co-op player joined yet.", 0xb8b0ccff, false});
    }
    return panel;
}

Snapshot BuildSnapshot() {
    Snapshot snap;
    snap.title = "Paper Cut Encore - Second Screen";
    if (pouch::g_PouchData != nullptr) {
        const pouch::PouchData& p = *pouch::g_PouchData;
        snap.hp = p.hp;
        snap.maxHp = std::max<int>(1, p.maxHp);
        snap.fp = p.fp;
        snap.maxFp = std::max<int>(1, p.maxFp);
        snap.ap = p.ap;
        snap.maxAp = std::max<int>(1, p.maxAp);
        snap.coins = p.coin;
        snap.starPieces = p.starPiece;
        snap.shines = p.superCoin;
        const std::string area = shared::GetAreaName(p.mapName);
        const std::string chapter = shared::GetChapterName();
        snap.subtitle = (chapter.empty() ? "" : (chapter + "  |  ")) + (area.empty() ? p.mapName : area);
    } else {
        snap.subtitle = "Title screen / loading";
    }

    int mode = features::GetSetting("second_screen.view");
    const bool coopSplitForced = features::GetSetting("second_screen.coop_split") != 0 && coop::IsPlaying(1);
    if (mode == VIEW_AUTO) {
        if (coopSplitForced) {
            mode = VIEW_COOP_SPLIT;
        } else if (hud::IsInBattle()) {
            mode = VIEW_TACTICAL;
        } else {
            mode = VIEW_MAP;
        }
    }

    switch (mode) {
        case VIEW_COOP_SPLIT:
            snap.modeLabel = "CO-OP P2 SPLIT";
            snap.splitView = true;
            snap.panels.push_back(BuildCoopSplitP1Panel());
            snap.panels.push_back(BuildCoopSplitP2Panel());
            if (hud::IsInBattle()) {
                snap.panels.push_back(BuildTattlePanel());
            } else {
                snap.panels.push_back(BuildMapPanel(&snap));
            }
            snap.panels.push_back(BuildInventoryPanel());
            break;
        case VIEW_TACTICAL:
            snap.modeLabel = "TACTICAL";
            snap.panels.push_back(BuildTacticalPanel());
            snap.panels.push_back(BuildTattlePanel());
            break;
        case VIEW_TATTLE:
            snap.modeLabel = "TATTLE LOG";
            snap.panels.push_back(BuildTattlePanel());
            snap.panels.push_back(BuildInventoryPanel());
            break;
        case VIEW_INVENTORY:
            snap.modeLabel = "INVENTORY";
            snap.panels.push_back(BuildInventoryPanel());
            snap.panels.push_back(BuildTacticalPanel());
            break;
        case VIEW_MAP:
        default:
            snap.modeLabel = "MAP / RADAR";
            snap.panels.push_back(BuildMapPanel(&snap));
            snap.panels.push_back(BuildInventoryPanel());
            break;
    }
    return snap;
}

void UpdateCompanion() {
    if (!pce::companion::IsSupported()) {
        if (!s_LoggedUnsupported && features::GetSetting("second_screen.open") != 0) {
            s_LoggedUnsupported = true;
            fprintf(stderr, "[second_screen] disabled on single-screen mobile platform\n");
        }
        return;
    }
    if (pce::companion::TakeCloseRequested()) {
        features::SetSetting("second_screen.open", 0);
        return;
    }
    const bool wanted = features::GetSetting("second_screen.open") != 0;
    if (!wanted) {
        if (pce::companion::IsOpen()) {
            pce::companion::Close();
        }
        return;
    }
    if (!pce::companion::IsOpen()) {
        if (!pce::companion::Open("Paper Cut Encore - Companion", 960, 640)) {
            features::SetSetting("second_screen.open", 0);
            return;
        }
        s_NextUpdate = {};
    }
    const auto now = std::chrono::steady_clock::now();
    if (now < s_NextUpdate) {
        return;
    }
    s_NextUpdate = now + std::chrono::milliseconds(100);
    pce::companion::Update(BuildSnapshot());
}

features::EachFrame s_Frame(UpdateCompanion);

}  // namespace
}  // namespace second_screen
}  // namespace pce
