// Paper Cut's exhibition matches (extern/paper_cut/include/port/postgame_extra.h): any team of the Glitz Pit once more, the
// champions' medals and their gauntlet ("Champions' medals"), and the two opponents of its own after the story. Its page
// starts them; here are the fights, and what they are worth.

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "battle_kit/setup.h"
#include "enemy_maker/enemy_maker.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "paper_cut/runs_start.h"
#include "paper_cut/characters_cards.h"
#include "paper_cut/own_foes.h"
#include "port/enemy_variant.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/gc_numbers.h"
#include "port/labs.h"
#include "port/playbill.h"
#include "port/postgame_extra.h"
#include "port/results.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "wld/btl/constants.h"

extern "C" void portCoopNotice(const char* english);

namespace pce {
namespace {

using namespace kit;

const char MODE[] = "exhibition";
const int UNIT_RAWK_HAWK = 64;  // (port/gc_numbers.h leaves him out)
const int GAUNTLET_TEAMS = 5;  // the first five, fought from the fifth up to the champion

const int TEAM_COUNT = 22;  // battle_kit's TEAMS
static_assert(TEAM_COUNT <= PORT_EXHIBITION_TEAMS, "the page's count");

/** A team's name as UTF-8, for Paper Cut's pages. */
const char* GetNameOf(int team) {
    static std::string s_Names[TEAM_COUNT];
    const std::string now = shared::ToUtf8(GetTeamName(static_cast<size_t>(team)));
    if (s_Names[team] != now) {
        s_Names[team] = now;
    }
    return s_Names[team].c_str();
}

enum Fight { FIGHT_NONE, FIGHT_TEAM, FIGHT_CHAMPION, FIGHT_NIGHTTAIL, FIGHT_MUSH };

/** What was asked for on the page. */
struct Wish {
    Fight fight = FIGHT_NONE;
    int team = 0, tier = 0;
    bool isGauntlet = false;
};
Wish s_Wish;

/** How it went. */
struct Outcome {
    bool isOver = false, isWon = false, isFled = false, isRuleKept = true;
    int bouts = 0;  // won in the gauntlet
};
Outcome s_Outcome;
bool s_IsOn = false, s_HasBegun = false;

// ---------------------------------------------------------------------------------------------------------------------
// The medals: the player's, whichever file earned them (Paper Cut's file)
// ---------------------------------------------------------------------------------------------------------------------

int s_Medals[TEAM_COUNT];
int s_GauntletBest = 0, s_GauntletLast = -1;

std::string GetPath() { return std::string(portSettingsUserPath()) + "/exhibition_medals.txt"; }

void ReadMedals() {
    static bool s_IsRead = false;
    if (s_IsRead) {
        return;
    }
    s_IsRead = true;
    FILE* const file = portFopen(GetPath().c_str(), "r");
    char line[64];
    while (file != nullptr && fgets(line, sizeof(line), file) != nullptr) {
        int team, value;
        if (sscanf(line, "t%d=%d", &team, &value) == 2 && team >= 0 && team < TEAM_COUNT) {
            s_Medals[team] = std::clamp<int>(value, 0, PORT_EXHIBITION_TIERS);
        } else if (sscanf(line, "gauntlet=%d", &value) == 1) {
            s_GauntletBest = std::max(value, 0);
        }
    }
    if (file != nullptr) {
        fclose(file);
    }
}

void WriteMedals() {
    const std::string path = GetPath();
    FILE* const file = portFileWriteOpen(path.c_str(), "w");
    if (file == nullptr) {
        return;
    }
    for (int i = 0; i < TEAM_COUNT; i++) {
        if (s_Medals[i] > 0) {
            fprintf(file, "t%d=%d\n", i, s_Medals[i]);
        }
    }
    fprintf(file, "gauntlet=%d\n", s_GauntletBest);
    portFileWriteClose(file, path.c_str());
}

// ---------------------------------------------------------------------------------------------------------------------
// The fights
// ---------------------------------------------------------------------------------------------------------------------

const int RANKED_TEAMS = 20;  // from the champion down; behind them the two that join in later

/** A team always has the same condition, the ten strongest one of the major league. */
const Condition& GetTeamCondition(int team) {
    return team < 10 ? MAJOR_CONDITIONS[static_cast<size_t>(team)] : MINOR_CONDITIONS[static_cast<size_t>(team % 10)];
}

/** What the kind is in the fight: its name, its HP in percent, and what is added to its hits and taken off those on it. */
PortEnemyVariant MakeFoe(int kind, const char* name, int hp, int attack, int defence) {
    PortEnemyVariant variant;
    portEnemyVariantInit(&variant, kind);
    variant.hpPercent = hp;
    variant.attack = attack;
    variant.defense = defence;
    snprintf(variant.name, sizeof(variant.name), "%s", portTr(name));
    return variant;
}

Fight s_Fighting = FIGHT_NONE;  // the battle that is on

// The champion, his Chomps and Nighttail, as Goombella has them.
const paper_cut::OwnFoe FOES[] = {
    {"pg The Golden Talon", "The Golden Talon",
     "That's the Golden Talon, the champion who went away before Rawk Hawk ever wore the belt.<p>He's "
     "back, and he wants it all back too.<p>Max HP is three times Rawk Hawk's, and his kicks burn!<p>"
     "Take out his Chomps first, or they'll wear us down while he shows off.<k>", nullptr},
    {"pg Talon's Chomp", "Talon's Chomp",
     "One of the Golden Talon's Chomps. He had them painted to match his feathers.<p>They're tougher than "
     "the Chomp Country's, and they bite just as hard.<k>", nullptr},
    {"pg Nighttail", "Nighttail",
     "Nighttail... the eldest of the three, so they say. Hooktail and Gloomtail never talked about "
     "her.<p>She breathes the dark itself, and it puts you to sleep like Bonetail's did.<p>Her HP is way "
     "past Gloomtail's. Keep your HP up, and don't nap in front of her!<k>", nullptr},
};
paper_cut::OwnFoes s_Foes(FOES, 3, [](const wld::btl::unit::BTLUNIT* unit) -> const paper_cut::OwnFoe* {
    const auto isKind = [&](int kind) {
        const char* const name = paper_cut::GetEnemyKind(kind);
        return name != nullptr && IsOfKind(unit, std::string("UNITKIND_ENEMY_") + name);
    };
    if (s_Fighting == FIGHT_CHAMPION) {
        return isKind(UNIT_RAWK_HAWK) ? &FOES[0] : isKind(GC_UNIT_RED_CHOMP) ? &FOES[1] : nullptr;
    }
    return s_Fighting == FIGHT_NIGHTTAIL && isKind(GC_UNIT_GLOOMTAIL) ? &FOES[2] : nullptr;
});

class Exhibition : public Mode {
public:
    void Next() override {
        if (m_Fight == FIGHT_NONE) {
            if (!s_IsOn) {
                AskWhom();
            }
            return;
        }
        if (m_IsNew) {
            m_IsNew = false;
            if (m_Bout <= 1) {
                Rest(100);  // (in the gauntlet nobody rests between two teams)
            } else {
                portCoopNotice("The next champion steps into the ring!");
            }
        }
        const Battle battle = Make();
        if (m_Tier >= PORT_EXHIBITION_TIER_CARD && !m_IsTold) {
            // The condition first, as Grubba tells it.
            m_IsTold = true;
            Show(GetConditionText(GetTeamCondition(m_Team)));
            return;
        }
        s_Fighting = m_Fight;
        kit::Fight(battle);
    }

