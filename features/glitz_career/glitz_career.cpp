// Paper Cut's Glitz Pit career (extern/paper_cut/include/port/glitz_career.h): a Mario of its own climbs from the 20th place to the belt and defends it. Between two matches there is
// a free turn: training, a deal with a sponsor, or a rest. Savings and prizes go to the player's file. Paper Cut's page
// starts it, continues it and leaves it, and its box over the picture shows the rank and the fans.

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <mutex>

#include "career.h"
#include "enemy_maker/enemy_maker.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "owed_prizes/owed_prizes.h"
#include "paper_cut/runs_start.h"
#include "port/achievements.h"
#include "port/gameplus.h"
#include "port/glitz_career.h"
#include "port/glitz_career_perks.h"
#include "port/playbill.h"
#include "port/results.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "wld/btl/constants.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace {

using namespace kit;
namespace btl = wld::btl;

/** The belt's challengers, by their place in TEAMS; -1 is Macho Grubba, -2 Prince Mush, whom only this game has. */
struct Defence {
    int team;
    int tier;
    int move;        // what their attacks do besides (PortVariantMove)
    unsigned color;  // their tint
};
const Defence DEFENCE_MATCHES[DEFENCES] = {{21, 1, PORT_VARIANT_MOVE_SOFT, 0xC08060FFu},
                                            {5, 2, PORT_VARIANT_MOVE_TINY, 0x6080F0FFu},
                                            {0, 3, PORT_VARIANT_MOVE_BURN, 0xF0C850FFu},
                                            {-1, 3, PORT_VARIANT_MOVE_DRAIN, 0xC04040FFu},
                                            {-2, 3, PORT_VARIANT_MOVE_NONE, 0xFFFFFFFFu}};
const int TIER_HP[] = {100, 130, 170, 220};

enum Goal { GOAL_STYLISH, GOAL_SUPERGUARD, GOAL_UNTOUCHED, GOAL_QUICK, GOAL_NO_ITEMS, GOAL_NO_FP, GOAL_BIG_HIT, GOAL_CROWD, GOAL_COUNT };
const int GOAL_COINS[GOAL_COUNT] = {40, 50, 60, 40, 20, 30, 30, 30};

bool IsMet(int goal, const Result& result) {
    switch (goal) {
    case GOAL_STYLISH:
        return result.stylish >= 3;
    case GOAL_SUPERGUARD:
        return result.superguards >= 1;
    case GOAL_UNTOUCHED:
        return result.damageTaken == 0;
    case GOAL_QUICK:
        return result.rounds <= 3;
    case GOAL_NO_ITEMS:
        return result.items == 0;
    case GOAL_NO_FP:
        return result.fp == 0;
    case GOAL_BIG_HIT:
        return result.bestHit >= 5;
    default:
        return result.crowd >= 40;
    }
}
Text GetGoalText(int goal) { return Say("GLITZ_CAREER_GOAL_" + std::to_string(goal)); }

struct Sponsor {
    int fans;
    const char* badge;
};
const Sponsor SPONSORS[] = {{100, "ITEM_BADGE_HAPPY_HEART"},     {300, "ITEM_BADGE_SUPER_APPEAL"}, {600, "ITEM_BADGE_CHARGE"},
                            {1000, "ITEM_BADGE_FLOWER_SETUYAKU"}, {1600, "ITEM_BADGE_NICE_DE_BOUGYO"}, {2500, "ITEM_BADGE_POWER_PLUS"},
                            {3500, "ITEM_BADGE_HEART_FUERU"},    {4500, "ITEM_BADGE_TAMA_NI_LUCKY"}};
const int SPONSOR_COUNT = sizeof(SPONSORS) / sizeof(SPONSORS[0]);

struct Style {
    int hp, fp, bp;
    std::vector<std::string> badges;
};
const Style STYLES[] = {
    {25, 10, 9, {"ITEM_BADGE_GATSUN_JUMP", "ITEM_BADGE_GATSUN_NAGURI"}},
    {20, 15, 12, {"ITEM_BADGE_GATSUN_JUMP", "ITEM_BADGE_GATSUN_NAGURI", "ITEM_BADGE_TUGITUGI_JUMP"}},
    {15, 20, 15, {"ITEM_BADGE_TUGITUGI_JUMP", "ITEM_BADGE_JISHIN_HAMMER", "ITEM_BADGE_GATSUN_JUMP"}},
};
const char* const STYLE_NAMES[] = {"GLITZ_CAREER_SLUGGER", "GLITZ_CAREER_BALANCED", "GLITZ_CAREER_STRATEGIST"};

const std::vector<std::string> SHOP_MINOR = {"ITEM_USE_KINOKO",         "ITEM_USE_HONEY_SYRUP",       "ITEM_USE_FIRE_FLOWER",
                                             "ITEM_USE_SUPER_KINOKO",   "ITEM_USE_YURAYURA_JISHIN",   "ITEM_USE_KAMINARI_GOROGORO",
                                             "ITEM_USE_DEKADEKA_DRINK", "ITEM_USE_TEKI_YOKEERU",      "ITEM_USE_IREKAEERU"};
const std::vector<std::string> SHOP_MAJOR = {"ITEM_USE_KOORINO_IBUKI", "ITEM_USE_MAPLE_SYRUP", "ITEM_BADGE_PINCH_DE_LUCKY",
                                             "ITEM_BADGE_RENZOKU_JUMP"};
const std::vector<std::string> SHOP_CHAMPION = {"ITEM_BADGE_PINCH_DE_GANBARU", "ITEM_BADGE_PINCH_DE_MAMORU", "ITEM_BADGE_BOUGYO_PLUS"};
const size_t MOST_ITEMS = 10;

/** Teams from the middle of the ranking that may take a dislike to the newcomer. */
const int RIVALS[] = {10, 8, 7, 12};

enum OfferKind { OFFER_NEXT, OFFER_STEP_UP, OFFER_GRUDGE, OFFER_SPARRING };
struct Offer {
    OfferKind kind = OFFER_NEXT;
    int target = 0;   // the step of the opponents
    int newStep = 0;  // where a win leads
    const Condition* condition = nullptr;
    int goal = 0;     // what the crowd wants to see
    int purse = 0;
};

