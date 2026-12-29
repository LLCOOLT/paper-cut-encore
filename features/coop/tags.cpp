// The players' tags: "1P" to "4P" over the characters, each on the game's window in its player's colour (docs/PLAYERS.md).

#include "battle_ui/battle_ui.h"
#include "brothers/brothers.h"
#include "coop.h"
#include "hud/hud.h"
#include "paper_cut/online_rows.h"
#include "player_card.h"
#include "port/players.h"
#include "split.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace coop {

using wld::btl::g_BattleWork;
using wld::btl::unit::BTLUNIT;

namespace {

const f32 ABOVE_HEAD = 0.6f;          // on the field, in its units
const f32 ABOVE_BATTLE_HEAD = 8.0f;  // on the stage, in its units; higher up is the ring of commands
const f32 TAG_SIZE = 26.0f, TAG_HEIGHT = 38.0f, TAG_MARGIN = 14.0f;

/** `place` is under the middle of the tag. */
void DrawTag(hud::Canvas& canvas, int player, const hud::Point& place) {
    if (place.x < 0.0f || place.x > hud::WIDTH || place.y < 0.0f || place.y > hud::HEIGHT) {
        return;
    }
    const hud::TextStyle style = {.size = TAG_SIZE, .color = hud::WHITE, .align = hud::ALIGN_CENTER, .outline = hud::INK};
    const std::u16string text = hud::GetText("COOP_TAG", {hud::ToText(player + 1)});
    const f32 width = hud::Canvas::Measure(text, style).x + TAG_MARGIN * 2.0f;
    canvas.window(place.x - width * 0.5f, place.y - TAG_HEIGHT, width, TAG_HEIGHT, GetPlayerColor(player));
    canvas.text(place.x, place.y - TAG_HEIGHT + (TAG_HEIGHT - TAG_SIZE) * 0.5f - 2.0f, text, style);
}

/** Where the picture shows a point of `player`'s character: with a split screen in the part that follows them. */
bool ProjectForPlayer(int player, const math::Vec3& world, hud::Point* place) {
    if (split::GetKind() != split::KIND_HALVES) {
        return hud::Project(world, place);
    }
    math::Vec3 screen;
    // (a player who has let go of the stick follows Mario in his part)
    if (!split::GetScreenPos(player == 0 || !IsWalking(player) ? 0 : 1, world, &screen)) {
        return false;
    }
    place->x = (screen.get_x() * 0.5f + 0.5f) * hud::WIDTH;
    place->y = (0.5f - screen.get_y() * 0.5f) * hud::HEIGHT;
    return true;
}

void DrawOnField(hud::Canvas& canvas) {
    for (int player = 0; player < PLAYER_COUNT; player++) {
        f32 head[3];
        hud::Point place;
        if (IsPlaying(player) && !IsEmoting(player) && GetHead(player, head) &&
            ProjectForPlayer(player, math::Vec3(head[0], head[1] + ABOVE_HEAD, head[2]), &place)) {
            DrawTag(canvas, player, place);
        }
    }
}

/** In battle only while a command is chosen: over the characters, whose turn it is by its player's colour. (Their HP: hud_size/more_bars.cpp) */
void DrawInBattle(hud::Canvas& canvas) {
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit == nullptr || unit->m_Hp <= 0 || unit->m_Belong != wld::btl::unit::BTL_BELONG_PLAYER ||
            (unit != g_BattleWork->getMario() && brothers::GetBrother(unit) == nullptr && GetPlayerOf(unit) == 0)) {
            continue;
        }
        hud::Point place;
        const math::Vec3 head(unit->m_Position.get_x(),
                              unit->m_Position.get_y() + unit->m_Height * unit->m_Scale.get_y() + ABOVE_BATTLE_HEAD,
                              unit->m_Position.get_z());
        if (hud::ProjectBattle(head, &place)) {
            DrawTag(canvas, GetPlayerOf(unit), place);
        }
    }
}

/** Over the Toads of the players in the crowd. */
void DrawSeats(hud::Canvas& canvas) {
    for (int player = 1; player < PLAYER_COUNT; player++) {
        f32 head[3];
        hud::Point place;
        if (GetSeatHead(player, head) && hud::ProjectBattle(math::Vec3(head[0], head[1], head[2]), &place)) {
            DrawTag(canvas, player, place);
        }
    }
}

/** From the crowd: the game's hand over whom a player aims at, with that player's tag. */
void DrawAims(hud::Canvas& canvas) {
    static battle_ui::Marks s_Hands("Cursor_Finger");
    for (int player = 1; player < PLAYER_COUNT; player++) {
        const s32 id = GetCrowdTarget(player);
        const BTLUNIT* const unit = id >= 0 ? g_BattleWork->m_Units[id] : nullptr;
        hud::Point place;
        if (unit == nullptr ||
            !hud::ProjectBattle(math::Vec3(unit->m_Position.get_x(),
                                           unit->m_Position.get_y() + unit->m_Height * unit->m_Scale.get_y() + ABOVE_BATTLE_HEAD,
                                           unit->m_Position.get_z()),
                                &place)) {
            continue;
        }
        s_Hands.get(player).turned(-90.0f).set(place, 0.8f, {{"Cursor_Finger1_Loop"}});
        DrawTag(canvas, player, {place.x, place.y - 84.0f});
    }
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (pce::paper_cut::IsPageOpen()) {
        return;
    }
    if (GetPlayerCount() < 2) {
        return;
    }
    if (hud::IsInBattle()) {
        DrawSeats(canvas);
        if (IsChoosingCommand()) {
            // A list lies over the characters: a tag there would cover its words.
            const s32 state = g_BattleWork->m_Command->m_State;
            if (state <= wld::btl::COMMAND_STATE_RING_ERROR || state == wld::btl::COMMAND_STATE_TARGET_OPEN || state == wld::btl::COMMAND_STATE_TARGET) {
                DrawInBattle(canvas);
            }
            DrawAims(canvas);
        }
    } else if (hud::IsFieldFree()) {
        DrawOnField(canvas);
    }
});

}  // namespace

u32 GetPlayerColor(int player) { return portPlayerColour(player); }

}  // namespace coop
}  // namespace pce
