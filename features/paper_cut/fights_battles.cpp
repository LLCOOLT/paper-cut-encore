// Paper Cut's battle puzzles, the battles of its battle maker and its dojo (extern/paper_cut/include/port/battlex.h,
// battle_maker.h, dojo.h) in this game's battles. Paper Cut has the lists, the goals' words, the records and the results
// page; here a battle is fought by the battle kit, as a mode of its own ("paper_cut"): it keeps the player's file and place
// and gives them back.
#include "fights_battles.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "battle_kit/challenge.h"
#include "battle_kit/setup.h"
#include "battle_puzzles/puzzles.h"
#include "dojo_boss.h"
#include "dungeon_master/look_ahead.h"
#include "enemy_maker/enemy_maker.h"
#include "field_numbers.h"
#include "fights_numbers.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "online/online.h"
#include "online/room_mode.h"
#include "mode_kit/kit.h"
#include "port/battle_maker_game.h"
#include "port/dojo.h"
#include "port/gameplus.h"
#include "port/dojo_list.h"
#include "port/dojo_results.h"
#include "port/guard_notes.h"
#include "port/puzzle_list.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "runs_start.h"
#include "shared/shared.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "world_numbers.h"

namespace pce {
namespace fights {
namespace {

const char MODE[] = "paper_cut";

/** The refusals of Paper Cut's own (its pages have them in every language). */
const char NO_FIELD[] = "Start it in the field, with a file loaded.";
const char OTHER_MODE[] = "Another mode is running: finish it first.";
const char NOT_HERE[] = "It isn't in this game yet.";

// ---------------------------------------------------------------------------------------------------------------------
// The puzzles
// ---------------------------------------------------------------------------------------------------------------------

/** One of Paper Cut's puzzles: this game has the same list in the same order, with its own names for everything in it. */
kit::Challenge GetPuzzleChallenge(int index, bool isMaster) {
    const Puzzle& puzzle = GetPuzzles()[static_cast<size_t>(index)];
    kit::Challenge challenge = puzzle.challenge;
    if (isMaster && puzzle.master.isThere) {
        const Master& master = puzzle.master;
        const auto change = [](int* value, int other) { *value = other != 0 ? other : *value; };
        change(&challenge.rounds, master.rounds);
        change(&challenge.superguards, master.superguards);
        change(&challenge.points.hp, master.points.hp);
        change(&challenge.points.fp, master.points.fp);
        change(&challenge.points.starPower, master.points.starPower);
        change(&challenge.points.partnerHp, master.points.partnerHp);
        challenge.rules |= master.rules;
        challenge.par = std::min(challenge.par, challenge.rounds);
    }
    return challenge;
}

/** The page tells the rounds and the goal that the battle really has, and no hint that is wrong here. */
void Tune(PortPuzzleInfo* info, int index) {
    const Puzzle& puzzle = GetPuzzles()[static_cast<size_t>(index)];
    info->maxTurns = puzzle.challenge.rounds;
    info->par = puzzle.challenge.par;
    if (info->goal == PORT_PUZZLE_GOAL_SP) {
        info->goalArg = puzzle.challenge.number;
    }
    if (strcmp(puzzle.id, "BRISTLE_WALL") == 0) {
        // Its hint is the Piercing Blow, but a Bristle has spikes in front as well, which stop every hammer.
        info->hint = "Their spikes hurt whoever touches them, and a hammer does. Earth Tremor doesn't.";
    } else if (strcmp(puzzle.id, "TWO_AT_ONCE") == 0) {
        // Paper Cut has one turn for it, with Goombella for the second: she can't touch a spiked Goomba in either game.
        info->hint = "Spikes on both, so Goombella can't touch them: Mario's hammer, one each turn.";
    }
}
const bool s_IsTuned = [] {
    gPortPzTune = Tune;
    return true;
}();

/** Copies the game's names of the things with these numbers; one that this game doesn't have is left out. */
std::vector<std::string> GetThings(const int* numbers, int count) {
    std::vector<std::string> things;
    for (int i = 0; i < count; i++) {
        const char* const item = numbers[i] != 0 ? paper_cut::FindItem(numbers[i]) : nullptr;
        if (item != nullptr) {
            things.push_back(item);
        }
    }
    return things;
}

std::string GetPlace(int area) { return std::string(gPortPzAreas[area].files).substr(0, 3); }

/** A stage of the battle maker by Paper Cut's number for it, and the battle here that has it. */
struct MadeStage {
    PortMadeStage stage;
    const char* battle;
};
struct MadePlace {
    const MadeStage* stages;
    int stageCount;
    const short* kinds;
    int kindCount;
};
#include "made_places.inc"

/** The enemy with this number as the place's battles have it, in those met by chance if there; "": this game's place hasn't got it. */
std::string FindMadeKind(const std::vector<Group>& groups, int number) {
    const std::string tag = enemy_maker::GetKindTag(number);  // (two numbers can have one)
    for (const bool isOrdinary : {true, false}) {
        for (const Group& group : groups) {
            for (const std::string& kind : group.kinds) {
                if (group.isOrdinary == isOrdinary && !tag.empty() && kit::GetKindLabel(kind) == tag) {
                    return kind;
                }
            }
        }
    }
    // The GameCube game has Goombas in three places' battles for its own tests; here they are the other places' Goombas.
    return tag == "kuriboo" ? "クリボー" : "";
}

/** The battle maker's battle. Its rules' bits are the battle kit's. */
kit::Challenge GetMadeChallenge(const PortMadeBattle& made) {
    static_assert(static_cast<int>(PORT_PUZZLE_NO_ITEMS) == kit::RULE_NO_ITEMS && static_cast<int>(PORT_PUZZLE_NO_DAMAGE) == kit::RULE_NO_DAMAGE &&
                      static_cast<int>(PORT_PUZZLE_NO_JUMP) == kit::RULE_NO_JUMP && static_cast<int>(PORT_PUZZLE_NO_HAMMER) == kit::RULE_NO_HAMMER &&
                      static_cast<int>(PORT_PUZZLE_NO_SPECIAL) == kit::RULE_NO_SPECIAL,
                  "the rules");
    kit::Challenge challenge = {};
    kit::Wave wave;
    wave.place = GetPlace(made.area);
    const std::vector<Group>& groups = GetGroups(wave.place);
    for (int i = 0; i < made.foeCount && i < PORT_MADE_FOES; i++) {
        // The place's own enemy of this number: others elsewhere may have its name.
        kit::Foe foe = {};
        foe.kind = FindMadeKind(groups, made.foes[i]);
        foe.count = 1;
        foe.hp = 100;  // (what the Enemy maker changed: ArmMadeFoes)
        if (!foe.kind.empty()) {
            wave.foes.push_back(foe);
        }
    }
    for (int i = 0; i < PLACES[made.area].stageCount; i++) {
        if (PLACES[made.area].stages[i].stage.entry == made.stage) {
            wave.stage = PLACES[made.area].stages[i].battle;
        }
    }
    challenge.waves = {wave};
    challenge.tier = made.tier;
    challenge.partner = made.partner;  // (the partners have the same order in both games)
    challenge.badges = GetThings(made.badges, PORT_MADE_BADGES);
    challenge.items = GetThings(made.items, PORT_MADE_ITEMS);
    challenge.goal = made.goal == PORT_PUZZLE_GOAL_SURVIVE   ? kit::GOAL_SURVIVE
                     : made.goal == PORT_PUZZLE_GOAL_PARTNER ? kit::GOAL_PARTNER
                     : made.goal == PORT_PUZZLE_GOAL_STATUS  ? kit::GOAL_NO_HITS
                     : made.goal == PORT_PUZZLE_GOAL_ITEMS   ? kit::GOAL_ITEMS
                     : made.goal == PORT_PUZZLE_GOAL_NO_AC   ? kit::GOAL_NO_COMMANDS
                                                             : kit::GOAL_WIN;
    challenge.rounds = challenge.par = made.maxTurns;
    challenge.rules = made.rules;
    return challenge;
}

/** The Enemy maker's versions of the enemies in the battle maker's battle. */
void ArmMadeFoes(const PortMadeBattle& made) {
    std::vector<PortEnemyVariant> foes;
    for (int i = 0; i < made.foeCount && i < PORT_MADE_FOES; i++) {
        if (made.hasVariant[i] != 0) {
            foes.push_back(made.variants[i]);
            foes.back().baseKind = made.foes[i];
        }
    }
    enemy_maker::Arm(foes.data(), static_cast<int>(foes.size()));
}

// ---------------------------------------------------------------------------------------------------------------------
// The mode
// ---------------------------------------------------------------------------------------------------------------------

enum Kind { KIND_NONE, KIND_PUZZLE, KIND_DOJO };

/** What was asked for last; the mode takes it when it begins. */
Kind s_Asked = KIND_NONE;
int s_Puzzle = -1;
PortDojoSetup s_Dojo;

Kind s_Playing = KIND_NONE;
bool s_HasBegun = false;  // the mode has: the end of modes is its end, whatever ended it
bool s_IsGivenUp = false;

/** The command whose press was judged, as Paper Cut's results count them; -1: none of them. */
int GetCommandType(bool isGuard, bool isSuperguard) {
    if (isGuard) {
        return isSuperguard ? PORT_DOJO_SUPERGUARD : PORT_DOJO_GUARD;
    }
    const int partner = kit::GetActingPartner();
    if (partner > 0) {
        static const int s_Partners[] = {PORT_DOJO_GOOMBELLA, PORT_DOJO_KOOPS,  PORT_DOJO_BOBBERY, PORT_DOJO_YOSHI,
                                         PORT_DOJO_FLURRIE,   PORT_DOJO_VIVIAN, PORT_DOJO_MOWZ};
        return partner <= 7 ? s_Partners[partner - 1] : -1;
    }
    switch (kit::GetResult().lastAct) {
    case kit::ACT_JUMP:
        return PORT_DOJO_JUMP;
    case kit::ACT_HAMMER:
        return PORT_DOJO_HAMMER;
    case kit::ACT_SPECIAL:
        return PORT_DOJO_SPECIAL;
    default:
        return -1;
    }
}

/** The attack of a boss that is practised. */
struct BossMove {
    std::string weapon;
    int kind = 0;            // whose it is, by the GameCube version's number
    bool isThere = false;    // that one stands on the stage: in some fights it is a later form's attack
    int waiting = 0;         // frames without
} s_BossMove;

/** One of the boss's own that stands on the stage and has the attack. */
bool IsItsAttacker(const wld::btl::unit::BTLUNIT* unit) { return unit->m_Hp > 0 && field::GetEnemyNumber(unit->m_Kind) == s_BossMove.kind; }

/** The dojo again with the same set-up, from its results. */
int PressOnDojoResults(unsigned action) {
    const char* why = nullptr;
    if (action != PORT_RESULTS_RETRY) {
        return 0;
    }
    const PortDojoSetup setup = s_Dojo;
    if (portDojoStart(&setup, &why) == 0) {
        fprintf(stderr, "[dojo] the results' retry refused: %s\n", why != nullptr ? why : "?");
    }
    return 1;
}

/** The end of the dojo on the results screen: for each kind of command the good presses of all of this session. */
void ShowDojoResults() {
    runs::TellBattle(kit::GetResult(), 0);
    portResultsBegin("dojo", "Action-command dojo", PORT_RESULTS_LEFT, PORT_RESULTS_NO_RECORDS);
    if (s_Dojo.practice != 0) {
        portResultsSubtitle((std::string(portDojoBossName(s_Dojo.boss)) + ": " + portTr(portDojoBossMoveName(s_Dojo.boss, s_Dojo.move))).c_str());
    } else {
        portResultsSubtitle(portDojoDummyName(s_Dojo.dummy));
    }
    for (int type = 0; type < PORT_DOJO_TYPES; type++) {
        PortDojoStats stats;
        portDojoGetStats(type, 1, &stats);
        if (stats.attempts > 0) {
            portResultsStat(portDojoTypeName(type), (std::to_string(stats.hits) + "/" + std::to_string(stats.attempts)).c_str());
        }
    }
    portResultsBattleStats(nullptr);
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, PressOnDojoResults);
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

class Battles : public kit::Mode {
public:
    void Begin() override {
        m_Kind = s_Asked;
        s_Asked = KIND_NONE;
        s_Playing = m_Kind;
        if (m_Kind == KIND_PUZZLE) {
            gPortPzActive = s_Puzzle;
            gPortPzWave = gPortPzTurnBase = gPortPzTurn = 0;
            gPortPzSpGained = gPortPzSuperguards = 0;
            s_IsGivenUp = false;
            if (s_Puzzle == PZ_MADE) {
                ArmMadeFoes(gPortMadePlaying);
            }
            m_Run.Begin(s_Puzzle == PZ_MADE ? GetMadeChallenge(gPortMadePlaying) : GetPuzzleChallenge(s_Puzzle, gPortPzMaster != 0));
        } else if (m_Kind == KIND_DOJO) {
            memset(gPortDojoSession, 0, sizeof(gPortDojoSession));
            portDojoSetAttacks(s_Dojo.attacks);
            portRunStatsBegin();
            DressForDojo();
            portAcAssistsDojoNotice();  // (automatic commands are off here: said when they are on otherwise)
        }
    }