const char MODE[] = "glitz_career";
const char* const BEST[] = {"glitz_career_best.rank", "glitz_career_best.defences", "glitz_career_best.fans", "glitz_career_best.careers",
                            "glitz_career_best.belt", "glitz_career_best.hall"};
enum { BEST_RANK, BEST_DEFENCES, BEST_FANS, BEST_CAREERS, BEST_BELT, BEST_HALL };

int CountSponsors(const Career& c) {
    int count = 0;
    for (int i = 0; i < SPONSOR_COUNT; i++) {
        count += c.sponsors >> i & 1;
    }
    return count;
}

/** What is told once the player's file is back. */
struct Farewell {
    int finished = GLITZ_CAREER_RUNNING;
    Career career;
    int coins = 0;
    std::vector<std::string> items;
};
Farewell s_Farewell;

std::vector<std::string> GetPrizeItems(int prizes) {
    std::vector<std::string> items;
    const std::pair<int, const char*> all[] = {
        {PRIZE_MAJOR, "ITEM_USE_KINKYUU_KINOKO"}, {PRIZE_BELT, "ITEM_BADGE_SUPER_APPEAL"}, {PRIZE_HALL, "ITEM_BADGE_HAPPY_FLOWER"}};
    for (const auto& prize : all) {
        if ((prizes & prize.first) != 0) {
            items.push_back(prize.second);
        }
    }
    return items;
}

class GlitzCareer : public Mode {
public:
    GlitzCareer() { s_Current = this; }
    ~GlitzCareer() override { s_Current = s_Current == this ? nullptr : s_Current; }

    /** The one that is played, or null. */
    static inline GlitzCareer* s_Current = nullptr;
    /** What Paper Cut's page asked for: a new career, or the one that is kept. */
    static inline bool s_IsFresh = false;

    const Career& GetCareer() const { return m_Career; }
    /** The next opponent, "" after the last one. */
    Text GetNext() const { return m_Career.step < STEPS ? GetName(m_Career.step) : Text(); }
    static Text GetNext(const Career& career) { return career.step < STEPS ? GetName(career.step) : Text(); }

    /** The player leaves from the page: everything is kept, and what was saved goes home. */
    void Leave() {
        if (m_Page != PAGE_OVER) {
            CountTime();
            SendSavings();
            m_Career.Write();
        }
    }

    void Begin() override {
        m_Career.Read();
        s_Farewell = Farewell();
        if (s_IsFresh || m_Career.isOn == 0) {
            BeginCareer();
        } else {
            m_Page = m_Career.style < 0 ? PAGE_STYLE : PAGE_LOCKER;
        }
        s_IsFresh = false;
    }

    void Next() override {
        switch (m_Page) {
        case PAGE_STYLE:
            AskStyle();
            break;
        case PAGE_LOCKER:
            AskLocker();
            break;
        case PAGE_BADGES:
            AskBadges();
            break;
        case PAGE_SHOP:
            AskShop();
            break;
        case PAGE_OVER:
            break;
        }
    }

    void Setup() override {
        // A challenger of the champion comes prepared.
        const int tier = m_Offer.kind == OFFER_SPARRING || m_Offer.target < RANKS ? 0 : DEFENCE_MATCHES[m_Offer.target - RANKS].tier;
        for (btl::unit::BTLUNIT* enemy : GetEnemies()) {
            if (tier >= 1) {
                GiveStatus(enemy, btl::STATUS_CHARGE, 1, 2);
            }
            if (tier >= 2) {
                GiveStatus(enemy, btl::STATUS_HARD, 3, 1);
            }
            if (tier >= 3) {
                GiveStatus(enemy, btl::STATUS_QUICK, 2, 0);
            }
        }
    }

    void End() override {
        const Result& result = GetResult();
        enemy_maker::Arm(nullptr, 0);
        m_Career.TakeOff();
        CountTime();
        runs::TellBattle(result, 0);
        if (result.isFled) {
            Show(Say("GLITZ_CAREER_FLED"));
        } else if (m_Offer.kind == OFFER_SPARRING) {
            Show(Say(result.isWon ? "GLITZ_CAREER_SPAR_WON" : "GLITZ_CAREER_SPAR_LOST"));
            m_Career.hp = std::max(1, m_Career.hp);
        } else if (result.isWon && result.isRuleKept) {
            Win(result);
        } else {
            Lose(result);
        }
        m_Career.Write();
    }

private:
    void CountTime() {
        const int now = GetTime();
        m_Career.seconds += std::max(0, now - m_Since) / 1000;
        m_Since = now;
    }

    enum Page { PAGE_STYLE, PAGE_LOCKER, PAGE_BADGES, PAGE_SHOP, PAGE_OVER };

    // -----------------------------------------------------------------------------------------------------------------
    // Opponents and offers
    // -----------------------------------------------------------------------------------------------------------------

    /** The team at a step, by its place in TEAMS; -1 Macho Grubba, -2 Prince Mush. */
    static int GetTeam(int step) { return step < RANKS ? (step == TITLE_STEP ? 0 : RANKS - 1 - step) : DEFENCE_MATCHES[step - RANKS].team; }
    static Text GetName(int step) {
        const int team = GetTeam(step);
        return team < 0 ? Say(team == -1 ? "BATTLE_KIT_BOSS_GRUBBA" : "BATTLE_KIT_BOSS_PRINCE_MUSH") : GetTeamName(static_cast<size_t>(team));
    }
    int GetRivalStep() const { return RANKS - 1 - m_Career.rival; }

    /** The same offers until the next match is over: what looks like chance comes from the career's seed. */
    unsigned GetChance(int target, int salt) const {
        return Mix(static_cast<unsigned>(m_Career.seed) ^ static_cast<unsigned>(target * 977 + m_Career.tries * 131 + salt * 7919));
    }