    void Begin() override {
        m_Fight = s_IsOn ? s_Wish.fight : FIGHT_NONE;
        m_Team = s_Wish.isGauntlet ? GAUNTLET_TEAMS - 1 : s_Wish.team;
        m_Tier = s_Wish.isGauntlet ? 0 : s_Wish.tier;
        m_Bout = s_Wish.isGauntlet ? 1 : 0;
        s_Outcome = Outcome();
        portRunStatsBegin();
    }

    void End() override {
        const Result& result = GetResult();
        s_Fighting = FIGHT_NONE;
        enemy_maker::Arm(nullptr, 0);
        runs::TellBattle(result, 0);
        s_Outcome.isWon = result.isWon;
        s_Outcome.isFled = result.isFled;
        s_Outcome.isRuleKept = result.isRuleKept;
        const bool isLast = m_Bout == 0 || !result.isWon || m_Fight == FIGHT_CHAMPION || (m_Team == 0 && portChampionOpen() == 0);
        s_Outcome.bouts += m_Bout > 0 && result.isWon ? 1 : 0;
        if (isLast) {
            s_Outcome.isOver = true;
            m_Fight = FIGHT_NONE;
            return;
        }
        m_Bout++;
        m_IsNew = true;
        if (m_Team > 0) {
            m_Team--;
        } else {
            m_Fight = FIGHT_CHAMPION;
        }
    }

private:
    /** The mode was begun in the world and not on Paper Cut's page. */
    void AskWhom() {
        if (m_IsAsked) {
            return;
        }
        m_IsAsked = true;
        std::vector<Row> rows;
        for (int i = 0; i < TEAM_COUNT; i++) {
            if (portExhibitionOpen(i) != 0) {
                rows.push_back({GetTeamName(static_cast<size_t>(i)), [this, i] {
                                    s_Wish = Wish();
                                    s_Wish.fight = m_Fight = FIGHT_TEAM;
                                    s_Wish.team = m_Team = i;
                                    m_IsNew = s_IsOn = s_HasBegun = true;
                                }});
            }
        }
        if (rows.empty()) {
            Show(features::ToWide(portTr("Only a team ranked below Mario: beat it in the Glitz Pit first.")));
            return;
        }
        rows.push_back({features::ToWide(portTr("Leave")), {}});
        Ask(features::ToWide(portTr("Exhibition matches")), rows);
    }

