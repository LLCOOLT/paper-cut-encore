// The special moves, the BINGO! and the end of a battle for those who fight beside Mario and his partner: the other brother of
// Brothers mode, and the partners of players 3 and 4. The game's own scripts know the two alone, so each time they heal or
// raise those two, or let them cheer, the others get theirs here with the same effects, numbers and sounds.
//
// In Sweet Treat and Sweet Feast the other brother has heads of his own, as many as the one who uses the move, and the things
// fall faster by as much. The fighters of players 3 and 4 get what the partner's heads give, and Power Lift raises them too.

#include "hud/hud.h"
#include "encore/allies.h"
#include "encore/coop.h"
#include "encore/tremor.h"

#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <memory>
#include <random>
#include <map>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "brothers/brothers.h"
#include "coop.h"
#include "framework/kit.h"
#include "gfx/models/default_obj.h"
#include "math/random.h"
#include "paper_cut/game_pictures.h"
#include "paper_cut/linked_paper.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/effect.h"
#include "wld/btl/sac/constants.h"
#include "wld/btl/sac/steps.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/ui/ui_genki.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"

namespace {

using namespace wld::btl;
using unit::BTLUNIT;
namespace bui = wld::btl::ui;
namespace coop = pce::coop;
namespace brothers = pce::brothers;

// As the game's scripts have them, in counts of 1/60 second.
const f32 HEAL_WAIT = 90.0f;       // from the hearts to the number in the status bar
const f32 HEAL_ALL_WAIT = 60.0f;
const f32 FP_AFTER_HP = 120.0f;

const s32 MOST = 99;

bool IsStanding(const BTLUNIT* unit) { return unit != nullptr && unit->m_Hp > 0 && unit->m_Status.m_KoTurn == 0; }

/** The brother who isn't Mario to the game just now, or null. */
BTLUNIT* GetOther() {
    BTLUNIT* const luigi = brothers::GetLuigi();
    return luigi == nullptr ? nullptr : brothers::IsLuigiActive() ? brothers::GetBrother(luigi) : luigi;
}

/** Everybody beside the two whom the game knows. */
std::vector<BTLUNIT*> GetAllies() {
    std::vector<BTLUNIT*> allies;
    if (g_BattleWork == nullptr) {
        return allies;
    }
    BTLUNIT* const other = GetOther();
    if (other != nullptr) {
        allies.push_back(other);
    }
    const BTLUNIT* const party = g_BattleWork->getParty();
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit != nullptr && unit != party && (coop::IsFighter(unit) || coop::IsWaitingPartner(unit))) {
            allies.push_back(unit);
        }
    }
    return allies;
}

// ---------------------------------------------------------------------------------------------------------------------
// Healing as it looks in the game
// ---------------------------------------------------------------------------------------------------------------------

struct Heal {
    s32 unitId;
    const BTLUNIT* unit;
    s32 amount;
    bool isFp, isAll, isShown;
    f32 wait;
};
std::vector<Heal>& GetHeals() {
    static std::vector<Heal>* heals = new std::vector<Heal>;
    return *heals;
}

/** The hearts or flowers around `unit`, the number over him and the sound. */
void ShowHeal(BTLUNIT* unit, s32 amount, bool isFp, bool isAll) {
    const f32 scale = bui::g_DispScale;
    const math::Vec3& place = unit->m_Position;
    const f32 height = unit->m_StatusMg * static_cast<f32>(unit->m_Height);
    bui::UIDamage* const numbers = g_BattleWork->m_UIManager->getUI<bui::UIDamage>();
    const f32 top = (place.get_y() + height) * scale;
    if (isFp) {
        numbers->healFP(place.get_x() * scale, top, place.get_z() * scale, isAll ? 999 : amount, false);
    } else {
        numbers->healHP(place.get_x() * scale, top, place.get_z() * scale, isAll ? 999 : amount, false);
    }
    const math::Vec3 middle = math::Vec3(place.get_x(), place.get_y() + height * 0.75f - 25.0f, place.get_z()) * scale;
    if (isAll) {
        effect::Entry(g_BattleWork->m_EffectManager, "heal", isFp ? "Eff_CMN_BTL_Flower_Max" : "Eff_CMN_BTL_Recovery_Max", middle, 1.0f,
                      math::Vec3(0.0f, 0.0f, 0.0f));
        unit->playSe(isFp ? "VIB_EFF_Flower_Recovery_Max" : "VIB_EFF_Heart_Recovery_Max", 0.0f, 1.0f, 0.0f);
        return;
    }
    for (s32 i = 0; i < amount; i++) {
        effect::Entry(g_BattleWork->m_EffectManager, "heal", isFp ? "Eff_CMN_BTL_Flower" : "Eff_CMN_BTL_Recovery", middle, 1.0f,
                      math::Vec3(0.0f, 360.0f * static_cast<f32>(i) / static_cast<f32>(amount), 0.0f));
    }
    if (amount > 0) {
        unit->playSe(isFp ? "VIB_EFF_Flower_Recovery" : "VIB_EFF_Heart_Recovery", 0.0f, 1.0f, 0.0f);
    }
}

