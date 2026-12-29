// What the enemies will do, over their heads: how strong the move is, whether it hits everybody and what it may leave behind.
// Only what is certain is told (look_ahead::Foresee); the rest has a question mark.
#include "intents.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "battle_ui/battle_ui.h"
#include "dungeon_master/look_ahead.h"
#include "hud/hud.h"
#include "names.h"
#include "paper_cut/text_tags.h"
#include "port/tr.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"

namespace battle_info {
namespace {

using namespace wld::btl;
using data::WEAPON;
using unit::BTLUNIT;
namespace battle_ui = pce::battle_ui;

const f32 SCALE = 0.75f, ICON_SCALE = 0.55f, ICON_STEP = 50.0f, HEIGHT = 52.0f, OVER_HEAD = 30.0f, TOP_MIN = 150.0f, GAP = 6.0f;
const size_t ICONS_MAX = 3;

/** What was found out about a unit; asked again when its event or the turn is another. */
struct Known {
    const BTLUNIT* unit = nullptr;
    const char* event = nullptr;
    s32 turn = -1, moves = 0;
    const WEAPON* weapon = nullptr;
};
Known s_Known[UNIT_MAX];

bool Has(BTLUNIT* unit, s32 status) {
    s32 turn = 0, power = 0;
    unit->getStatus(status, &turn, &power);
    return turn != 0;
}

const WEAPON* GetNext(BTLUNIT* unit) {
    if (!unit->canAct() || Has(unit, STATUS_CONFUSION) || (unit->m_Attribute & unit::UNITATTR_Hide) != 0) {
        return nullptr;
    }
    Known& known = s_Known[unit->m_Id];
    const char* const event = unit->m_AttackEvent.m_Func.m_Type == unit::UNITWORK_STRING ? unit->m_AttackEvent.m_Func.m_Value.str : nullptr;
    if (known.unit != unit || known.event != event || known.turn != g_BattleWork->m_Turn || known.moves != unit->m_MoveCount) {
        known = {unit, event, g_BattleWork->m_Turn, unit->m_MoveCount, look_ahead::Foresee(unit)};
        fprintf(stderr, "[order] unit %d will use %s\n", unit->m_Id, known.weapon != nullptr ? known.weapon->m_Name : "what isn't certain");
    }
    return known.weapon;
}

std::u16string Describe(const WEAPON* weapon) {
    if (weapon == nullptr) {
        return u"?";
    }
    if (weapon->m_DamageFunction == nullptr || strcmp(weapon->m_DamageFunction, "weaponGetPowerDefault") != 0) {
        return u"!";
    }
    const bool isSingle = (weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0;
    return pce::paper_cut::ToGameText(portTrf(isSingle ? "ATK %d" : "ATK %d all", static_cast<int>(weapon->m_RawPower[0])));
}

/** The icons of what the weapon can cause, or its element shows. */
std::vector<s32> GetIcons(const WEAPON* weapon) {
    std::vector<s32> icons;
    if (weapon == nullptr) {
        return icons;
    }
    const struct {
        bool is;
        s32 status;
    } CAUSES[] = {
        {weapon->m_Element == data::WEAPON_ELEMENT_FIRE || weapon->m_FireRate > 0, STATUS_FIRE},
        {weapon->m_Element == data::WEAPON_ELEMENT_COLD || weapon->m_FreezeRate > 0, STATUS_FREEZE},
        {weapon->m_Element == data::WEAPON_ELEMENT_THUNDER || weapon->m_BiribiriRate > 0, STATUS_BIRIBIRI},
        {weapon->m_PoisonRate > 0, STATUS_POISON},
        {weapon->m_SleepRate > 0, STATUS_SLEEP},
        {weapon->m_StopRate > 0, STATUS_STAN},
        {weapon->m_GuruguruRate > 0, STATUS_GURUGURU},
        {weapon->m_KonranRate > 0, STATUS_CONFUSION},
        {weapon->m_SizeChangeRate > 0 && weapon->m_SizeChangeStrength < 0, STATUS_SMALL},
        {weapon->m_AttackChangeRate > 0 && weapon->m_AttackChangeStrength < 0, STATUS_YOWAYOWA},
        {weapon->m_DefenceChangeRate > 0 && weapon->m_DefenceChangeStrength < 0, STATUS_SOFT},
        {weapon->m_AttackChangeRate > 0 && weapon->m_AttackChangeStrength > 0, STATUS_TUYOTUYO},
        {weapon->m_DefenceChangeRate > 0 && weapon->m_DefenceChangeStrength > 0, STATUS_HARD},
    };
    for (const auto& cause : CAUSES) {
        const s32 icon = cause.is ? battle_ui::GetStatusIcon(cause.status) : -1;
        if (icon >= 0 && icons.size() < ICONS_MAX) {
            icons.push_back(icon);
        }
    }
    return icons;
}

struct Tag {
    pce::hud::Point head;  // the middle of its lower edge
    f32 width, paper;      // with the icons, and the strip alone
    std::u16string text;
    std::vector<s32> icons;
    bool isOurs = false;
};

}  // namespace

void ShowIntents(const std::map<s32, s32>& places, bool hasIntents) {
    std::vector<Tag> tags;
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        const auto number = unit != nullptr ? places.find(unit->m_Id) : places.end();
        const bool isFoe = unit != nullptr && unit->m_KindId == UNITKIND_ENEMY && unit->m_Belong == unit::BTL_BELONG_MONSTER;
        const bool hasIntent = hasIntents && isFoe;
        if (unit == nullptr || (!hasIntent && number == places.end()) || unit->m_Hp <= 0 || IsDead(unit) ||
            unit->m_Id == g_BattleWork->m_AttackUnitId ||
            (unit->m_Attribute & (unit::UNITATTR_Corpse | unit::UNITATTR_Noncombatant | unit::UNITATTR_RealTime | unit::UNITATTR_DispOff)) != 0 ||
            GetUnitName(unit).empty()) {
            continue;
        }
        const bool isOnCeiling = (unit->m_Attribute & unit::UNITATTR_Ceil) != 0;
        math::Vec3 place = unit->m_Position;
        const f32 height = static_cast<f32>(unit->m_Height) * unit->m_StatusMg;
        place.set_y(place.get_y() + (isOnCeiling ? -height : height));
        Tag tag;
        if (!pce::hud::ProjectBattle(place, &tag.head)) {
            continue;
        }
        tag.head.y += isOnCeiling ? OVER_HEAD + HEIGHT : -OVER_HEAD;
        if (hasIntent) {
            const WEAPON* const weapon = GetNext(unit);
            tag.text = Describe(weapon);
            tag.icons = GetIcons(weapon);
        }
        if (number != places.end()) {
            tag.text = pce::hud::ToText(number->second) + (tag.text.empty() ? u"" : u"  ") + tag.text;
        }
        tag.isOurs = !isFoe;
        tag.paper = battle_ui::MeasureStrip(tag.text, SCALE);
        tag.width = tag.paper + ICON_STEP * static_cast<f32>(tag.icons.size());
        tags.push_back(tag);
    }
    // From the left to the right, each clear of those before it: units stand closer together than a tag is wide.
    std::sort(tags.begin(), tags.end(), [](const Tag& a, const Tag& b) { return a.head.x < b.head.x; });
    static battle_ui::Marks s_Strips("Battle_TargetName"), s_Icons("Battle_Balloon_Condition");
    size_t icons = 0;
    for (size_t i = 0; i < tags.size(); i++) {
        Tag& tag = tags[i];
        tag.head.x = std::min(std::max(tag.head.x, tag.width * 0.5f + GAP), pce::hud::WIDTH - tag.width * 0.5f - GAP);
        for (size_t other = 0; other < i; other++) {
            const Tag& placed = tags[other];
            if (fabsf(placed.head.x - tag.head.x) < (placed.width + tag.width) * 0.5f + GAP && fabsf(placed.head.y - tag.head.y) < HEIGHT + GAP) {
                tag.head.y = placed.head.y - HEIGHT - GAP;
                other = static_cast<size_t>(-1);
            }
        }
        const f32 y = std::max(tag.head.y, TOP_MIN);
        const f32 left = tag.head.x - tag.width * 0.5f;
        battle_ui::SetStrip(s_Strips.get(i), {left + tag.paper * 0.5f, y}, tag.paper, SCALE, tag.text, tag.isOurs, 12.0f);
        for (size_t k = 0; k < tag.icons.size(); k++) {
            battle_ui::SetIcon(s_Icons.get(icons++), {left + tag.paper + ICON_STEP * (static_cast<f32>(k) + 0.5f), y}, ICON_SCALE, tag.icons[k], u"",
                               battle_ui::TAIL_NONE, 12.0f);
        }
    }
}

}  // namespace battle_info
