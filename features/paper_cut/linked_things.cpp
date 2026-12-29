// Sticker Star's Things as items of this game's battles (port/ss_thing_list.h, the setting "ss_things"), for who has linked that
// game. A Toad in Star Haven (in Rogueport's plaza until that is open) sells one of each for a file, more of them after every chapter; each makes one large attack
// and is gone. The rows are the game's own (new_items/items.h). How Mario uses one, the hit on the foes and what a hit does are the
// game's, as for the item here that does something alike; over the stage hangs, rolls or swings the Thing itself, from the linked
// game, with its own music where it has some.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "field_numbers.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "linked_figure.h"
#include "linked_members.h"
#include "linked_music.h"
#include "linked_paper.h"
#include "linked_sprite.h"
#include "linked_time.h"
#include "mode_kit/kit.h"
#include "new_items/items.h"
#include "new_items/own_icons.h"
#include "pages/pages.h"
#include "port/discover.h"
#include "port/gc_numbers.h"
#include "port/replay.h"
#include "port/ss_thing_list.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "star_haven/haven.h"
#include "star_haven/room_files.h"
#include "story_extras/people.h"
#include "text_tags.h"
#include "wld/base/model.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/data/item_data.h"

namespace linked {
namespace {

using namespace pce;
typedef wld::fld::data::ItemData ItemData;
typedef wld::btl::data::WEAPON Weapon;

const char KEPT[] = "ss_things";  // the ones bought in this file, a bit each

std::string GetId(int thing) { return "PCE_SS_THING_" + std::to_string(thing); }
/** Not in a session or a replay, whose other side has no Things. */
bool IsOn() { return GetSetting("ss_things", 1, 0, 1) != 0 && portSsOn() != 0 && !portStateSyncOn() && !portReplayActive(); }
bool IsBought(int thing) { return (GetKept(KEPT) >> thing & 1) != 0; }
std::u16string Say(const char* english) { return paper_cut::ToGameText(portTrMessage(english)); }

// ---- The rows and the attacks ----

/** The item of this game whose use on the stage a Thing has. */
int GetLike(int thing) {
    switch (thing) {
        case PORT_SS_THING_LIGHTBULB: return GC_ITEM_THUNDER_RAGE;     // (its own look-alike strikes one foe)
        case PORT_SS_THING_BASEBALL_BAT: return GC_ITEM_POW_BLOCK;    // (its look-alike is for Mario himself)
        default: return gPortSsThings[thing].looks;
    }
}

const ItemData* GetGameRow(int number) {
    const char* const name = field::GetItemName(number);
    return name != nullptr ? new_items::GetRow(name) : nullptr;
}

/** The sticker that the thing is in its own game's album. */
bool ReadSticker(int thing, u8* rgba) {
    static const char* const NAMES[PORT_SS_THINGS] = {"slr_fan", "slr_scissors", "slr_trumpet_s", "slr_lamp", "slr_bowling", "slr_sponge",
                                                      "slr_bat", "slr_zippo", "slr_shaved_ice", "slr_battery_1", "slr_pocket_watch"};
    int width = 0, height = 0;
    const std::unique_ptr<unsigned char, void (*)(void*)> pixels(portSsNamedTextureDecode(NAMES[thing], &width, &height), free);
    if (pixels == nullptr) {
        return false;
    }
    const auto isSolid = [&](int x, int y) { return pixels.get()[static_cast<size_t>(y * width + x) * 4 + 3] >= 128; };
    int left = width, right = -1, top = height, bottom = -1;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            if (isSolid(x, y)) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    if (right < left) {
        return false;
    }
    const int wide = right - left + 1, high = bottom - top + 1;
    std::vector<unsigned char> cut(static_cast<size_t>(wide) * high * 4);
    for (int y = 0; y < high; y++) {
        memcpy(&cut[static_cast<size_t>(y) * wide * 4], pixels.get() + static_cast<size_t>((top + y) * width + left) * 4, static_cast<size_t>(wide) * 4);
    }
    return portStickerFromPictureFill(cut.data(), wide, high, new_items::ICON_SIZE, 0.84f, rgba) != 0;
}

void PutRows() {
    static const ItemData* s_Table = nullptr;
    static std::u16string s_First;  // the first one's name, by which a change of the language shows
    const ItemData* const table = wld::fld::data::GetItemTable();
    if (table == nullptr || table->id == nullptr || new_items::GetRow("ITEM_BADGE_MUSIC_CHANGE") == nullptr) {
        return;
    }
    const std::u16string first = Say(gPortSsThings[0].english);
    if (table == s_Table && first == s_First) {
        return;
    }
    s_Table = table;
    s_First = first;
    for (int i = 0; i < PORT_SS_THINGS; i++) {
        const PortSsThing& thing = gPortSsThings[i];
        const ItemData* const look = GetGameRow(thing.looks);
        const std::string id = GetId(i), label = "LINKED_THING_" + std::to_string(i);
        features::SetText(label, Say(thing.english));
        features::SetText(label + "_ABOUT", Say(thing.description));
        if (look == nullptr || !new_items::PutDish(id.c_str(), look->id, label, thing.hp, thing.fp, thing.price)) {
            fprintf(stderr, "[things] no place for %s\n", thing.english);
            continue;
        }
        ItemData* const row = const_cast<ItemData*>(new_items::GetRow(id));
        row->statField = false;
        row->icon = new_items::PutIcon("ICON_" + id, look->icon, [i](u8* rgba) { return ReadSticker(i, rgba); });
        row->tradePrice = static_cast<u16>(thing.price / 2);
        if ((thing.flags & PORT_SS_THING_HEALS) == 0) {
            row->kind = GetGameRow(GC_ITEM_POW_BLOCK)->kind;
        }
    }
    new_items::Refresh();
}

Weapon s_Weapons[PORT_SS_THINGS];  // (battles keep pointers to them)

void PutWeapons() {
    using namespace wld::btl::data;
    const auto getWeapon = [](int item) {
        const ItemData* const row = GetGameRow(item);
        return row != nullptr && row->weapon != nullptr ? wld::btl::data::GetWeapon(row->weapon) : nullptr;
    };
    const Weapon* const plain = getWeapon(GC_ITEM_POW_BLOCK);
    if (plain == nullptr || wld::btl::data::GetWeapon(GetId(0).c_str()) != nullptr) {
        return;
    }
    for (int i = 0; i < PORT_SS_THINGS; i++) {
        const PortSsThing& thing = gPortSsThings[i];
        const ItemData* const row = new_items::GetRow(GetId(i));
        const Weapon* const like = getWeapon(GetLike(i));
        if (row == nullptr || like == nullptr) {
            continue;
        }
        Weapon& weapon = s_Weapons[i];
        const bool isHeal = (thing.flags & PORT_SS_THING_HEALS) != 0;
        weapon = isHeal ? *like : *plain;
        weapon.m_ItemId = row->id;
        weapon.m_AttackEvent = like->m_AttackEvent;
        weapon.m_SubScript = like->m_SubScript;
        weapon.m_SubScriptFunc = like->m_SubScriptFunc;
        // (the statuses are all numbers that lie together)
        memset(&weapon.m_SleepRate, 0, offsetof(Weapon, m_CureSleepRate) - offsetof(Weapon, m_SleepRate));
        weapon.m_DefenceChangeRate = thing.defense.strength != 0 ? 100 : 0;
        weapon.m_DefenceChangeTurn = thing.defense.turns;
        weapon.m_DefenceChangeStrength = thing.defense.strength;
        if (!isHeal) {
            weapon.m_DamageFunction = thing.damage > 0 ? "weaponGetPowerDefault" : nullptr;
            weapon.m_ItemValue = thing.damage;
            for (s64& power : weapon.m_RawPower) {
                power = 0;
            }
            weapon.m_RawPower[0] = thing.damage;
            weapon.m_TargetFlags = (plain->m_TargetFlags & ~WEAPON_TARGET_FLAG_COUNT_MASK) |
                                   ((thing.flags & PORT_SS_THING_ONE_FOE) != 0 ? WEAPON_TARGET_FLAG_SINGLE : WEAPON_TARGET_FLAG_MULTIPLE);
            const u32 onGround = WEAPON_ATTACK_FLAG_NO_CEIL | WEAPON_ATTACK_FLAG_NO_FLY | WEAPON_ATTACK_FLAG_NO_FLY_2;
            weapon.m_AttackFlags = (plain->m_AttackFlags & ~onGround) | ((thing.flags & PORT_SS_THING_ON_GROUND) != 0 ? WEAPON_ATTACK_FLAG_NO_CEIL | WEAPON_ATTACK_FLAG_NO_FLY : 0);
            static const u32 ELEMENTS[] = {WEAPON_ELEMENT_NONE, WEAPON_ELEMENT_FIRE, WEAPON_ELEMENT_COLD, WEAPON_ELEMENT_THUNDER};
            weapon.m_Element = ELEMENTS[thing.element];
            weapon.m_DamagePattern = like->m_DamagePattern;
            weapon.m_SpecialFlags = WEAPON_SPECIAL_FLAG_CONFUSE | WEAPON_SPECIAL_FLAG_UNGUARDABLE;
            if ((thing.flags & PORT_SS_THING_PIERCES) != 0) {
                weapon.m_SpecialFlags |= WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE;
            }
            if ((thing.flags & PORT_SS_THING_GROUNDS) != 0) {
                weapon.m_SpecialFlags |= WEAPON_SPECIAL_FLAG_LOSE_FEATHER;
            }
            if ((thing.flags & PORT_SS_THING_FLIPS) != 0) {
                weapon.m_SpecialFlags |= WEAPON_SPECIAL_FLAG_TURN | WEAPON_SPECIAL_FLAG_TURN_ROCK;
            }
            weapon.m_BlowRate = thing.gale;
            weapon.m_GuruguruRate = thing.dizzy.chance, weapon.m_GuruguruTurn = thing.dizzy.turns;
            weapon.m_FireRate = thing.burn.chance, weapon.m_FireTurn = thing.burn.turns;
            weapon.m_FreezeRate = thing.freeze.chance, weapon.m_FreezeTurn = thing.freeze.turns;
            weapon.m_StopRate = thing.stop.chance, weapon.m_StopTurn = thing.stop.turns;
        }
        wld::btl::data::AddWeapon(row->weapon, &weapon);
    }
}

// ---- The Thing on the stage ----

/** The animation it plays: the first of its list that its model has, else its stand. */
int GetAnim(Figure* figure, const PortSsThing& thing) {
    std::string names = std::string(thing.anims) + "|S_1|";
    for (size_t at = 0, end; (end = names.find('|', at)) != std::string::npos; at = end + 1) {
        const int anim = figure->FindAnim(names.substr(at, end - at).c_str());
        if (anim < 0) {
            continue;
        }
        // (one that carries it off by itself is of no use: the attack moves it)
        const auto first = figure->GetPicture(anim, 0.0f, View()), last = figure->GetPicture(anim, std::max(figure->GetLength(anim) - 1.0f, 0.0f), View());
        if (first != nullptr && last != nullptr && fabsf(first->left + first->right - last->left - last->right) < first->right - first->left) {
            return anim;
        }
    }
    return figure->GetAnimCount() > 0 ? 0 : -1;
}

struct Stage {
    int thing = -1, anim = -1;
    float time = 0.0f;
    bool isHealed = false;
    StandIn paper{true};
};
Stage& GetStage() {
    static Stage& s_Stage = *new Stage;  // (never deleted: the game may be gone first)
    return s_Stage;
}

/** Whose turn it is with a Thing in hand, null: nobody's. */
wld::btl::unit::BTLUNIT* FindUser(int* thing) {
    if (wld::btl::g_BattleWork == nullptr || !wld::btl::g_BattleWork->m_Active) {
        return nullptr;
    }
    const Weapon* const weapon = wld::btl::g_WeaponTargetWork.m_Weapon;
    if (weapon < s_Weapons || weapon >= s_Weapons + PORT_SS_THINGS) {
        return nullptr;
    }
    *thing = static_cast<int>(weapon - s_Weapons);
    for (wld::btl::unit::BTLUNIT* const unit : wld::btl::g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER && wld::btl::unit::IsEventRunning(unit->m_AttackEventContext)) {
            return unit;
        }
    }
    return nullptr;
}

/** The Sponge is for both: what it does for its user the game sees to, the other one gets the same here. */
void HealOther(const wld::btl::unit::BTLUNIT* user, const PortSsThing& thing) {
    for (wld::btl::unit::BTLUNIT* const unit : wld::btl::g_BattleWork->m_Units) {
        if (unit != nullptr && unit != user && unit->m_Belong == user->m_Belong && unit->m_Hp > 0) {
            wld::btl::unit::RunRecoverHpEvent(unit, thing.hp);
            unit->m_Status.m_DefenceTurn = (thing.defense.turns);
            unit->m_Status.m_DefencePower = (thing.defense.strength);
        }
    }
}

void Leave() {
    Stage& stage = GetStage();
    if (stage.thing >= 0) {
        stage.paper.Stand(nullptr, nullptr, math::Vec3(0.0f, 0.0f, 0.0f), 1.0f);
        if (gPortSsThings[stage.thing].cue != nullptr) {
            portSsMusicOverride(nullptr, 1);
            RestartMusic();
        }
        stage.thing = -1;
    }
}

void Show() {
    Stage& stage = GetStage();
    int number = -1;
    wld::btl::unit::BTLUNIT* const user = FindUser(&number);
    wld::base::Model* const model = GetBody(user);
    if (model == nullptr) {
        Leave();
        return;
    }
    const PortSsThing& thing = gPortSsThings[number];
    if (stage.thing != number) {
        Leave();
        stage.thing = number;
        stage.anim = -1;
        stage.time = 0.0f;
        stage.isHealed = false;
        if (thing.cue != nullptr && portSsOn() != 0 && portSsTrackFind(thing.cue) >= 0) {
            portSsMusicOverride(thing.cue, 1);
            RestartMusic();
        }
        fprintf(stderr, "[things] %s on the stage\n", thing.english);
    }
    const float START = 70.0f;  // (Mario has shown the item by then)
    stage.time += GetTimeStep();
    const float time = stage.time - START;
    if ((thing.flags & PORT_SS_THING_HEALS) != 0 && !stage.isHealed && time > static_cast<float>(thing.hitAt)) {
        stage.isHealed = true;
        HealOther(user, thing);
    }
    Figure& figure = Figure::GetStickerStar(thing.model);
    if (portSsOn() == 0 || !figure.IsReady() || time < 0.0f || time > 200.0f) {
        stage.paper.Stand(nullptr, nullptr, math::Vec3(0.0f, 0.0f, 0.0f), 1.0f);
        return;
    }
    if (stage.anim < 0) {
        stage.anim = GetAnim(&figure, thing);
    }
    model->getSrt().update();
    float m[4][4];
    memcpy(m, &model->getSrt().m_WorldMatrix._m, sizeof(m));
    const float LENGTH = 4.0f / 21.8f;  // the GameCube game's in the characters' own (linked_figure.cpp)
    const float unit = sqrtf(m[1][0] * m[1][0] + m[1][1] * m[1][1] + m[1][2] * m[1][2]) * LENGTH;
    const math::Vec3 at(m[3][0], m[3][1], m[3][2]);
    float bottom = 0.0f, top = 0.0f;
    figure.GetHeights(stage.anim, &bottom, &top);
    const auto shape = figure.GetPicture(stage.anim, 0.0f, View());
    const float wide = shape != nullptr ? (shape->right - shape->left) / LENGTH : 0.0f;
    const float side = std::max(std::max(top - bottom, wide), 1.0f);
    View view;
    if (thing.move != PORT_SS_THING_MOVE_ROLL && thing.move != PORT_SS_THING_MOVE_SWEEP && thing.move != PORT_SS_THING_MOVE_SWING && top - bottom < wide * 0.4f) {
        view.tip = 40.0f;  // (a flat one shows its upper side)
    }
    view.size = thing.size * 0.5f / side;  // (its size is in lengths of the GameCube game's stage, two of which are one here)
    view.lift = -(top + bottom) * 0.5f * view.size;
    // The way it takes, in the same lengths from its user's feet to the foes on the right.
    const float part = std::min(time / static_cast<float>(thing.hitAt), 1.0f), eased = part * part * (3.0f - 2.0f * part);
    const float come = 1.0f - std::min(time / 20.0f, 1.0f), hover = 2.0f * sinf(time * 0.08f);
    float x = 0.0f, y = 0.0f, z = 10.0f;
    switch (thing.move) {
        case PORT_SS_THING_MOVE_FRONT: x = 28.0f, y = 24.0f + 15.0f * come + hover; break;
        case PORT_SS_THING_MOVE_OVER: x = 85.0f, y = 40.0f + 15.0f * come + hover; break;
        case PORT_SS_THING_MOVE_SWEEP: x = 25.0f + 130.0f * eased, y = 18.0f; break;
        case PORT_SS_THING_MOVE_ROLL: x = 20.0f + 160.0f * eased, y = thing.size * 0.25f, view.tip = 0.0f; break;
        case PORT_SS_THING_MOVE_SWING: x = 20.0f + 45.0f * eased, y = 20.0f; break;
        default: x = 0.0f, y = 38.0f + 15.0f * come + hover; break;
    }
    const float frame = std::min(time, 600.0f);
    stage.paper.Stand(model, figure.GetPicture(stage.anim, frame, view), at + math::Vec3(x * unit, y * unit, z * unit), unit / LENGTH);
}
AfterWorld s_Shown(Show);

// ---- The collector ----

bool IsReached(int thing) { return field::HasReached(gPortSsThings[thing].story); }

void Buy(int thing) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const int price = gPortSsThings[thing].price;
    const char* answer = "Thank you! Use it well. Anything else?<k>";
    if (pouch.coin < price) {
        answer = "Oh, you don't have enough coins.<k>";
    } else if (!pouch::AddItem(GetId(thing).c_str())) {
        answer = "You can't carry any more items!<k>";
    } else {
        pouch.coin -= static_cast<s16>(price);
        Keep(KEPT, GetKept(KEPT) | 1 << thing);
        fprintf(stderr, "[things] bought: %s\n", gPortSsThings[thing].english);
    }
    pages::Close();
    pages::OpenText(Say(answer));
}