void Give(BTLUNIT* unit, s32 amount, bool isFp, bool isAll, f32 delay = 0.0f) {
    if (isAll || amount > 0) {
        GetHeals().push_back({unit->m_Id, unit, amount, isFp, isAll, false, delay});
    }
}

void UpdateHeals() {
    std::vector<Heal>& heals = GetHeals();
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active) {
        heals.clear();
        return;
    }
    for (size_t i = 0; i < heals.size();) {
        Heal& heal = heals[i];
        BTLUNIT* const unit = g_BattleWork->m_Units[heal.unitId];
        if (unit != heal.unit || !IsStanding(unit)) {
            heals.erase(heals.begin() + i);
            continue;
        }
        heal.wait -= pouch::g_PouchData->fieldTimeStep;
        if (heal.wait > 0.0f) {
            i++;
        } else if (!heal.isShown) {
            heal.isShown = true;
            heal.wait = heal.isAll ? HEAL_ALL_WAIT : HEAL_WAIT;
            ShowHeal(unit, heal.amount, heal.isFp, heal.isAll);
            i++;
        } else {
            const s32 before = heal.isFp ? unit->m_Fp : unit->m_Hp;
            if (heal.isFp) {
                unit->m_Fp = static_cast<s16>(heal.isAll ? unit->m_MaxFp : std::min<s32>(unit->m_Fp + heal.amount, unit->m_MaxFp));
            } else {
                unit->recoverHp(heal.isAll ? unit->m_MaxHp : heal.amount);
            }
            fprintf(stderr, "[allies] unit %d: %s %d to %d\n", unit->m_Id, heal.isFp ? "FP" : "HP", before, heal.isFp ? unit->m_Fp : unit->m_Hp);
            heals.erase(heals.begin() + i);
        }
    }
}