    void Next() override {
        if (m_IsDone) {
            return;  // nothing more to show: the mode is over
        }
        if (m_Kind == KIND_PUZZLE) {
            m_Run.FightWave();
        } else if (m_Kind == KIND_DOJO) {
            if (s_Dojo.practice != 0) {
                FightBoss();
            } else {
                FightDummy();
            }
            m_IsDone = true;
        }
    }

    void Setup() override {
        m_Round = 0;
        if (m_Kind == KIND_PUZZLE) {
            m_Run.Setup();
        }
    }

    void Frame() override {
        const kit::Result& result = kit::GetResult();
        if (m_Kind == KIND_PUZZLE) {
            gPortPzTurn = result.rounds;
            gPortPzSpGained = m_StarPower + result.starPower;
            gPortPzSuperguards = m_Superguards + result.superguards;
            m_Run.Frame();
            return;
        }
        if (result.rounds != m_Round) {
            m_Round = result.rounds;
            kit::Refill();
        }
        if (s_Dojo.practice != 0) {
            WatchBoss();
        }
    }

    int Strike(wld::btl::unit::BTLUNIT*, int damage) override { return m_Kind == KIND_PUZZLE ? m_Run.Strike(damage) : damage; }

    bool SkipsAct(wld::btl::unit::BTLUNIT* unit) override {
        const int attacks = portDojoAttacks();
        if (m_Kind == KIND_DOJO && s_Dojo.practice != 0 && kit::IsEnemyActing()) {
            // Until the one who has the attack is there, the fight goes as in the story; then the others rest.
            if (!s_BossMove.isThere) {
                return false;
            }
            if (unit == nullptr || !IsItsAttacker(unit)) {
                return true;
            }
        }
        return m_Kind == KIND_DOJO && kit::IsEnemyActing() &&
               (attacks == PORT_DOJO_DUMMY_NEVER || (attacks == PORT_DOJO_DUMMY_ON_DEFEND && !kit::IsDefending()));
    }