void OpenThing(int thing) {
    pages::Page page;
    page.text = [thing] {
        std::u16string text = Say(gPortSsThings[thing].english) + u"\n" + Say(gPortSsThings[thing].description);
        if (GetKept(KEPT) == 0) {  // (before the first one)
            text += Say("<p>Just so you know: every Thing is a one-time buy!");
        }
        return text;
    };
    page.rows = [thing] { return std::vector<pages::Row>{{pages::GetText("NEW_ITEMS_SHOP_BUY"), [thing] { Buy(thing); }}}; };
    pages::Open(page);
}

void OpenShop() {
    pages::CloseAll();
    pages::Page page;
    page.text = [] {
        bool hasAny = false, hasLater = false;
        for (int i = 0; i < PORT_SS_THINGS; i++) {
            hasAny = hasAny || (!IsBought(i) && IsReached(i));
            hasLater = hasLater || !IsReached(i);
        }
        return hasAny ? pages::Format("NEW_ITEMS_SHOP_TEXT", {pages::Number(pouch::g_PouchData->coin)})
                      : Say(hasLater ? "More Things are on their way to me. Come back after your next adventure!<k>" : "That's every Thing I have! Use them well.<k>");
    };
    page.rows = [] {
        std::vector<pages::Row> rows;
        for (int i = 0; i < PORT_SS_THINGS; i++) {
            if (!IsBought(i) && IsReached(i)) {
                rows.push_back({pages::Format("NEW_ITEMS_SHOP_ROW", {new_items::GetName(GetId(i)), pages::Number(gPortSsThings[i].price)}), [i] { OpenThing(i); }});
            }
        }
        return rows;
    };
    pages::Open(page);
    pages::OpenText(Say("Welcome! I collect Things: odd objects from the real world.<p>In battle each one makes a single huge attack, then it's gone. "
                        "I have only one of each!<p>Have a look!<k>"));
}