/** What Sweet Treat takes from the two whom it knows. */
void Cure(BTLUNIT* unit) {
    static const s32 STATUSES[] = {STATUS_SLEEP, STATUS_STAN,     STATUS_GURUGURU, STATUS_POISON, STATUS_CONFUSION, STATUS_FIRE,
                                   STATUS_FREEZE, STATUS_YOWAYOWA, STATUS_SMALL,    STATUS_SOFT,   STATUS_SLOW};
    for (const s32 status : STATUSES) {
        s32 turns = 0, power = 0;
        unit->getStatus(status, &turns, &power);
        if (turns != 0) {
            unit->setStatus(status, 0, 0);
        }
    }
    unit->m_SkillDisableTurn = 0;
    unit->m_ItemDisableTurn = 0;
    if ((unit->m_UnitFlags & unit::UNITFLAG_Broken) == 0) {
        unit->startWaitEvent();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Sweet Treat and Sweet Feast
// ---------------------------------------------------------------------------------------------------------------------

struct Genki {
    bool isOn = false;           // from the start of the game until its healing
    s32 otherId = -1;            // the other brother, if he stands
    bool isCasterLuigi = false;
    s32 mode = 0;
    f32 pace = 1.0f;
    s32 score = 0;
    f32 shown = 0.0f;
    // his total, over his head
    bui::UIGenki* totals = nullptr;
    bui::UILayer* total = nullptr;
    char16_t text[0x100] = {};
};
Genki s_Genki;

s32 GetNumber(const char* name) { return static_cast<s32>(data::GetParamData(name, 0)->m_Value); }

s32 CountHeads(bool isLarge) {
    if (s_Genki.otherId < 0) {
        return 0;
    }
    if (s_Genki.mode == sac::GENKI_TYPE_GenkiGenki) {
        return isLarge ? 0 : GetNumber("SAC_GENKIGENKI_MARIO_HEART_NUM");
    }
    return GetNumber(isLarge ? "SAC_SUPER_GENKI_DEKA_MARIO_HEART_NUM" : "SAC_SUPER_GENKI_MARIO_HEART_NUM");
}

struct Image {
    int width = 0, height = 0;
    std::shared_ptr<const std::vector<uint8_t>> pixels;
};
std::map<std::string, Image>& s_Luigis = *new std::map<std::string, Image>;  // his heads, for what is drawn by hand

using Pixels = std::vector<uint8_t>;  // red, green, blue and how opaque

/** Mario's red, of the cap and of its letter. */
bool IsRed(const uint8_t* pixel) { return pixel[3] > 100 && pixel[0] > 110 && 2 * pixel[0] > 3 * pixel[1] && 2 * pixel[0] > 3 * pixel[2]; }

/** The picture twice as large in both ways, smooth between its pixels. */
Pixels Double(const Pixels& from, int width, int height) {
    Pixels to(from.size() * 4);
    for (int y = 0; y < height * 2; y++) {
        for (int x = 0; x < width * 2; x++) {
            // Each new pixel lies a quarter from the middle of an old one: nine sixteenths of that, and of its neighbours the rest.
            const int column = x / 2, row = y / 2;
            const int nextX = std::clamp(column + (x % 2 != 0 ? 1 : -1), 0, width - 1), nextY = std::clamp(row + (y % 2 != 0 ? 1 : -1), 0, height - 1);
            const struct {
                int column, row, weight;
            } parts[] = {{column, row, 9}, {nextX, row, 3}, {column, nextY, 3}, {nextX, nextY, 1}};
            int sum[4] = {};
            for (const auto& part : parts) {
                const uint8_t* const pixel = &from[(static_cast<size_t>(part.row) * width + part.column) * 4];
                const int weight = part.weight * pixel[3];
                for (int i = 0; i < 3; i++) {
                    sum[i] += pixel[i] * weight;
                }
                sum[3] += weight;
            }
            uint8_t* const pixel = &to[(static_cast<size_t>(y) * width * 2 + x) * 4];
            for (int i = 0; i < 3; i++) {
                pixel[i] = static_cast<uint8_t>(sum[3] != 0 ? sum[i] / sum[3] : 0);
            }
            pixel[3] = static_cast<uint8_t>(sum[3] / 16);
        }
    }
    return to;
}

/** The white round on the front of the cap: the largest patch of white that has a red letter in its middle. */
bool FindSign(const Pixels& pixels, int width, int height, int* x, int* y, int* size) {
    std::vector<bool> isDone(static_cast<size_t>(width) * height);
    const auto isWhite = [&](int at) {
        const uint8_t* const pixel = &pixels[static_cast<size_t>(at) * 4];
        return pixel[3] > 200 && std::min({pixel[0], pixel[1], pixel[2]}) > 215;
    };
    int best = 0;
    for (int start = 0; start < width * height; start++) {
        if (isDone[start] || !isWhite(start)) {
            continue;
        }
        std::vector<int> open = {start};
        isDone[start] = true;
        int left = width, right = 0, top = height, bottom = 0, count = 0;
        while (!open.empty()) {
            const int at = open.back(), column = at % width, row = at / width;
            open.pop_back();
            count++;
            left = std::min(left, column), right = std::max(right, column), top = std::min(top, row), bottom = std::max(bottom, row);
            const int next[] = {column > 0 ? at - 1 : at, column + 1 < width ? at + 1 : at, row > 0 ? at - width : at, row + 1 < height ? at + width : at};
            for (const int to : next) {
                if (!isDone[to] && isWhite(to)) {
                    isDone[to] = true;
                    open.push_back(to);
                }
            }
        }
        const int across = right - left + 1, down = bottom - top + 1;
        int letter = 0;
        for (int at = 0; at < across * down && count > 40; at++) {
            letter += IsRed(&pixels[static_cast<size_t>((top + at / across) * width + left + at % across) * 4]);
        }
        if (count > best && letter > across * down / 12 && across > 12 && down > 12 && across < width / 4 && down < height / 3) {
            best = count;
            *x = (left + right) / 2;
            *y = (top + bottom) / 2;
            *size = std::max(across, down);
        }
    }
    return best > 0;
}

/**
 * Luigi's head on one of the pictures of Sweet Treat's heads, which the game has of Mario and the partners only: Mario's with the cap in
 * green and Luigi's emblem on it. Made once from the player's own game. `isBright`: the layout reads its own picture as this one is read;
 * the totals' is read as it is.
 */
const linked::Picture* GetHead(const std::string& name, bool isBright) {
    static std::map<std::string, std::shared_ptr<const linked::Picture>>& s_Heads = *new std::map<std::string, std::shared_ptr<const linked::Picture>>;
    const auto known = s_Heads.find(name);
    if (known != s_Heads.end()) {
        return known->second.get();
    }
    int width = 0, height = 0, signWidth = 0, signHeight = 0, x = 0, y = 0, size = 0;
    const auto mario = pce::paper_cut::GetIconByName(name.c_str(), 1024, &width, &height);
    const auto sign = pce::paper_cut::GetIconByName("ITEM_BADGE_SUPER_EMBLEM_L", 64, &signWidth, &signHeight);
    if (mario == nullptr || sign == nullptr) {
        return nullptr;  // (not remembered: before a game is loaded there are no items, and the emblem is one)
    }
    std::shared_ptr<const linked::Picture>& head = s_Heads[name];
    Pixels pixels = *mario;
    while (std::min(width, height) < 256) {  // (the emblem would be a few dots on the small one of the status bar)
        pixels = Double(pixels, width, height);
        width *= 2, height *= 2;
    }
    const bool hasSign = FindSign(pixels, width, height, &x, &y, &size);
    fprintf(stderr, "[allies] Luigi's head from %s, %d by %d, the sign at %d, %d, %d wide\n", name.c_str(), width, height, x, y, size);
    if (!hasSign) {
        return nullptr;
    }
    // The parts of the cap, which dark lines part from each other and from the heart, from a point in each: how far from the round, in its widths.
    const f32 PARTS[][2] = {{-0.75f, 0.0f}, {-0.5f, -0.6f}, {0.0f, -0.72f}, {-0.3f, 0.75f}, {-0.7f, 0.9f}, {0.5f, 0.6f}, {1.1f, 0.42f}, {-2.25f, 1.3f}};
    std::vector<int> open;
    std::vector<bool> isDone(static_cast<size_t>(width) * height);
    const auto add = [&](int column, int row) {
        const int at = row * width + column;
        if (column >= 0 && row >= 0 && column < width && row < height && !isDone[at] && IsRed(&pixels[static_cast<size_t>(at) * 4])) {
            isDone[at] = true;
            open.push_back(at);
        }
    };
    for (const auto& part : PARTS) {
        add(x + static_cast<int>(part[0] * size), y + static_cast<int>(part[1] * size));
    }
    while (!open.empty()) {
        const int at = open.back(), column = at % width, row = at / width;
        open.pop_back();
        add(column - 1, row), add(column + 1, row), add(column, row - 1), add(column, row + 1);
        uint8_t* const pixel = &pixels[static_cast<size_t>(at) * 4];
        const int red = pixel[0];
        pixel[0] = static_cast<uint8_t>(pixel[1] * 9 / 10);
        pixel[1] = static_cast<uint8_t>(red * 3 / 4);
    }
    size = size * 7 / 5;  // (the badge's picture has room around it)
    for (int row = 0; row < size; row++) {
        for (int column = 0; column < size; column++) {
            const int toX = x - size / 2 + column, toY = y - size / 2 + row;
            if (toX < 0 || toY < 0 || toX >= width || toY >= height) {
                continue;
            }
            const uint8_t* const from = &(*sign)[static_cast<size_t>(row * signHeight / size * signWidth + column * signWidth / size) * 4];
            uint8_t* const pixel = &pixels[static_cast<size_t>(toY * width + toX) * 4];
            for (int i = 0; i < 3; i++) {
                pixel[i] = static_cast<uint8_t>((from[i] * from[3] + pixel[i] * (255 - from[3])) / 255);
            }
        }
    }
    if (!isBright) {
        for (size_t i = 0; i < pixels.size(); i += (i % 4 == 2 ? 2 : 1)) {
            pixels[i] = static_cast<uint8_t>(std::pow(static_cast<f32>(pixels[i]) / 255.0f, 1.0f / 2.2f) * 255.0f + 0.5f);
        }
    }
    head = linked::MakePicture(pixels.data(), width, height, 0.0f, 0.0f, 1.0f, false);
    if (isBright) {
        s_Luigis[name] = {width, height, std::make_shared<const Pixels>(std::move(pixels))};
    }
    return head.get();
}

/** Puts Luigi's head on an icon whose animation 0 picks among the heads. */
void PutLuigi(bui::UILayer* icon, bool isTotal) {
    const linked::Picture* const head = isTotal ? GetHead("battle/AC_SpSkill1_6_HealIcon/SpSkill1_6_HeartIcon.01", false) : GetHead("battle/AC_SpSkill1_6_TargetIcon/SpSkill1_6_Icon.01", true);
    if (head == nullptr || icon->m_Model.get() == nullptr || icon->m_Model->getCurrentObj() == nullptr) {
        return;
    }
    gfx::models::DefaultObj* const obj = icon->m_Model->getCurrentObj();
    icon->deleteAnime(0);  // (it would put its own choice back; without it the layout shows the first head, and a total the flower too)
    if (isTotal) {
        for (size_t i = 0; i < obj->m_Shapes.size(); i++) {
            const int material = obj->m_G3dModel.GetShape(static_cast<int>(i))->GetResource()->GetMaterialIndex();
            if (std::strcmp(obj->m_G3dModel.GetMaterial(material)->GetResource()->GetName(), "Mt_Icon_FP") == 0) {
                obj->m_Shapes[i]->m_Visible = false;
            }
        }
    }
    linked::SetMaterialTextures(obj, isTotal ? "Mt_Icon_HP" : "Mt_TargetIcon", *head);
}

// Earth Tremor

const f32 BEFORE_STAR = 34.0f, STEP_ASIDE = 2.5f, ROW_STEP = 40.0f;  // from the star's middle to the camera; a frame; from one to the next
bool s_IsTremor = false;

/** The star stands where they do and hides them, so they are before it for as long as it is there. */
void UpdateTremor() {
    static std::map<s32, std::pair<f32, f32>> s_Places;  // by unit, where each was: x and z
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active) {
        s_IsTremor = false;
        s_Places.clear();
        return;
    }
    const s32 step = s_IsTremor ? g_BattleWork->m_AC->m_DekaStarStoneStep : SAC_STAR_STONE_NONE;
    if (s_IsTremor && (step == SAC_STAR_STONE_NONE || step == SAC_DEKA_STAR_STONE_GONE)) {
        s_IsTremor = false;
    }
    if (!s_IsTremor && s_Places.empty()) {
        return;
    }
    bool isBack = !s_IsTremor;
    std::vector<BTLUNIT*> standing;
    for (BTLUNIT* unit : GetAllies()) {
        if (IsStanding(unit)) {
            standing.push_back(unit);
        }
    }
    const auto stepTo = [](f32 now, f32 wanted) { return fabsf(wanted - now) <= STEP_ASIDE ? wanted : now + (wanted > now ? STEP_ASIDE : -STEP_ASIDE); };
    const math::Vec3& star = g_BattleWork->m_AC->m_DekaStarStonePos;
    for (size_t i = 0; i < standing.size(); i++) {
        math::Vec3& place = standing[i]->m_Position;
        const auto own = s_Places.emplace(standing[i]->m_Id, std::make_pair(place.get_x(), place.get_z())).first->second;
        // In one row, so that nobody stands on another.
        const f32 aside = (static_cast<f32>(i) - static_cast<f32>(standing.size() - 1) * 0.5f) * ROW_STEP;
        place.set_x(stepTo(place.get_x(), s_IsTremor ? star.get_x() + aside : own.first));
        place.set_z(stepTo(place.get_z(), s_IsTremor ? std::max(own.second, star.get_z() + BEFORE_STAR) : own.second));
        isBack = isBack && place.get_x() == own.first && place.get_z() == own.second;
    }
    if (isBack) {
        s_Places.clear();
    }
}

pce::features::EachFrame s_Frame([] {
    UpdateHeals();
    UpdateTremor();
    if (s_Genki.isOn && (g_BattleWork == nullptr || !g_BattleWork->m_Active)) {
        s_Genki = Genki();
    }
});

}  // namespace