    // (features/timing_notes shows how each press was, and counts the Stylish moves)
    void Timed(bool isGuard, bool isSuperguard, bool isGood, bool isKnown, int offset) override {
        const int type = m_Kind == KIND_DOJO ? GetCommandType(isGuard, isSuperguard) : -1;
        if (type < 0) {
            return;
        }
        portDojoReadLife();
        portDojoAddTo(&gPortDojoSession[type], isGood, isKnown, static_cast<float>(offset));
        portDojoAddTo(&gPortDojoLife[type], isGood, isKnown, static_cast<float>(offset));
        gPortDojoLifeDirty = 1;
        portDojoWriteLife();
    }

    void End() override {
        if (m_Kind == KIND_DOJO) {
            ShowDojoResults();
        }
        if (m_Kind != KIND_PUZZLE) {
            return;
        }
        const kit::Result result = kit::GetResult();
        const int turns = gPortPzTurnBase + result.rounds;
        if (!s_IsGivenUp && !m_Run.End()) {
            // The next wave, or the second half of the last boss.
            m_StarPower += result.starPower;
            m_Superguards += result.superguards;
            gPortPzTurnBase = turns;
            gPortPzTurn = 0;
            gPortPzWave += result.isWon ? 1 : 0;
            return;
        }
        m_IsDone = true;
        const bool isSolved = !s_IsGivenUp && m_Run.IsSolved();
        portPuzzleFinished(isSolved, isSolved ? std::max(1, m_Run.GetRounds()) : turns, s_IsGivenUp, "the field");
        gPortPzActive = -1;
        gPortPzMaster = 0;
    }

private:
    /** Everyone and every move, or the player's own, with the partner who was chosen in front. */
    static void DressForDojo() {
        if (s_Dojo.everyMove != 0) {
            kit::Gear gear = kit::GetLoadout(true);
            gear.badges = {"ITEM_BADGE_GATSUN_JUMP",   "ITEM_BADGE_TUGITUGI_JUMP",     "ITEM_BADGE_RENZOKU_JUMP",  "ITEM_BADGE_TATSUMAKI_JUMP",
                           "ITEM_BADGE_MINIMINI_FUMI", "ITEM_BADGE_NEMURASE_FUMI",     "ITEM_BADGE_FUNYAFUNYA_JUMP", "ITEM_BADGE_GATSUN_NAGURI",
                           "ITEM_BADGE_JISHIN_HAMMER", "ITEM_BADGE_HAMMER_NAGERU",     "ITEM_BADGE_TSURANUKI_NAGURI", "ITEM_BADGE_CONFUSE_HAMMER",
                           "ITEM_BADGE_FIRE_NAGURI",   "ITEM_BADGE_ICE_NAGURI"};
            kit::Wear(gear);
        }
        const int partner = s_Dojo.partner;
        if (partner <= 0 || (partner < pouch::PARTY_COUNT && pouch::g_PouchData->party[partner].joined)) {
            kit::SetPartner(std::max(0, partner));
        }
        kit::Rest(100);
    }

