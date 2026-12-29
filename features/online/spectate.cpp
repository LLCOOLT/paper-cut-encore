// The battle of another player of the room, shown beside one's own game: his HP and FP, his partner's and the enemies' HP.
// It is chosen on the page of the room (features/paper_cut/online_page.cpp); nothing is shown until then.

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "explore_aids/ways.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "paper_cut/online_rows.h"
#include "online.h"
#include "port/labs.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace pce {
namespace online {
namespace {

const double SEND_EVERY_SECONDS = 0.25;
const double STALE_ROOM_SECONDS = 4.5;
const size_t MAX_ENEMIES = 4;
const size_t MAX_KIND = 60, MAX_NAME = 16;

struct EnemySnap {
    std::string name;  // on the way the kind, whose name is this player's language's
    s32 hp = 0;
    s32 maxHp = 0;
};

struct BattleSnap {
    std::string map;
    s32 turn = 0;
    s32 hp = 0, maxHp = 0;
    s32 fp = 0, maxFp = 0;
    s32 partnerHp = 0, partnerMaxHp = 0;
    s32 ap = 0;
    std::vector<EnemySnap> enemies;
    double updatedAt = -100.0;
};

std::map<int, BattleSnap> s_RoomSnaps;  // by place in the room
int s_Watched = -1;                     // a place; -1: nobody's
double s_NextSendAt = 0.0;

bool IsRoomSpectateOn() { return portLabOn("spectate") != 0; }

std::string CleanLabel(const std::string& text, size_t maxLen) {
    std::string out;
    out.reserve(std::min(text.size(), maxLen));
    for (unsigned char c : text) {
        if (c >= 0x20 && c != 0x7f) {
            out.push_back(static_cast<char>(c));
        }
        if (out.size() >= maxLen) {
            break;
        }
    }
    return out;
}

BattleSnap CaptureLocalBattle() {
    BattleSnap snap;
    snap.map = GetMapName();
    if (wld::btl::g_BattleWork == nullptr) {
        return snap;
    }
    snap.turn = wld::btl::g_BattleWork->m_Turn;
    const wld::btl::unit::BTLUNIT* mario = wld::btl::g_BattleWork->getMario();
    if (mario != nullptr) {
        snap.hp = mario->m_Hp;
        snap.maxHp = std::max<s32>(1, mario->m_MaxHp);
        snap.fp = mario->m_Fp;
        snap.maxFp = std::max<s32>(1, mario->m_MaxFp);
    } else if (pouch::g_PouchData != nullptr) {
        snap.hp = pouch::g_PouchData->hp;
        snap.maxHp = std::max<s32>(1, pouch::g_PouchData->maxHp);
        snap.fp = pouch::g_PouchData->fp;
        snap.maxFp = std::max<s32>(1, pouch::g_PouchData->maxFp);
    }
    const wld::btl::unit::BTLUNIT* partner = wld::btl::g_BattleWork->getParty();
    if (partner != nullptr) {
        snap.partnerHp = partner->m_Hp;
        snap.partnerMaxHp = std::max<s32>(1, partner->m_MaxHp);
    }
    if (pouch::g_PouchData != nullptr) {
        snap.ap = pouch::g_PouchData->ap;
    }
    for (s32 i = 0; i < wld::btl::UNIT_MAX && snap.enemies.size() < MAX_ENEMIES; i++) {
        const wld::btl::unit::BTLUNIT* unit = wld::btl::g_BattleWork->m_Units[i];
        if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER || unit->m_Hp <= 0) {
            continue;
        }
        EnemySnap enemy;
        enemy.name = CleanLabel(unit->m_Kind, MAX_KIND);
        enemy.hp = unit->m_Hp;
        enemy.maxHp = std::max<s32>(1, unit->m_MaxHp);
        snap.enemies.push_back(std::move(enemy));
    }
    return snap;
}

void SendOwnBattle() {
    const double now = GetTime();
    if (!IsRoomSpectateOn() || !IsTogether() || !tools::IsInBattle() || wld::btl::g_BattleWork == nullptr ||
        IsInOthersBattle() || now < s_NextSendAt) {
        return;
    }
    s_NextSendAt = now + SEND_EVERY_SECONDS;
    const BattleSnap snap = CaptureLocalBattle();
    Writer writer;
    writer.text(snap.map)
        .put<s32>(snap.turn)
        .put<s16>(static_cast<s16>(snap.hp))
        .put<s16>(static_cast<s16>(snap.maxHp))
        .put<s16>(static_cast<s16>(snap.fp))
        .put<s16>(static_cast<s16>(snap.maxFp))
        .put<s16>(static_cast<s16>(snap.partnerHp))
        .put<s16>(static_cast<s16>(snap.partnerMaxHp))
        .put<s16>(static_cast<s16>(snap.ap));
    writer.put<u8>(static_cast<u8>(std::min<size_t>(snap.enemies.size(), MAX_ENEMIES)));
    for (size_t i = 0; i < snap.enemies.size() && i < MAX_ENEMIES; i++) {
        writer.text(snap.enemies[i].name)
            .put<s16>(static_cast<s16>(snap.enemies[i].hp))
            .put<s16>(static_cast<s16>(snap.enemies[i].maxHp));
    }
    GetRoom().send(MESSAGE_SPECTATE, writer.bytes, EVERYONE, false);
}

void TakeSpectate(const Room::Message& message) {
    if (!IsRoomSpectateOn()) {
        return;
    }
    Reader reader(message.bytes);
    BattleSnap snap;
    snap.map = CleanLabel(reader.text(), 24);
    snap.turn = reader.get<s32>();
    snap.hp = reader.get<s16>();
    snap.maxHp = std::max<s32>(1, reader.get<s16>());
    snap.fp = reader.get<s16>();
    snap.maxFp = std::max<s32>(1, reader.get<s16>());
    snap.partnerHp = reader.get<s16>();
    snap.partnerMaxHp = reader.get<s16>();
    snap.ap = reader.get<s16>();
    const u8 count = std::min<u8>(reader.get<u8>(), static_cast<u8>(MAX_ENEMIES));
    for (u8 i = 0; i < count; i++) {
        EnemySnap enemy;
        const std::string kind = CleanLabel(reader.text(), MAX_KIND);
        enemy.name = modes::GetUnitName(kind.c_str());
        enemy.hp = reader.get<s16>();
        enemy.maxHp = std::max<s32>(1, reader.get<s16>());
        snap.enemies.push_back(std::move(enemy));
    }
    if (!reader.isGood) {
        return;
    }
    snap.updatedAt = GetTime();
    s_RoomSnaps[message.from] = std::move(snap);
}

void PruneStale() {
    const double now = GetTime();
    for (auto it = s_RoomSnaps.begin(); it != s_RoomSnaps.end();) {
        const bool alive = IsTogether() && GetRoom().getPlayer(it->first).isHere &&
                           (now - it->second.updatedAt < STALE_ROOM_SECONDS);
        it = alive ? std::next(it) : s_RoomSnaps.erase(it);
    }
}

void DrawBar(hud::Canvas& canvas, f32 x, f32 y, f32 w, f32 h, s32 cur, s32 maxVal) {
    canvas.gauge(x, y, w, h, maxVal > 0 ? std::clamp(static_cast<f32>(cur) / static_cast<f32>(maxVal), 0.0f, 1.0f) : 0.0f);
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (pce::paper_cut::IsPageOpen()) {
        return;
    }
    const auto it = s_RoomSnaps.find(s_Watched);
    if (it == s_RoomSnaps.end() || !hud::IsInGame()) {
        return;
    }
    const BattleSnap* const snap = &it->second;
    const f32 panelW = 360.0f;
    const f32 baseH = 152.0f + static_cast<f32>(std::min<size_t>(snap->enemies.size(), MAX_ENEMIES)) * 34.0f +
                      (snap->partnerMaxHp > 0 ? 28.0f : 0.0f);
    const f32 x = hud::WIDTH - panelW - 28.0f;
    const f32 y = 92.0f;
    canvas.window(x, y, panelW, baseH);

    const std::u16string hostLabel = GetShownName(s_Watched);
    canvas.text(x + 14.0f, y + 10.0f, hud::GetText("ONLINE_SPECTATE_HUD_TITLE", {hostLabel}),
                {.size = 22.0f, .color = hud::INK});
    canvas.text(x + 14.0f, y + 36.0f,
                hud::GetText("ONLINE_SPECTATE_HUD_META",
                             {snap->map.empty() ? u"-" : explore_aids::GetRoomName(snap->map), hud::ToText(snap->turn)}),
                {.size = 18.0f, .color = hud::INK});

    f32 rowY = y + 66.0f;
    canvas.text(x + 14.0f, rowY,
                u"HP " + hud::ToText(snap->hp) + u"/" + hud::ToText(snap->maxHp),
                {.size = 18.0f, .color = hud::INK});
    DrawBar(canvas, x + 132.0f, rowY + 3.0f, 210.0f, 16.0f, snap->hp, snap->maxHp);
    rowY += 26.0f;

    canvas.text(x + 14.0f, rowY,
                u"FP " + hud::ToText(snap->fp) + u"/" + hud::ToText(snap->maxFp),
                {.size = 18.0f, .color = hud::INK});
    DrawBar(canvas, x + 132.0f, rowY + 3.0f, 210.0f, 16.0f, snap->fp, snap->maxFp);
    rowY += 26.0f;

    if (snap->partnerMaxHp > 0) {
        canvas.text(x + 14.0f, rowY,
                    u"PT " + hud::ToText(snap->partnerHp) + u"/" + hud::ToText(snap->partnerMaxHp),
                    {.size = 18.0f, .color = hud::INK});
        DrawBar(canvas, x + 132.0f, rowY + 3.0f, 210.0f, 16.0f, snap->partnerHp, snap->partnerMaxHp);
        rowY += 28.0f;
    }

    if (!snap->enemies.empty()) {
        rowY += 6.0f;
        for (size_t i = 0; i < snap->enemies.size() && i < MAX_ENEMIES; i++) {
            const EnemySnap& e = snap->enemies[i];
            canvas.text(x + 14.0f, rowY,
                        features::ToWide(e.name).substr(0, MAX_NAME) + u" " + hud::ToText(e.hp) + u"/" + hud::ToText(e.maxHp),
                        {.size = 16.0f, .color = hud::INK});
            DrawBar(canvas, x + 210.0f, rowY + 3.0f, 132.0f, 14.0f, e.hp, e.maxHp);
            rowY += 32.0f;
        }
    }
});

tools::Task s_Task([] {
    static const bool s_Listening = [] {
        Listen(MESSAGE_SPECTATE, TakeSpectate);
        return true;
    }();
    (void)s_Listening;
    if (!IsRoomSpectateOn() || !IsTogether()) {
        s_RoomSnaps.clear();
        s_Watched = -1;
        return;
    }
    if (s_Watched >= 0 && !GetRoom().getPlayer(s_Watched).isHere) {
        s_Watched = -1;
    }
    SendOwnBattle();
    PruneStale();
});

}  // namespace

bool CanWatchBattle(int seat) { return s_RoomSnaps.count(seat) != 0; }
int GetWatchedSeat() { return s_Watched; }
void WatchBattle(int seat) { s_Watched = seat; }

}  // namespace online
}  // namespace pce