const linked::Picture* pce::coop::GetLuigiHead(const char* name) { return ::GetHead(name, true); }

bool pce::coop::DrawLuigiHead(hud::Canvas& canvas, f32 x, f32 y, f32 size) {
    const char* const name = "cmn/Unit_Status/Icon_Hp.0";
    if (GetLuigiHead(name) == nullptr) {
        return false;
    }
    const Image& image = s_Luigis[name];
    hud::ImageStyle style;
    style.cacheId = reinterpret_cast<uintptr_t>(image.pixels.get());
    canvas.image(x, y, size, size, image.width, image.height, image.pixels, style);
    return true;
}

wld::btl::data::WEAPON* (*pce_firstStrikeWeapon)(const BTLUNIT* attacker, s32 kind) = nullptr;

s32 pce_GenkiBegins(s32 mode, s32 num) {
    s_Genki = Genki();
    s_Genki.isOn = true;
    s_Genki.mode = mode;
    s_Genki.isCasterLuigi = brothers::IsLuigiActive();
    const BTLUNIT* const other = GetOther();
    if (IsStanding(other)) {
        s_Genki.otherId = other->m_Id;
    }
    const s32 heads = CountHeads(false) + CountHeads(true);
    if (heads > 0) {
        s_Genki.pace = static_cast<f32>(num) / static_cast<f32>(num + heads);
        fprintf(stderr, "[allies] Sweet %s: %s's heads fall too, %d more than %d\n", mode == 0 ? "Treat" : "Feast",
                s_Genki.isCasterLuigi ? "Mario" : "Luigi", heads, num);
    }
    return heads;
}