    /** One of the Glitz Pit's fighters in its ring, who never falls; running away always ends it. */
    static void FightDummy() {
        const std::string tag = std::string(portDojoDummyAt(s_Dojo.dummy)->tag).substr(strlen("btl_un_"));
        kit::Battle battle;
        battle.name = "tou";
        battle.stage = "tou_rank_19";
        battle.isPractice = true;
        // Most are in this game's teams of the Glitz Pit too; the others are taken from the places where they are met.
        for (const char* place : {"tou", "tik", "hei", "gon", "win", "gra", "jin", "usu", "muj", "dou", "rsh", "aji", "moo", "las", "jon"}) {
            for (const Group& group : GetGroups(place)) {
                const bool isFit = strcmp(place, "tou") == 0 ? group.name.compare(0, 9, "tou_rank_") == 0 : group.isOrdinary;
                for (const std::string& kind : group.kinds) {
                    if (battle.foes.empty() && isFit && kit::GetKindLabel(kind) == tag) {
                        kit::Foe foe = {};
                        foe.kind = kind;
                        foe.count = 1;
                        foe.hp = 100;
                        battle.foes = {foe};
                    }
                }
            }
        }
        if (!battle.foes.empty()) {
            kit::Fight(battle);
        } else {
            fprintf(stderr, "[dojo] no fighter %s in the Glitz Pit's teams\n", tag.c_str());
        }
    }

