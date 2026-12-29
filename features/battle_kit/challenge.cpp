#include "challenge.h"

#include <algorithm>

#include "wld/btl/battle.h"

namespace pce {
namespace kit {

Text GetGoalText(const Challenge& c) {
    Text text = c.goal == GOAL_SURVIVE ? Say("BATTLE_KIT_GOAL_SURVIVE", {Number(c.rounds)})
                : c.waves.size() > 1   ? Say("BATTLE_KIT_GOAL_WAVES", {Number(static_cast<int>(c.waves.size())), Number(c.rounds)})
                                       : Say("BATTLE_KIT_GOAL_WIN", {Number(c.rounds)});
    static const char* const s_Acts[] = {"", "JUMP", "HAMMER", "SPECIAL", "ITEM", "PARTNER"};
    const auto add = [&text](const Text& more) { text += u" " + more; };
    switch (c.goal) {
        case GOAL_STAR_POWER:
            add(Say("BATTLE_KIT_GOAL_STAR_POWER", {Number(c.number / 100), Number(c.number % 100 / 10)}));
            break;
        case GOAL_PARTNER:
            add(Say("BATTLE_KIT_GOAL_PARTNER"));
            break;
        case GOAL_NO_HITS:
            add(Say("BATTLE_KIT_GOAL_NO_HITS"));
            break;
        case GOAL_ITEMS:
            add(Say("BATTLE_KIT_GOAL_ITEMS"));
            break;
        case GOAL_NO_COMMANDS:
            add(Say("BATTLE_KIT_GOAL_NO_COMMANDS"));
            break;
        case GOAL_FINISHER:
            add(Say(std::string("BATTLE_KIT_GOAL_FINISHER_") + s_Acts[c.number]));
            break;
        case GOAL_FIRST:
            add(Say("BATTLE_KIT_GOAL_FIRST", {GetKindName(c.kind)}));
            break;
        case GOAL_LAST:
            add(Say("BATTLE_KIT_GOAL_LAST", {GetKindName(c.kind)}));
            break;
        default:
            break;
    }
    if (c.superguards > 0) {
        add(Say("BATTLE_KIT_GOAL_SUPERGUARDS", {Number(c.superguards)}));
    }
    static const std::pair<unsigned, const char*> s_Rules[] = {{RULE_NO_ITEMS, "BATTLE_KIT_NO_ITEMS"},
                                                               {RULE_NO_DAMAGE, "BATTLE_KIT_NO_DAMAGE"},
                                                               {RULE_NO_JUMP, "BATTLE_KIT_NO_JUMP"},
                                                               {RULE_NO_HAMMER, "BATTLE_KIT_NO_HAMMER"},
                                                               {RULE_NO_SPECIAL, "BATTLE_KIT_NO_SPECIAL"}};
    std::vector<Text> rules;
    for (const auto& rule : s_Rules) {
        if (c.rules & rule.first) {
            rules.push_back(Say(rule.second));
        }
    }
    if (!rules.empty()) {
        add(Say("BATTLE_KIT_RULES", {Join(rules)}));
    }
    return text;
}

void ChallengeRun::Begin(const Challenge& challenge) {
    *this = ChallengeRun();
    m_Challenge = challenge;
    struct Tier {
        int level, hp, fp, boots, hammer, rank, stars, starPower;
    };
    static const Tier s_Tiers[TIERS] = {{1, 10, 5, 1, 1, 0, 0x00, 0},     {5, 20, 10, 1, 1, 0, 0x03, 200},  {10, 25, 15, 2, 1, 1, 0x07, 300},
                                        {15, 30, 25, 2, 2, 1, 0x1f, 400}, {22, 40, 35, 2, 2, 2, 0x3f, 500}, {30, 60, 50, 3, 3, 2, 0xff, 700}};
    const Tier& tier = s_Tiers[std::max(0, std::min(challenge.tier, TIERS - 1))];
    const Points& points = challenge.points;
    Gear gear = {};
    gear.level = tier.level;
    gear.hp = tier.hp;
    gear.fp = std::max(tier.fp, points.fp);
    gear.bp = 99;
    gear.boots = tier.boots;
    gear.hammer = tier.hammer;
    gear.rank = tier.rank;
    gear.stars = tier.stars;
    gear.starPower = tier.starPower;
    gear.badges = challenge.badges;
    gear.items = challenge.items;
    gear.partner = challenge.partner;
    gear.partners = challenge.partner > 0 ? 1 << challenge.partner : 0;
    Wear(gear);
    SetPoints(points.hp > 0 ? points.hp : -1, points.fp > 0 ? points.fp : -1,
              points.starPower < 0   ? 0
              : points.starPower > 0 ? points.starPower
                                     : -1,
              points.partnerHp > 0 ? points.partnerHp : -1);
}

void ChallengeRun::FightWave() {
    const Wave& wave = m_Challenge.waves[m_Wave];
    Battle battle;
    battle.name = m_IsSecondHalf ? GetShadowQueen().secondHalf : wave.place;
    battle.foes = wave.foes;
    battle.stage = wave.stage;
    battle.flags = (m_Challenge.rules & RULE_NO_JUMP ? wld::btl::BATTLESET_FLAG_NO_JUMP : 0) |
                   (m_Challenge.rules & RULE_NO_HAMMER ? wld::btl::BATTLESET_FLAG_NO_HAMMER : 0) |
                   (m_Challenge.partner > 0 ? wld::btl::BATTLESET_FLAG_NO_CHANGE_PARTY : 0);
    Fight(battle);
}

void ChallengeRun::Setup() {
    m_HasStopped = false;
    if (m_Wave == 0 && !m_IsSecondHalf) {
        Announce(GetGoalText(m_Challenge));
    }
}

Result ChallengeRun::Add(const Result& result) const {
    Result all = result;
    all.rounds += m_Before.rounds;
    all.damageTaken += m_Before.damageTaken;
    all.superguards += m_Before.superguards;
    all.timed += m_Before.timed;
    all.items += m_Before.items;
    all.jumps += m_Before.jumps;
    all.hammers += m_Before.hammers;
    all.specials += m_Before.specials;
    all.partnerMoves += m_Before.partnerMoves;
    all.starPower += m_Before.starPower;
    all.hasPartnerFallen = all.hasPartnerFallen || m_Before.hasPartnerFallen;
    all.fallen.insert(all.fallen.begin(), m_Before.fallen.begin(), m_Before.fallen.end());
    return all;
}

const char* ChallengeRun::FindFault() const {
    const Result all = Add(GetResult());
    const unsigned rules = m_Challenge.rules;
    if (all.rounds > m_Challenge.rounds && m_Challenge.goal != GOAL_SURVIVE) {
        return "BATTLE_KIT_FAULT_ROUNDS";
    }
    if (((rules & RULE_NO_ITEMS) && all.items > 0) || ((rules & RULE_NO_DAMAGE) && all.damageTaken > 0) ||
        ((rules & RULE_NO_JUMP) && all.jumps > 0) || ((rules & RULE_NO_HAMMER) && all.hammers > 0) ||
        ((rules & RULE_NO_SPECIAL) && all.specials > 0)) {
        return "BATTLE_KIT_FAULT_RULE";
    }
    const std::string kind = m_Challenge.kind != nullptr ? GetKindLabel(m_Challenge.kind) : "";
    switch (m_Challenge.goal) {
        case GOAL_PARTNER:
            return all.hasPartnerFallen ? "BATTLE_KIT_FAULT_PARTNER" : nullptr;
        case GOAL_NO_HITS:
            return m_Hits > 0 ? "BATTLE_KIT_FAULT_HIT" : nullptr;
        case GOAL_ITEMS:
            return all.jumps + all.hammers + all.specials + all.partnerMoves > 0 ? "BATTLE_KIT_FAULT_ITEMS" : nullptr;
        case GOAL_NO_COMMANDS:
            return all.timed > 0 ? "BATTLE_KIT_FAULT_COMMAND" : nullptr;
        case GOAL_FIRST:
            return !all.fallen.empty() && all.fallen.front() != kind ? "BATTLE_KIT_FAULT_ORDER" : nullptr;
        default:
            return nullptr;
    }
}

void ChallengeRun::Frame() {
    if (m_HasStopped) {
        return;
    }
    if (m_Challenge.goal == GOAL_SURVIVE && m_Before.rounds + GetResult().rounds > m_Challenge.rounds) {
        m_HasSurvived = m_HasStopped = true;
        StopBattle();
    } else if (FindFault() != nullptr) {
        m_HasStopped = true;
        StopBattle();
    }
}

int ChallengeRun::Strike(int damage) {
    // A superguard hurts the enemy in its own turn; items are counted by themselves.
    if (!IsEnemyActing() && GetResult().lastAct != ACT_ITEM) {
        m_Hits++;
    }
    return damage;
}

bool ChallengeRun::End() {
    const Result& result = GetResult();
    // The Shadow Queen's first battle ends by itself; between the two everybody is healed, as in the story.
    if (!m_HasStopped && result.isInterrupted && !m_IsSecondHalf && m_Challenge.waves[m_Wave].place == GetShadowQueen().battle) {
        m_Before = Add(result);
        m_IsSecondHalf = true;
        Rest(100);
        return false;
    }
    const Result all = Add(result);
    m_Rounds = std::min(all.rounds, m_Challenge.rounds);
    const char* fault = FindFault();
    if (fault == nullptr && !m_HasSurvived && !result.isWon) {
        fault = result.isFled ? "BATTLE_KIT_FAULT_FLED" : "BATTLE_KIT_FAULT_LOST";
    }
    if (fault == nullptr && result.isWon && m_Wave + 1 < m_Challenge.waves.size()) {
        m_Before = all;
        m_Wave++;
        m_IsSecondHalf = false;
        return false;
    }
    if (fault == nullptr) {
        // What can only be told at the end.
        const std::string kind = m_Challenge.kind != nullptr ? GetKindLabel(m_Challenge.kind) : "";
        if (all.superguards < m_Challenge.superguards) {
            fault = "BATTLE_KIT_FAULT_SUPERGUARDS";
        } else if (m_Challenge.goal == GOAL_STAR_POWER && all.starPower < m_Challenge.number) {
            fault = "BATTLE_KIT_FAULT_STAR_POWER";
        } else if (m_Challenge.goal == GOAL_FINISHER && result.lastAct != m_Challenge.number) {
            fault = "BATTLE_KIT_FAULT_FINISHER";
        } else if (m_Challenge.goal == GOAL_LAST && (all.fallen.empty() || all.fallen.back() != kind)) {
            fault = "BATTLE_KIT_FAULT_ORDER";
        }
    }
    m_IsSolved = fault == nullptr;
    m_Reason = fault != nullptr ? Say(fault) : Text();
    return true;
}

}  // namespace kit
}  // namespace pce