s32 pce_GenkiFill(s32* table) {
    const s32 small = CountHeads(false), large = CountHeads(true);
    std::fill(table, table + small, PCE_GENKI_KIND_BROTHER);
    std::fill(table + small, table + small + large, PCE_GENKI_KIND_BROTHER_LARGE);
    return small + large;
}

f32 pce_GenkiPace() { return s_Genki.pace; }

s32 pce_GenkiNextKind(s32 kind) {
    const bool isLarge = kind == SAC_GENKI_KIND_MARIO_HEART_LARGE;
    if (s_Genki.otherId < 0 || (kind != SAC_GENKI_KIND_MARIO_HEART && !isLarge) ||
        std::uniform_int_distribution<s32>(0, 1)(math::g_RandomEngine) != 0) {
        return kind;
    }
    return isLarge ? PCE_GENKI_KIND_BROTHER_LARGE : PCE_GENKI_KIND_BROTHER;
}

void pce_GenkiHit(bool isLarge) { s_Genki.score = std::min(s_Genki.score + (isLarge ? 3 : 1), MOST); }

void pce_GenkiDrawHead(wld::btl::ui::UILayer* icon, s32 kind) {
    if (s_Genki.otherId < 0) {
        return;
    }
    const bool isOwn = kind == SAC_GENKI_KIND_MARIO_HEART || kind == SAC_GENKI_KIND_MARIO_HEART_LARGE;
    const bool isOther = kind == PCE_GENKI_KIND_BROTHER || kind == PCE_GENKI_KIND_BROTHER_LARGE;
    if (s_Genki.isCasterLuigi ? isOwn : isOther) {
        PutLuigi(icon, false);
    }
}