    /** A boss's own fight on his stage, in which he makes only the attack that was chosen. */
    static void FightBoss() {
        PortGuardNote moves[PORT_DOJO_BOSS_MOVES];
        const int count = portDojoBossMoves(s_Dojo.boss, moves, PORT_DOJO_BOSS_MOVES);
        if (s_Dojo.move < 0 || s_Dojo.move >= count) {
            fprintf(stderr, "[dojo] no attack %d of boss %d\n", s_Dojo.move, s_Dojo.boss);
            return;
        }
        s_BossMove = BossMove();
        s_BossMove.weapon = pce_GetNotedWeapon(moves[s_Dojo.move].signature);
        s_BossMove.kind = moves[s_Dojo.move].kind;
        const kit::Boss& boss = kit::BOSSES[static_cast<size_t>(s_Dojo.boss)];  // (the story's come first, in the same order)
        const auto& kinds = portDojoBossAt(s_Dojo.boss)->kinds;
        kit::Battle battle;
        // A fight in two halves: the first two kinds are those of the first.
        battle.name = boss.secondHalf != nullptr && s_BossMove.kind != kinds[0] && s_BossMove.kind != kinds[1] ? boss.secondHalf : boss.battle;
        battle.isPractice = true;
        battle.canFall = true;
        fprintf(stderr, "[dojo] boss fight %s, the attack %s of kind %d\n", battle.name.c_str(), s_BossMove.weapon.c_str(), s_BossMove.kind);
        kit::Fight(battle);
    }

    /** Once the one with the attack is out, nobody of the boss's falls any more. */
    static void WatchBoss() {
        const int SOON = 30;  // frames
        const std::vector<wld::btl::unit::BTLUNIT*> enemies = kit::GetEnemies(true);
        const bool wasThere = s_BossMove.isThere;
        s_BossMove.isThere = std::any_of(enemies.begin(), enemies.end(), IsItsAttacker);
        if (s_BossMove.isThere) {
            s_BossMove.waiting = 0;
            for (wld::btl::unit::BTLUNIT* enemy : enemies) {
                enemy->m_Attribute |= wld::btl::unit::UNITATTR_HPInfinity;
            }
            if (!wasThere) {
                fprintf(stderr, "[dojo] practising %s\n", s_BossMove.weapon.c_str());
            }
        } else if (++s_BossMove.waiting > SOON) {
            portUiPostNotice("dojo_boss_wait", PORT_UI_AT_TOP, PORT_UI_ENGLISH, "The boss can't make that attack yet: it comes later in the fight.");
        }
    }