    const Condition* DrawCondition(int target, int salt, bool isCertain) const {
        static const int s_Chance[] = {40, 60, 80};
        if (target == 0) {
            return &MINOR_CONDITIONS[8];  // the story's first match: use a special move
        }
        const unsigned chance = GetChance(target, salt);
        if (!isCertain && static_cast<int>(chance % 100) >= s_Chance[m_Career.difficulty]) {
            return nullptr;
        }
        const std::vector<Condition>& conditions = target < MAJOR_STEP ? MINOR_CONDITIONS : MAJOR_CONDITIONS;
        return &conditions[chance / 100 % conditions.size()];
    }

    Offer MakeOffer(OfferKind kind, int target, int newStep) const {
        Offer offer;
        offer.kind = kind;
        offer.target = target;
        offer.newStep = newStep;
        offer.condition = DrawCondition(target, kind + 1, kind == OFFER_STEP_UP);
        offer.goal = static_cast<int>(GetChance(target, 100 + kind) % GOAL_COUNT);
        const int purse = target >= RANKS ? 60 + 20 * (target - RANKS) : target == TITLE_STEP ? 100 : 10 + 3 * target;
        offer.purse = kind == OFFER_STEP_UP ? purse * 2 : kind == OFFER_GRUDGE ? purse * 3 / 2 : purse;
        return offer;
    }

