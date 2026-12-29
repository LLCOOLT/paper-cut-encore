// The HP of those who fight or walk beside Mario and his partner (players 3 and 4, own partners, Luigi of Brothers mode) on the
// game's own piece of the status bar, "Unit_Status", in a row below the bar. They come and go with it.
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "brothers/brothers.h"
#include "coop/coop.h"
#include "coop/lent.h"
#include "coop/split.h"
#include "encore/brothers_name.h"
#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "gfx/lct/locator.h"
#include "gfx/models/default_obj.h"
#include "hud/hud.h"
#include "nn/g3d/g3d_SkeletonObj.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/game_pictures.h"
#include "paper_cut/linked_paper.h"
#include "pouch/pouch.h"
#include "ui/layer.h"
#include "ui/manager.h"
#include "versus/sides.h"
#include "wide_picture/wide_picture.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"

namespace {

using namespace pce;
using wld::btl::g_BattleWork;
using wld::btl::unit::BTLUNIT;

const pce::paper_cut::Setting s_Percent("hud_scale");

const int BAR_COUNT = 6;
const s32 STAR_POWER = 100;  // of one star
const f32 HALF_WIDTH = 960.0f;
const f32 FIRST_X = 142.0f, ROW_Y = 400.0f, STEP_X = 262.0f, SIZE = 0.8f;  // from the picture's left edge, in the HUD's units
const f32 SPLIT_BELOW = 60.0f;                                              // the top of a split picture's other part to the bars' middle
const f32 BAR_WAY = 110.0f;                                                // the bar's own way up out of the picture
const s32 ICON_MARIO = 0, ICON_STAR = -2, ICON_LUIGI = -1;  // (the bar has no picture of Luigi: his is made of Mario's)
const s32 CHANNEL_ICON = 2;
const char STAR_PICTURE[] = "cmn/Info_Status/Status_Base_SpSkill@30,12,90,90";  // the star of the bar's Star Power, on its blue
const char HP_BASE[] = "cmn/Unit_Status/Status_Base_Hp";
const char LUIGI_PICTURE[] = "cmn/Unit_Status/Icon_Hp.0";

/** One piece of the bar and what is written on it. */
struct Bar {
    ui::Layer layer;
    bool isUp = false, isFp = false, isStar = false;
    int value = -1, most = -1;
};

struct Line {
    bool isFp;
    s32 icon;
    int value, most;
};

game_ui::Layouts* s_Layouts = nullptr;
Bar* s_Bars = nullptr;  // (never destroyed: the scene that they lie in goes before the end)

/** The frame of the icons for a partner, as the bar itself has them. */
s32 GetIcon(s32 party) {
    if (party != pouch::PARTY_YOSHI) {
        return party < pouch::PARTY_YOSHI ? party : party == pouch::PARTY_CLOUD ? 5 : party == pouch::PARTY_VIVIAN ? 6 : 7;
    }
    switch (pouch::g_PouchData->party[party].color) {
        case pouch::PARTY_COLOR_RED: return 8;
        case pouch::PARTY_COLOR_BLUE: return 9;
        case pouch::PARTY_COLOR_ORANGE: return 10;
        case pouch::PARTY_COLOR_PINK: return 11;
        case pouch::PARTY_COLOR_BLACK: return 12;
        case pouch::PARTY_COLOR_WHITE: return 13;
        default: return 4;
    }
}

s32 GetPartyOf(const BTLUNIT* unit) {
    static const char* const KINDS[] = {"UNITKIND_PARTY_CHRISTINE", "UNITKIND_PARTY_NOKOTAROU", "UNITKIND_PARTY_BARREL", "UNITKIND_PARTY_YOSHI",
                                        "UNITKIND_PARTY_CLAUDA",    "UNITKIND_PARTY_VIVIAN",   "UNITKIND_PARTY_CHUCHURINA"};
    for (s32 i = 0; i < 7; i++) {
        if (unit->m_Kind == KINDS[i]) {
            return i + 1;
        }
    }
    return 0;
}

std::vector<Line> GetLines() {
    std::vector<Line> lines;
    if (g_BattleWork != nullptr && g_BattleWork->m_Active && versus::HasSides()) {
        // A versus fight: the bar has the side that acts, and the other one stands here.
        const int side = 1 - versus::GetActingSide();
        const BTLUNIT *const hero = versus::GetHero(side), *const partner = versus::GetPartner(side);
        if (hero != nullptr) {
            lines.push_back({false, side == versus::SIDE_LUIGI ? ICON_LUIGI : ICON_MARIO, hero->m_Hp, hero->m_MaxHp});
        }
        if (partner != nullptr) {
            lines.push_back({false, GetIcon(GetPartyOf(partner)), partner->m_Hp, partner->m_MaxHp});
        }
        if (hero != nullptr) {
            lines.push_back({true, 0, hero->m_Fp, hero->m_MaxFp});
            s32 most = 0;
            const s32 power = versus::GetStarPower(side, &most);
            lines.push_back({false, ICON_STAR, power / STAR_POWER, most / STAR_POWER});
        }
    } else if (g_BattleWork != nullptr && g_BattleWork->m_Active) {
        const BTLUNIT* const luigi = brothers::GetLuigi();
        if (luigi != nullptr) {
            // The bar has the numbers of the brother who acts.
            BTLUNIT* const other = brothers::IsLuigiActive() ? brothers::GetBrother(luigi) : const_cast<BTLUNIT*>(luigi);
            if (other != nullptr) {
                lines.push_back({false, brothers::IsLuigiActive() ? ICON_MARIO : ICON_LUIGI, other->m_Hp, other->m_MaxHp});
                if (!pce_BrothersFillPartnersPlace()) {  // (there the FP are Mario's, for both)
                    lines.push_back({true, 0, other->m_Fp, other->m_MaxFp});
                }
            }
        }
        const BTLUNIT* const party = g_BattleWork->getParty();
        // While a fighter acts, the bar has theirs in the partner's place, and the partner stands here. With Luigi in
        // that place the bar has none there.
        const bool isFightersTurn = party != nullptr && coop::IsFighter(party);
        for (const BTLUNIT* unit : g_BattleWork->m_Units) {
            if (unit != nullptr && (isFightersTurn || coop::IsFighter(unit)) && (unit != party || pce_BrothersFillPartnersPlace()) && GetPartyOf(unit) != 0) {
                lines.push_back({false, GetIcon(GetPartyOf(unit)), unit->m_Hp, unit->m_MaxHp});
            }
        }
    } else if (coop::GetMario() != nullptr) {
        // Luigi, who has no other bar on the field.
        if (brothers::IsOn() && brothers::GetFigure(nullptr)) {
            Line hp = {false, ICON_LUIGI, 0, 0}, fp = {true, 0, 0, 0};
            brothers::GetRest(&hp.value, &hp.most, &fp.value, &fp.most);
            lines.push_back(hp);
            if (!brothers::IsPartner()) {
                lines.push_back(fp);
            }
        }
        const s32 first = pouch::g_PouchData->followingParty;
        if (split::GetKind() == split::KIND_HALVES && coop::IsWalking(1) && first > 0 && first < pouch::PARTY_COUNT && !coop::HasOwnPartners()) {
            // Player 2's part of the picture has the HP of whom they walk, who is on the bar in player 1's too.
            const pouch::PouchParty& party = pouch::g_PouchData->party[first];
            lines.push_back({false, GetIcon(first), party.hp, party.maxHp});
        }
        for (int player = 1; player < coop::PLAYER_COUNT; player++) {
            const s32 id = coop::GetCompanion(player);
            if (id > 0 && !coop::IsLent(id) && id < pouch::PARTY_COUNT && id != pouch::g_PouchData->followingParty) {
                const bool isOwn = coop::HasOwnPartners();
                const coop::Stats own = isOwn ? coop::GetStats(player) : coop::Stats();
                const pouch::PouchParty& party = pouch::g_PouchData->party[id];
                lines.push_back({false, GetIcon(id), isOwn ? own.hp : party.hp, isOwn ? own.maxHp : party.maxHp});
            }
        }
    }
    if (lines.size() > static_cast<size_t>(BAR_COUNT)) {
        lines.resize(BAR_COUNT);
    }
    return lines;
}

/** How far the game's bar is up and away: 0 in its place. False: there is no bar. */
bool GetWay(f32* way) {
    ui::Layer* const status = ui::g_Manager != nullptr ? ui::g_Manager->findBind("Info_Status") : nullptr;
    if (status == nullptr || status->m_Parts.empty() || !status->isShown() || status->m_Model == nullptr || status->m_Model->m_Obj == nullptr ||
        status->m_Model->m_Obj->m_Locators == nullptr) {
        return false;
    }
    const ::gfx::lct::Manager* const locators = status->m_Model->m_Obj->m_Locators;
    const s32 bone = locators->findBoneIndex("IO");
    *way = bone >= 0 ? vgetq_lane_f32(locators->m_Skeleton->GetLocalMtxArray()[bone].mtx._m.val[3], 1) : 0.0f;
    return *way < BAR_WAY - 1.0f;
}

/** A picture of the game with `change` made to each pixel; null until the game's pictures are there. */
std::shared_ptr<const ::linked::Picture> ReadPicture(const char* name, void (*change)(uint8_t*)) {
    int width = 0, height = 0;
    const auto pixels = pce::paper_cut::GetIconByName(name, 374, &width, &height);
    if (pixels == nullptr) {
        return nullptr;
    }
    std::vector<uint8_t> own = *pixels;
    for (size_t i = 0; i + 3 < own.size() && change != nullptr; i += 4) {
        change(&own[i]);
    }
    return ::linked::MakeWholePicture(own.data(), width, height);
}

const ::linked::Picture* GetOnce(std::shared_ptr<const ::linked::Picture>& picture, const char* name, void (*change)(uint8_t*)) {
    picture = picture != nullptr ? picture : ReadPicture(name, change);
    return picture.get();
}

/** The star alone, without the blue around it. */
const ::linked::Picture* GetStar() {
    static auto& s_Star = *new std::shared_ptr<const ::linked::Picture>;
    return GetOnce(s_Star, STAR_PICTURE, [](uint8_t* c) { c[3] = c[2] > c[0] + 12 ? 0 : c[3]; });
}

/** The piece's own red, or the blue of Star Power: the same picture with red and blue changed over. */
const ::linked::Picture* GetBase(bool isStar) {
    static auto& s_Red = *new std::shared_ptr<const ::linked::Picture>;
    static auto& s_Blue = *new std::shared_ptr<const ::linked::Picture>;
    return isStar ? GetOnce(s_Blue, HP_BASE, [](uint8_t* c) { std::swap(c[0], c[2]); }) : GetOnce(s_Red, HP_BASE, nullptr);
}

void Draw(Bar& bar, const Line& line, f32 x, f32 y, f32 size) {
    ui::Layer& layer = bar.layer;
    const bool isNew = !bar.isUp;
    if (isNew || bar.isFp != line.isFp) {
        bar.isUp = true;
        bar.isFp = line.isFp;
        bar.value = bar.most = -1;
        layer.show();
        layer.playAnim(line.isFp ? "Unit_Status_FP" : "Unit_Status_Hp", 0, false, false, false);
        layer.playAnim("Unit_Status_Change", 1, false, false, false);
        layer.setAnimEnd(1);
        layer.playAnim("Unit_Status_Color_Default", 3, false, false, false);
    }
    if (!line.isFp && (isNew || bar.isStar != (line.icon == ICON_STAR))) {
        const ::linked::Picture* const base = GetBase(line.icon == ICON_STAR);
        if (base != nullptr) {
            bar.isStar = line.icon == ICON_STAR;
            ::linked::SetMaterialTextures(layer.m_Model->m_Obj, "Mt_Hp_Base", *base);
        }
    }
    if (!line.isFp) {
        const ::linked::Picture* const own = line.icon == ICON_LUIGI ? coop::GetLuigiHead(LUIGI_PICTURE) : line.icon == ICON_STAR ? GetStar() : nullptr;
        if (own != nullptr) {
            layer.removeAnime(CHANNEL_ICON);  // (it would put its own picture back)
            ::linked::SetMaterialTextures(layer.m_Model->m_Obj, "Mt_Icon", *own);
        } else {
            layer.playAnim("Unit_Status_Hp_Icon", CHANNEL_ICON, false, false, false);
            layer.setAnimFrame(CHANNEL_ICON, static_cast<f32>(std::max(line.icon, ICON_MARIO)));
        }
    }
    if (bar.value != line.value) {
        if (bar.value >= 0) {
            layer.playAnim("Unit_Status_Change", 1, true, false, false);  // the bar's own blink
        }
        bar.value = line.value;
        layer.setText("Txt_2", "Info_Status_01", line.value, 0, 0, 0, 0);
        layer.setText("Txt_2_Sdw", "Info_Status_01", line.value, 0, 0, 0, 0);
    }
    if (bar.most != line.most) {
        bar.most = line.most;
        layer.setText("Txt_1", "Info_Status_00", line.most, 0, 0, 0, 0);
        layer.setText("Txt_1_Sdw", "Info_Status_00", line.most, 0, 0, 0, 0);
    }
    game_ui::SetPlace(layer, x, y, 0.0f, size, size);
}

/** The bar itself has the brother's numbers who acts, so also his head. */
void PutHead() {
    static ui::BindModel* s_Shown = nullptr;  // whose picture is Luigi's
    ui::Layer* const status = ui::g_Manager != nullptr ? ui::g_Manager->findBind("Info_Status") : nullptr;
    ui::BindModel* const model = status != nullptr && status->m_Model != nullptr ? status->findPartModel("Lct_Hp_MAR") : nullptr;
    const bool isLuigi = model != nullptr && g_BattleWork != nullptr && g_BattleWork->m_Active &&
                         (brothers::IsLuigiActive() || (versus::HasSides() && versus::GetActingSide() == versus::SIDE_LUIGI));
    if (isLuigi) {
        if (const ::linked::Picture* const luigi = coop::GetLuigiHead(LUIGI_PICTURE)) {
            status->removeAnime("Lct_Hp_MAR", CHANNEL_ICON);
            ::linked::SetMaterialTextures(model->m_Obj, "Mt_Icon", *luigi);
            s_Shown = model;
        }
    } else if (s_Shown != nullptr) {
        if (s_Shown == model) {
            status->playPartAnim("Lct_Hp_MAR", "Unit_Status_Hp_Icon", CHANNEL_ICON, true, false, true);
            status->setPartAnimSpeed("Lct_Hp_MAR", CHANNEL_ICON, 0.0f);
            status->setPartAnimFrame("Lct_Hp_MAR", CHANNEL_ICON, 0.0f);
        }
        s_Shown = nullptr;
    }
}

// The turn passes to the other brother in the middle of a frame, and the bar has his numbers in that same frame.
const bool s_IsTold = (brothers::OnActive(PutHead), versus::OnTurn([](int) { PutHead(); }), true);

features::EachFrame s_Frame([] {
    PutHead();
    if (game_ui::GetScene() == nullptr || pouch::g_PouchData == nullptr) {
        if (s_Layouts != nullptr && !s_Layouts->isEmpty()) {
            s_Layouts->release();
            for (int i = 0; i < BAR_COUNT; i++) {
                s_Bars[i].isUp = false;
            }
        }
        return;
    }
    f32 way = 0.0f;
    const std::vector<Line> lines = features::IsInGame() && GetWay(&way) ? GetLines() : std::vector<Line>();
    if (lines.empty() && (s_Layouts == nullptr || s_Layouts->isEmpty())) {
        return;
    }
    if (s_Layouts == nullptr) {
        s_Layouts = new game_ui::Layouts;
        s_Bars = new Bar[BAR_COUNT];
    }
    if (s_Layouts->isEmpty()) {
        for (int i = 0; i < BAR_COUNT; i++) {
            s_Bars[i].isUp = false;  // (the last ones may have gone with their scene)
            if (!s_Layouts->add(&s_Bars[i].layer, "Unit_Status")) {
                return;
            }
        }
    }
    if (!s_Layouts->isBuilt()) {
        return;
    }
    const f32 hud = static_cast<f32>(std::clamp<s32>(s_Percent.Get(), 50, 150)) / 100.0f;
    // The others' bars stand below Mario's, or at the top of the part of the picture that follows them.
    const bool isSplit = !hud::IsInBattle() && split::GetKind() == split::KIND_HALVES;
    const f32 left = isSplit && split::IsSideBySide() ? 0.0f : -HALF_WIDTH * std::max(wide_picture::GetWidth(), 1.0f);
    const f32 top = isSplit && !split::IsSideBySide() ? 0.0f : 540.0f;
    const f32 below = isSplit ? SPLIT_BELOW : 540.0f - ROW_Y;
    for (int i = 0; i < BAR_COUNT; i++) {
        Bar& bar = s_Bars[i];
        if (i < static_cast<int>(lines.size())) {
            Draw(bar, lines[i], left + (FIRST_X + STEP_X * static_cast<f32>(i)) * hud, top - below * hud + (isSplit && !split::IsSideBySide() ? 0.0f : way * 2.0f), SIZE * hud);
        } else if (bar.isUp) {
            bar.isUp = false;
            bar.layer.hide();
        }
        bar.layer.update();
    }
});

}  // namespace