    Kind m_Kind = KIND_NONE;
    kit::ChallengeRun m_Run;
    bool m_IsDone = false;
    int m_Round = 0;
    int m_StarPower = 0, m_Superguards = 0;  // of the waves before this one
};

// In a room a puzzle is everybody's: the host's, and each player acts for one of Mario's side in the shared battle. (A battle from the
// battle maker is one player's alone, as in Paper Cut.)
const online::RoomMode s_RoomMode(
    MODE,
    [](bool isUnderWay) {
        online::Writer writer;
        if (!isUnderWay && s_Asked == KIND_PUZZLE) {  // (what is left of one that is on is no puzzle any more)
            writer.put<s32>(s_Puzzle).put<s32>(gPortPzMaster);
        }
        return writer.bytes;
    },
    [](online::Reader& reader) {
        const s32 puzzle = reader.get<s32>(), isMaster = reader.get<s32>();
        if (!reader.isGood || puzzle < 0 || puzzle >= PORT_PZ_COUNT) {
            return;
        }
        s_Puzzle = puzzle;
        gPortPzMaster = isMaster != 0 ? 1 : 0;
        s_Asked = KIND_PUZZLE;
    },
    nullptr, nullptr, "The host started a battle puzzle: you solve it together.");
const kit::ModeEntry s_Entry(MODE, [] { return static_cast<kit::Mode*>(new Battles); });

void Ask(Kind kind) {
    s_Asked = kind;
    s_HasBegun = false;
    features::RequestMode(MODE);
}

features::EachFrame s_Frame([] {
    const bool isOn = features::IsModeOn();
    if (s_Playing != KIND_NONE) {
        s_HasBegun = s_HasBegun || isOn;
        if (s_HasBegun && !isOn) {
            // Over, or the player went to the title in the middle of it: then nothing of it counts.
            s_Playing = KIND_NONE;
            s_HasBegun = false;
            enemy_maker::Arm(nullptr, 0);
            gPortPzActive = -1;
            gPortPzMaster = 0;
        }
    }
    if (__atomic_exchange_n(&gPortPzStopAsk, 0, __ATOMIC_SEQ_CST) != 0 && s_Playing == KIND_PUZZLE && gPortPzActive >= 0) {
        s_IsGivenUp = true;
        kit::StopBattle();
    }
    if (s_Asked != KIND_NONE && !hud::IsInGame()) {
        s_Asked = KIND_NONE;  // the file it was asked in is gone
    }
    if (!isOn && s_Asked == KIND_NONE && features::IsFieldFree()) {
        const int asked = __atomic_exchange_n(&gPortPzStartAsk, -1, __ATOMIC_SEQ_CST);
        if (asked >= 0 && (asked == PZ_MADE || asked < static_cast<int>(GetPuzzles().size()))) {
            s_Puzzle = asked;
            gPortPzDaily = __atomic_load_n(&gPortPzStartDaily, __ATOMIC_SEQ_CST);
            const PortPuzzle* const puzzle = portPuzzleAt(asked);
            gPortPzMaster = __atomic_load_n(&gPortPzStartMaster, __ATOMIC_SEQ_CST) != 0 && puzzle->info.hasMaster ? 1 : 0;
            Ask(KIND_PUZZLE);
        }
    }
});

}  // namespace

const char* GetStartRefusal() {
    const features::Package* const mode = features::FindPackage(MODE);
    if (mode == nullptr || mode->modeScript.empty()) {
        return NOT_HERE;
    }
    if (!hud::IsInGame() || hud::IsInBattle()) {
        return NO_FIELD;
    }
    return features::IsModeOn() || s_Asked != KIND_NONE ? OTHER_MODE : nullptr;
}

}  // namespace fights
}  // namespace pce

using namespace pce::fights;

bool pce_DojoPicksMove(wld::btl::unit::BTLUNIT* unit) {
    if (portDojoRunning() == 0 || s_Dojo.practice == 0 || !pce::kit::IsEnemyActing() || !IsItsAttacker(unit)) {
        return false;
    }
    bool hasChance = false;
    for (const look_ahead::Move& move : look_ahead::Find(unit, &hasChance)) {
        if (move.weapon != nullptr && s_BossMove.weapon == move.weapon->m_Name) {
            fprintf(stderr, "[dojo] boss attack: %s, %d in 100 by itself\n", move.weapon->m_Name, move.percent);
            look_ahead::Steer(unit, move, nullptr, nullptr);
            return true;
        }
    }
    // What its script doesn't leave to chance in this turn stays as it is.
    fprintf(stderr, "[dojo] %s isn't among what the boss can do in this turn\n", s_BossMove.weapon.c_str());
    return false;
}