const int CHAPTER_1 = 23;  // the story's number for its start
bool IsCollectorWanted() { return IsOn() && !features::IsModeOn() && field::HasReached(CHAPTER_1); }

// In Star Haven, beside Rowf; on Rogueport's plaza until that is open.
people::Register s_Collector({"linked_things_toad", "キノピオ", "gor_01", 22.0f, 0.0f, -15.0f, 270.0f,
                              [] { return IsCollectorWanted() && !star_haven::IsOpen(); }, OpenShop});
people::Register s_InHaven({"linked_things_toad", "キノピオ", star_haven::ROOM, 0.0f, 0.0f, 0.0f, 90.0f,
                            [] {
                                const bool isWanted = IsCollectorWanted() && star_haven::IsOpen();
                                if (isWanted) {
                                    portDiscoverReady("ss_things");
                                }
                                return isWanted;
                            },
                            OpenShop, 1.0f, false, 0,
                            [](f32* x, f32* y, f32* z) {
                                const math::Vec3 place = modes::ToRoom(star_haven::ROOM, 240.0f, 0.0f, 130.0f);
                                *x = place.get_x();
                                *y = place.get_y();
                                *z = place.get_z();
                                return true;
                            }});

features::EachFrame s_Frame([] {
    PutRows();
    PutWeapons();
});

}  // namespace
}  // namespace linked