    Battle Make() const {
        Battle battle;
        if (m_Fight == FIGHT_CHAMPION) {
            // Rawk Hawk's body gilded, bigger and stronger, whose kicks burn, and two Chomps in his colours.
            PortEnemyVariant foes[] = {MakeFoe(UNIT_RAWK_HAWK, "The Golden Talon", 300, 3, 1),
                                       MakeFoe(GC_UNIT_RED_CHOMP, "Talon's Chomp", 150, 1, 0)};
            foes[0].color = 0xf0c850ff;
            foes[0].sizePercent = 115;
            foes[0].move = PORT_VARIANT_MOVE_BURN;
            foes[0].coins = 50;
            foes[1].color = 0xb08a30ff;
            foes[1].sizePercent = 90;
            enemy_maker::Arm(foes, 2);
            battle = GetGoldenTalon();
            for (Foe& foe : battle.foes) {
                foe.hp = 100;  // (the numbers are those above)
                foe.extraAttack = 0;
            }
            return battle;
        }
        if (m_Fight == FIGHT_NIGHTTAIL) {
            // Gloomtail in the night's colours, who breathes sleep.
            PortEnemyVariant foe = MakeFoe(GC_UNIT_GLOOMTAIL, "Nighttail", 250, 2, 1);
            foe.color = 0x6a50a8ff;
            foe.sizePercent = 105;
            foe.move = PORT_VARIANT_MOVE_SLEEP;
            foe.coins = 80;
            enemy_maker::Arm(&foe, 1);
            battle.name = "las_bunbaba";
            return battle;
        }
        if (m_Fight == FIGHT_MUSH) {
            battle.name = "tou_exhibition";
            return battle;
        }
        battle.name = TEAMS[static_cast<size_t>(m_Team)].battle;
        if (m_Tier >= PORT_EXHIBITION_TIER_CARD) {
            SetCondition(&battle, GetTeamCondition(m_Team));
        }
        if (m_Tier >= PORT_EXHIBITION_TIER_HEAT) {
            battle.hp = 150;
            battle.extraAttack = 1;
        }
        return battle;
    }