namespace pce {
namespace fights {

const char* ReadMadeCode(const std::string& code, kit::Challenge* battle, std::string* title, bool* isWon) {
    PortMadeBattle made;
    const char* why = nullptr;
    if (portMadeDecode(code.c_str(), &made, &why) == 0 || (why = portMadeGameRefusal(&made)) != nullptr) {
        return why;
    }
    if (std::any_of(made.hasVariant, made.hasVariant + made.foeCount, [](int has) { return has != 0; })) {
        return "It has enemies from the Enemy maker: play it from the settings, Modes, Battle maker.";
    }
    *battle = GetMadeChallenge(made);
    *title = made.name;
    *isWon = made.won != 0;
    return nullptr;
}

std::string WriteMadeCode(const kit::Challenge& battle, const std::string& title, bool isWon) {
    const kit::Wave& wave = battle.waves.front();
    PortMadeBattle made;
    portMadeInit(&made);
    snprintf(made.name, sizeof(made.name), "%s", title.empty() ? "My battle" : title.c_str());
    made.area = -1;
    for (int area = 0; area < PORT_MADE_AREAS; area++) {
        if (PLACES[area].stageCount > 0 && GetPlace(area) == wave.place) {
            made.area = area;
        }
    }
    if (made.area < 0 || wave.foes.size() > PORT_MADE_FOES || battle.badges.size() > PORT_MADE_BADGES || battle.items.size() > PORT_MADE_ITEMS) {
        return "";
    }
    // The stage's own battle there, or another one on the same stage.
    const MadePlace& place = PLACES[made.area];
    made.stage = wave.stage.empty() ? place.stages[0].stage.entry : -1;
    for (int i = 0; i < place.stageCount && made.stage < 0; i++) {
        made.stage = wave.stage == place.stages[i].battle ? place.stages[i].stage.entry : -1;
    }
    made.foeCount = 0;
    for (const kit::Foe& foe : wave.foes) {
        made.foes[made.foeCount++] = GetKindNumber(kit::GetKindLabel(foe.kind));
    }
    memset(made.badges, 0, sizeof(made.badges));
    memset(made.items, 0, sizeof(made.items));
    for (size_t i = 0; i < battle.badges.size(); i++) {
        made.badges[i] = pce::field::GetItemNumber(battle.badges[i].c_str());
    }
    for (size_t i = 0; i < battle.items.size(); i++) {
        made.items[i] = pce::field::GetItemNumber(battle.items[i].c_str());
    }
    made.tier = battle.tier;
    made.partner = battle.partner;
    made.goal = battle.goal == kit::GOAL_SURVIVE       ? PORT_PUZZLE_GOAL_SURVIVE
                : battle.goal == kit::GOAL_PARTNER     ? PORT_PUZZLE_GOAL_PARTNER
                : battle.goal == kit::GOAL_NO_HITS     ? PORT_PUZZLE_GOAL_STATUS
                : battle.goal == kit::GOAL_ITEMS       ? PORT_PUZZLE_GOAL_ITEMS
                : battle.goal == kit::GOAL_NO_COMMANDS ? PORT_PUZZLE_GOAL_NO_AC
                                                       : PORT_PUZZLE_GOAL_WIN;
    made.maxTurns = battle.rounds;
    made.rules = battle.rules;
    made.won = isWon ? 1 : 0;
    std::vector<char> code(PORT_MADE_CODE_MAX);
    return portMadeCheck(&made) == nullptr && portMadeEncode(&made, code.data(), static_cast<int>(code.size())) > 0 ? code.data() : "";
}

}  // namespace fights
}  // namespace pce