    void AskOffers() {
        const int step = m_Career.step;
        std::vector<Offer> offers;
        const int rival = GetRivalStep();
        const bool isGrudge = m_Career.wins > 0 && m_Career.rivalState == RIVAL_AHEAD && rival >= step && rival <= step + 4 && step < TITLE_STEP;
        if (isGrudge) {
            offers.push_back(MakeOffer(OFFER_GRUDGE, rival, rival + 1));
        }
        if (!isGrudge || rival != step) {
            offers.push_back(MakeOffer(OFFER_NEXT, step, step + 1));
        }
        if (step > 0 && step + 3 <= TITLE_STEP) {
            offers.push_back(MakeOffer(OFFER_STEP_UP, step + 2, step + 3));
        }
        static const char* const s_Labels[] = {"GLITZ_CAREER_OFFER_NEXT", "GLITZ_CAREER_OFFER_STEP_UP", "GLITZ_CAREER_OFFER_GRUDGE"};
        std::vector<Row> rows;
        for (const Offer& offer : offers) {
            rows.push_back({Say(s_Labels[offer.kind], {GetName(offer.target)}), [this, offer] { ShowOffer(offer); }});
        }
        rows.push_back({Say("GLITZ_CAREER_SPARRING"), [this] {
                            Offer offer;
                            offer.kind = OFFER_SPARRING;
                            offer.target = Draw(std::max(1, std::min(m_Career.step, RANKS)));
                            BeginMatch(offer);
                        }});
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("GLITZ_CAREER_OFFERS"), rows);
    }

    void ShowOffer(const Offer& offer) {
        const Text condition = offer.condition != nullptr ? GetConditionText(*offer.condition) : Say("GLITZ_CAREER_NO_CONDITION");
        Text text = Say("GLITZ_CAREER_OFFER", {GetName(offer.target), Number(offer.purse), condition, GetGoalText(offer.goal)});
        Ask(text, {{Say("GLITZ_CAREER_FIGHT"), [this, offer] { BeginMatch(offer); }}, {Say("BATTLE_KIT_KEEP"), {}}});
    }

    void BeginMatch(const Offer& offer) {
        static const int s_Hp[] = {80, 100, 125};
        static const int s_Attack[] = {80, 100, 130};
        m_Offer = offer;
        const int team = GetTeam(offer.target);
        const int tier = offer.kind == OFFER_SPARRING || offer.target < RANKS ? 0 : DEFENCE_MATCHES[offer.target - RANKS].tier;
        Battle battle;
        battle.name = team == -1 ? "tou_boss" : team == -2 ? "tou_exhibition" : TEAMS[static_cast<size_t>(team)].battle;
        battle.hp = s_Hp[m_Career.difficulty];
        battle.attack = s_Attack[m_Career.difficulty];
        if (offer.kind == OFFER_SPARRING) {  // (easier than a match, whatever the career's difficulty)
            battle.hp = m_Career.difficulty == 2 ? 110 : 90;
            battle.attack = 90;
        }
        enemy_maker::Arm(nullptr, 0);
        if (tier > 0) {
            const Defence& defence = DEFENCE_MATCHES[offer.target - RANKS];
            PortEnemyVariant foe;
            portEnemyVariantInit(&foe, enemy_maker::EVERY_KIND);
            foe.hpPercent = TIER_HP[tier];
            foe.attack = tier;
            foe.defense = tier >= 3 ? 1 : 0;
            foe.color = defence.color;
            foe.move = defence.move;
            foe.coins = 3 * tier;
            enemy_maker::Arm(&foe, 1);
        }
        if (offer.condition != nullptr) {
            SetCondition(&battle, *offer.condition);
        }
        m_Career.PutOn();
        Fight(battle);
    }

    // -----------------------------------------------------------------------------------------------------------------
    // After a match
    // -----------------------------------------------------------------------------------------------------------------

    /** What the Glitz Pit Gazette writes about the match. */
    Text GetHeadline(bool isWon, int old) const {
        const Text name = GetName(m_Offer.target);
        const int number = m_Career.wins + m_Career.losses + m_Career.seed % 6;
        if (!isWon) {
            return Say("GLITZ_CAREER_PAPER_LOST_" + std::to_string(number % 2), {name});
        }
        if (m_Career.step == STEPS) {
            return Say("GLITZ_CAREER_PAPER_HALL", {name});
        }
        if (old < RANKS && m_Career.step == RANKS) {
            return Say("GLITZ_CAREER_PAPER_BELT");
        }
        return m_Offer.target >= RANKS             ? Say("GLITZ_CAREER_PAPER_DEFENCE", {name})
               : m_Offer.kind == OFFER_STEP_UP     ? Say("GLITZ_CAREER_PAPER_STEP_UP", {name})
               : m_Offer.kind == OFFER_GRUDGE      ? Say("GLITZ_CAREER_PAPER_GRUDGE", {name})
                                                   : Say("GLITZ_CAREER_PAPER_WON_" + std::to_string(number % 3), {name});
    }

    void Win(const Result& result) {
        Career& c = m_Career;
        const int old = c.step;
        c.step = std::min(STEPS, std::max(m_Offer.newStep, old + 1));
        c.wins++;
        c.tries = 0;
        c.streak++;
        c.bestStreak = std::max(c.bestStreak, c.streak);
        // A fifth of the purse is put aside for home.
        const int saved = std::max(1, m_Offer.purse / 5);
        c.savings += saved;
        int coins = m_Offer.purse - saved;

        const bool isGoalMet = IsMet(m_Offer.goal, result);
        const int percent = 100 + (m_Offer.condition != nullptr ? 100 : 0) + (m_Offer.kind == OFFER_STEP_UP ? 50 : 0) +
                            (m_Offer.kind == OFFER_GRUDGE ? 100 : 0) + (isGoalMet ? 50 : 0) + 10 * std::min(5, c.streak - 1);
        const int fans = (20 + 2 * m_Offer.target + 15 * result.stylish + 10 * result.superguards + result.crowd / 5 +
                          (result.damageTaken == 0 ? 25 : 0)) *
                         percent / 100;
        c.fans += fans;
        c.bestFans = std::max(c.bestFans, c.fans);
        Show(GetHeadline(true, old));
        Show(Say("GLITZ_CAREER_WON", {Number(m_Offer.purse), Number(saved)}));
        Show(Say(isGoalMet ? "GLITZ_CAREER_FANS_GOAL" : "GLITZ_CAREER_FANS", {Number(fans)}));
        if (!isGoalMet) {
            Show(Say("GLITZ_CAREER_CROWD_MISSED"));
        }
        if (c.streak >= 2) {
            Show(Say("GLITZ_CAREER_STREAK", {Number(c.streak)}));
        }

        const int sponsors = CountSponsors(c);
        if (sponsors > 0) {
            coins += 5 * sponsors;
            Show(Say("GLITZ_CAREER_SPONSORS_PAY", {Number(5 * sponsors)}));
        }
        if (c.deal > 0) {
            const bool isMet = IsMet(c.deal - 1, result);
            coins += isMet ? GOAL_COINS[c.deal - 1] : 0;
            Show(isMet ? Say("GLITZ_CAREER_DEAL_MET", {Number(GOAL_COINS[c.deal - 1])}) : Say("GLITZ_CAREER_DEAL_MISSED"));
        }
        c.coins = std::min<int>(pouch::COIN_MAX, c.coins + coins);
        for (int i = 0; i < SPONSOR_COUNT; i++) {
            if (c.fans >= SPONSORS[i].fans && !(c.sponsors >> i & 1)) {
                c.sponsors |= 1 << i;
                c.badges.push_back(SPONSORS[i].badge);
                Show(Say("GLITZ_CAREER_SPONSOR", {GetItemName(SPONSORS[i].badge)}));
            }
        }
        if (c.rivalState == RIVAL_AHEAD && m_Offer.target == GetRivalStep()) {
            c.rivalState = RIVAL_BEATEN;
            portModeReward(PB_CAREER, PB_REWARD_BONUS, 5, "rival");
            Show(Say("GLITZ_CAREER_RIVAL_BEATEN", {GetName(GetRivalStep())}));
        } else if (c.rivalState == RIVAL_AHEAD && c.step > GetRivalStep()) {
            c.rivalState = RIVAL_PASSED;
            Show(Say("GLITZ_CAREER_RIVAL_PASSED", {GetName(GetRivalStep())}));
        } else if (c.wins == 1) {
            Show(Say("GLITZ_CAREER_RIVAL_LETTER", {GetName(GetRivalStep())}));
        } else if (const bool isNear = c.step <= GetRivalStep() && GetRivalStep() - c.step <= 4;
                   isNear && (c.wins == 2 || GetRivalStep() - old > 4) && c.rivalState == RIVAL_AHEAD) {
            Show(Say("GLITZ_CAREER_RIVAL_NEAR", {GetName(GetRivalStep())}));
        }
        // Rawk Hawk writes, too: as the major league begins, and before the match for the belt.
        if (old < MAJOR_STEP && c.step >= MAJOR_STEP) {
            Show(Say("GLITZ_CAREER_HAWK_MAJOR", {GetName(RANKS - 1)}));
        }
        if (c.step == RANKS - 1) {
            Show(Say("GLITZ_CAREER_HAWK_TITLE", {GetName(RANKS - 1)}));
        }
        if (c.hasYoshi == 0) {
            c.hasYoshi = 1;
            c.partnerHp[pouch::PARTY_YOSHI] = 999;  // cut to the most he can have
            c.Recover(0);
            Show(Say("GLITZ_CAREER_YOSHI"));
        }
        if (old < MAJOR_STEP && c.step >= MAJOR_STEP) {
            c.prizes |= PRIZE_MAJOR;
            portAchievementCounterMax("gc_major", 1);
            portModeGoal(PB_CAREER, "major");
            Show(Say("GLITZ_CAREER_MAJOR"));
        }
        if (c.step == RANKS && c.isChampion == 0) {
            c.isChampion = 1;
            c.prizes |= PRIZE_BELT;
            RaiseRecord(BEST[BEST_BELT], 1);
            portAchievementCounterMax("gc_belt", 1);
            if (c.seconds < 3600) {
                portAchievementCounterMax("gc_fast", 1);
            }
            portUnlockGrant("look.glitz_theme");
            portModeGoal(PB_CAREER, "belt");
            c.Recover(100);
            Show(Say("GLITZ_CAREER_CHAMPION"));
        }
        EndMatch();
        // The ranks: a first win, the major league, the belt, two defences, the Hall of Fame.
        portModeRank(PB_CAREER, c.step >= STEPS ? 5 : c.step >= RANKS + 2 ? 4 : c.isChampion != 0 ? 3 : c.step >= MAJOR_STEP ? 2 : 1);
        portAchievementCounterMax("gc_sponsors", CountSponsors(c));
        if (CountSponsors(c) == SPONSOR_COUNT) {
            portModeReward(PB_CAREER, PB_REWARD_BONUS, 10, "sponsors");
        }
        if (c.step == STEPS) {
            c.prizes |= PRIZE_HALL;
            RaiseRecord(BEST[BEST_HALL], 1);
            portAchievementCounterMax("gc_hall", 1);
            portModeGoal(PB_CAREER, "hall");
            Show(Say("GLITZ_CAREER_HALL", {GetName(m_Offer.target)}));
            Retire(GLITZ_CAREER_HALL);
        } else if (c.step > RANKS) {
            Show(Say("GLITZ_CAREER_DEFENCE", {Number(c.step - RANKS), Number(STEPS - RANKS)}));
        } else if (c.step < RANKS) {  // (the champion has been told already)
            Show(Say("GLITZ_CAREER_RANK", {Number(GetRank(c.step))}));
        }
    }

    void Lose(const Result& result) {
        Career& c = m_Career;
        const int lost = c.fans / 10;
        c.fans -= lost;
        c.losses++;
        c.tries++;
        c.streak = 0;
        Show(GetHeadline(false, c.step));
        Show(Say(result.isWon ? "GLITZ_CAREER_BROKEN" : "GLITZ_CAREER_LOST", {}));
        Show(lost > 0 ? Say("GLITZ_CAREER_LOST_FANS", {Number(lost)}) : Say("GLITZ_CAREER_NO_FANS"));
        if (c.difficulty == DIFFICULTY_HARD && c.step > 0 && c.step < RANKS) {
            c.step--;
            Show(Say("GLITZ_CAREER_DROPPED"));
        } else {
            Show(Say("GLITZ_CAREER_RANK_SAFE"));
        }
        if (c.deal > 0) {
            Show(Say("GLITZ_CAREER_DEAL_MISSED"));
        }
        if (m_Offer.kind == OFFER_GRUDGE) {
            Show(Say("GLITZ_CAREER_RIVAL_WON", {GetName(m_Offer.target)}));
        }
        if (!result.isWon) {
            // Not sure: how much the GameCube version gives back after a knock-out.
            c.Recover(50);
        }
        EndMatch();
    }

    void EndMatch() {
        Career& c = m_Career;
        c.deal = 0;
        c.hasFreeTurn = 1;
        Log("result: step " + std::to_string(c.step) + ", fans " + std::to_string(c.fans));
        const int rank = GetRank(c.step);
        if (c.step > 0) {
            LowerRecord(BEST[BEST_RANK], rank);
        }
        RaiseRecord(BEST[BEST_DEFENCES], std::max(0, c.step - RANKS));
        RaiseRecord(BEST[BEST_FANS], c.bestFans);
    }

    // -----------------------------------------------------------------------------------------------------------------
    // The pages
    // -----------------------------------------------------------------------------------------------------------------

    void BeginCareer() {
        // What the old one has saved still goes home.
        SendSavings();
        m_Career = Career();
        m_Career.isOn = 1;
        m_Career.difficulty = std::clamp(portGameplus("glitz_career_difficulty"), 0, 2);
        m_Career.seed = 1 + Draw(1000000000);
        m_Career.rival = RIVALS[Draw(sizeof(RIVALS) / sizeof(RIVALS[0]))];
        m_Career.items = {"ITEM_USE_KINOKO",      "ITEM_USE_KINOKO",      "ITEM_USE_KINOKO",
                          "ITEM_USE_HONEY_SYRUP", "ITEM_USE_HONEY_SYRUP", "ITEM_USE_FIRE_FLOWER"};
        m_Page = PAGE_STYLE;
    }

    void AskStyle() {
        std::vector<Row> rows;
        for (int i = 0; i < 3; i++) {
            rows.push_back({Say(STYLE_NAMES[i]), [this, i] {
                                const Style& style = STYLES[i];
                                m_Career.style = i;
                                m_Career.maxHp = style.hp;
                                m_Career.maxFp = style.fp;
                                m_Career.bp = style.bp;
                                m_Career.badges = m_Career.wornBadges = style.badges;
                                m_Career.Recover(100);
                                m_Career.Write();
                                Show(Say(std::string(STYLE_NAMES[i]) + "_ABOUT"));
                                Show(Say("GLITZ_CAREER_WELCOME"));
                                m_Page = PAGE_LOCKER;
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] { m_Page = PAGE_OVER; }});
        Ask(Say("GLITZ_CAREER_STYLE"), rows, 1);
    }

    void AskLocker() {
        const Career& c = m_Career;
        std::vector<Row> rows = {{Say("GLITZ_CAREER_MATCH"), [this] { AskOffers(); }}};
        if (c.hasFreeTurn != 0) {
            rows.push_back({Say("GLITZ_CAREER_FREE_TURN"), [this] { AskFreeTurn(); }});
        }
        static const int s_RestCoins[] = {5, 10, 20};
        const int price = s_RestCoins[c.difficulty];
        rows.push_back({Say("GLITZ_CAREER_REST", {Number(price)}), [this, price] {
                            if (m_Career.coins < price) {
                                Show(Say("GLITZ_CAREER_NO_COINS"));
                                return;
                            }
                            m_Career.coins -= price;
                            TakeRest();
                        }});
        rows.push_back({Say("GLITZ_CAREER_SHOP"), [this] { m_Page = PAGE_SHOP; }});
        rows.push_back({Say("GLITZ_CAREER_BADGES"), [this] {
                            m_Cursor = 0;
                            m_Page = PAGE_BADGES;
                        }});
        rows.push_back({Say("GLITZ_CAREER_PARTNER"), [this] { AskPartner(); }});
        rows.push_back({Say("GLITZ_CAREER_RECORD"), [this] { ShowRecord(); }});
        rows.push_back({Say("GLITZ_CAREER_RETIRE"), [this] {
                            Ask(Say("GLITZ_CAREER_RETIRE_ASK"),
                                {{Say("GLITZ_CAREER_RETIRE"), [this] { Retire(GLITZ_CAREER_RETIRED); }}, {Say("BATTLE_KIT_KEEP"), {}}}, 1);
                        }});
        rows.push_back({Say("GLITZ_CAREER_PAUSE"), [this] {
                            SendSavings();
                            m_Career.Write();
                            m_Page = PAGE_OVER;
                        }});
        Ask(Say("GLITZ_CAREER_LOCKER", {Number(GetRank(c.step)), Number(c.fans), Number(c.coins), Number(c.hp), Number(c.maxHp), Number(c.fp),
                                        Number(c.maxFp)}),
            rows);
    }

    void TakeRest() {
        m_Career.Recover(100);
        m_Career.Write();
        Show(Say("GLITZ_CAREER_RESTED"));
    }

    void AskFreeTurn() {
        Ask(Say("GLITZ_CAREER_FREE_TURN_ASK"), {{Say("GLITZ_CAREER_TRAIN"), [this] { AskTraining(); }},
                                                {Say("GLITZ_CAREER_DEAL"), [this] { AskDeal(); }},
                                                {Say("GLITZ_CAREER_FREE_REST"),
                                                 [this] {
                                                     m_Career.hasFreeTurn = 0;
                                                     TakeRest();
                                                 }},
                                                {Say("BATTLE_KIT_KEEP"), {}}});
    }

    void AskTraining() {
        struct Training {
            const char* label;
            int Career::*value;
            int more, most;
        };
        static const Training s_Trainings[] = {{"GLITZ_CAREER_TRAIN_HP", &Career::maxHp, 5, 60},
                                               {"GLITZ_CAREER_TRAIN_FP", &Career::maxFp, 5, 50},
                                               {"GLITZ_CAREER_TRAIN_BP", &Career::bp, 3, 40}};
        std::vector<Row> rows;
        for (const Training& training : s_Trainings) {
            if (m_Career.*training.value < training.most) {
                rows.push_back({Say(training.label), [this, &training] {
                                    int& value = m_Career.*training.value;
                                    const int more = std::min(training.more, training.most - value);
                                    value += more;
                                    if (training.value == &Career::maxHp) {
                                        m_Career.hp += more;
                                    } else if (training.value == &Career::maxFp) {
                                        m_Career.fp += more;
                                    }
                                    m_Career.level++;
                                    m_Career.hasFreeTurn = 0;
                                    m_Career.Write();
                                    Show(Say(std::string(training.label) + "_DONE"));
                                }});
            }
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("GLITZ_CAREER_TRAIN_ASK"), rows);
    }

    void AskDeal() {
        const int first = static_cast<int>(GetChance(m_Career.wins + m_Career.losses, 200) % GOAL_COUNT);
        const int second = static_cast<int>((first + 1 + GetChance(m_Career.wins + m_Career.losses, 201) % (GOAL_COUNT - 1)) % GOAL_COUNT);
        std::vector<Row> rows;
        for (int goal : {first, second}) {
            rows.push_back({Say("GLITZ_CAREER_DEAL_ROW", {GetGoalText(goal), Number(GOAL_COINS[goal])}), [this, goal] {
                                m_Career.deal = goal + 1;
                                m_Career.hasFreeTurn = 0;
                                m_Career.Write();
                                Show(Say("GLITZ_CAREER_DEAL_SIGNED", {GetGoalText(goal)}));
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("GLITZ_CAREER_DEAL_ASK"), rows);
    }

    void AskBadges() {
        std::vector<Row> rows;
        const int left = m_Career.bp - m_Career.GetWornPoints();
        for (size_t i = 0; i < m_Career.badges.size(); i++) {
            const std::string badge = m_Career.badges[i];
            const auto worn = std::find(m_Career.wornBadges.begin(), m_Career.wornBadges.end(), badge);
            const bool isWorn = worn != m_Career.wornBadges.end();
            rows.push_back({Say(isWorn ? "GLITZ_CAREER_BADGE_ON" : "GLITZ_CAREER_BADGE_OFF", {GetItemName(badge), Number(GetBadgePoints(badge))}),
                            [this, badge, isWorn, left, i] {
                                m_Cursor = i;
                                std::vector<std::string>& all = m_Career.wornBadges;
                                if (isWorn) {
                                    all.erase(std::find(all.begin(), all.end(), badge));
                                } else if (GetBadgePoints(badge) <= left) {
                                    all.push_back(badge);
                                } else {
                                    Show(Say("GLITZ_CAREER_NO_BP"));
                                }
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] {
                            m_Career.Write();
                            m_Page = PAGE_LOCKER;
                        }});
        Ask(Say("GLITZ_CAREER_BADGES_ASK", {Number(left), Number(m_Career.bp)}), rows, m_Cursor);
    }

    void AskShop() {
        std::vector<std::string> wares = SHOP_MINOR;
        if (m_Career.step >= MAJOR_STEP) {
            wares.insert(wares.end(), SHOP_MAJOR.begin(), SHOP_MAJOR.end());
        }
        if (m_Career.step >= RANKS) {
            wares.insert(wares.end(), SHOP_CHAMPION.begin(), SHOP_CHAMPION.end());
        }
        std::vector<Row> rows;
        for (const std::string& ware : wares) {
            const wld::fld::item::ItemData* data = wld::fld::item::GetData(ware.c_str());
            const bool isBadge = ware.compare(0, 11, "ITEM_BADGE_") == 0;
            if (data == nullptr || (isBadge && std::find(m_Career.badges.begin(), m_Career.badges.end(), ware) != m_Career.badges.end())) {
                continue;
            }
            const int price = data->price;
            rows.push_back({Say("GLITZ_CAREER_WARE", {GetItemName(ware), Number(price)}), [this, ware, isBadge, price] {
                                if (m_Career.coins < price) {
                                    Show(Say("GLITZ_CAREER_NO_COINS"));
                                } else if (!isBadge && m_Career.items.size() >= MOST_ITEMS) {
                                    Show(Say("GLITZ_CAREER_FULL"));
                                } else {
                                    m_Career.coins -= price;
                                    (isBadge ? m_Career.badges : m_Career.items).push_back(ware);
                                    m_Career.Write();
                                    Show(Say("GLITZ_CAREER_BOUGHT", {GetItemName(ware)}));
                                }
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] { m_Page = PAGE_LOCKER; }});
        Ask(Say("GLITZ_CAREER_SHOP_ASK", {Number(m_Career.coins), Number(static_cast<int>(m_Career.items.size())),
                                          Number(static_cast<int>(MOST_ITEMS))}),
            rows);
    }

    void AskPartner() {
        static const std::pair<int, const char*> s_Partners[] = {{pouch::PARTY_CHRISTINE, "GLITZ_CAREER_GOOMBELLA"},
                                                                 {pouch::PARTY_NOKOTARO, "GLITZ_CAREER_KOOPS"},
                                                                 {pouch::PARTY_CLOUD, "GLITZ_CAREER_FLURRIE"},
                                                                 {pouch::PARTY_YOSHI, "GLITZ_CAREER_YOSHI_NAME"}};
        std::vector<Row> rows;
        for (const auto& partner : s_Partners) {
            if (partner.first != pouch::PARTY_YOSHI || m_Career.hasYoshi != 0) {
                rows.push_back({Say(partner.second, {Number(m_Career.partnerHp[partner.first])}), [this, id = partner.first] {
                                    m_Career.partner = id;
                                    m_Career.Write();
                                }});
            }
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("GLITZ_CAREER_PARTNER_ASK"), rows);
    }

    void ShowRecord() {
        if (m_Career.isOn != 0) {
            Show(Say("GLITZ_CAREER_RECORD_NOW", {Number(m_Career.wins), Number(m_Career.losses), Number(m_Career.bestStreak)}));
        }
        const int rank = GetRecord(BEST[BEST_RANK]);
        Show(rank > 0 ? Say("GLITZ_CAREER_RECORD_BEST", {Number(rank), Number(GetRecord(BEST[BEST_DEFENCES])),
                                                         Number(GetRecord(BEST[BEST_FANS]))})
                      : Say("GLITZ_CAREER_RECORD_NONE"));
    }

    void Retire(int how) {
        Show(Say("GLITZ_CAREER_END", {Number(m_Career.wins), Number(m_Career.fans), Number(GetRank(m_Career.step))}));
        SendSavings();
        s_Farewell.finished = how;
        s_Farewell.career = m_Career;
        m_Career.isOn = 0;
        m_Career.Write();
        RaiseRecord(BEST[BEST_CAREERS], GetRecord(BEST[BEST_CAREERS]) + 1);
        m_Page = PAGE_OVER;
    }

    /** What the career has earned for the player's file; it arrives when the mode is left. */
    void SendSavings() {
        const int due = m_Career.prizes & ~m_Career.prizesSent;
        const std::vector<std::string> items = GetPrizeItems(due);
        if (m_Career.savings == 0 && items.empty()) {
            return;
        }
        SendHome(m_Career.savings, items);
        owed_prizes::Pay("CAREER", m_Career.savings, static_cast<unsigned>(due));
        s_Farewell.coins += m_Career.savings;
        m_Career.sentHome += m_Career.savings;
        s_Farewell.items.insert(s_Farewell.items.end(), items.begin(), items.end());
        m_Career.savings = 0;
        m_Career.prizesSent |= due;
    }

    Career m_Career;
    Offer m_Offer;
    Page m_Page = PAGE_LOCKER;
    size_t m_Cursor = 0;
    int m_Since = GetTime();
};

/**
 * The file was never saved with what a career had sent home: the career has it again and sends it the next time it is left.
 * One that is over isn't left again, so the same file gets it at once.
 */
bool TakeBack(int savings, unsigned prizes, bool isSameFile) {
    Career career;
    career.Read();
    if (career.isOn == 0) {
        if (!isSameFile) {
            return false;
        }
        SendHome(savings, GetPrizeItems(static_cast<int>(prizes)));
        owed_prizes::Pay("CAREER", savings, prizes);
        return true;
    }
    career.savings += savings;
    career.sentHome = std::max(0, career.sentHome - savings);
    career.prizesSent &= ~static_cast<int>(prizes);
    career.Write();
    return true;
}
const owed_prizes::Kind s_Owed("CAREER", TakeBack);

const ModeEntry s_Entry(MODE, [] { return static_cast<Mode*>(new GlitzCareer); });

// ---------------------------------------------------------------------------------------------------------------------
// What Paper Cut's page asks and shows
// ---------------------------------------------------------------------------------------------------------------------

std::atomic<int> s_Asked{0};  // the page isn't on the game's thread: 1 the kept career, 2 a new one, 3 leave
bool s_IsOn = false, s_HasBegun = false;
std::string s_Home;
unsigned s_HomeCount = 0;

void ShowEnd() {
    const Career& c = s_Farewell.career;
    portResultsBegin(MODE, "Glitz Pit career", s_Farewell.finished == GLITZ_CAREER_HALL ? PORT_RESULTS_WON : PORT_RESULTS_LEFT, 0);
    if (s_Farewell.finished == GLITZ_CAREER_RETIRED) {
        portResultsStamp("Retired");
    }
    if (c.step >= STEPS) {
        portResultsSubtitle("Hall of Fame: every title defence won");
    } else if (c.step >= RANKS) {
        portResultsSubtitleInts("Champion, %d of %d title defences won", c.step - RANKS, DEFENCES);
    } else {
        portResultsSubtitleInts("Ranked number %d", GetRank(c.step), 0);
    }
    portResultsTime(c.seconds * 1000ull, 0);
    portResultsStatInt("Best place", GetRank(c.step), PORT_RESULTS_LOWER);
    portResultsStatInt("Wins", c.wins, PORT_RESULTS_PLAIN);
    portResultsStatInt("Losses", c.losses, PORT_RESULTS_PLAIN);
    portResultsStatInt("Best streak", c.bestStreak, PORT_RESULTS_HIGHER);
    portResultsStatInt("Fans", c.bestFans, PORT_RESULTS_HIGHER);
    portResultsStatInt("Sponsors", CountSponsors(c), PORT_RESULTS_PLAIN);
    if (s_Farewell.coins > 0) {
        portResultsRewardMade(-1, portUiGameFormat("+%d coins sent home", s_Farewell.coins));
    }
    for (const std::string& item : s_Farewell.items) {
        portResultsRewardMade(-1, shared::ToUtf8(GetItemName(item)).c_str());
    }
    if (c.isChampion != 0) {
        portResultsReward(-1, "Wardrobe: the Glitz Pit theme");
    }
    portResultsActions(PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, nullptr);
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

void TellHome() {
    if (s_Farewell.finished != GLITZ_CAREER_RUNNING) {
        portModePlayed(PB_CAREER);  // (a career is the run, not each match)
        ShowEnd();
    } else if (s_Farewell.coins > 0 || !s_Farewell.items.empty()) {
        s_Home = portTrf("Glitz Pit career: %d coins sent home", s_Farewell.coins);
        for (const std::string& item : s_Farewell.items) {
            s_Home += ", " + shared::ToUtf8(GetItemName(item));
        }
        s_HomeCount++;
    }
}

PortGlitzCareerInfo s_Info;  // as the last frame left it, under the lock
std::mutex s_InfoLock;

void TakeInfo() {
    PortGlitzCareerInfo info;
    PortGlitzCareerInfo* const out = &info;
    // (a kept career only changes while it is played)
    static Career s_Kept;
    static bool s_IsRead = false;
    const GlitzCareer* const current = GlitzCareer::s_Current;
    if (current != nullptr) {
        s_Kept = current->GetCareer();
        s_IsRead = true;
    } else if (!s_IsRead && hud::IsInGame()) {
        s_Kept.Read();
        s_IsRead = true;
    }
    const Career& c = s_Kept;
    memset(out, 0, sizeof(*out));
    out->active = current != nullptr ? 1 : 0;
    out->kept = c.isOn;
    out->step = c.isOn != 0 ? c.step : 0;
    out->rank = c.isOn != 0 ? GetRank(c.step) : GLITZ_CAREER_RANKS + 1;
    out->defences = std::max(0, out->step - RANKS);
    out->fans = c.fans;
    out->bestFans = c.bestFans;
    out->wins = c.wins;
    out->losses = c.losses;
    out->perks = CountSponsors(c);
    out->difficulty = c.difficulty;
    out->level = c.level;
    out->ms = c.seconds * 1000ull;
    out->streak = c.streak;
    out->bestStreak = c.bestStreak;
    out->savings = c.savings;
    out->sentHome = c.sentHome;
    out->style = c.style;
    // Neither inLocker nor freeTurn: the locker room is a page here, and nobody has to be walked up to.
    if (hud::IsInGame()) {
        snprintf(out->next, sizeof(out->next), "%s", shared::ToUtf8(GlitzCareer::GetNext(c)).c_str());
        for (int i = 0; i < SPONSOR_COUNT && i < GLITZ_CAREER_PERKS; i++) {
            if (gPortGlitzCareerPerkNames[i][0] == '\0') {
                snprintf(gPortGlitzCareerPerkNames[i], sizeof(gPortGlitzCareerPerkNames[i]), "%s", shared::ToUtf8(GetItemName(SPONSORS[i].badge)).c_str());
            }
        }
    }
    out->recordRank = GetRecord(BEST[BEST_RANK]);
    out->recordDefences = GetRecord(BEST[BEST_DEFENCES]);
    out->recordFans = GetRecord(BEST[BEST_FANS]);
    out->recordCareers = GetRecord(BEST[BEST_CAREERS]);
    out->recordBelt = GetRecord(BEST[BEST_BELT]);
    out->recordHall = GetRecord(BEST[BEST_HALL]);
    const std::lock_guard<std::mutex> lock(s_InfoLock);
    s_Info = info;
}

features::EachFrame s_Frame([] {
    const int asked = s_Asked.exchange(0);
    if (asked == 3) {
        if (GlitzCareer::s_Current != nullptr) {
            GlitzCareer::s_Current->Leave();
            features::LeaveMode();
        } else if (runs::IsAsked(MODE)) {
            runs::CancelStart(MODE);
            s_IsOn = false;
        }
    } else if (asked != 0 && !s_IsOn && runs::GetStartRefusal(MODE) == nullptr) {
        GlitzCareer::s_IsFresh = asked == 2;
        s_IsOn = true;
        s_HasBegun = false;
        runs::AskStart(MODE);
    }
    if (hud::IsInGame()) {
        TakeInfo();
    }
    if (GlitzCareer::s_Current != nullptr) {
        s_IsOn = true;  // (it may have been begun in the world and not on the page)
    }
    if (!s_IsOn) {
        return;
    }
    if (features::IsModeOn()) {
        s_HasBegun = true;
    } else if (s_HasBegun) {
        s_IsOn = false;
        if (hud::IsInGame()) {
            TellHome();
        }
    } else if (!runs::IsAsked(MODE) && !hud::IsInGame()) {
        s_IsOn = false;
    }
});

}  // namespace
}  // namespace pce

using namespace pce;

extern "C" {

int portGlitzCareerInfo(PortGlitzCareerInfo* out) {
    const std::lock_guard<std::mutex> lock(s_InfoLock);
    *out = s_Info;
    if (out->rank == 0) {
        out->rank = GLITZ_CAREER_RANKS + 1;  // (no file has been played yet)
        out->style = -1;
    }
    return out->kept;
}

int portGlitzCareerStart(int fresh, const char** why) {
    if (s_IsOn) {
        *why = "Not now.";
        return 0;
    }
    if ((*why = runs::GetStartRefusal(MODE)) != nullptr) {
        return 0;
    }
    s_Asked = fresh != 0 ? 2 : 1;
    return 1;
}
void portGlitzCareerLeave(void) { s_Asked = 3; }
void portGlitzCareerTalk(int) {}  // (Grubba and Jolene are the career's pages here)
int portGlitzCareerActive(void) { return s_IsOn && s_HasBegun ? 1 : 0; }

unsigned portGlitzCareerHomeResult(char* out, int size) {
    if (out != nullptr && size > 0) {
        snprintf(out, static_cast<size_t>(size), "%s", s_Home.c_str());
    }
    return s_HomeCount;
}

}  // extern "C"