    Fight m_Fight = FIGHT_NONE;
    int m_Team = 0, m_Tier = 0;
    int m_Bout = 0;  // of the gauntlet, from 1 on
    bool m_IsNew = true, m_IsTold = false, m_IsAsked = false;
};
const ModeEntry s_Entry(MODE, [] { return static_cast<Mode*>(new Exhibition); });

// ---------------------------------------------------------------------------------------------------------------------
// The end: the player's file is back
// ---------------------------------------------------------------------------------------------------------------------

const char* GetRefusal() { return s_IsOn ? "A fight is already on." : runs::GetStartRefusal(MODE); }

int Start(const Wish& wish) {
    s_Wish = wish;
    s_IsOn = true;
    s_HasBegun = false;
    s_Outcome = Outcome();
    if (wish.isGauntlet) {
        s_GauntletLast = 0;
    }
    runs::AskStart(MODE);
    return 1;
}

int Retry(unsigned action) {
    if (action != PORT_RESULTS_RETRY) {
        return 0;
    }
    if (GetRefusal() == nullptr) {
        Start(s_Wish);
    }
    return 1;
}

/** The medal it was worth, 0 none. */
int GiveMedal() {
    const int tier = s_Wish.tier + 1;
    if (!s_Outcome.isWon || (tier > 1 && !s_Outcome.isRuleKept)) {
        return 0;
    }
    if (s_Medals[s_Wish.team] < tier) {
        s_Medals[s_Wish.team] = tier;
        WriteMedals();
    }
    const int teams = static_cast<int>(std::count_if(std::begin(s_Medals), std::end(s_Medals), [](int medal) { return medal > 0; }));
    portModeRank(PB_VERSUS, teams >= TEAM_COUNT ? 5 : teams >= 10 ? 4 : teams >= 6 ? 3 : teams >= 3 ? 2 : 1);
    return tier;
}

void ShowCard(int medal) {
    const bool isGood = s_Wish.isGauntlet ? s_Outcome.bouts > 0 : medal > 0;
    portResultsBegin(s_Wish.isGauntlet ? "exhibition.gauntlet" : "exhibition.medals", "Exhibition matches",
                     isGood ? PORT_RESULTS_WON : s_Outcome.isFled ? PORT_RESULTS_LEFT : PORT_RESULTS_LOST, 0);
    if (s_Wish.isGauntlet) {
        portResultsSubtitle("Champions' gauntlet");
        portResultsStatInt("Bouts won", s_Outcome.bouts, PORT_RESULTS_HIGHER);
    } else {
        const std::string name = portTr(GetNameOf(s_Wish.team));
        portResultsSubtitle((name + ": " + portTr(portExhibitionTierName(s_Wish.tier))).c_str());
        if (medal > 0) {
            portResultsReward(-1, medal == 3 ? "A gold medal!" : medal == 2 ? "A silver medal!" : "A bronze medal!");
        } else if (s_Outcome.isWon) {
            portResultsFell(nullptr, "Grubba's condition was broken: no medal this time.");
        }
        char text[8];
        snprintf(text, sizeof(text), "%d/3", s_Medals[s_Wish.team]);
        portResultsStat("Champions' medals", text);
    }
    portResultsRetryLabel("Try again");
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_LEAVE, Retry);
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

void Finish() {
    ReadMedals();
    if (!s_Outcome.isFled) {
        portModePlayed(PB_VERSUS);
    }
    if (s_Wish.isGauntlet) {
        s_GauntletLast = s_Outcome.bouts;
        if (s_Outcome.bouts > s_GauntletBest) {
            s_GauntletBest = s_Outcome.bouts;
            WriteMedals();
        }
        if (s_Outcome.isWon) {
            portModeGoal(PB_VERSUS, "exhibition");
        }
        ShowCard(0);
    } else if (s_Outcome.isWon && (s_Wish.fight == FIGHT_CHAMPION || s_Wish.fight == FIGHT_NIGHTTAIL)) {
        // Ours, in the player's save, which is back by now: for the achievements.
        pouch::g_Switch->setGswf(s_Wish.fight == FIGHT_CHAMPION ? "GSWF_PCE_CHAMPION_BEATEN" : "GSWF_PCE_NIGHTTAIL_BEATEN", true);
    } else if (s_Wish.fight == FIGHT_TEAM && portExhibitionMedalsOn() != 0) {
        ShowCard(GiveMedal());
    }
}

features::EachFrame s_Frame([] {
    if (!s_IsOn) {
        return;
    }
    if (features::IsModeOn()) {
        s_HasBegun = true;
    } else if (s_HasBegun) {
        s_IsOn = false;
        enemy_maker::Arm(nullptr, 0);
        // (otherwise it was left, or the player went to the title in the middle of it)
        if (s_Outcome.isOver && hud::IsInGame()) {
            Finish();
        }
    } else if (!runs::IsAsked(MODE) && !hud::IsInGame()) {
        s_IsOn = false;
    }
});

int StartTeam(int team, int tier, const char** why) {
    if ((*why = GetRefusal()) != nullptr) {
        return 0;
    }
    if (portExhibitionOpen(team) == 0) {
        *why = "Only a team ranked below Mario: beat it in the Glitz Pit first.";
        return 0;
    }
    Wish wish;
    wish.fight = FIGHT_TEAM;
    wish.team = team;
    wish.tier = tier;
    return Start(wish);
}

int StartOwn(Fight fight, const char* closed, const char** why) {
    if ((*why = GetRefusal()) != nullptr) {
        return 0;
    }
    if (portChampionOpen() == 0) {
        *why = closed;
        return 0;
    }
    Wish wish;
    wish.fight = fight;
    return Start(wish);
}

}  // namespace
}  // namespace pce