void pce_GenkiDrawTotals(wld::btl::ui::UIGenki* ui) {
    const BTLUNIT* const other = s_Genki.otherId >= 0 ? g_BattleWork->m_Units[s_Genki.otherId] : nullptr;
    if (other == nullptr) {
        return;
    }
    if (s_Genki.total == nullptr) {
        s_Genki.totals = ui;
        s_Genki.total = new wld::btl::ui::UILayer(ui->m_Manager);
        ui->addChild(s_Genki.total);
        s_Genki.total->load("pce_other", "ui/battle", "AC_SpSkill1_6_HealIcon");
        return;
    }
    wld::btl::ui::UILayer* const total = s_Genki.total;
    if (s_Genki.totals != ui || !total->isReady()) {
        return;
    }
    const f32 score = static_cast<f32>(s_Genki.score);
    s_Genki.shown += s_Genki.shown < score ? 1.0f : 0.0f;
    if (s_Genki.isCasterLuigi) {
        PutLuigi(ui->m_HealIcons[0], true);
    }
    const s32 step = g_BattleWork->m_AC->m_GenkiStep;
    if (step == SAC_GENKI_STEP_NONE) {
        total->hide();
        return;
    }
    if (std::strcmp(total->getAnimeName(3), "AC_SpSkill1_6_HealIcon_In") != 0) {
        total->changeAnime("AC_SpSkill1_6_HealIcon_Type_HP", 0, 0, 0.0f);
        total->setAnimeFrame(0.0f, 0);
        total->setAnimeSpeed(0.0f, 0);
        total->changeAnime("AC_SpSkill1_6_HealIcon_In", 3, 0, 0.0f);
    }
    if (!s_Genki.isCasterLuigi) {
        PutLuigi(total, true);
    }
    // The game's layout has places for three totals: this one stands to the left of the flower, over the two hearts.
    const wld::btl::ui::UILayer *const hp = ui->m_HealIcons[0], *const fp = ui->m_HealIcons[1], *const php = ui->m_HealIcons[2];
    const f32 apart = ui->m_HasParty ? std::fabs(hp->m_Position.get_x() - php->m_Position.get_x()) : 1.2f * std::fabs(fp->m_Position.get_y() - hp->m_Position.get_y());
    math::Vec3 place = fp->m_Position;
    place.set_x(place.get_x() - apart);
    total->m_FixAngle = true;
    total->m_Matrix = fp->m_Matrix;
    total->m_Matrix._m.val[3] = place._v;
    total->m_Position = place;
    total->show();
    for (const char* pane : {"Txt_HealNum", "Txt_HealNum_Sdw"}) {
        total->setText("AC_SpSkill1_6_Heal", static_cast<s32>(s_Genki.shown), s_Genki.text, 0x100, pane,
                       wld::btl::ui::TEXT_FLAG_WHITE | wld::btl::ui::TEXT_FLAG_CENTER, 1.0f);
    }
}

