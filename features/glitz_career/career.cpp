#include "career.h"

#include <algorithm>
#include <utility>

#include "pouch/pouch.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace {

using namespace kit;

const char ITEM_FILE[] = "glitz_career_items.txt";

std::vector<std::pair<std::string, int*>> GetNumbers(Career* c) {
    std::vector<std::pair<std::string, int*>> numbers = {
        {"on", &c->isOn},           {"difficulty", &c->difficulty}, {"step", &c->step},
        {"fans", &c->fans},         {"best_fans", &c->bestFans},    {"wins", &c->wins},
        {"losses", &c->losses},     {"streak", &c->streak},         {"best_streak", &c->bestStreak},
        {"tries", &c->tries},       {"seed", &c->seed},             {"style", &c->style},
        {"free_turn", &c->hasFreeTurn}, {"deal", &c->deal},         {"savings", &c->savings},
        {"prizes", &c->prizes},     {"prizes_sent", &c->prizesSent}, {"rival", &c->rival},
        {"rival_state", &c->rivalState}, {"sponsors", &c->sponsors}, {"level", &c->level},
        {"max_hp", &c->maxHp},      {"max_fp", &c->maxFp},          {"bp", &c->bp},
        {"coins", &c->coins},       {"hp", &c->hp},                 {"fp", &c->fp},
        {"star_power", &c->starPower}, {"partner", &c->partner},    {"yoshi", &c->hasYoshi},
        {"champion", &c->isChampion},  {"seconds", &c->seconds},     {"sent_home", &c->sentHome},
    };
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        numbers.push_back({"partner_hp" + std::to_string(i), &c->partnerHp[i]});
    }
    return numbers;
}

}  // namespace

int GetRank(int step) { return step < RANKS ? RANKS + 1 - step : 1; }

int GetBadgePoints(const std::string& badge) {
    const wld::fld::item::ItemData* data = wld::fld::item::GetData(badge.c_str());
    return data != nullptr ? data->needBp : 0;
}

void Career::Read() {
    for (const auto& number : GetNumbers(this)) {
        *number.second = GetRecord("glitz_career." + number.first, *number.second);
    }
    items.clear();
    badges.clear();
    wornBadges.clear();
    for (const std::string& line : ReadLines(ITEM_FILE)) {
        const size_t space = line.find(' ');
        if (space == std::string::npos || wld::fld::item::GetData(line.substr(space + 1).c_str()) == nullptr) {
            continue;
        }
        const std::string kind = line.substr(0, space);
        (kind == "item" ? items : kind == "worn" ? wornBadges : badges).push_back(line.substr(space + 1));
    }
    // The file may have been changed by hand, and these are places in tables.
    const auto limit = [](int* value, int least, int most) { *value = std::max(least, std::min(*value, most)); };
    limit(&step, 0, isOn != 0 ? STEPS - 1 : STEPS);
    limit(&difficulty, DIFFICULTY_EASY, DIFFICULTY_HARD);
    limit(&style, -1, 2);
    limit(&rival, 1, RANKS - 1);
    limit(&deal, 0, 8);
    limit(&partner, 1, pouch::PARTY_COUNT - 1);
    limit(&coins, 0, pouch::COIN_MAX);
}

void Career::Write() {
    for (const auto& number : GetNumbers(this)) {
        SetRecord("glitz_career." + number.first, *number.second);
    }
    std::vector<std::string> lines;
    for (const std::string& item : items) {
        lines.push_back("item " + item);
    }
    for (const std::string& badge : badges) {
        lines.push_back("badge " + badge);
    }
    for (const std::string& badge : wornBadges) {
        lines.push_back("worn " + badge);
    }
    WriteLines(ITEM_FILE, lines);
}

int Career::GetWornPoints() const {
    int points = 0;
    for (const std::string& badge : wornBadges) {
        points += GetBadgePoints(badge);
    }
    return points;
}

void Career::PutOn() const {
    Gear gear = {};
    gear.level = level;
    gear.hp = maxHp;
    gear.fp = maxFp;
    gear.bp = bp;
    gear.boots = 2;
    gear.hammer = 1;
    gear.rank = isChampion != 0 ? 1 : 0;
    gear.stars = 0x07;
    gear.starPower = 300;
    gear.badges = wornBadges;
    gear.items = items;
    gear.partner = partner;
    gear.partners = 1 << pouch::PARTY_CHRISTINE | 1 << pouch::PARTY_NOKOTARO | 1 << pouch::PARTY_CLOUD |
                    (hasYoshi != 0 ? 1 << pouch::PARTY_YOSHI : 0);
    Wear(gear);
    // Nobody goes into a match with nothing left.
    SetPoints(std::max(1, hp), fp, starPower, -1);
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        pouch::PouchParty& party = pouch::g_PouchData->party[i];
        party.hp = static_cast<s16>(std::max(0, std::min<int>(partnerHp[i], party.maxHp)));
    }
    if (pouch::g_PouchData->party[partner].hp == 0) {
        pouch::g_PouchData->party[partner].hp = 1;
    }
    pouch::g_PouchData->coin = static_cast<s16>(coins);
}

void Career::TakeOff() {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    hp = pouch->hp;
    fp = pouch->fp;
    starPower = pouch->ap;
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        partnerHp[i] = pouch->party[i].hp;
    }
    items.clear();
    for (const std::string& item : pouch->haveItems) {
        if (!item.empty() && item != pouch::ITEM_NULL) {
            items.push_back(item);
        }
    }
}

void Career::Recover(int percent) {
    PutOn();
    Rest(percent);
    TakeOff();
}

}  // namespace pce