extern "C" {

const char* portPuzzleStartRefusal(void) {
    if (portStateSyncOn() != 0) {
        if (const char* const why = pce::online::GetRoomModeRefusal()) {
            return why;  // (a guest comes along with the host's)
        }
    }
    return GetStartRefusal();
}

// ---------------------------------------------------------------------------------------------------------------------
// The battle maker's places
// ---------------------------------------------------------------------------------------------------------------------

// Paper Cut's own, so that a battle's code means the same in both games.
int portMadeItemsKnown(void) { return pce::features::IsInGame() ? 1 : 0; }

const PortMadeArea* portMadeCatalog(int area) {
    static PortMadeArea s_Areas[PORT_MADE_AREAS];
    static std::vector<PortMadeStage> s_Stages[PORT_MADE_AREAS];
    static std::string s_Codes[PORT_MADE_AREAS];
    PortMadeArea& entry = s_Areas[area];
    if (entry.code == nullptr) {
        const MadePlace& place = PLACES[area];
        for (int i = 0; i < place.stageCount; i++) {
            s_Stages[area].push_back(place.stages[i].stage);
        }
        s_Codes[area] = GetPlace(area);
        entry = {s_Codes[area].c_str(), s_Stages[area].data(), place.stageCount, place.kinds, place.kindCount};
    }
    return &entry;
}

const char* portMadeGameRefusal(const PortMadeBattle* b) {
    // (another game's enemy looks like the one it comes as while that game isn't linked)
    const std::vector<Group>& groups = GetGroups(GetPlace(b->area));
    for (int i = 0; i < b->foeCount && !groups.empty(); i++) {
        if (FindMadeKind(groups, b->foes[i]).empty()) {
            return "One of its enemies isn't met in that place in this game.";
        }
    }
    for (const int badge : b->badges) {
        if (badge != 0 && pce::paper_cut::FindItem(badge) == nullptr) {
            return "This game doesn't have one of its badges.";
        }
    }
    for (const int item : b->items) {
        if (item != 0 && pce::paper_cut::FindItem(item) == nullptr) {
            return "This game doesn't have one of its items.";
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// The dojo
// ---------------------------------------------------------------------------------------------------------------------

int portDojoStart(const PortDojoSetup* setup, const char** why) {
    if (portStateSyncOn() != 0 || portReplayActive() != 0) {
        *why = "The dojo is offline only: not during online play or a replay.";
        return 0;
    }
    if ((*why = GetStartRefusal()) != nullptr) {
        return 0;
    }
    if (setup->practice != 0) {
        if (setup->boss < 0 || setup->boss >= PORT_DOJO_BOSSES || setup->move < 0 || setup->move >= portDojoBossMoveCount(setup->boss)) {
            *why = NOT_HERE;
            return 0;
        }
    } else if (setup->dummy < 0 || setup->dummy >= PORT_DOJO_DUMMIES) {
        *why = NOT_HERE;
        return 0;
    }
    s_Dojo = *setup;
    Ask(KIND_DOJO);
    return 1;
}

void portDojoStop(void) {
    if (s_Playing == KIND_DOJO) {
        pce::kit::StopBattle();
    } else if (s_Asked == KIND_DOJO) {
        s_Asked = KIND_NONE;  // (the mode finds nothing to do then)
    }
}

int portDojoRunning(void) { return s_Playing == KIND_DOJO ? 1 : 0; }
int portDojoActive(void) { return s_Playing == KIND_DOJO || s_Asked == KIND_DOJO ? 1 : 0; }

const char* portDojoGameName(int what, int i) {
    static char s_Names[PORT_DOJO_DUMMIES + PORT_DOJO_BOSSES + 8 + PORT_DOJO_SPECIAL + 1][64];
    static const int s_TypePartners[PORT_DOJO_TYPES] = {0, 0, 0, 1, 2, 5, 4, 6, 3, 7};
    if (!pce::hud::IsInGame()) {
        return "";
    }
    const auto keep = [](int slot, const std::string& name) {
        Copy(name, s_Names[slot], sizeof(s_Names[slot]));
        return static_cast<const char*>(s_Names[slot]);
    };
    if (what == PORT_DOJO_NAME_DUMMY) {
        return keep(i, pce::shared::ToUtf8(pce::hud::GetGameText(portDojoDummyAt(i)->tag)));
    }
    if (what == PORT_DOJO_NAME_BOSS) {
        const PortDojoBossInfo* const boss = portDojoBossAt(i);
        char names[3][64] = {};
        for (int k = 0; k < boss->ownName && k < 3; k++) {
            if (portBattlexEnemyName(boss->kinds[k], names[k], sizeof(names[k]))[0] == '\0') {
                return "";
            }
        }
        return keep(PORT_DOJO_DUMMIES + i, boss->ownName == 0   ? portTr(boss->english)
                                           : boss->ownName == 1 ? names[0]
                                           : boss->ownName == 2 ? portTrf("%s and %s", names[0], names[1])
                                                                : portTrf("%s, %s and %s", names[0], names[1], names[2]));
    }
    if (what == PORT_DOJO_NAME_TYPE && i <= PORT_DOJO_SPECIAL) {
        static const char* const s_Commands[] = {"btl_cmd_act_jump", "btl_cmd_act_hammer", "btl_cmd_act_super_action"};
        const std::string name = pce::shared::ToUtf8(pce::hud::GetGameText(s_Commands[i]));
        return keep(PORT_DOJO_DUMMIES + PORT_DOJO_BOSSES + 8 + i, name != s_Commands[i] ? name : "");
    }
    const int partner = what == PORT_DOJO_NAME_TYPE ? s_TypePartners[i] : i;
    return partner > 0 ? keep(PORT_DOJO_DUMMIES + PORT_DOJO_BOSSES + partner, pce::modes::GetPartnerName(partner)) : "";
}

}  // extern "C"