void pce_GenkiHeals() {
    if (!s_Genki.isOn) {
        return;  // (the script cures the partner after the one who used the move)
    }
    const ACWork* const ac = g_BattleWork->m_AC;
    const Genki genki = s_Genki;
    s_Genki.isOn = false;
    for (BTLUNIT* unit : GetAllies()) {
        if (!IsStanding(unit)) {
            continue;
        }
        const bool isBrother = unit->m_Id == genki.otherId;
        Cure(unit);
        effect::Entry(g_BattleWork->m_EffectManager, "stardust", "Eff_MAR_BTL_Genki_Recovery", unit->m_Position * bui::g_DispScale, 1.0f,
                      math::Vec3(0.0f, 0.0f, 0.0f));
        Give(unit, isBrother ? genki.score : ac->m_GenkiPhp, false, false);
        if (isBrother && brothers::HasOwnFp()) {
            Give(unit, ac->m_GenkiFp, true, false, FP_AFTER_HP);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Power Lift and BINGO!
// ---------------------------------------------------------------------------------------------------------------------

void pce_MukiRaises(wld::btl::data::WEAPON* weapon) {
    for (BTLUNIT* unit : GetAllies()) {
        if (IsStanding(unit) && unit != GetOther()) {
            BattleCheckDamage(g_BattleWork->getMario(), unit, unit->getBodyParts(), weapon, BTL_CODE_FLAG_LASTATTACK);
        }
    }
}

void pce_BingoHeals(bool isHp, bool isFp) {
    BTLUNIT* const other = GetOther();
    if (!IsStanding(other)) {
        return;
    }
    if (isHp) {
        Give(other, other->m_MaxHp, false, true);
    }
    if (isFp && brothers::HasOwnFp()) {
        Give(other, other->m_MaxFp, true, true, isHp ? FP_AFTER_HP : 0.0f);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The end of a battle that is won
// ---------------------------------------------------------------------------------------------------------------------

bool pce_IsAlly(const wld::btl::unit::BTLUNIT* unit) {
    const std::vector<BTLUNIT*> allies = GetAllies();
    return unit != nullptr && IsStanding(unit) && std::find(allies.begin(), allies.end(), unit) != allies.end();
}

void pce_AlliesEndStatuses() {
    for (BTLUNIT* unit : GetAllies()) {
        if (unit->m_Hp > 0 && (unit->m_StatusFlags & unit::STATUSFLAG_TURN) != 0) {
            // Koops lies on his back.
            const as::ContextHandle rises =
                unit::RunUnitEvent(unit->m_ScriptRes, unit->m_UnitData->m_ScriptName, unit->m_Id, "force_wakeup_event", "force_wakeup_event", 0);
            if (rises.get() != nullptr) {
                rises->m_BattleUnitId = unit->m_Id;
                unit->m_AttackEventContext = rises;
            }
        }
        for (s32 status = 0; status < STATUS_NORMAL; status++) {
            if (static_cast<u32>(status - STATUS_TERROR) >= 3) {
                unit->setStatus(status, 0, 0);
            }
        }
    }
}

void pce_HealWithShow(BTLUNIT* unit, s32 hp, s32 fp) {
    Give(unit, hp, false, false);
    Give(unit, fp, true, false, hp > 0 ? HEAL_WAIT : 0.0f);
}

void pce_AlliesStand() {
    for (const BTLUNIT* unit : GetAllies()) {
        if (IsStanding(unit)) {
            unit::ChangeStayPose(unit->m_Id);
        }
    }
}

void pce_AlliesLevelUp() {
    for (BTLUNIT* unit : GetAllies()) {
        ShowHeal(unit, 0, false, true);
    }
}

void pce_AlliesLevelUpHp() {
    pouch::PouchData* const data = pouch::g_PouchData;
    for (BTLUNIT* unit : GetAllies()) {
        const s32 before = unit->m_Hp;
        unit->setStatus(STATUS_DEAD, 0, 0);
        unit->reviseHpFp(false);
        unit->m_Hp = unit->m_MaxHp;
        if (unit != GetOther() && !pce_CoopHasOwnStats(unit)) {
            const s32 id = g_BattleWork->getPartyId(unit->m_Kind);
            data->party[id].hp = data->party[id].maxHp;
        }
        fprintf(stderr, "[allies] level up: unit %d HP %d to %d of %d\n", unit->m_Id, before, unit->m_Hp, unit->m_MaxHp);
    }
}

void pce_AlliesLevelUpFp() {
    BTLUNIT* const other = GetOther();
    if (other != nullptr && brothers::HasOwnFp()) {
        ShowHeal(other, 0, true, true);
        other->m_Fp = other->m_MaxFp;
    }
}

void pce_AlliesWinPose() {
    if (BTLUNIT* const other = GetOther(); IsStanding(other)) {
        other->changePose("M_V_1");
    }
}

void pce_AlliesRunOff() {
    for (BTLUNIT* unit : GetAllies()) {
        if (IsStanding(unit)) {
            unit->changePoseType(POSETYPE_RUN);
        }
    }
}

void pce_TremorBegins() { s_IsTremor = true; }