using namespace pce;

extern "C" {

int portExhibitionCount(void) { return TEAM_COUNT; }
const char* portExhibitionName(int team) { return team >= 0 && team < TEAM_COUNT ? GetNameOf(team) : ""; }
// The teams that stand below Mario; once he is the champion, that is everyone.
int portExhibitionOpen(int team) {
    if (team < 0 || team >= TEAM_COUNT || !hud::IsInGame()) {
        return 0;
    }
    char beaten[32];
    snprintf(beaten, sizeof(beaten), "GSWF_TOU_MATCH_WIN_R%02d", team < RANKED_TEAMS ? team : team + 1);  // (Mario himself is 20)
    return IsPitOpen() || pouch::g_Switch->getGswf(beaten) ? 1 : 0;
}
int portExhibitionStart(int team, const char** why) { return StartTeam(team, 0, why); }

int portExhibitionMedalsOn(void) { return portLabOn("exhibition_medals"); }
int portExhibitionStartTier(int team, int tier, const char** why) {
    const bool isTier = tier > 0 && tier < PORT_EXHIBITION_TIERS && portExhibitionMedalsOn() != 0;
    return StartTeam(team, isTier ? tier : 0, why);
}
int portExhibitionMedal(int team) {
    ReadMedals();
    return team >= 0 && team < TEAM_COUNT ? s_Medals[team] : 0;
}
int portExhibitionMedalCount(int* total) {
    ReadMedals();
    *total = TEAM_COUNT * PORT_EXHIBITION_TIERS;
    int count = 0;
    for (const int medal : s_Medals) {
        count += medal;
    }
    return count;
}
const char* portExhibitionTierName(int tier) {
    static const char* const s_Names[PORT_EXHIBITION_TIERS] = {"Exhibition", "Grubba's condition", "Heat"};
    return tier >= 0 && tier < PORT_EXHIBITION_TIERS ? s_Names[tier] : "";
}

int portExhibitionGauntletOpen(void) { return portExhibitionOpen(0); }
int portExhibitionGauntletStart(const char** why) {
    if ((*why = GetRefusal()) != nullptr) {
        return 0;
    }
    if (portExhibitionGauntletOpen() == 0) {
        *why = "The top five teams must be ranked below Mario first.";
        return 0;
    }
    Wish wish;
    wish.fight = FIGHT_TEAM;
    wish.isGauntlet = true;
    return Start(wish);
}
int portExhibitionGauntlet(int* best, int* last) {
    ReadMedals();
    *best = s_GauntletBest;
    *last = s_GauntletLast;
    return s_IsOn && s_Wish.isGauntlet ? s_Outcome.bouts + 1 : 0;
}

int portChampionOpen(void) { return hud::IsInGame() && IsStoryAt("STG8_END") ? 1 : 0; }
int portChampionStart(const char** why) { return StartOwn(FIGHT_CHAMPION, "The champion comes back once the story is over.", why); }
int portNighttailOpen(void) { return portChampionOpen(); }
int portNighttailStart(const char** why) { return StartOwn(FIGHT_NIGHTTAIL, "Nighttail stirs once the story is over.", why); }

// The remake's own Prince Mush, once he has been beaten where the player finds him.
int portPrinceMushOpen(void) { return hud::IsInGame() && pouch::g_Switch->getGswf("GSWF_TOU_PRINCE_1ST_WIN") ? 1 : 0; }
int portExhibitionMushStart(void) {
    if (portPrinceMushOpen() == 0 || GetRefusal() != nullptr) {
        return 0;
    }
    Wish wish;
    wish.fight = FIGHT_MUSH;
    return Start(wish);
}

}  // extern "C"
