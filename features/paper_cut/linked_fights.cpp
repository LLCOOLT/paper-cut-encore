// The bosses of the linked games, fought in this game's battles.
//
// What they are and do is in Paper Cut's tables (port/pm64_boss.h; Super Paper Mario's and Sticker Star's bosses are written down
// the same way in linked_fights_spm.cpp and linked_fights_ss.cpp). This file plays the tables: it is for this game what
// pm64_bosses_aurora.c is for the GameCube game, whose battle scripts can't run here.
//
// Every unit of such a fight is a Goomba to the game, so that it is hit, burns, falls asleep and falls by the game's rules and
// scripts. Its HP, defence, name, what it can't stand and what it does to who touches it are its own, and its picture is drawn in
// the Goomba's place. Its turn is played here, frame by frame, with the game's own functions for hits, guards and counters.
#include "linked_fights.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <vector>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "encore/linked.h"
#include "encore/linked_fights.h"
#include "enemy_maker/enemy_maker.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "hud/hud.h"
#include "linked_boss.h"
#include "linked_enemies.h"
#include "linked_face_icon.h"
#include "linked_figure.h"
#include "linked_members.h"
#include "linked_music.h"
#include "linked_spirits.h"
#include "linked_sprite.h"
#include "math/random.h"
#include "play_as/own_moves.h"
#include "pce/music.h"
#include "port/discover.h"
#include "port/pm64_music.h"
#include "port/pm64_sfx.h"
#include "port/pm64_tattle.h"
#include "port/spm.h"
#include "port/spm_sound.h"
#include "port/sticker_star.h"
#include "port/labs.h"
#include "port/postgame_extra.h"
#include "port/tattles_log.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "text_tags.h"
#include "wld/base/model.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/battle_set_data.h"
#include "wld/btl/camera.h"
#include "wld/btl/camera/constants.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/effect.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace linked {
namespace fights {
namespace {

using namespace wld::btl;
using namespace wld::btl::camera;
using unit::BTLUNIT;
using unit::UNITPARTS;
using math::Vec3;
using namespace pce;
namespace bui = ::wld::btl::ui;  // there is a ::ui too

const char* const BODY = "クリボー";  // the Goomba
const int UNITS = 96;
const int MOVES = BOSS_MOVES;
const int PM64_FIGHTS = PM64_BOSS_FIGHTS;

// ---- The tables: every file's units in one list, its links made to count from 1 in the whole list ----

struct Unit {
    Pm64Boss boss;
    int file = -1;  // its fight's file, the same for all who can meet
    Game game = GAME_PM64;
    const Cast* cast = nullptr;
};
std::vector<Unit> s_Units;
int s_StoryFoes = 0, s_StoryFoesEnd = 0;  // the units of the enemies that this game has no cousin of
int s_Fights[FIGHT_END];  // the unit that a fight is named after, -1: no such fight

const MoveExtra& GetExtra(int b, int move) {
    static const MoveExtra NONE;
    const Cast* const cast = s_Units[b].cast;
    return cast != nullptr && cast->extras != nullptr ? cast->extras[move] : NONE;
}

bool IsMoveEnd(const BossMove& m) { return m.kind < 0 || (m.kind == 0 && m.power == 0 && m.row == 0 && m.weight == 0 && m.sfx == nullptr); }

int AddFile(const Pm64BossSet& set, Game game, const Cast* casts) {
    static int s_Files = 0;
    const int base = static_cast<int>(s_Units.size());
    const auto link = [&](signed char& to) { to = static_cast<signed char>(to > 0 && to <= set.count ? base + to : 0); };
    for (int i = 0; i < set.count; i++) {
        Unit unit;
        unit.boss = set.units[i];
        unit.file = s_Files;
        unit.game = game;
        unit.cast = casts != nullptr ? &casts[i] : nullptr;
        Pm64Boss& p = unit.boss;
        link(p.lead1), link(p.spawn1), link(p.shed1), link(p.early1);
        for (signed char& with : p.with1) {
            link(with);
        }
        for (BossMove& m : p.moves) {
            link(m.unit1);
        }
        s_Units.push_back(unit);
    }
    s_Files++;
    return base;
}

void MakeTables() {
    if (!s_Units.empty()) {
        return;
    }
    std::fill(s_Fights, s_Fights + FIGHT_END, -1);
    int fight = 0;
    static const Pm64BossSet* const SETS[] = {
#define PM64_BOSS(id) &kPm64Boss_##id,
#include "port/pm64_boss_list.h"
#undef PM64_BOSS
    };
    for (const Pm64BossSet* const set : SETS) {
        const int base = AddFile(*set, GAME_PM64, nullptr);
        const bool isDojo = strcmp(set->id, "dojo") == 0;
        if (strcmp(set->id, "story_foes") == 0) {
            s_StoryFoes = base;
            s_StoryFoesEnd = base + set->count;
        }
        for (int i = 0; i < set->fights; i++) {
            s_Fights[isDojo ? FIGHT_DOJO + i : fight++] = base + i;
        }
    }
    s_Fights[PM64_FIGHT_KOOPA_BROS_REMATCH] = s_Fights[PM64_FIGHT_KOOPA_BROS];
    for (const CastSet* set : {&g_SpmBosses, &g_SsBosses}) {
        if (set->set != nullptr) {
            const int base = AddFile(*set->set, set->game, set->casts);
            for (int i = 0; i < set->set->fights; i++) {
                s_Fights[(set == &g_SpmBosses ? FIGHT_SPM : FIGHT_SS) + i] = base + i;
            }
        }
    }
}

int GetUnitOf(int fight) {
    MakeTables();
    return fight >= 0 && fight < FIGHT_END ? s_Fights[fight] : -1;
}

/** What level that game's Mario has about when he meets them. */
int GetFightLevel(int fight) {
    static const int BOSSES[] = {3, 6, 9, 13, 16, 19, 22, 25, 27, 27, 14}, DOJO[] = {6, 10, 15, 21, 27};
    return fight < PM64_FIGHTS ? BOSSES[fight] : fight >= FIGHT_DOJO && fight < FIGHT_DOJO + 5 ? DOJO[fight - FIGHT_DOJO] : 30;
}

// ---- The fight that is on ----

struct Fight {
    int number = -1;
    bool isGuests = false;  // a battle of this game's, in which some of the enemies are that game's and act by its tables
    Options options;
    int scale = 0;       // in a hundred; 0: the numbers for after the story
    int defenceCap = 99;
    Vec3 leadHome;
    std::deque<std::pair<int, int>> coming;  // the units that enter next, and their places beside the lead
    bool isLeadDown = false;
    unsigned said[UNITS] = {};
};
Fight s_Fight;
bool IsOn() { return s_Fight.number >= 0 || s_Fight.isGuests; }
std::string s_Id;  // of the last group that was asked for
int s_IdFight = -1;
Options s_IdOptions;
bool s_IsLossFinal = false;

int GetScaled(int value, int least) { return std::max((value * s_Fight.scale + 50) / 100, least); }
int GetPower(int power) { return s_Fight.scale > 0 ? GetScaled(power, power > 0 ? 1 : 0) : power + 2; }

int GetUnitHp(int b, int scale) {
    const Unit& unit = s_Units[b];
    if (unit.game != GAME_PM64) {
        return unit.boss.hp;  // made for this game's numbers
    }
    return scale > 0 ? std::max((unit.boss.hp * scale + 50) / 100, 1) : unit.boss.hp * 5 / 2;
}

int GetScale(int fight, const Options& options) {
    if (!options.isScaled || pouch::g_PouchData == nullptr || fight >= FIGHT_SPM) {
        return 0;
    }
    const int want = options.isFirst ? 1 : GetFightLevel(fight);
    return 50 + 50 * std::clamp<int>(pouch::g_PouchData->level, 1, want) / want;
}

int GetLeadUnit(int fight, bool isFirst) {
    const int b = GetUnitOf(fight);
    if (b < 0) {
        return -1;
    }
    const Pm64Boss& p = s_Units[b].boss;
    return isFirst && p.early1 > 0 ? p.early1 - 1 : p.lead1 > 0 ? p.lead1 - 1 : b;
}

/** One unit of the fight. */
struct Foe {
    BTLUNIT* unit = nullptr;
    int kind = -1;  // what it is
    int form = -1;  // what it plays as, a copy (Lee); -1: itself
    int slot = 0;   // its place beside its lead
    int guestScale = 0;  // of its power, in a hundred; 0: it isn't a guest in another fight
    data::UNITDATA data;
    data::REGISTSTATUS regist;
    Vec3 baseScale, hitOffset, cursorOffset;
    int baseWidth = 0, baseHeight = 0;

    int turn = 0, forced = 0, move = -1, order = 0;
    int uses[MOVES] = {}, lastTurn[MOVES] = {};
    int row = -1;  // that the move shows; -1: by what it does
    int swell = 0, charged = 0, armed = 0;
    int hitTurns = 0, lastHitTurn = -1, skipRound = -1;
    int toppled = 0;  // turns left on its back
    int brokeTurn = 0;
    bool hasBarrier = false, isDoused = false, isGoing = false, isGone = false;
    // What a hit has set off, shown once the act is over.
    bool isShed = false, isFlipped = false, isVanishing = false, hasBounced = false, hasBroken = false, hasFallen = false;
    bool hasFailedBeam = false;
    int power = 0, hits = 1;
    int formLeft = 0, copyRank = 0, lastCopy = 0;
    unsigned copied = 0;
    int seen = 0;  // the mirror's: 1 a jump, 2 a hammer, and 4 when it cost FP; 8: hit in another way
    bool isPlaced = false;
    Vec3 place;

    // Its picture.
    std::unique_ptr<StandIn> stand;
    std::unique_ptr<Actor> actor;
    std::vector<std::unique_ptr<StandIn>> limbs;
    float limbTime = 0.0f;
    Pm64Anim anims[4] = {};
    int shownKind = -1, shownRow = -1;
    int fitted = -1;
    float rowTime = 0.0f;
    unsigned generation = 0;
    // What flies from it.
    std::unique_ptr<StandIn> prop;
    Pm64Anim propAnim = {};
    int propSprite = -1;
    const char* propFile = nullptr;  // a model of the other games
    const char* propName = nullptr;
    float propTime = 0.0f, propFrames = 0.0f;
    Vec3 propFrom, propTo;
    float propArc = 0.0f;
};
Foe s_Foes[UNIT_MAX];

struct Tower {
    bool isUp = false, isTipped = false, isFalling = false, sayOver = false, saidOver = false, saidBuild = false;
    std::vector<int> ids;  // from the ground up
    std::vector<Vec3> ground;
    int spun = -1;  // the round it last spun
};
Tower s_Tower;

Foe* GetFoe(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Id >= 0 && unit->m_Id < UNIT_MAX && s_Foes[unit->m_Id].unit == unit ? &s_Foes[unit->m_Id] : nullptr;
}
const Pm64Boss& Table(int b) { return s_Units[b].boss; }
int GetKind(const Foe& foe) { return foe.form >= 0 ? foe.form : foe.kind; }
const Pm64Boss& Table(const Foe& foe) { return Table(GetKind(foe)); }

bool IsStanding(const Foe& foe) {
    return foe.unit != nullptr && !foe.isGone && foe.unit->m_Hp > 0 && foe.unit->m_Status.m_KoTurn == 0 && (foe.unit->m_UnitFlags & unit::UNITFLAG_Broken) == 0;
}
std::vector<Foe*> GetStanding() {
    std::vector<Foe*> foes;
    for (Foe& foe : s_Foes) {
        if (IsStanding(foe)) {
            foes.push_back(&foe);
        }
    }
    return foes;
}

int GetRound() { return g_BattleWork->m_Turn; }
bool Chance(int percent) { return math::Randi(100) < percent; }

int FindInTower(const Foe& foe) {
    for (size_t i = 0; s_Tower.isUp && i < s_Tower.ids.size(); i++) {
        if (s_Tower.ids[i] == foe.unit->m_Id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

BTLUNIT* GetMario() {
    BTLUNIT* const mario = g_BattleWork->getMario();
    return mario != nullptr && mario->m_Hp > 0 ? mario : nullptr;
}
BTLUNIT* GetPartner() {
    BTLUNIT* const party = g_BattleWork->getParty();
    return party != nullptr && party->m_Hp > 0 ? party : nullptr;
}

// ---- The words ----

/** What the bosses of the two other games say (Paper Cut's texts, in the language that is played). */
std::string FindText(const char* tag) {
    static const PortPgText TEXTS[] = {
#include "port/spm_boss_texts.h"
#include "port/ss_boss_texts.h"
#include "port/pm64_dojo_texts.h"
        // (the names in these three are the ROM's own in English)
        {"pc_pm64dj_intro",
         "Welcome to my dojo, Mario! My students and I have come all the way from Toad Town.<p>Beat Chan, then Lee, then "
         "me in three rounds. Each win earns you a rank, all the way to my Diploma!<k>", 1},
        {"pc_pm64dj_ask0", "First, Chan. Ready to fight?<o>", 1},
        {"pc_pm64dj_ask1", "Next, Lee. Ready to fight?<o>", 1},
    };
    for (const PortPgText& text : TEXTS) {
        if (tag != nullptr && strcmp(text.tag, tag) == 0) {
            // Its marks: <p> a new window; <k> and <o> wait, which these windows do by themselves.
            std::string line = portTr(text.english);
            for (size_t at; (at = line.find("<p>")) != std::string::npos;) {
                line.replace(at, 3, "\n\n");
            }
            for (const char* mark : {"<k>", "<o>"}) {
                for (size_t at; (at = line.find(mark)) != std::string::npos;) {
                    line.erase(at, 3);
                }
            }
            return line;
        }
    }
    return "";
}

/** Paper Mario 64's message, or the cast's own line. The marks of Paper Cut's texts in it. */
std::string GetLine(int b, unsigned message) {
    if (message == 0) {
        return "";
    }
    const Unit& unit = s_Units[b];
    if (unit.game != GAME_PM64) {
        return unit.cast != nullptr && static_cast<int>(message) <= unit.cast->lineCount ? FindText(unit.cast->lines[message - 1]) : "";
    }
    char raw[2048];
    if (portPm64MessageUtf8(message, portPm64GameLanguage(), raw, sizeof(raw)) <= 0) {
        return "";
    }
    return raw;
}

std::string GetPm64Line(unsigned message) {
    char raw[2048];
    return portPm64MessageUtf8(message, portPm64GameLanguage(), raw, sizeof(raw)) > 0 ? raw : "";
}

/** Three lines to a window, and a new one where the text has an empty line. */
std::string GetWindows(const std::string& text, size_t letters) {
    std::vector<std::string> windows(1);
    int lines = 0;
    const auto addLine = [&](const std::string& line) {
        if (lines == 3) {
            windows.emplace_back();
            lines = 0;
        }
        windows.back() += (lines++ > 0 ? "\n" : "") + line;
    };
    size_t at = 0;
    while (at <= text.size()) {
        const size_t end = std::min(text.find("\n\n", at), text.size());
        std::string page = text.substr(at, end - at);
        std::replace(page.begin(), page.end(), '\n', ' ');
        std::string line;
        size_t word = 0;
        while (word < page.size()) {
            const size_t stop = std::min(page.find(' ', word), page.size());
            const std::string next = page.substr(word, stop - word);
            if (!line.empty() && line.size() + 1 + next.size() > letters) {
                addLine(line);
                line.clear();
            }
            line += (line.empty() || next.empty() ? "" : " ") + next;
            word = stop + 1;
        }
        if (!line.empty()) {
            addLine(line);
        }
        if (!windows.back().empty()) {
            windows.emplace_back();
            lines = 0;
        }
        at = end + 2;
    }
    std::string all;
    for (const std::string& window : windows) {
        if (!window.empty()) {
            all += (all.empty() ? "" : "\n<k>\n<p>\n") + window;
        }
    }
    return all;
}

std::string GetUnitName(int b) {
    const Unit& unit = s_Units[b];
    if (unit.game != GAME_PM64) {
        return portTr(unit.cast->name);
    }
    char name[96];
    if (portPm64MessageUtf8(PM64_MSG(0x29, unit.boss.nameMsg), portPm64GameLanguage(), name, sizeof(name)) > 0) {
        return name;
    }
    return unit.boss.english;
}

std::string GetLabel(int b) { return "LINKED_FIGHT_" + std::to_string(b); }

int GetDefence(int b) { return std::min<int>(Table(b).defense, s_Units[b].game == GAME_PM64 ? s_Fight.defenceCap : 99); }

/** Paper Cut's words for the bosses of whom Paper Mario 64 says nothing (its tattles_plus_aurora.c). */
const struct {
    const char *english, *tattle;
} OWN_TATTLES[] = {
    {"Kammy Koopa",
     "That's Kammy Koopa, the Magikoopa who's been Bowser's right hand for, like, forever.<p>She's been scheming "
     "against you since your first adventure. Guess she wants to settle things herself!<p>Max HP is {HP}, "
     "Attack is {ATK}, and Defense is {DEF}.<p>She floats way up high and drops a huge block on whoever she's "
     "glaring at. Your hammer can't reach her up there, so jump!<k>"},
    {"Jr. Troopa",
     "That's Jr. Troopa, the way he was the very first time you two fought, way back at the start of your first "
     "adventure.<p>Max HP is {HP}, "
     "Attack is {ATK}, and Defense is {DEF}.<p>When he's almost out of HP he powers up, and his leap hits harder. "
     "He's just a kid, but a really, really stubborn one!<k>"},
    {"Light Bulb",
     "That's the big light bulb General Guy brought along. It just hangs there, glowing.<p>Max HP is {HP} and "
     "Defense is {DEF}. It never attacks at all.<p>But break it, and the General's lightning has nothing left to "
     "run on. Lights out, General!<k>"},
};
const char* FindOwnTattle(const char* english) {
    for (const auto& own : OWN_TATTLES) {
        if (strcmp(own.english, english) == 0 && portLabOn("tattles_plus") != 0) {
            return own.tattle;
        }
    }
    return nullptr;
}

void SetTattle(int b, int hp) {
    int attack = 0;
    for (const BossMove& m : Table(b).moves) {
        if (IsMoveEnd(m)) {
            break;
        }
        if (m.weight > 0 && m.kind < MV_HEAL && m.power > 0) {
            attack = GetPower(m.power);
            break;
        }
    }
    char text[2048];
    std::string said;
    if (s_Units[b].game != GAME_PM64) {
        said = FindText(s_Units[b].cast->tattle);
    } else if (portPm64TattleText(Table(b).tattleMsg, hp, attack, text, sizeof(text)) > 0) {
        said = text;
    } else if (const char* const own = FindOwnTattle(s_Units[b].boss.english)) {
        portTattlesFillTokens(text, sizeof(text), portTr(own), nullptr, hp, attack, GetDefence(b), nullptr, nullptr, 0);
        said = text;
        for (size_t at; (at = said.find("<p>")) != std::string::npos;) {
            said.replace(at, 3, "\n\n");
        }
        said = said.substr(0, said.find("<k>"));
    } else {
        snprintf(text, sizeof(text), portTr("That's %s, from Paper Mario.\n\nMax HP is %d."), GetUnitName(b).c_str(), hp);
        said = text;
    }
    features::SetText(GetLabel(b) + "_TATTLE", paper_cut::ToGameText(GetWindows(said, 29).c_str()));
}

// ---- What the units are ----

u32 GetCounters(int hazard) {
    return (hazard & HZ_FIRE ? unit::PARTSATTRCOUNTER_Fire : 0) | (hazard & HZ_SPIKE ? unit::PARTSATTRCOUNTER_ThornHead : 0) |
           (hazard & HZ_SHOCK ? unit::PARTSATTRCOUNTER_Thunder : 0) | (hazard & HZ_ICE ? unit::PARTSATTRCOUNTER_Ice : 0);
}

void SetDefence(Foe& foe, int defence) {
    for (UNITPARTS* part = foe.unit->m_Parts; part != nullptr; part = part->m_Next) {
        for (int i = 0; i < unit::DEFENCE_MAX; i++) {
            part->m_Defence[i] = defence;
        }
    }
}

void ArmHazard(Foe& foe, int extra) {
    if (foe.guestScale > 0) {
        return;  // what hurts whoever touches the enemy whose place it has
    }
    foe.armed = extra;
    int hazard = Table(foe).hazard;
    if (foe.isDoused) {
        hazard &= ~HZ_FIRE;
    }
    foe.unit->m_Parts->m_CounterAttribute = GetCounters(hazard | extra);
}

/** How big it is to the game: where it is hit, and where the cursor points. */
void SetSize(Foe& foe, f32 width, f32 height) {
    const f32 high = foe.baseHeight > 0 ? height / foe.baseHeight : 1.0f;
    BTLUNIT* const unit = foe.unit;
    unit->m_Width = foe.data.m_Width = static_cast<s32>(width);
    unit->m_Height = foe.data.m_Height = static_cast<s32>(height);
    UNITPARTS* const body = unit->m_Parts;
    body->m_Width = unit->m_Width;
    body->m_Height = unit->m_Height;
    body->m_HitBaseOffset = Vec3(foe.hitOffset.get_x(), foe.hitOffset.get_y() * high, foe.hitOffset.get_z());
    body->m_HitCursorBaseOffset = Vec3(foe.cursorOffset.get_x(), foe.cursorOffset.get_y() * high, foe.cursorOffset.get_z());
}

/**
 * Where a figure is touched (Paper Cut's boss_contact_aurora.c): the front of what is drawn, near its top there, so that jumps come
 * down onto it, and hammers and partners stop before it. `corners`: of its triangles, aside and up; it looks to the left.
 */
void SetContact(Foe& foe, const std::vector<std::pair<float, float>>& corners, float size, float lift) {
    const float LOW = 40.0f, HAMMER_REACH = 35.0f, BODY = 12.0f, FOOT = 3.0f, INSET = 6.0f, HIGH_SHARE = 0.55f, SINK = 3.0f;
    // Not as their outline has it: Mimi's head on its legs, Dimentio's hat, and three whose pictures have empty corners.
    static const struct {
        const char* name;
        bool isSecond;
        float x, y;
    } BY_HAND[] = {{"Mimi", true, 8.0f, 98.0f}, {"Dimentio", false, 12.0f, 48.0f}, {"Megasparkle Goomba", false, 38.0f, 88.0f}, {"Gooper Blooper", false, 42.0f, 100.0f}, {"Tower Power Pokey", false, 22.0f, 118.0f}};
    std::vector<std::pair<float, float>> points;
    float front = 0.0f, back = 0.0f, high = 0.0f, low = -1e9f;
    for (const auto& corner : corners) {
        points.emplace_back(-corner.first * size, corner.second * size + lift);
        const auto& [ahead, up] = points.back();
        front = std::max(front, ahead);
        back = std::min(back, ahead);
        high = std::max(high, up);
        low = up <= LOW ? std::max(low, ahead) : low;
    }
    if (points.size() < 3 || high < 1.0f) {
        return;
    }
    low = low < -1e8f ? front : low;  // (all of it floats over a hammer)
    const auto top = [&](float at) {
        float best = -1.0f;
        for (size_t i = 0; i < points.size(); i++) {
            const auto &a = points[i], &b = points[i % 3 == 2 ? i - 2 : i + 1];
            if (std::min(a.first, b.first) <= at && at <= std::max(a.first, b.first)) {
                const float way = b.first - a.first;
                best = std::max(best, fabsf(way) < 0.01f ? std::max(a.second, b.second) : a.second + (b.second - a.second) * (at - a.first) / way);
            }
        }
        return best;
    };
    // From just inside its front near the floor, back until it is tall enough to be landed on; a hammer still stands before its feet.
    float x = std::max(low - INSET, 0.0f), y = -1.0f;
    for (float at = x; at >= 0.0f && at >= low - HAMMER_REACH + BODY; at -= 1.0f) {
        const float here = std::min(top(at), top(at + FOOT));
        if (here > y + 1.0f) {
            y = here;
            x = at;
        }
        if (here >= high * HIGH_SHARE) {
            break;
        }
    }
    y = top(x);
    y = y > SINK ? y - SINK : high * 0.8f;
    const Unit& own = s_Units[GetKind(foe)];
    for (const auto& spot : BY_HAND) {
        if (strcmp(spot.name, own.boss.english) == 0 && spot.isSecond == own.cast->keepsHp) {
            x = spot.x;
            y = spot.y;
        }
    }
    UNITPARTS* const body = foe.unit->m_Parts;
    const f32 raised = body->m_HitCursorBaseOffset.get_y() - body->m_HitBaseOffset.get_y();
    body->m_HitBaseOffset = Vec3(x, y, body->m_HitBaseOffset.get_z());
    body->m_HitCursorBaseOffset = Vec3(x, y + raised, body->m_HitCursorBaseOffset.get_z());
    const f32 slap = std::max(low - 6.0f, 0.0f);
    foe.unit->m_BintaHitOffset.set_x(slap);
    foe.unit->m_KissHitOffset.set_x(slap);
    fprintf(stderr, "[linked fight] %s: touched %.0f ahead of its middle, %.0f up (%.0f ahead, %.0f behind, %.0f high, %.0f ahead near the floor)\n",
            own.boss.english, x, y, front, -back, high, low);
}

/** The unit is what table `b` says from now on. Its HP stays when `keepHp`. */
void SetForm(Foe& foe, int b, bool keepHp) {
    const Pm64Boss& p = Table(b);
    BTLUNIT* const unit = foe.unit;
    const int hp = GetUnitHp(b, s_Fight.scale);
    foe.data.m_MaxHp = hp;
    foe.data.m_DangerHp = hp / 4;
    foe.data.m_PinchHp = hp / 10;
    if (!keepHp) {
        unit->m_MaxHp = unit->m_BaseMaxHp = hp;
        unit->setHp(static_cast<s16>(hp));
        unit->checkPinchStatus(true);
    }
    // One label for each kind that may stand there at the same time.
    static std::string s_Names[UNITS];
    s_Names[b] = "linked_" + std::to_string(b);
    foe.data.m_UnitName = s_Names[b].c_str();
    // The body has the label by which the choice of a target and the Tattle Check name him.
    static std::string s_Labels[UNITS];
    s_Labels[b] = "btl_un_" + s_Names[b];
    unit->m_Parts->m_Name = s_Labels[b].c_str();
    features::SetText(s_Labels[b], paper_cut::ToGameText(GetUnitName(b).c_str()));
    SetTattle(b, unit->m_MaxHp);

    SetSize(foe, p.width * p.scale, p.height * p.scale);
    if (s_Units[b].game == GAME_PM64) {
        const f32 up = p.height * p.scale * 0.83f, raised = unit->m_Parts->m_HitCursorBaseOffset.get_y() - unit->m_Parts->m_HitBaseOffset.get_y();
        unit->m_Parts->m_HitBaseOffset = Vec3(p.width * p.scale * 0.3f, up, unit->m_Parts->m_HitBaseOffset.get_z());
        unit->m_Parts->m_HitCursorBaseOffset = Vec3(p.width * p.scale * 0.3f, up + raised, unit->m_Parts->m_HitCursorBaseOffset.get_z());
    }
    UNITPARTS* const body = unit->m_Parts;
    static const int IMMUNE[][2] = {{IM_FIRE, unit::DEFENCE_FIRE}, {IM_ICE, unit::DEFENCE_ICE}, {IM_BLAST, unit::DEFENCE_EXP}, {IM_SHOCK, unit::DEFENCE_THUNDER}};
    for (const auto& element : IMMUNE) {
        body->m_DefenceAttr[element[1]] = p.immune & element[0] ? unit::DEFENCE_ATTR_IMMUNE
                                          : s_Units[b].cast != nullptr && (s_Units[b].cast->weak & element[0]) != 0 ? unit::DEFENCE_ATTR_WEAK
                                                                                                                    : unit::DEFENCE_ATTR_NONE;
    }
    SetDefence(foe, GetDefence(b));
    ArmHazard(foe, 0);
    if (p.fly > 0) {
        unit->m_Attribute |= unit::UNITATTR_Fly;
        body->m_Attribute |= unit::PARTSATTR_HammerScopeOff;
    } else {
        unit->m_Attribute &= ~unit::UNITATTR_Fly;
        body->m_Attribute &= ~unit::PARTSATTR_HammerScopeOff;
    }
    foe.row = -1;
    foe.charged = foe.swell = foe.forced = foe.order = 0;
    memset(foe.uses, 0, sizeof(foe.uses));
    memset(foe.lastTurn, 0, sizeof(foe.lastTurn));
}

void Enter(BTLUNIT* unit, int b, int slot) {
    Foe& foe = s_Foes[unit->m_Id];
    foe = Foe();
    foe.unit = unit;
    foe.kind = b;
    foe.slot = slot;
    foe.data = *unit->m_UnitData;
    foe.baseScale = unit->m_BaseScale;
    foe.baseWidth = unit->m_Width;
    foe.baseHeight = unit->m_Height;
    foe.hitOffset = unit->m_Parts->m_HitBaseOffset;
    foe.cursorOffset = unit->m_Parts->m_HitCursorBaseOffset;
    // No fright, no gale and no sudden end for a boss and those with him, and the other statuses less often than on others.
    static const s32 REGIST[data::REGIST_NUM] = {30, 30, 40, 50, 30, 100, 80, 50, 100, 50, 100, 100, 100, 100, 100, 0, 0, 100, 50, 100, 100, 0};
    std::copy(REGIST, REGIST + data::REGIST_NUM, foe.regist.m_Values);
    unit->m_Regist = &foe.regist;
    const bool isLead = slot == 0;
    foe.data.m_Level = isLead ? std::max<int>(pouch::g_PouchData->level + 8, 10) : pouch::g_PouchData->level;
    foe.data.m_Exp = isLead ? 30 : 1;
    foe.data.m_EscapeRate = 100;
    foe.data.m_BlowRate = 0;
    foe.data.m_CoinBase = isLead ? 10 : 0;
    foe.data.m_CoinRolls = 0;
    unit->m_Rank = foe.data.m_Level;
    unit->m_UnitData = &foe.data;
    unit->m_Attribute |= unit::UNITATTR_DontBlow;
    if (isLead) {
        unit->m_Attribute |= unit::UNITATTR_Leader;
    }
    unit->m_PossessionItem = "ITEM_NULL";
    unit->m_JumpSound = unit->m_LandSound = nullptr;
    SetForm(foe, b, false);
    fprintf(stderr, "[linked fight] %s enters as %d: %d HP, defence %d, at %.0f %.0f %.0f\n", Table(b).english, unit->m_Id, unit->m_Hp,
            GetDefence(b), unit->m_Position.get_x(), unit->m_Position.get_y(), unit->m_Position.get_z());
}

/** An enemy of a battle of this game's is one of that game's. Its HP, its texts and what it gives are set already (linked_enemies.cpp). */
void EnterGuest(BTLUNIT* unit, int b, int scale) {
    if (!s_Fight.isGuests) {
        s_Fight = Fight();
        s_Tower = Tower();
        s_Fight.isGuests = true;
    }
    Foe& foe = s_Foes[unit->m_Id];
    foe = Foe();
    foe.unit = unit;
    foe.kind = b;
    foe.slot = 1;  // nobody's lead: the others stay when it falls
    foe.guestScale = scale;
    foe.data = *unit->m_UnitData;
    foe.baseScale = unit->m_BaseScale;
    foe.baseWidth = unit->m_Width;
    foe.baseHeight = unit->m_Height;
    foe.hitOffset = unit->m_Parts->m_HitBaseOffset;
    foe.cursorOffset = unit->m_Parts->m_HitCursorBaseOffset;
    unit->m_UnitData = &foe.data;
    // It is still known by the kind whose place it has, and flies or hangs where that one did.
    const auto name = foe.data.m_UnitName;
    const auto label = unit->m_Parts->m_Name;
    const auto attribute = unit->m_Attribute;
    const auto part = unit->m_Parts->m_Attribute;
    s_Fight.scale = scale;
    SetForm(foe, b, true);
    foe.data.m_UnitName = name;
    foe.data.m_MaxHp = unit->m_MaxHp;
    foe.data.m_DangerHp = unit->m_MaxHp / 4;
    foe.data.m_PinchHp = unit->m_MaxHp / 10;
    unit->m_Parts->m_Name = label;
    unit->m_Attribute = attribute;
    unit->m_Parts->m_Attribute = part;
    fprintf(stderr, "[linked fight] %s is a guest as %d: %d HP, its power at %d%%\n", Table(b).english, unit->m_Id, unit->m_Hp, scale);
}

Vec3 GetSlotPlace(const Vec3& home, int b, int k, int count) {
    const Pm64Boss& q = Table(b);
    if (q.at[0] != 0 || q.at[1] != 0 || q.at[2] != 0) {
        return Vec3(home.get_x() + q.at[0], q.at[1], home.get_z() + q.at[2]);
    }
    return Vec3(home.get_x() + (count <= 2 ? 90.0f + 60.0f * k : 45.0f * (k + 1)), q.fly, home.get_z() + 10.0f * (k + 1));
}

int CountWith(const Pm64Boss& p) {
    int n = 0;
    while (n < BOSS_WITH && p.with1[n] > 0) {
        n++;
    }
    return n;
}

/** Those the fight begins with: unit, place beside the lead, and where. */
struct Start {
    int kind, slot;
    Vec3 place;
};
std::vector<Start> GetStart(int fight, const Options& options) {
    const int lead = GetLeadUnit(fight, options.isFirst);
    const Pm64Boss& p = Table(lead);
    const int n = CountWith(p);
    std::vector<Start> start;
    const Vec3 home(n == 0 ? 90.0f : n <= 2 ? 60.0f : 40.0f, p.fly, 0.0f);
    start.push_back({lead, 0, home});
    for (int k = 0; k < n; k++) {
        const int b = p.with1[k] - 1;
        Vec3 place = GetSlotPlace(home, b, k, n);
        int same = 0;
        for (int j = 0; j < k; j++) {
            same += p.with1[j] - 1 == b;
        }
        const Pm64Boss& q = Table(b);
        if (same > 0 && (q.at[0] != 0 || q.at[1] != 0 || q.at[2] != 0)) {
            place.set_x(place.get_x() + 45.0f * same);
        }
        start.push_back({b, k + 1, place});
    }
    return start;
}

void Prepare(int fight, const Options& options) {
    s_Fight = Fight();
    s_Tower = Tower();
    s_Fight.number = fight;
    s_Fight.options = options;
    s_Fight.scale = GetScale(fight, options);
    if (s_Fight.scale > 0) {
        const int gear = std::max<int>(pouch::g_PouchData->bootsLv, pouch::g_PouchData->hammerLv);
        s_Fight.defenceCap = gear > 1 ? std::min(gear, 3) - 1 : 0;
    }
    const std::vector<Start> start = GetStart(fight, options);
    s_Fight.leadHome = start[0].place;
    for (const Start& one : start) {
        s_Fight.coming.push_back({one.kind, one.slot});
    }
    for (Foe& foe : s_Foes) {
        foe = Foe();
    }
    enemy_maker::Arm(nullptr, 0);
    fprintf(stderr, "[linked fight] %s (%d), %s %d%%\n", GetEnglishName(fight), fight, options.isFirst ? "the first meeting," : "scaled to", s_Fight.scale);
}

// ---- Steps: what is done one after another, a frame at a time ----

struct Step {
    std::function<bool(f32 time)> run;  // true: done
    f32 time = 0.0f;
};
std::deque<Step> s_Steps;
std::vector<Step> s_New;  // those that the step which runs now has added: they come before the others
BTLUNIT* s_Acting = nullptr;
bool s_IsOut = false, s_IsMissed = false;  // its attack was countered, or dodged

void Until(std::function<bool(f32)> run) { s_New.push_back({std::move(run)}); }
void Do(std::function<void()> run) {
    Until([run](f32) { run(); return true; });
}
void Wait(f32 frames) {
    Until([frames](f32 time) { return time >= frames; });
}

/** One frame; true when nothing is left to do. */
bool RunSteps() {
    const f32 frames = pouch::g_PouchData->fieldTimeStep;
    bool isFirst = true;
    for (;;) {
        s_Steps.insert(s_Steps.begin(), std::make_move_iterator(s_New.begin()), std::make_move_iterator(s_New.end()));
        s_New.clear();
        if (s_Steps.empty()) {
            return true;
        }
        Step step = std::move(s_Steps.front());
        s_Steps.pop_front();
        step.time += isFirst ? frames : 0.0f;
        isFirst = false;
        if (!step.run(step.time)) {
            s_Steps.insert(s_Steps.begin(), std::make_move_iterator(s_New.begin()), std::make_move_iterator(s_New.end()));
            s_New.clear();
            s_Steps.push_front(std::move(step));
            return false;
        }
    }
}

bool IsThereStill(const BTLUNIT* unit) { return GetFoe(unit) != nullptr && g_BattleWork->m_Units[unit->m_Id] == unit; }

/** From where it is to `to`, `height` over the straight line in the middle. */
void Move(BTLUNIT* unit, const Vec3& to, f32 frames, f32 height = 0.0f) {
    auto from = std::make_shared<Vec3>();
    auto isBegun = std::make_shared<bool>(false);
    Until([=](f32 time) {
        if (!IsThereStill(unit)) {
            return true;
        }
        if (!*isBegun) {
            *isBegun = true;
            *from = unit->m_Position;
        }
        const f32 t = std::clamp(time / std::max(frames, 1.0f), 0.0f, 1.0f);
        unit->m_Position = Vec3(from->get_x() + (to.get_x() - from->get_x()) * t, from->get_y() + (to.get_y() - from->get_y()) * t + 4.0f * height * t * (1.0f - t),
                                from->get_z() + (to.get_z() - from->get_z()) * t);
        return t >= 1.0f;
    });
}
f32 GetWay(const Vec3& a, const Vec3& b) { return sqrtf((a.get_x() - b.get_x()) * (a.get_x() - b.get_x()) + (a.get_z() - b.get_z()) * (a.get_z() - b.get_z())); }

void Look(BTLUNIT* unit, BTLUNIT* other, f32 zoom) {
    Do([=] {
        BattleCamera* const camera = g_BattleWork->m_Camera;
        if (camera->m_PriLimit > BTLCAM_PRI_NORMAL) {
            return;
        }
        camera->setMode(BTLCAM_PRI_NORMAL, unit == nullptr ? BTL_CAMERA_MODE_DEFAULT : other != nullptr ? BTL_CAMERA_MODE_HOMING_2UNIT_MID : BTL_CAMERA_MODE_HOMING_UNIT);
        if (unit == nullptr) {
            return;
        }
        BTLUNIT* const seen[] = {unit, other != nullptr ? other : unit};
        for (int i = 0; i < 2; i++) {
            camera->m_HomingUnit[i] = seen[i]->m_Id;
            camera->m_HomingParts[i] = seen[i]->getBodyParts()->getId();
            camera->m_HomingPos[i] = seen[i]->m_HomePosition;
        }
        camera->m_Zoom = zoom;
    });
}
void LookBack() { Look(nullptr, nullptr, 0.0f); }

void Shake(f32 height, int frames) {
    BattleCamera* const camera = g_BattleWork->m_Camera;
    camera->m_ShakeH0 = height;
    camera->m_ShakeH1 = 0.0f;
    camera->m_ShakeTypeH = 0;
    camera->m_Flags |= CAMERA_FLAG_SHAKE_H;
    camera->m_ShakeFrameH = frames;
    camera->m_ShakeCountH = static_cast<f32>(frames);
}

/** It is over after `frames` at the latest: some of the game's effects go on until they are told to stop. */
void Effect(const char* name, const Vec3& place, f32 size = 1.0f, f32 frames = 240.0f) {
    effect::EffectHandle handle = effect::Entry(g_BattleWork->m_EffectManager, "", name, place * bui::g_DispScale, size, Vec3(0.0f, 0.0f, 0.0f));
    if (effect::Effect* const shown = handle.get()) {
        shown->m_LifeTime = frames;
    }
}
void Puff(const Vec3& place) { Effect("Eff_chNACY_FLD_Smoke", Vec3(place.get_x(), place.get_y() + 12.0f, place.get_z() + 6.0f)); }
Vec3 GetMiddle(const BTLUNIT* unit) {
    return Vec3(unit->m_Position.get_x(), unit->m_Position.get_y() + unit->m_Height * 0.5f, unit->m_Position.get_z() + 6.0f);
}

/** The linked ROM's sound ("SOUND_X", or "SOUND_X|SFX_Y", whose second name is the GameCube game's), else this game's. */
void Sound(BTLUNIT* unit, const char* rom, const char* own) {
    if (rom != nullptr) {
        const std::string name = std::string(rom).substr(0, std::string(rom).find('|'));
        if (name.compare(0, 6, "SOUND_") == 0 && portPm64SfxPlayName(name.c_str(), 100) != 0) {
            return;
        }
    }
    if (rom != nullptr && strncmp(rom, "SFX_BS_", 7) == 0 && portSpmSfxPlay(rom, 100, 64, 1.0f) > 0) {
        return;
    }
    if (own != nullptr && unit != nullptr) {
        unit->playSe(own, 0.0f, 1.0f, 0.0f);
    }
}
const char* const SE_JUMP = "SE_BTL_GDNN_GymnasticFormation_Jump1";
const char* const SE_LAND = "SE_BTL_GDNN_GymnasticFormation_Landing";
const char* const SE_POWER = "SE_EFF_Charge";
const char* const SE_THUNDER = "SE_EFF_Electric";
const char* const SE_MAGIC = "SE_BTL_CMN_Sp_Zubato_Star_Up";
const char* const SE_BLAST = "SE_BTL_BOMB_Fure_Explosion";
const char* const SE_FALL = "SE_BTL_CMN_Sp_Dekaku_Quake_Hit";
const char* const SE_VANISH = "SE_BTL_CMN_Sp_Genki_Vanish";

s32 s_Speaker = 0;
s32 GetSpeaker() {
    as::Context::current()->done();
    return s_Speaker;
}
as::RegisterGlobalFunction s_GetSpeaker("linked_fights", asFUNCTION(GetSpeaker), "as_s32 GetSpeaker()");

/** `unit` null: the words are nobody's on the stage. */
void SayWords(BTLUNIT* unit, const std::string& line, int row, bool isNear);
/** It says something in the battle's window. */
void Say(Foe& foe, unsigned message, int row, bool isNear = true) {
    BTLUNIT* const unit = foe.unit;
    const std::string line = GetLine(GetKind(foe), message);
    if (line.empty()) {
        return;
    }
    SayWords(unit, line, row, isNear);
}
void SayWords(BTLUNIT* unit, const std::string& line, int row, bool isNear) {
    if (isNear) {
        Look(unit, nullptr, 200.0f);
        Wait(30.0f);
    }
    auto context = std::make_shared<as::ContextHandle>();
    Do([=] {
        if (Foe* const speaker = GetFoe(unit)) {
            speaker->row = row;
        }
        static as::ScriptHandle s_Script;
        if (s_Script.get() == nullptr) {
            s_Script = features::LoadScript("paper_cut/linked_fights.as");
        }
        features::SetText("LINKED_FIGHT_LINE", paper_cut::ToGameText(GetWindows(line, 29).c_str()));
        s_Speaker = unit != nullptr ? unit->m_Id : -1;
        if (s_Script.get() != nullptr) {
            *context = as::g_Manager->createNamedContext("linked_fight_line", s_Script, "void linked_fights::Say()", 0, 0, as::CONTEXT_MAIN_THREAD);
        }
        fprintf(stderr, "[linked fight] %d says: %s\n", s_Speaker, line.c_str());
    });
    Until([=](f32) { return !unit::IsEventRunning(*context); });
    Do([=] {
        if (Foe* const speaker = GetFoe(unit)) {
            speaker->row = -1;
        }
    });
    if (isNear) {
        LookBack();
    }
}

/** The Star Beam has failed on Bowser's barrier: the partner who stands beside Mario says so, and the Spirits make it the Peach Beam. */
void PowerUpBeam() {
    // Paper Mario 64's own lines, in its order: Goombario, Kooper, Bombette, Parakarry, Bow, Watt, Sushie, Lakilester. This game's
    // partners say the one of him who is most like them.
    const int LINES = 0x86, SPIRITS = 0xa4;
    static const int OF_PM64[] = {0, 0, 1, 2, 3, 5, 6, 7, 4};
    BTLUNIT* const partner = g_BattleWork->getParty();
    if (partner != nullptr && partner->m_Hp > 0) {
        const s32 party = g_BattleWork->getPartyId(partner->m_Kind);
        const int worn = GetWornPm64(party);
        const int own = party == pouch::PARTY_NOKOTARO  ? 1
                        : party == pouch::PARTY_BARREL  ? 2
                        : party == pouch::PARTY_CLOUD   ? 4
                        : party == pouch::PARTY_VIVIAN  ? 5
                        : party == pouch::PARTY_CHUCHULINA ? 6
                        : party == pouch::PARTY_YOSHI   ? 7
                                                        : 0;
        const std::string line = GetPm64Line(PM64_MSG(0x13, LINES + (worn > 0 && worn <= 8 ? OF_PM64[worn] : own)));
        if (!line.empty()) {
            SayWords(partner, line, -1, true);
        }
    }
    const std::string spirits = GetPm64Line(PM64_MSG(0x13, SPIRITS));
    if (!spirits.empty()) {
        SayWords(nullptr, spirits, -1, false);
    }
    Do([] {
        MakePeachBeam();
        if (BTLUNIT* const mario = g_BattleWork->getMario()) {
            Effect("Eff_CMN_BTL_Levelup_Confetti", GetMiddle(mario));
            Sound(mario, "SOUND_SPIRIT_BEGINS", "SE_BTL_CMN_Sp_Genki_Start");
        }
    });
    SayWords(nullptr, portTrGame("The Star Beam became\nthe Peach Beam!"), -1, false);
}

/** Once in a fight for each kind. */
bool SaysNow(int b, int which) {
    if (s_Fight.said[b] & 1u << which) {
        return false;
    }
    s_Fight.said[b] |= 1u << which;
    return true;
}
enum { SAID_LINE, SAID_START, SAID_LOW, SAID_MOVE, SAID_BOUNCE = SAID_MOVE + MOVES, SAID_BREAK, SAID_HINT };

void Kill(Foe& foe) {
    if (foe.unit == nullptr) {
        return;
    }
    foe.unit->m_Hp = 0;
    foe.unit->clearAllStatus();
    foe.unit->m_Status.m_KoTurn = 1;
    foe.unit->m_UnitFlags |= unit::UNITFLAG_Broken;
    foe.isGone = true;
}

void SetRow(Foe& foe, int row) {
    BTLUNIT* const unit = foe.unit;
    Do([=] {
        if (Foe* const now = GetFoe(unit)) {
            now->row = row;
        }
    });
}

// ---- Who comes in ----

BTLUNIT* Summon(int b, int slot, const Vec3& place) {
    s_Fight.coming.clear();
    s_Fight.coming.push_back({b, slot});
    data::ENTRYUNIT entry = {};
    entry.m_Name = BODY;
    entry.m_Alliance = unit::BTL_BELONG_MONSTER;
    entry.m_AttackPhase = seq::UNITMOVEPHASE_MONSTER;
    entry.m_Position = place;
    BTLUNIT* const unit = unit::BattleUnitEntry(&entry);
    s_Fight.coming.clear();
    return GetFoe(unit) != nullptr ? unit : nullptr;
}

/** From where it starts to its home, as its table says. */
void ComeIn(BTLUNIT* unit, int b, const Vec3& home) {
    const int enter = Table(b).enter;
    Do([=] {
        if (Foe* const foe = GetFoe(unit)) {
            foe->isGone = false;
            unit->m_HomePosition = home;
            unit->m_Position = enter == ENTER_PLACE  ? home
                               : enter == ENTER_DROP ? Vec3(home.get_x(), home.get_y() + 240.0f, home.get_z())
                                                     : Vec3(enter == ENTER_LEFT ? -300.0f : 300.0f, home.get_y(), home.get_z());
            foe->row = enter == ENTER_PLACE ? -1 : enter == ENTER_DROP ? Table(b).jump : Table(b).walk;
            if (enter == ENTER_PLACE) {
                Puff(home);
            }
        }
    });
    if (enter == ENTER_PLACE) {
        Wait(20.0f);
    } else if (enter == ENTER_DROP) {
        Move(unit, home, 30.0f);
        Do([=] {
            Shake(3.0f, 12);
            Sound(unit, Table(b).sounds != nullptr ? Table(b).sounds->land : nullptr, SE_LAND);
        });
    } else {
        Move(unit, home, enter == ENTER_LEFT ? 100.0f : 70.0f);
    }
    Do([=] {
        if (Foe* const foe = GetFoe(unit)) {
            foe->row = -1;
        }
    });
}

bool IsSlotTaken(int b, int slot) {
    for (const Foe* const foe : GetStanding()) {
        if (GetKind(*foe) == b && foe->slot == slot) {
            return true;
        }
    }
    return false;
}

/** The companions that are gone, or those a move names, come in one after another. */
void BringIn(const Pm64Boss& p, const BossMove* m, const Vec3& home) {
    const bool isNamed = m != nullptr && m->unit1 > 0;
    const int count = isNamed ? std::max<int>(m->count, 1) : CountWith(p);
    for (int k = 0; k < count; k++) {
        const int b = (isNamed ? m->unit1 : p.with1[k]) - 1, slot = isNamed ? 16 + k : k + 1;
        if (IsSlotTaken(b, slot)) {
            continue;
        }
        const Vec3 place = GetSlotPlace(home, b, k, count);
        Do([=] {
            if (BTLUNIT* const unit = Summon(b, slot, place)) {
                ComeIn(unit, b, place);
            }
        });
    }
}

// ---- The pick of a move ----

bool IsMate(int b, int k) {
    const Pm64Boss& p = Table(b);
    for (const signed char with : p.with1) {
        if (with > 0 && with - 1 == k) {
            return true;
        }
    }
    for (const BossMove& m : p.moves) {
        if (m.kind == MV_SUMMON && m.unit1 - 1 == k) {
            return true;
        }
    }
    return p.shed1 > 0 && p.shed1 - 1 == k;
}
bool IsClone(int b, int k) {
    for (const BossMove& m : Table(b).moves) {
        if (m.kind == MV_CLONES && m.unit1 - 1 == k) {
            return true;
        }
    }
    return false;
}

enum { COUNT_MATES, COUNT_CLONES, COUNT_KIND };
std::vector<Foe*> FindFoes(const Foe& self, int what, int kind = -1) {
    std::vector<Foe*> found;
    const int b = GetKind(self);
    for (Foe* const foe : GetStanding()) {
        const int k = GetKind(*foe);
        const bool isGang = k == b;  // its own kind (the Tuff Puffs' swarm)
        if (foe != &self && (what == COUNT_KIND ? k == kind : what == COUNT_CLONES ? IsClone(b, k) : IsMate(b, k) || isGang)) {
            found.push_back(foe);
        }
    }
    return found;
}

bool IsMarioFrozen() {
    const BTLUNIT* const mario = GetMario();
    return mario != nullptr && mario->m_Status.m_FreezeTurn > 0;
}

bool FitsNow(const Foe& foe, const BossMove& m) {
    const BTLUNIT* const mario = GetMario();
    switch (m.cond) {
        case C_MATES: return !FindFoes(foe, COUNT_MATES).empty();
        case C_NO_MATES: return FindFoes(foe, COUNT_MATES).empty();
        case C_CLONES: return !FindFoes(foe, COUNT_CLONES).empty();
        case C_NO_CLONES: return FindFoes(foe, COUNT_CLONES).empty();
        case C_FROZEN: return IsMarioFrozen();
        case C_NOT_FROZEN: return !IsMarioFrozen();
        case C_HURT: return foe.unit->m_Hp < foe.unit->m_MaxHp;
        case C_UNIT: return !FindFoes(foe, COUNT_KIND, m.unit1 - 1).empty();
        case C_NO_UNIT: return FindFoes(foe, COUNT_KIND, m.unit1 - 1).empty();
        case C_UNIT_PARTNER: return !FindFoes(foe, COUNT_KIND, m.unit1 - 1).empty() && GetPartner() != nullptr;
        case C_MARIO_HIGH: return mario != nullptr && mario->m_Hp * 100 > mario->m_MaxHp * 40;
        default: return true;
    }
}

bool CanPlay(const Foe& foe, int i) {
    if (i < 0 || i >= MOVES) {
        return false;
    }
    const BossMove& m = Table(foe).moves[i];
    if (IsMoveEnd(m) || (m.uses > 0 && foe.uses[i] >= m.uses) || !FitsNow(foe, m) ||
        (m.cooldown > 0 && foe.uses[i] > 0 && foe.turn - foe.lastTurn[i] <= m.cooldown)) {
        return false;
    }
    const MoveExtra& extra = GetExtra(GetKind(foe), i);
    if (foe.turn < extra.from || (extra.every > 0 && foe.turn % extra.every != 0)) {
        return false;
    }
    switch (m.kind) {
        case MV_SWALLOW: return !FindFoes(foe, COUNT_MATES).empty();
        case MV_BARRIER: return !foe.hasBarrier && foe.turn >= 2;
        case MV_HEAL: return foe.unit->m_Hp < foe.unit->m_MaxHp;
        default: return true;
    }
}

bool IsOwnPhase(const BossMove& m, bool isLow) { return !((m.phase == 1 && isLow) || (m.phase == 2 && !isLow)); }

bool IsDue(const Foe& foe, const BossMove& m) {
    const BTLUNIT* const unit = foe.unit;
    if (m.lead > 0) {
        const BTLUNIT* const mario = GetMario();
        if (mario == nullptr || mario->m_Hp * 100 / mario->m_MaxHp - unit->m_Hp * 100 / unit->m_MaxHp < m.lead) {
            return false;
        }
    }
    if (m.chance == nullptr) {
        return true;
    }
    for (const signed char* c = m.chance; c[0] > 0; c += 2) {
        if (unit->m_Hp * 100 < c[0] * unit->m_MaxHp) {
            return Chance(c[1]);
        }
    }
    return false;
}

int PickByWeight(const Foe& foe, bool isLow) {
    const Pm64Boss& p = Table(foe);
    const auto weigh = [&](int i) {
        const BossMove& m = p.moves[i];
        const bool isIn = CanPlay(foe, i) && IsOwnPhase(m, isLow) && m.phase != 3 && m.weight > 0 &&
                          !(m.kind == MV_HEAL && m.chance == nullptr && m.uses == 0 && foe.unit->m_Hp + m.power > foe.unit->m_MaxHp);
        return isIn ? m.weight : 0;
    };
    int total = 0;
    for (int i = 0; i < MOVES && !IsMoveEnd(p.moves[i]); i++) {
        total += weigh(i);
    }
    int pick = total > 0 ? math::Randi(total) : 0;
    for (int i = 0; i < MOVES && !IsMoveEnd(p.moves[i]); i++) {
        const int weight = weigh(i);
        if (weight > 0 && (pick -= weight) < 0) {
            return i;
        }
    }
    return 0;
}

/** For tests: PCE_LINKED_MOVE "2,5,1" plays these moves in turn, whatever the tables say. */
int GetForcedMove(const Foe& foe) {
    static const std::vector<int> s_Moves = [] {
        std::vector<int> moves;
        for (const char* text = getenv("PCE_LINKED_MOVE"); text != nullptr && *text != '\0'; text = strchr(text, ',') != nullptr ? strchr(text, ',') + 1 : nullptr) {
            moves.push_back(atoi(text) - 1);
        }
        return moves;
    }();
    if (s_Moves.empty() || foe.slot != 0) {
        return -1;
    }
    const int i = s_Moves[(foe.turn - 1) % s_Moves.size()];
    return CanPlay(foe, i) ? i : -1;
}

const int PICK_REST = -1;

bool s_IsPinch = false;

/** From half their HP on Sticker Star's bosses have their other music, as in their own game. */
void PlayPinch() {
    static const char* const SONGS[] = {"BOSS_BATTLE_PINCH", "BOSS_BATTLE_2_PINCH", nullptr, "BOSS_BATTLE_5_PINCH",
                                        "BOSS_BATTLE4_PINCH", "KAMEK_BATTLE_PINCH", "KOOPA_JR_BATTLE_PINCH", "KOOPA_BATTLE2"};
    const int boss = s_Fight.number - FIGHT_SS;
    if (s_IsPinch || boss < 0 || boss >= static_cast<int>(std::size(SONGS)) || SONGS[boss] == nullptr) {
        return;
    }
    s_IsPinch = true;
    portSsMusicOverride((std::string("STRM_BGM_") + SONGS[boss]).c_str(), 1);
    RestartMusic();
}

/** Sets the move that the unit plays now, its power and its hits. */
int Pick(Foe& foe, int first) {
    const Pm64Boss& p = Table(foe);
    const bool isLow = foe.unit->m_Hp * 2 <= foe.unit->m_MaxHp;
    if (isLow) {
        PlayPinch();
    }
    int i = first;
    bool isAhead = i >= 0;
    if (!isAhead && (i = GetForcedMove(foe)) >= 0) {
        isAhead = true;
    }
    for (int k = 0; !isAhead && k < MOVES && !IsMoveEnd(p.moves[k]); k++) {
        const BossMove& m = p.moves[k];
        if (!m.pre || !CanPlay(foe, k) || !IsOwnPhase(m, isLow)) {
            continue;
        }
        const int since = foe.turn - foe.brokeTurn;
        if (m.kind == MV_BARRIER ? foe.uses[k] == 0 || Chance(since <= 2 ? 0 : since == 3 ? 15 : 75) : IsDue(foe, m)) {
            i = k;
            isAhead = true;
        }
    }
    const Cast* const cast = s_Units[GetKind(foe)].cast;
    if (!isAhead && cast != nullptr && cast->isMirror) {
        // The move that Mario used on him last, as he used it; a round in which nobody hit him, he shows off.
        const int seen = foe.seen;
        foe.seen = 0;
        if (seen & 3) {
            i = (seen & 1 ? 0 : 2) + (seen & 4 ? 1 : 0);
        } else {
            i = seen == 0 && foe.turn >= 2 && CanPlay(foe, 5) ? 5 : PickByWeight(foe, isLow);
        }
    } else if (!isAhead) {
        if (foe.forced > 0) {
            i = foe.forced - 1;
            foe.forced = 0;
            if (!IsOwnPhase(p.moves[i], isLow)) {
                i = PickByWeight(foe, isLow);
            }
        } else if (p.order != nullptr && p.order[0] > 0) {
            foe.order = p.order[foe.order] <= 0 ? 0 : foe.order;
            i = p.order[foe.order++] - 1;
        } else {
            i = PickByWeight(foe, isLow);
        }
        for (int k = 0; k < 4 && !CanPlay(foe, i) && p.moves[i].else1 > 0; k++) {
            i = p.moves[i].else1 - 1;
        }
        i = CanPlay(foe, i) ? i : PickByWeight(foe, isLow);
    }
    const BossMove& m = p.moves[i];
    foe.move = i;
    foe.uses[i]++;
    foe.lastTurn[i] = foe.turn;
    if (!isAhead || (s_Units[GetKind(foe)].cast != nullptr && m.next1 > 0)) {
        foe.forced = m.after1 > 0 && m.afterN > 0 && foe.uses[i] >= m.afterN ? m.after1 : m.next1;
    }
    int power = m.ranks != nullptr ? m.ranks[std::clamp(foe.copyRank, 0, 2)] : m.power;
    if (p.tower && s_Tower.isUp) {
        power = static_cast<int>(s_Tower.ids.size());
    } else if (m.byHp & BY_HP_POWER) {
        power = std::max((m.power * foe.unit->m_Hp + foe.unit->m_MaxHp - 1) / foe.unit->m_MaxHp, 1);
    }
    if (m.perMate > 0) {
        power += m.perMate * static_cast<int>(FindFoes(foe, COUNT_MATES).size());
    }
    if (foe.hasBarrier && !m.flat && m.kind < MV_HEAL) {
        power = s_Fight.scale > 0 ? power * 3 / 2 : power * 2;
    }
    if (m.kind == MV_HEAL && s_Fight.scale > 0) {
        power = GetScaled(power * 2 / 5, 1);
    }
    foe.power = power;
    foe.hits = m.hits > 1 ? m.hits : 1;
    if (m.ranks != nullptr && m.rankHits > 0) {
        foe.hits = m.rankHits + std::clamp(foe.copyRank, 0, 2);
    }
    if ((m.byHp & BY_HP_HITS) && m.hits > 1) {
        foe.hits = std::max((m.hits * foe.unit->m_Hp + foe.unit->m_MaxHp - 1) / foe.unit->m_MaxHp, 1);
    }
    fprintf(stderr, "[linked fight] %s turn %d: move %d (kind %d, power %d, %d hits)\n", p.english, foe.turn, i + 1, m.kind, power, foe.hits);
    return i;
}

// ---- Hits ----

/** The weapon of a move, with `power` as that game counts it. */
data::WEAPON* MakeWeapon(const BossMove& m, int power, bool isScaled, const MoveExtra& extra = MoveExtra()) {
    // The Goomba's: its name tells the reactions and the records that an enemy has hit.
    static data::WEAPON s_Weapons[8];
    static unsigned s_Next = 0;
    data::WEAPON& w = s_Weapons[s_Next++ % 8];
    const data::WEAPON* const base = data::GetWeapon("ENEMY_WEAPON_KURIBOO_ZUTSUKI");
    if (base != nullptr) {
        w = *base;
        memset(&w.m_SleepRate, 0, offsetof(data::WEAPON, m_WakeupRate) - offsetof(data::WEAPON, m_SleepRate));
    } else {
        memset(static_cast<void*>(&w), 0, sizeof(w));
        w.m_Name = w.m_MsgName = "linked_fight";
    }
    const bool isTouch = m.kind == MV_JUMP || m.kind == MV_RUSH || m.kind == MV_POUND || m.kind == MV_SLAM;
    w.m_ItemId = "ITEM_NULL";  // (looked up for every status that lands)
    w.m_Accuracy = 100;
    w.m_DamageFunction = "weaponGetPowerDefault";
    std::fill(w.m_RawPower, w.m_RawPower + 8, 0);
    w.m_RawPower[0] = isScaled ? GetPower(power) : power;
    w.m_FPDamageFunction = nullptr;
    w.m_Element = m.element;  // (the same numbers)
    w.m_DamagePattern = 0;
    w.m_CounterAllowed = isTouch ? data::WEAPON_SUPERGUARD_DAMAGE : 0;
    w.m_SpecialFlags = data::WEAPON_SPECIAL_FLAG_BADGE_POWER | data::WEAPON_SPECIAL_FLAG_STATUS_POWER | data::WEAPON_SPECIAL_FLAG_CHARGEABLE |
                       (m.pierce ? data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE : 0);
    w.m_CounterResistFlags = isTouch ? 0 : 0x7ff;
    const int chance = m.statusChance > 0 ? m.statusChance : 100, turns = std::max<int>(m.statusTurns, 1);
    switch (m.status) {
        case ST_FREEZE: w.m_FreezeRate = chance, w.m_FreezeTurn = turns; break;
        case ST_BURN: w.m_FireRate = chance, w.m_FireTurn = turns; break;
        case ST_DIZZY: w.m_GuruguruRate = chance, w.m_GuruguruTurn = turns; break;
        case ST_SLEEP: w.m_SleepRate = chance, w.m_SleepTurn = turns; break;
        case ST_STOP: w.m_StopRate = chance, w.m_StopTurn = turns; break;
        case ST_POISON: w.m_PoisonRate = chance, w.m_PoisonTurnMin = w.m_PoisonTurn = turns, w.m_PoisonStrength = 1; break;
        case ST_SHRINK: w.m_SizeChangeRate = chance, w.m_SizeChangeTurn = turns, w.m_SizeChangeStrength = -2; break;
        case ST_CONFUSE: w.m_KonranRate = chance, w.m_KonranTurn = turns; break;
        default: break;
    }
    if (m.kind == MV_QUAKE && isScaled) {
        w.m_GuruguruRate = std::max(w.m_GuruguruRate, 30);
        w.m_GuruguruTurn = std::max(w.m_GuruguruTurn, 1);
    }
    if (extra.attackDown > 0) {
        w.m_AttackChangeRate = extra.attackDownChance;
        w.m_AttackChangeTurn = 3;
        w.m_AttackChangeStrength = -extra.attackDown;
    }
    return &w;
}

void Hit(BTLUNIT* attacker, BTLUNIT* target, data::WEAPON* weapon, bool isLast) {
    if (target == nullptr || s_IsOut || g_BattleWork->m_Units[target->m_Id] != target) {
        return;
    }
    UNITPARTS* const part = target->getBodyParts();
    const u32 flags = isLast ? BTL_CODE_FLAG_LASTATTACK : 0;
    const s32 check = BattlePreCheckDamage(attacker, target, part, weapon, flags);
    if (check == BTL_CODE_PROPHECY_HIT || check == BTL_CODE_PROPHECY_COUNTER_THORN_FRONT) {
        BattleActionCommandCheckDefence(g_BattleWork->m_AC, target, weapon);
        const s32 before = target->m_Hp, result = BattleCheckDamage(attacker, target, part, weapon, flags);
        s_IsOut = result < 0;
        fprintf(stderr, "[linked fight] %d hits %d for %d (power %d, answer %d)\n", attacker->m_Id, target->m_Id, before - target->m_Hp,
                static_cast<int>(weapon->m_RawPower[0]), result);
        return;
    }
    s_IsMissed = true;
    target->m_DamagePattern = 0;
    if (target->m_DamageEvent.m_Func.getInt() != 0) {
        unit::UnitWork event(target->m_DamageEvent.m_Func);
        target->runDamageEvent(flags | BTL_CODE_FLAG_LASTATTACK | BTL_CODE_AVOID_DODGE, event);
    }
    fprintf(stderr, "[linked fight] %d misses %d (%d)\n", attacker->m_Id, target->m_Id, check);
}

void HitLook(const BossMove& m, BTLUNIT* target) {
    const Vec3 place = GetMiddle(target);
    switch (m.fx) {
        case FX_FIRE_BREATH: case FX_SPIT_FIRE: case FX_FIRE_STREAM: case FX_PETIT: Effect("Eff_CMN_BTL_Hit_Fire", place); break;
        case FX_ICE_BOLT: case FX_ICY_BREATH: case FX_SPIT_BITS:
            Effect("Eff_CMN_BTL_Hit_Ice_Add", place);
            Effect("Eff_CMN_BTL_Hit_Ice", place);
            break;
        case FX_SKY_BOLT: case FX_GROUND_BOLTS: case FX_BULB_BOLT: case FX_ROD_BOLT: case FX_STAFF_BOLT: Effect("Eff_CMN_BTL_Hit_Thunder", place); break;
        case FX_BOMB:
            Effect("Eff_chNACY_FLD_Smoke", place);
            Effect("Eff_CMN_BTL_Hit_Explosion", place);
            break;
        case FX_DEBRIS: case FX_BLOCK:
            Effect("Eff_enBOMHY_BTL_Smoke", Vec3(place.get_x(), 0.0f, place.get_z()));
            Shake(6.0f, 20);
            break;
        case FX_SPELL: Effect("Eff_CMN_GEN_Star_Hit", place); break;
        default: Effect("Eff_CMN_BTL_Hit_Hanyou", place); break;
    }
}

void Throw(Foe& foe, BTLUNIT* target, f32 frames);

bool s_IsForAll = false;  // one blow is hitting everybody
s32 s_Frame = 0;
hud::Updater s_FrameCounter([] { s_Frame++; });

/** All the hits of a move on one target. */
void HitAll(Foe& foe, const BossMove& m, BTLUNIT* target, bool isPartner = false) {
    BTLUNIT* const unit = foe.unit;
    const int count = foe.hits, power = isPartner && m.partner > 0 ? m.partner : foe.power;
    const bool isScaled = s_Units[GetKind(foe)].game == GAME_PM64;
    const MoveExtra& extra = GetExtra(GetKind(foe), std::max(foe.move, 0));
    for (int i = 0; i < count; i++) {
        Do([=, &m, &extra] {
            if (s_IsOut || s_IsMissed) {
                return;
            }
            BTLUNIT* at = target;
            if (extra.isScattered && i > 0) {
                BTLUNIT* const party = GetPartner();
                BTLUNIT* const mario = GetMario();
                at = mario == nullptr || (party != nullptr && Chance(50)) ? party : mario;
                at = at != nullptr ? at : target;
            }
            HitLook(m, at);
            Hit(unit, at, MakeWeapon(m, power + m.rise * i, isScaled, extra), i + 1 == count);
        });
        if (i + 1 < count) {
            Wait(extra.prop != nullptr ? 6.0f : 22.0f);
            if (extra.prop != nullptr) {
                Do([=] { Throw(*GetFoe(unit), target, 20.0f); });
                Wait(20.0f);
            }
        }
    }
}

// ---- The moves ----

struct Prop {
    const char* english;
    int move, row, palette, lift, arc, sprite;
};
const Prop PROPS[] = {{"Tutankoopa", 1, 5, 0, 40, 30, 50}, {"General Guy", 1, 1, 0, 30, 40, 118}, {"Shy Stack", 1, 0, 0, 50, 8, 116}};

void Throw(Foe& foe, BTLUNIT* target, f32 frames) {
    const MoveExtra& extra = GetExtra(GetKind(foe), std::max(foe.move, 0));
    if (extra.prop != nullptr) {
        foe.propFile = extra.prop;
        foe.propName = extra.propAnim;
        foe.propTime = 0.0f;
        foe.propFrames = std::max(frames, 8.0f);
        foe.propFrom = GetMiddle(foe.unit) + Vec3(-foe.unit->m_Width * 0.3f, foe.unit->m_Height * 0.2f, 4.0f);
        foe.propTo = GetMiddle(target);
        foe.propArc = 16.0f;
        return;
    }
    for (const Prop& prop : PROPS) {
        if (prop.move == foe.move + 1 && strcmp(prop.english, Table(foe).english) == 0) {
            foe.propSprite = prop.sprite;
            foe.propFile = nullptr;
            const Pm64Sprite* const sprite = portPm64NpcSprite(prop.sprite);
            if (sprite != nullptr) {
                portPm64AnimStart(&foe.propAnim, sprite, prop.row);
                foe.propTime = 0.0f;
                foe.propFrames = std::max(frames, 8.0f);
                foe.propFrom = Vec3(foe.unit->m_Position.get_x(), foe.unit->m_Position.get_y() + prop.lift, foe.unit->m_Position.get_z() + 2.0f);
                foe.propTo = GetMiddle(target);
                foe.propArc = prop.arc;
            }
        }
    }
}

/** What is seen as a shot lets go; how long it is on its way, in frames. */
f32 GoLook(Foe& foe, const BossMove& m, BTLUNIT* target) {
    BTLUNIT* const unit = foe.unit;
    const Vec3 mouth(unit->m_Position.get_x() - unit->m_Width * 0.4f, unit->m_Position.get_y() + unit->m_Height * 0.6f, unit->m_Position.get_z() + 8.0f);
    const Vec3 aim = target != nullptr ? GetMiddle(target) : Vec3(-80.0f, 20.0f, 0.0f);
    switch (m.fx) {
        case FX_FIRE_BREATH: case FX_FIRE_STREAM: case FX_SPIT_FIRE: case FX_PETIT: {
            // The flames one after another along the way.
            const int count = m.fx == FX_FIRE_BREATH || m.fx == FX_FIRE_STREAM ? 8 : 4;
            for (int i = 1; i <= count; i++) {
                const f32 t = static_cast<f32>(i) / count;
                Do([=] { Effect("Eff_CMN_BTL_Hit_Fire", mouth + (aim - mouth) * t, 0.7f); });
                Wait(5.0f);
            }
            Do([=] { Sound(unit, nullptr, "SE_EFF_Fire"); });
            return 4.0f;
        }
        case FX_ICE_BOLT: case FX_ICY_BREATH:
            for (int i = 1; i <= 6; i++) {
                const f32 t = i / 6.0f;
                Do([=] { Effect("Eff_CMN_BTL_Hit_Ice_Add", mouth + (aim - mouth) * t, 0.7f); });
                Wait(5.0f);
            }
            return 4.0f;
        case FX_HURRICANE:
            for (int i = 0; i < 10; i++) {
                Do([=] {
                    if (i == 0) {
                        Effect("Eff_chCLDA_FLD_Windbreath", mouth, 1.0f, 120.0f);
                    }
                    if (target != nullptr) {
                        Puff(target->m_Position);
                    }
                });
                Wait(12.0f);
            }
            return 1.0f;
        case FX_SPELL:
            for (int i = 1; i <= 6; i++) {
                const f32 t = i / 6.0f;
                Do([=] { Effect("Eff_CMN_BTL_Kirakira_Fake", mouth + (aim - mouth) * t); });
                Wait(4.0f);
            }
            return 2.0f;
        case FX_GROUND_BOLTS:
            for (int i = 0; i < 8; i++) {
                Do([=] {
                    Effect("Eff_CMN_BTL_Hit_Thunder", Vec3(-150.0f + 20.0f * ((i * 5) % 8), 14.0f, 10.0f * (i % 3)));
                    Sound(unit, nullptr, i % 3 == 0 ? SE_THUNDER : nullptr);
                    Shake(4.0f, 8);
                });
                Wait(7.0f);
            }
            return 1.0f;
        case FX_SKY_BOLT: case FX_STAFF_BOLT: case FX_ROD_BOLT: case FX_BULB_BOLT:
            for (int i = 3; i >= 1; i--) {
                Do([=] { Effect("Eff_CMN_BTL_Hit_Thunder", Vec3(aim.get_x(), aim.get_y() + 35.0f * i, aim.get_z())); });
                Wait(3.0f);
            }
            Do([=] { Sound(unit, nullptr, SE_THUNDER); });
            return 2.0f;
        case FX_ROD_WAVE:
            Do([=] {
                Effect("Eff_CMN_BTL_Starpower", GetMiddle(unit), 2.0f);
                Shake(5.0f, 30);
            });
            return 30.0f;
        case FX_DEBRIS: case FX_BLOCK: return 20.0f;
        default: return 30.0f;
    }
}

/** Its strength gathers. */
void Gather(BTLUNIT* unit, f32 frames) {
    Do([=] {
        Effect("Eff_CMN_BTL_Condition_Charge", GetMiddle(unit));
        Sound(unit, nullptr, SE_POWER);
    });
    Wait(frames);
}

void GoHome(Foe& foe) {
    BTLUNIT* const unit = foe.unit;
    const Pm64Boss& p = Table(foe);
    // Countered, its own damage event has it for a while.
    Until([=](f32 time) { return time > 240.0f || !IsThereStill(unit) || !unit::IsEventRunning(unit->m_DamageEventContext); });
    Do([=, &p] {
        Foe* const now = GetFoe(unit);
        if (now == nullptr || !IsStanding(*now)) {
            return;
        }
        const f32 way = GetWay(unit->m_Position, unit->m_HomePosition);
        if (way < 2.0f && fabsf(unit->m_Position.get_y() - unit->m_HomePosition.get_y()) < 2.0f) {
            unit->m_Position = unit->m_HomePosition;
            return;
        }
        now->row = p.walk;
        if (p.hops) {
            const int hops = std::max(static_cast<int>(way / 40.0f), 1);
            const Vec3 from = unit->m_Position;
            for (int i = 1; i <= hops; i++) {
                Move(unit, from + (unit->m_HomePosition - from) * (static_cast<f32>(i) / hops), 14.0f, 12.0f);
            }
        } else {
            Move(unit, unit->m_HomePosition, std::max(way / 6.0f, 12.0f));
        }
        SetRow(*now, -1);
    });
}

/** One target: a leap onto it, a run into it, a blow, or something sent at it from where it stands. */
void Single(Foe& foe, const BossMove& m, BTLUNIT* target) {
    BTLUNIT* const unit = foe.unit;
    const Pm64Boss& p = Table(foe);
    const f32 windup = m.windup > 0 ? 2.0f * m.windup : m.kind == MV_RUSH ? 12.0f : 30.0f;
    Look(unit, target, 250.0f);
    if (m.kind == MV_SWARM) {
        Wait(20.0f);
        SetRow(foe, m.row);
        Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->swarm[0] : nullptr, SE_POWER); });
        Gather(unit, 120.0f);
        SetRow(foe, -1);
        Do([=, &p] {
            GetFoe(unit)->charged = 0;
            Sound(unit, p.sounds != nullptr ? p.sounds->swarm[1] : nullptr, SE_MAGIC);
        });
        const auto spin = [=](f32 share, f32 round) {
            const Vec3 from = GetMiddle(unit), to = GetMiddle(target), at = from + (to - from) * share;
            for (int i = 0; i < 3; i++) {
                const f32 angle = round * 6.2832f + i * 2.0944f;
                Effect("Eff_CMN_BTL_Condition_Yowayowa", Vec3(at.get_x() + 14.0f * cosf(angle), at.get_y() + 8.0f * sinf(angle), at.get_z() + 4.0f), 0.8f);
            }
        };
        for (int i = 1; i <= 16; i++) {
            Do([=] { spin(std::min(i / 6.0f, 1.0f), i / 6.0f); });
            Wait(10.0f);
        }
        HitAll(foe, m, target);
        Wait(30.0f);
        return;
    }
    if (m.kind == MV_SHOT) {
        SetRow(foe, m.row);
        Do([=, &m] {
            Sound(unit, m.wind, nullptr);
            GetFoe(unit)->swell = m.swell;
            if (m.fx == FX_SPELL || m.fx == FX_STAFF_BOLT || m.fx == FX_ROD_BOLT || m.fx == FX_BLOCK || m.fx == FX_BULB_BOLT) {
                Effect("Eff_CMN_BTL_Condition_Charge", GetMiddle(unit));
            }
        });
        Wait(windup);
        if (m.release > 0) {
            SetRow(foe, m.release);
        }
        Wait(GetExtra(GetKind(foe), foe.move).hit);
        Do([=, &m] {
            Foe* const now = GetFoe(unit);
            now->swell = 0;
            Sound(unit, m.go, SE_MAGIC);
            const f32 frames = GoLook(*now, m, target);
            Throw(*now, target, frames);
            Wait(frames);
        });
        HitAll(foe, m, target);
        Wait(20.0f);
        if (m.post > 0) {
            SetRow(foe, m.post);
        }
        Wait(20.0f);
        return;
    }
    // Up to the target.
    const Vec3 aim = target->m_Position;
    const Vec3 near(aim.get_x() + 70.0f, p.fly > 0 ? std::max<f32>(aim.get_y() + 20.0f, 20.0f) : 0.0f, aim.get_z());
    SetRow(foe, p.walk);
    if (p.hops) {
        const int hops = std::max(static_cast<int>(GetWay(unit->m_Position, near) / 30.0f), 1);
        for (int i = 1; i <= hops; i++) {
            Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->jump : nullptr, nullptr); });
            Move(unit, unit->m_Position + (near - unit->m_Position) * (static_cast<f32>(i) / hops), 14.0f, 14.0f);
            Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->land : nullptr, nullptr); });
        }
    } else {
        Move(unit, near, std::max(GetWay(unit->m_Position, near) / 6.0f, 10.0f));
    }
    const Vec3 touch(aim.get_x() + 10.0f, p.fly > 0 ? aim.get_y() + 6.0f : 0.0f, aim.get_z() + 2.0f);
    if (m.kind == MV_POUND) {
        SetRow(foe, m.row);
        Wait(16.0f);
        Do([=, &m] { Sound(unit, m.go, SE_JUMP); });
        SetRow(foe, m.row + 1);
        Wait(40.0f);
        SetRow(foe, m.row + 2);
        Wait(6.0f);
        Do([=, &m] {
            Puff(aim);
            Shake(5.0f, 15);
            Sound(unit, m.sfx, SE_FALL);
        });
        HitAll(foe, m, target);
        Wait(30.0f);
        return;
    }
    if (m.kind == MV_RUSH) {
        SetRow(foe, m.row);
        Do([=, &m] { Sound(unit, m.wind, nullptr); });
        Wait(windup);
        if (m.release > 0) {
            SetRow(foe, m.release);
        }
        Do([=, &m] { Sound(unit, m.go, SE_JUMP); });
        Move(unit, touch, 10.0f);
        Wait(std::max(GetExtra(GetKind(foe), foe.move).hit - 10.0f, 0.0f));
        Do([=, &m] { Sound(unit, m.sfx, nullptr); });
        HitAll(foe, m, target);
        Wait(10.0f);
        if (m.post > 0) {
            SetRow(foe, m.post);
            Wait(10.0f);
        }
        return;
    }
    const bool isSlam = m.kind == MV_SLAM;
    const Vec3 onto(aim.get_x() + 4.0f, aim.get_y() + target->m_Height * 0.7f, aim.get_z() + 2.0f);
    const int up = isSlam && p.rise > 0 ? p.rise : m.row, down = isSlam && p.fall > 0 ? p.fall : m.release > 0 ? m.release : m.row;
    SetRow(foe, p.jump);
    Wait(isSlam ? 16.0f : 10.0f);
    SetRow(foe, up);
    Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->jump : nullptr, SE_JUMP); });
    const f32 frames = isSlam ? 36.0f : 30.0f, height = isSlam ? 110.0f : 50.0f;
    auto from = std::make_shared<Vec3>();
    auto isBegun = std::make_shared<bool>(false);
    Until([=](f32 time) {
        Foe* const now = GetFoe(unit);
        if (now == nullptr) {
            return true;
        }
        if (!*isBegun) {
            *isBegun = true;
            *from = unit->m_Position;
        }
        const f32 t = std::min(time / frames, 1.0f);
        unit->m_Position = *from + (onto - *from) * t + Vec3(0.0f, 4.0f * height * t * (1.0f - t), 0.0f);
        now->row = t > 0.5f ? down : up;
        return t >= 1.0f;
    });
    Do([=, &m] {
        if (isSlam) {
            Shake(6.0f, 24);
            Puff(aim);
        }
        Sound(unit, m.sfx, isSlam ? SE_FALL : nullptr);
    });
    HitAll(foe, m, target);
    if (isSlam && p.land > 0) {
        SetRow(foe, p.land);
    }
    Do([=, &p] {
        if (!s_IsOut && IsThereStill(unit)) {
            Move(unit, Vec3(aim.get_x() + 60.0f, p.fly > 0 ? 20.0f : 0.0f, aim.get_z()), 25.0f, 30.0f);
            Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->land : nullptr, SE_LAND); });
        }
    });
    if (m.post > 0) {
        SetRow(foe, m.post);
    }
    Wait(20.0f);
}

/** Mario and his partner. */
void Everyone(Foe& foe, const BossMove& m) {
    BTLUNIT* const unit = foe.unit;
    const Pm64Boss& p = Table(foe);
    Look(unit, nullptr, 200.0f);
    const f32 hit = GetExtra(GetKind(foe), foe.move).hit;
    if (m.kind == MV_QUAKE && hit > 0.0f) {
        // Its model leaps by itself.
        SetRow(foe, m.row);
        Do([=, &m] { Sound(unit, m.wind, SE_JUMP); });
        Wait(m.windup > 0 ? 2.0f * m.windup : 20.0f);
        SetRow(foe, m.release > 0 ? m.release : m.row);
        Wait(hit);
        Do([=, &m] {
            Shake(6.0f, 30);
            Puff(unit->m_Position);
            Sound(unit, m.sfx, SE_FALL);
        });
    } else if (m.kind == MV_QUAKE) {
        SetRow(foe, p.jump);
        Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->jump : nullptr, SE_JUMP); });
        Move(unit, unit->m_Position, 45.0f, 60.0f);
        SetRow(foe, m.row);
        Do([=, &p, &m] {
            Shake(6.0f, 30);
            Puff(unit->m_Position);
            Sound(unit, m.sfx != nullptr ? m.sfx : p.sounds != nullptr ? p.sounds->land : nullptr, SE_FALL);
        });
    } else {
        SetRow(foe, m.row);
        Do([=, &m] {
            Sound(unit, m.wind, SE_POWER);
            GetFoe(unit)->swell = m.swell;
        });
        Wait(m.windup > 0 ? 2.0f * m.windup : 40.0f);
        if (m.release > 0) {
            SetRow(foe, m.release);
        }
        Do([=, &m] { Sound(unit, m.sfx, SE_MAGIC); });
        Wait(hit);
    }
    LookBack();
    Do([=, &m] {
        Foe* const now = GetFoe(unit);
        now->swell = 0;
        BTLUNIT* const targets[] = {GetMario(), GetPartner()};
        const f32 frames = GoLook(*now, m, targets[0]);
        Wait(m.kind == MV_QUAKE ? 6.0f : frames);
        for (BTLUNIT* const target : targets) {
            const bool isPartner = target != nullptr && target == targets[1];
            if (target == nullptr || (isPartner && m.partner <= 0 && s_Units[GetKind(*now)].game == GAME_PM64 && m.kind != MV_QUAKE)) {
                continue;  // that game's enemies are after Mario alone
            }
            Do([] {
                s_IsMissed = false;
                s_IsForAll = true;
            });
            HitAll(*now, m, target, isPartner);
        }
        Do([] { s_IsForAll = false; });
    });
    Wait(40.0f);
}

/** Its companions fly at the target, one after another; `gang`: they come back. */
void SendMates(Foe& foe, const BossMove& m, BTLUNIT* target) {
    BTLUNIT* const unit = foe.unit;
    std::vector<Foe*> mates = FindFoes(foe, COUNT_MATES);
    Look(unit, target, 300.0f);
    if (m.gang) {
        mates.insert(mates.begin(), &foe);
    } else {
        SetRow(foe, m.row);
        Do([=, &m] { Sound(unit, m.wind, SE_POWER); });
        for (Foe* const mate : mates) {
            Move(mate->unit, GetMiddle(unit), 14.0f);
            Do([mate] { mate->isGone = true; });
        }
        Wait(m.windup > 0 ? 2.0f * m.windup : 30.0f);
    }
    const bool isScaled = s_Units[GetKind(foe)].game == GAME_PM64;
    const int power = foe.power, hits = std::max<int>(m.mateHits, 1);
    const Vec3 aim = GetMiddle(target);
    for (size_t i = 0; i < mates.size(); i++) {
        BTLUNIT* const mate = mates[i]->unit;
        const bool isLast = i + 1 == mates.size();
        Do([=, &m] {
            Foe* const now = GetFoe(mate);
            if (now == nullptr) {
                return;
            }
            now->isGone = false;
            now->skipRound = GetRound();
            now->row = m.gang ? m.row : -1;
            if (!m.gang) {
                mate->m_Position = GetMiddle(unit);
                GetFoe(unit)->row = m.release > 0 ? m.release : m.row;
            }
            Sound(unit, m.go, SE_MAGIC);
        });
        Move(mate, Vec3(aim.get_x() + (m.gang ? 8.0f * (i % 3) : 0.0f), aim.get_y() - 8.0f, aim.get_z() + 2.0f), m.gang ? 18.0f : 14.0f);
        for (int k = 0; k < hits; k++) {
            Do([=, &m] {
                HitLook(m, target);
                Hit(unit, target, MakeWeapon(m, power, isScaled), isLast && k + 1 == hits);
            });
            Wait(16.0f);
        }
        if (!m.gang) {
            Do([=] {
                if (Foe* const now = GetFoe(mate)) {
                    Puff(mate->m_Position);
                    Kill(*now);
                }
            });
        }
    }
    Wait(20.0f);
    if (m.gang) {
        for (Foe* const mate : mates) {
            BTLUNIT* const one = mate->unit;
            Do([=] {
                if (IsThereStill(one)) {
                    Move(one, one->m_HomePosition, 16.0f);
                    SetRow(*GetFoe(one), -1);
                }
            });
        }
    }
}

int GetPartnerCopy(int party) {
    // The partners of the two games that stand for each other.
    static const int COPIES[] = {0, PM64_PARTNER_GOOMBARIO, PM64_PARTNER_KOOPER, PM64_PARTNER_BOMBETTE, PM64_PARTNER_PARAKARRY, PM64_PARTNER_LAKILESTER,
                                 PM64_PARTNER_SUSHIE, PM64_PARTNER_WATT};
    if (party < 1 || party > 7) {
        return 0;
    }
    const int worn = GetWornPm64(party);
    return worn > 0 ? worn : COPIES[party];
}

/** Lee takes the shape of a partner. */
void Copy(Foe& foe, const BossMove& m) {
    BTLUNIT* const party = g_BattleWork->getParty();
    const int out = party != nullptr ? g_BattleWork->getPartyId(party->m_Kind) : 0;
    int now = GetPartnerCopy(out), host = out;
    now = now > 0 ? now : PM64_PARTNER_GOOMBARIO;
    int pick = now;
    if (foe.lastCopy > 0 && (now == foe.lastCopy || (foe.copied & 1u << now) != 0)) {
        std::vector<std::pair<int, int>> others;
        for (int place = 1; place < 8; place++) {
            const int copy = GetPartnerCopy(place);
            if (pouch::g_PouchData->party[place].joined && copy > 0 && copy != now && (foe.copied & 1u << copy) == 0) {
                others.push_back({copy, place});
            }
        }
        if (!others.empty()) {
            std::tie(pick, host) = others[math::Randi(static_cast<s32>(others.size()))];
        } else {
            foe.copied = 0;
        }
    }
    foe.copied |= 1u << pick;
    foe.lastCopy = pick;
    foe.copyRank = host > 0 ? std::clamp<int>(pouch::g_PouchData->party[host].lv, 0, 2) : 0;
    const int b = m.unit1 - 1 + pick - 1;
    foe.form = b;
    SetForm(foe, b, true);
    foe.formLeft = Table(b).copyTurns;
    foe.unit->m_HomePosition.set_y(Table(b).fly);
    Move(foe.unit, foe.unit->m_HomePosition, 30.0f);
}

/** What it does for itself. */
void Itself(Foe& foe, const BossMove& m) {
    BTLUNIT* const unit = foe.unit;
    const Pm64Boss& p = Table(foe);
    const int power = foe.power;
    const auto sound = [&](const char* Pm64BossSounds::*which, const char* own) {
        const char* const rom = p.sounds != nullptr ? p.sounds->*which : nullptr;
        Do([=] { Sound(unit, rom, own); });
    };
    Look(unit, nullptr, 200.0f);
    SetRow(foe, m.row);
    Wait(30.0f);
    switch (m.kind) {
        case MV_HEAL:
            sound(&Pm64BossSounds::heal, nullptr);
            Do([=] { unit::RunRecoverHpEvent(unit, power); });
            Wait(30.0f);
            break;
        case MV_CHARGE:
            sound(&Pm64BossSounds::power, nullptr);
            Gather(unit, 30.0f);
            Do([=] { unit->setStatus(STATUS_CHARGE, 1, power); });
            break;
        case MV_SUMMON:
            sound(&Pm64BossSounds::summon, SE_MAGIC);
            LookBack();
            BringIn(p, &m, unit->m_HomePosition);
            break;
        case MV_CLONES: {
            Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->clones[0] : nullptr, SE_MAGIC); });
            LookBack();
            const int count = std::max<int>(m.count, 1), b = m.unit1 - 1;
            for (int have = static_cast<int>(FindFoes(foe, COUNT_KIND, b).size()); have < count; have++) {
                const Vec3 place(unit->m_HomePosition.get_x() + (have % 2 == 0 ? 55.0f : -55.0f) * (have / 2 + 1), unit->m_HomePosition.get_y(), unit->m_HomePosition.get_z() - 5.0f);
                Do([=] {
                    BTLUNIT* const clone = Summon(b, 48 + have, place);
                    if (clone == nullptr) {
                        return;
                    }
                    clone->m_MaxHp = clone->m_BaseMaxHp = unit->m_MaxHp;
                    clone->setHp(unit->m_Hp);
                    clone->m_Position = unit->m_Position;
                    Move(clone, place, 30.0f);
                });
            }
            Do([=] {
                // They change places, so that nobody knows which is which.
                Foe& self = *GetFoe(unit);
                const std::vector<Foe*> clones = FindFoes(self, COUNT_KIND, b);
                Puff(unit->m_Position);
                if (!self.isPlaced) {
                    self.isPlaced = true;
                    self.place = unit->m_HomePosition;
                }
                const s32 pick = math::Randi(static_cast<s32>(clones.size()) + 1);
                if (pick < static_cast<s32>(clones.size())) {
                    std::swap(unit->m_HomePosition, clones[pick]->unit->m_HomePosition);
                    std::swap(unit->m_Position, clones[pick]->unit->m_Position);
                }
            });
            Wait(20.0f);
            break;
        }
        case MV_SWALLOW: {
            sound(&Pm64BossSounds::inhale, SE_MAGIC);
            const std::vector<Foe*> mates = FindFoes(foe, COUNT_MATES);
            for (Foe* const mate : mates) {
                Move(mate->unit, GetMiddle(unit), 20.0f);
                Do([mate] { Kill(*mate); });
            }
            const int healed = (s_Fight.scale > 0 ? GetScaled(1, 1) : power) * static_cast<int>(mates.size());
            Do([=] { unit::RunRecoverHpEvent(unit, healed); });
            Wait(30.0f);
            break;
        }
        case MV_BARRIER:
            Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->cast[0] : nullptr, SE_POWER); });
            Gather(unit, 130.0f);
            Do([=, &p] {
                Sound(unit, p.sounds != nullptr ? p.sounds->barrier[0] : nullptr, "SE_BTL_CMN_Sp_Dekaku_Star_Grow5");
                Foe& self = *GetFoe(unit);
                self.hasBarrier = true;
                SetDefence(self, 99);
                Effect("Eff_CMN_BTL_Starpower", GetMiddle(unit), 2.0f);
                Shake(4.0f, 20);
            });
            Wait(60.0f);
            break;
        case MV_COPY:
            sound(&Pm64BossSounds::exit, SE_VANISH);
            Do([=, &m] {
                Puff(unit->m_Position);
                Copy(*GetFoe(unit), m);
            });
            Wait(40.0f);
            break;
        case MV_REST: break;
        default:
            if (const MoveExtra& extra = GetExtra(GetKind(foe), foe.move); extra.status != 0) {
                Do([=, &m] { Sound(unit, m.go, SE_POWER); });
                Gather(unit, 40.0f);
                Do([=, &extra] { unit->setStatus(extra.status, extra.statusTurns, extra.statusPower); });
                break;
            }
            sound(&Pm64BossSounds::power, nullptr);
            Gather(unit, 100.0f);
            Move(unit, unit->m_Position, 15.0f, 10.0f);
            Do([=, &m] {
                Foe& self = *GetFoe(unit);
                self.charged = 1;
                ArmHazard(self, m.hazard);
                if (m.hazard & HZ_SHOCK) {
                    Effect("Eff_CMN_BTL_Condition_Spark", GetMiddle(unit));
                }
            });
            break;
    }
    if (m.post > 0) {
        SetRow(foe, m.post);
    }
    Wait(40.0f);
}

// ---- The Koopa Bros.' tower ----

void SayAsTop(bool isTip) {
    Foe* const top = s_Tower.ids.empty() ? nullptr : GetFoe(g_BattleWork->getUnit(s_Tower.ids.back()));
    if (top == nullptr) {
        return;
    }
    bool& hasSaid = isTip ? s_Tower.saidOver : s_Tower.saidBuild;
    if (!hasSaid) {
        hasSaid = true;
        Say(*top, isTip ? Table(*top).tipMsg : Table(*top).buildMsg, Table(*top).talkRow);
    }
}

void Climb(BTLUNIT* unit, int place, f32 x) {
    const Vec3 to(x, place * unit->m_Height * 0.6f, 2.0f * place);
    Do([=] {
        Sound(unit, Table(*GetFoe(unit)).sounds != nullptr ? Table(*GetFoe(unit)).sounds->jump : nullptr, SE_JUMP);
        unit->m_HomePosition = to;
    });
    Move(unit, to, 20.0f, 40.0f);
    Do([=] { Sound(unit, Table(*GetFoe(unit)).sounds != nullptr ? Table(*GetFoe(unit)).sounds->land : nullptr, SE_LAND); });
}

/** Whether the unit attacks this turn. What it does before that is added to the steps. */
bool TowerTurn(Foe& foe) {
    BTLUNIT* const unit = foe.unit;
    if (foe.toppled > 0) {
        if (--foe.toppled == 0) {
            SetDefence(foe, GetDefence(foe.kind));
            Move(unit, unit->m_Position, 16.0f, 14.0f);
        }
        return false;
    }
    if (!Table(foe).tower) {
        return true;
    }
    if (s_Tower.isUp) {
        const int place = FindInTower(foe);
        if (place < 0) {
            s_Tower.ids.push_back(unit->m_Id);
            s_Tower.ground.push_back(unit->m_HomePosition);
            s_Tower.isTipped = false;
            s_Tower.saidOver = false;
            Climb(unit, static_cast<int>(s_Tower.ids.size()) - 1, g_BattleWork->getUnit(s_Tower.ids[0])->m_HomePosition.get_x());
        } else if (place != static_cast<int>(s_Tower.ids.size()) - 1) {
            return false;
        }
        if (s_Tower.spun == GetRound()) {
            return false;
        }
        s_Tower.isTipped = false;
        s_Tower.saidOver = false;
        s_Tower.spun = GetRound();
        return true;
    }
    std::vector<Foe*> standing;
    for (Foe* const other : GetStanding()) {
        if (Table(*other).tower && other->toppled == 0 && other != &foe) {
            standing.push_back(other);
        }
    }
    if (standing.empty()) {
        return true;
    }
    std::reverse(standing.begin(), standing.end());
    standing.push_back(&foe);
    s_Tower.ids.clear();
    s_Tower.ground.clear();
    f32 x = 1000.0f;
    for (const Foe* const other : standing) {
        s_Tower.ids.push_back(other->unit->m_Id);
        s_Tower.ground.push_back(other->unit->m_HomePosition);
        x = std::min(x, other->unit->m_HomePosition.get_x());
    }
    s_Tower.isUp = true;
    s_Tower.isTipped = s_Tower.saidOver = false;
    s_Tower.spun = GetRound();
    for (size_t i = 0; i < standing.size(); i++) {
        Climb(standing[i]->unit, static_cast<int>(i), x);
    }
    SayAsTop(false);
    return true;
}

void Topple() {
    s_Tower.isUp = false;
    s_Tower.isTipped = false;
    s_Tower.isFalling = true;
    for (size_t i = 0; i < s_Tower.ids.size(); i++) {
        if (Foe* const foe = GetFoe(g_BattleWork->getUnit(s_Tower.ids[i]))) {
            foe->toppled = 2;
            foe->hasFallen = true;
            SetDefence(*foe, 0);
            foe->unit->m_HomePosition = s_Tower.ground[i];
        }
    }
}

// ---- A turn ----

/**
 * Whom the attack is for, in the battle's own list: those get ready for it and relax after it. Without this the list still has
 * whom Mario chose last, who may be gone.
 */
void SetTargets(std::initializer_list<BTLUNIT*> units) {
    WeaponTargetWork& work = g_WeaponTargetWork;
    work.m_TargetCount = 0;
    for (BTLUNIT* const unit : units) {
        if (unit == nullptr) {
            continue;
        }
        const s32 i = work.m_TargetCount++;
        UNITPARTS* const part = unit->getBodyParts();
        work.m_Targets[i] = WeaponTarget();
        work.m_Targets[i].m_UnitId = unit->m_Id;
        work.m_Targets[i].m_PartsId = part != nullptr ? part->getId() : 1;
        work.m_Order[i] = i;
    }
    work.m_Current = work.m_Selected = 0;
}

/** Picks a move, or takes the one that is given, and adds its steps. */
void PlayMove(Foe& self, int first) {
    BTLUNIT* const unit = self.unit;
    const Pm64Boss& p = Table(self);
    const int b = GetKind(self);
    const BossMove& m = p.moves[Pick(self, first)];
    if (m.msg != 0 && SaysNow(b, SAID_MOVE + self.move)) {
        Say(self, m.msg, p.talkRow > 0 ? p.talkRow : m.row, !m.offstage);
    }
    if (p.lineMsg != 0 && self.move == p.lineMove - 1 && SaysNow(b, SAID_LINE)) {
        Say(self, p.lineMsg, m.row);
    }
    Do([=, &m] {
        Foe& now = *GetFoe(unit);
        BTLUNIT* target = GetMario();
        if (target == nullptr || (s_Units[GetKind(now)].game != GAME_PM64 && GetPartner() != nullptr && m.kind != MV_SWARM && Chance(30))) {
            target = GetPartner() != nullptr ? GetPartner() : target;
        }
        if (now.charged != 0 && m.kind < MV_HEAL) {
            ArmHazard(now, 0);
        }
        if (m.kind >= MV_HEAL) {
            Itself(now, m);
        } else if (target == nullptr) {
            return;
        } else {
            if (m.kind >= MV_ALL) {
                SetTargets({GetMario(), GetPartner()});
            } else {
                SetTargets({target});
            }
            BattleAttackDeclareAll(unit->m_Id);
            if (m.kind >= MV_ALL) {
                Everyone(now, m);
            } else if (m.hits == BOSS_HITS_MATES) {
                SendMates(now, m, target);
            } else {
                Single(now, m, target);
            }
            Do([=] { BattleAttackEndAll(unit->m_Id); });
        }
        const bool isAttack = m.kind < MV_HEAL;
        Do([=] {
            LookBack();
            if (Foe* const after = GetFoe(unit)) {
                after->charged = isAttack ? 0 : after->charged;
                after->swell = 0;
                GoHome(*after);
            }
        });
    });
}

/** The mirror takes Mario's moves from him as Doopliss does: the light goes over him from below, then he is the copy. */
void Scan(BTLUNIT* unit, BTLUNIT* mario) {
    Look(mario, nullptr, 200.0f);
    Wait(30.0f);
    Do([=] {
        Sound(unit, nullptr, "SE_BTL_RPL_Transform2");
        Effect("Eff_EVT_S4_044_RPL_Scan", mario->m_Position, 1.0f, 90.0f);
    });
    Wait(12.0f);
    Do([=] { Sound(unit, nullptr, "SE_BTL_RPL_Transform1"); });
    Wait(78.0f);
    Do([=] {
        Sound(unit, nullptr, "SE_BTL_RPL_Transform3");
        Effect("Eff_EVT_S4_044_RPL_Scan_Out", mario->m_Position, 1.0f, 60.0f);
    });
    Wait(40.0f);
}

void TakeTurn(Foe& foe) {
    BTLUNIT* const unit = foe.unit;
    foe.turn++;
    foe.move = -1;
    if (foe.skipRound == GetRound() || IsMoveEnd(Table(foe).moves[0])) {
        return;  // it was part of another's move, or has none
    }
    if ((Table(foe).tower || Table(foe).flips) && !TowerTurn(foe)) {
        Wait(10.0f);
        return;
    }
    int first = -1;
    if (foe.form >= 0 && foe.formLeft-- <= 0) {
        // The copy's time is up.
        foe.form = -1;
        const int hp = unit->m_Hp;
        Do([=] {
            Puff(unit->m_Position);
            SetForm(*GetFoe(unit), GetFoe(unit)->kind, true);
            unit->m_Hp = hp;
            unit->m_HomePosition.set_y(Table(*GetFoe(unit)).fly);
        });
        Move(unit, Vec3(unit->m_HomePosition.get_x(), Table(foe.kind).fly, unit->m_HomePosition.get_z()), 30.0f);
        for (int i = 0; i < MOVES && !IsMoveEnd(Table(foe).moves[i]); i++) {
            first = Table(foe).moves[i].phase == 3 ? i : first;
        }
    }
    Do([=] {
        Foe& self = *GetFoe(unit);
        const Pm64Boss& p = Table(self);
        const int b = GetKind(self);
        if (self.turn == 1 && p.startMsg != 0 && SaysNow(b, SAID_START)) {
            if (s_Units[b].cast != nullptr && s_Units[b].cast->isMirror && GetMario() != nullptr) {
                Scan(unit, GetMario());
            }
            Say(self, p.startMsg, p.talkRow > 0 ? p.talkRow : -1);
        } else if (p.lowMsg != 0 && unit->m_Hp * 100 < p.lowAt * unit->m_MaxHp && SaysNow(b, SAID_LOW)) {
            Say(self, p.lowMsg, p.talkRow > 0 ? p.talkRow : -1);
        }
        PlayMove(self, first);
    });
    const Cast* const cast = s_Units[GetKind(foe)].cast;
    if (cast != nullptr && cast->again != 0) {
        Do([=] {
            Foe* const self = GetFoe(unit);
            if (self == nullptr || !IsStanding(*self) || unit->m_Hp * 2 > unit->m_MaxHp) {
                return;
            }
            s_IsOut = s_IsMissed = false;
            PlayMove(*self, cast->again > 0 ? cast->again - 1 : -1);
        });
    }
    Wait(6.0f);
    SetRow(foe, -1);
}

// ---- What follows from hits ----

void Transform(Foe& foe) {
    BTLUNIT* const unit = foe.unit;
    const int b = foe.kind, next = Table(b).spawn1 - 1;
    const Pm64Boss& p = Table(b);
    const Pm64Boss& q = Table(next);
    Look(unit, nullptr, 200.0f);
    SetRow(foe, p.hurt);
    Wait(30.0f);
    if (p.fleeMsg != 0) {
        Say(foe, p.fleeMsg, p.hurt);
    }
    Do([=, &p] { Sound(unit, p.sounds != nullptr ? p.sounds->exit : nullptr, p.exit == EXIT_TRANSFORM ? SE_MAGIC : nullptr); });
    const Vec3 lead = foe.slot > 0 ? s_Fight.leadHome : unit->m_HomePosition;
    const Vec3 home(lead.get_x(), q.fly, lead.get_z());
    if (p.exit == EXIT_FLEE) {
        SetRow(foe, p.walk);
        for (int i = 0; i < 6; i++) {
            Move(unit, Vec3(unit->m_HomePosition.get_x() + 45.0f * (i + 1), p.fly, unit->m_HomePosition.get_z()), 12.0f, p.fly > 0 ? 0.0f : 14.0f);
        }
    } else if (p.exit == EXIT_BEATEN) {
        Move(unit, Vec3(unit->m_HomePosition.get_x() + 12.0f, unit->m_HomePosition.get_y(), unit->m_HomePosition.get_z()), 12.0f, 16.0f);
    }
    Do([=] { Puff(unit->m_Position); });
    if (q.revive == 1) {
        for (Foe* const mate : FindFoes(foe, COUNT_MATES)) {
            Do([mate] {
                Puff(mate->unit->m_Position);
                Kill(*mate);
            });
        }
    }
    Do([=, &q] {
        Foe& self = *GetFoe(unit);
        fprintf(stderr, "[linked fight] %s gives way to %s\n", Table(b).english, q.english);
        self.kind = next;
        self.slot = 0;
        self.isGoing = false;
        self.hitTurns = 0;
        self.turn = 0;
        unit->clearAllStatus();
        SetForm(self, next, s_Units[next].cast != nullptr && s_Units[next].cast->keepsHp);
        LookBack();
        ComeIn(unit, next, home);
        if (q.revive != 0) {
            BringIn(q, nullptr, home);
        }
    });
    Wait(20.0f);
}

/** Adds the steps for what the last act has set off; false: there is nothing. */
bool React() {
    if (s_Tower.isFalling) {
        s_Tower.isFalling = false;
        for (size_t i = 0; i < s_Tower.ids.size(); i++) {
            BTLUNIT* const unit = g_BattleWork->getUnit(s_Tower.ids[i]);
            if (GetFoe(unit) != nullptr) {
                Move(unit, s_Tower.ground[i], 14.0f, 10.0f);
                Do([=] {
                    Puff(unit->m_Position);
                    Shake(3.0f, 8);
                    Sound(unit, nullptr, SE_LAND);
                });
            }
        }
        s_Tower.ids.clear();
        return true;
    }
    if (s_Tower.sayOver) {
        s_Tower.sayOver = false;
        SayAsTop(true);
        return true;
    }
    if (s_Fight.isLeadDown) {
        s_Fight.isLeadDown = false;
        for (Foe* const foe : GetStanding()) {
            Do([foe] {
                Puff(foe->unit->m_Position);
                Kill(*foe);
            });
        }
        Wait(10.0f);
        return true;
    }
    for (Foe& foe : s_Foes) {
        if (foe.unit == nullptr) {
            continue;
        }
        if (g_BattleWork->m_Units[foe.unit->m_Id] != foe.unit) {
            foe = Foe();
            continue;
        }
        foe.hasFallen = false;
        if (foe.isVanishing) {
            foe.isVanishing = false;
            Puff(foe.unit->m_Position);
            Kill(foe);
            Wait(10.0f);
            return true;
        }
        if (!IsStanding(foe)) {
            continue;
        }
        const Pm64Boss& p = Table(foe);
        BTLUNIT* const unit = foe.unit;
        if (foe.isGoing) {
            Transform(foe);
            return true;
        }
        if (foe.hasBroken || foe.hasBounced) {
            const bool isBroken = foe.hasBroken;
            foe.hasBroken = foe.hasBounced = false;
            if (isBroken) {
                Effect("Eff_CMN_BTL_Levelup_Confetti", GetMiddle(unit));
                Sound(unit, nullptr, SE_BLAST);
                Wait(30.0f);
            }
            if (isBroken ? p.breakMsg != 0 && SaysNow(foe.kind, SAID_BREAK) : p.bounceMsg != 0 && SaysNow(foe.kind, SAID_BOUNCE)) {
                Say(foe, isBroken ? p.breakMsg : p.bounceMsg, isBroken ? p.hurt : p.mockRow);
            } else if (!isBroken && p.mockRow > 0) {
                SetRow(foe, p.mockRow);
                Wait(60.0f);
                SetRow(foe, -1);
            }
            if (foe.hasFailedBeam) {
                foe.hasFailedBeam = false;
                PowerUpBeam();
            }
            return true;
        }
        if (foe.isFlipped) {
            foe.isFlipped = false;
            Move(unit, unit->m_HomePosition, 16.0f, 20.0f);
            return true;
        }
        if (foe.isShed) {
            foe.isShed = false;
            const int b = p.shed1 - 1, most = p.shedMax > 0 ? p.shedMax : 4;
            for (int k = 0; b >= 0 && k < most; k++) {
                if (!IsSlotTaken(b, 32 + k)) {
                    const Vec3 place = GetSlotPlace(s_Fight.leadHome, b, k, most);
                    if (BTLUNIT* const piece = Summon(b, 32 + k, place)) {
                        piece->m_Position = GetMiddle(unit);
                        Move(piece, place, 24.0f, 30.0f);
                    }
                    return true;
                }
            }
        }
        const std::vector<Foe*> clones = foe.isPlaced ? FindFoes(foe, COUNT_CLONES) : std::vector<Foe*>();
        if (foe.isPlaced && clones.empty()) {
            foe.isPlaced = false;
            unit->m_HomePosition = foe.place;
            Move(unit, foe.place, 24.0f);
            return true;
        }
    }
    return false;
}

// ---- The pictures ----

int GetShownRow(const Foe& foe) {
    const Pm64Boss& p = Table(foe);
    int row = foe.row;
    const BTLUNIT* const unit = foe.unit;
    if (row < 0) {
        switch (GetDoing(GetBody(foe.unit))) {
            case DOING_HURT: case DOING_DEAD: case DOING_BURN: row = p.hurt; break;
            case DOING_WALK: case DOING_RUN: row = p.walk; break;
            default: row = foe.charged != 0 && p.angry > 0 ? p.angry : p.idle; break;
        }
        const int place = p.tower ? FindInTower(foe) : -1, height = static_cast<int>(s_Tower.ids.size());
        if (foe.toppled > 0 && p.downRow > 0) {
            row = p.downRow;
        } else if (place >= 0 && place == height - 1 && s_Tower.isTipped && p.tipRow > 0) {
            row = p.tipRow;
        } else if (place >= 0 && place < height - 1 && p.crouchRow > 0) {
            row = p.crouchRow;
        }
    }
    if (p.hpRows > 1) {
        const int left = (unit->m_Hp * p.hpRows + unit->m_MaxHp - 1) / std::max(unit->m_MaxHp, 1);
        row += (p.hpRows - std::max(left, 1)) * p.hpStep;
    }
    return row;
}

/** The rows that are drawn together: the row itself, its layers, or the vine under a head. */
void StartAnims(Foe& foe, const Pm64Sprite* sprite, int row) {
    const Pm64Boss& p = Table(foe);
    for (Pm64Anim& anim : foe.anims) {
        anim = {};
    }
    const int count = portPm64SpriteAnimCount(sprite);
    const auto start = [&](int i, int which) {
        if (which >= 0 && which < count) {
            portPm64AnimStart(&foe.anims[i], sprite, which);
        }
    };
    if (p.vineA > 0 && p.vine > 0) {
        start(1, p.vineA - 1);
        start(2, (p.vineB > 0 ? p.vineB : p.vineA) - 1);
    }
    start(0, row);
    for (const signed char* layer = p.layers; layer != nullptr && layer[0] >= 0; layer += 3) {
        if (layer[0] == row) {
            start(1, layer[1]);
            start(2, layer[2]);
        }
    }
}

Pm64Anim Join(const Foe& foe) {
    const Pm64Boss& p = Table(foe);
    Pm64Anim all = {};
    all.sprite = foe.anims[0].sprite;
    const auto add = [&](const Pm64Anim& anim, float lift) {
        for (int i = 0; i < anim.count && all.count < PM64_MAX_PARTS; i++) {
            all.part[all.count] = anim.part[i];
            all.part[all.count++].y += lift;
        }
    };
    if (p.vineA > 0 && p.vine > 0) {
        // Its table counts in that world's lengths, of which a pixel of its sprites is 0.714.
        const float height = p.vine / 0.714f, step = height / 9.0f;
        const int segments = std::min(9, PM64_MAX_PARTS - foe.anims[0].count);
        for (int i = 0; i < segments; i++) {
            add(foe.anims[1 + i % 2], step * i * 9.0f / segments);
        }
        add(foe.anims[0], height);
        return all;
    }
    for (const Pm64Anim& anim : foe.anims) {
        if (anim.sprite != nullptr) {
            add(anim, 0.0f);
        }
    }
    return all;
}

std::shared_ptr<const Picture> GetColored(Pm64Anim anim, int palette) {
    for (int i = 0; palette >= 0 && i < anim.count; i++) {
        anim.part[i].palette = anim.part[i].palette < 0 ? palette : anim.part[i].palette;
    }
    return GetSpritePicture(anim, true);
}

/** What one of the characters' lengths is in the battle's space. */
f32 GetLength(const Foe& foe, wld::base::Model* body) {
    // As long as the body's own is now.
    const float* const across = reinterpret_cast<const float*>(&body->getSrt().m_WorldMatrix._m);
    return sqrtf(across[0] * across[0] + across[1] * across[1] + across[2] * across[2]) / std::max(foe.unit->m_BaseScale.get_x() / foe.baseScale.get_x(), 0.01f);
}

Figure& GetFigure(int b, const char* file) { return s_Units[b].game == GAME_SPM ? Figure::GetSpm(file) : Figure::GetStickerStar(file); }

/** An animation's code in Super Paper Mario: its last letter, number and small letter ("d_luigi_J_1B": J, 1, b). */
bool ReadCode(const char* name, char* letter, int* group, char* sub) {
    const int n = static_cast<int>(strlen(name));
    int j = n;
    while (j > 0 && isalpha(static_cast<unsigned char>(name[j - 1])) && n - j < 2) {
        j--;
    }
    int k = j;
    while (k > 0 && isdigit(static_cast<unsigned char>(name[k - 1]))) {
        k--;
    }
    if (k == j || k < 2 || name[k - 1] != '_' || !isalpha(static_cast<unsigned char>(name[k - 2])) || (k >= 3 && name[k - 3] != '_')) {
        return false;
    }
    *letter = static_cast<char>(toupper(static_cast<unsigned char>(name[k - 2])));
    *group = atoi(name + k);
    *sub = j < n ? static_cast<char>(tolower(static_cast<unsigned char>(name[j]))) : 0;
    return true;
}

/** The first of "A1b|A1|S1" that the model has: a name's end ("A_1B"), or a code. -1: none. */
int FindAnim(Figure& figure, const char* asked) {
    for (const char* at = asked; at != nullptr && *at != '\0'; at = strchr(at, '|') != nullptr ? strchr(at, '|') + 1 : nullptr) {
        const std::string one(at, strcspn(at, "|"));
        const int count = figure.GetAnimCount();
        if (one.find('_') != std::string::npos) {
            for (int i = 0; i < count; i++) {
                const std::string name = figure.GetAnimName(i);
                if (name == one || (name.size() > one.size() && name.compare(name.size() - one.size(), one.size(), one) == 0 && name[name.size() - one.size() - 1] == '_')) {
                    return i;
                }
            }
            continue;
        }
        const char letter = static_cast<char>(toupper(static_cast<unsigned char>(one[0])));
        const int group = atoi(one.c_str() + 1);
        const char sub = isalpha(static_cast<unsigned char>(one.back())) && one.size() > 1 ? one.back() : 0;
        int best = -1, bestRank = 1 << 20;
        for (int i = 0; i < count; i++) {
            char l, u;
            int g;
            if (!ReadCode(figure.GetAnimName(i), &l, &g, &u) || l != letter || (group != 0 && g != group)) {
                continue;
            }
            // The small letter that is asked for, else the nearest before it, else the first.
            const int rank = g * 64 + (u == sub ? 0 : u != 0 && u < sub ? 1 + sub - u : 32 + (u != 0 ? u - 'a' : 0));
            if (rank < bestRank) {
                best = i;
                bestRank = rank;
            }
        }
        if (best >= 0) {
            return best;
        }
    }
    return -1;
}

/** The step of "A_1A@78>A_1B" that plays after so many frames: each has its frames behind the @, the last goes on. */
int FindStep(Figure& figure, const std::string& chain, float time) {
    size_t at = 0;
    for (;;) {
        const size_t end = std::min(chain.find('>', at), chain.size());
        const std::string step = chain.substr(at, end - at);
        const size_t mark = step.find('@');
        const float frames = mark != std::string::npos ? static_cast<float>(atof(step.c_str() + mark + 1)) : 0.0f;
        if (end == chain.size() || time < frames) {
            return FindAnim(figure, step.substr(0, mark).c_str());
        }
        time -= frames;
        at = end + 1;
    }
}

/** A character's heights as he stands: the box in a file knows nothing of its animations, and some raise a body far over it. */
void GetStandingHeights(Figure& figure, int kind, float* bottom, float* top) {
    static std::map<int, std::pair<float, float>> s_Heights;
    auto found = s_Heights.find(kind);
    if (found == s_Heights.end()) {
        figure.GetHeights(std::max(FindAnim(figure, s_Units[kind].cast->anims[Table(kind).idle]), 0), bottom, top);
        if (*top - *bottom < 1.0f) {
            figure.GetHeights(bottom, top);
        }
        found = s_Heights.emplace(kind, std::make_pair(*bottom, *top)).first;
    }
    *bottom = found->second.first;
    *top = found->second.second;
}

void ShowFoe(Foe& foe) {
    BTLUNIT* const unit = foe.unit;
    const Pm64Boss& p = Table(foe);
    wld::base::Model* const body = GetBody(unit);
    f32 size = s_Units[GetKind(foe)].game == GAME_PM64 ? p.scale : 1.0f;
    if (p.shrink > 0) {
        size *= 1.0f - p.shrink / 100.0f * (1.0f - static_cast<f32>(unit->m_Hp) / std::max(unit->m_MaxHp, 1));
    }
    size *= 1.0f + foe.swell / 100.0f;
    static f32 s_Time = 0.0f;
    s_Time += 1.0f / 60.0f;
    if (p.wobble > 0 && foe.row < 0) {
        size *= 1.0f + p.wobble / 100.0f * sinf(s_Time * 3.14f);
    }
    unit->m_BaseScale = foe.isGone ? Vec3(0.001f, 0.001f, 0.001f) : foe.baseScale * size;
    const int row = GetShownRow(foe);
    if (s_Units[GetKind(foe)].game != GAME_PM64) {
        const Cast& cast = *s_Units[GetKind(foe)].cast;
        if (cast.limbCount == 0) {
            foe.limbs.clear();
        }
        if (foe.actor == nullptr) {
            foe.actor = std::make_unique<Actor>(true);
        }
        Figure& figure = GetFigure(GetKind(foe), cast.file);
        View view;
        int anim = -1;
        if (body != nullptr && figure.IsReady()) {
            foe.rowTime = foe.shownKind == GetKind(foe) && foe.shownRow == row ? foe.rowTime + pouch::g_PouchData->fieldTimeStep : 0.0f;
            anim = row >= 0 && row < cast.animCount ? FindStep(figure, cast.anims[row], foe.rowTime) : -1;
            anim = anim < 0 ? FindAnim(figure, cast.anims[p.idle]) : anim;
            anim = std::max(anim, 0);
            // As high as its table says, with what it stands on.
            float bottom, top, reach = 0.0f;
            GetStandingHeights(figure, GetKind(foe), &bottom, &top);
            for (int i = 0; i < cast.limbCount; i++) {
                reach = std::max(reach, cast.limbs[0].y);
            }
            // Its own size beside Mario, unless that is more than the stage has room for.
            const float own = top + reach - bottom;
            view.size = own > p.height * p.scale ? p.height * p.scale / own : 1.0f;
            if (foe.fitted != GetKind(foe)) {
                foe.fitted = GetKind(foe);
                SetSize(foe, p.width * view.size, own * view.size);
                std::vector<std::pair<float, float>> corners;
                figure.GetCorners(std::max(FindAnim(figure, cast.anims[p.idle]), 0), &corners);
                SetContact(foe, corners, view.size, reach * view.size);
                fprintf(stderr, "[linked fight] %s: %.0f high, drawn at %.2f\n", p.english, own, view.size);
                for (int i = 0; getenv("PCE_LINKED_ANIMS") != nullptr && i < figure.GetAnimCount(); i++) {
                    fprintf(stderr, "[linked fight]   %s, %.0f frames\n", figure.GetAnimName(i), figure.GetLength(i));
                }
            }
            view.lift = reach * view.size;
            if (foe.shownKind != GetKind(foe) || foe.shownRow != row) {
                foe.shownKind = GetKind(foe);
                foe.shownRow = row;
                fprintf(stderr, "[linked fight] %s shows %s\n", p.english, figure.GetAnimName(anim));
            }
            if (cast.limbCount > 0) {
                foe.limbs.resize(cast.limbCount);
                foe.limbTime += pouch::g_PouchData->fieldTimeStep;
            }
            for (int i = 1; i < cast.limbCount; i++) {
                const Limb& limb = cast.limbs[i];
                Figure& part = GetFigure(GetKind(foe), limb.file);
                if (!part.IsReady()) {
                    continue;
                }
                if (foe.limbs[i] == nullptr) {
                    foe.limbs[i] = std::make_unique<StandIn>(true);
                }
                View own;
                own.size = limb.size * view.size;
                const int stand = std::max(FindAnim(part, "S1|Z1"), 0);
                const Vec3 at = unit->m_Position + Vec3(limb.x, limb.y, limb.z) * view.size;
                foe.limbs[i]->Stand(body, foe.isGone ? nullptr : part.GetPicture(stand, fmodf(foe.limbTime, std::max(part.GetLength(stand), 1.0f)), own), at * bui::g_DispScale, GetLength(foe, body));
            }
        }
        foe.actor->Update(body, &figure, anim, 1.0f, view);
        return;
    }
    if (foe.stand == nullptr) {
        foe.stand = std::make_unique<StandIn>(true);
    }
    const Pm64Sprite* const sprite = body != nullptr && portPm64Linked() != PM64_NONE ? portPm64NpcSprite(p.sprite) : nullptr;
    if (sprite == nullptr || row < 0 || row >= portPm64SpriteAnimCount(sprite)) {
        foe.stand->Update(body, nullptr);
        return;
    }
    if (foe.shownKind != GetKind(foe) || foe.shownRow != row || foe.generation != portPm64Generation()) {
        foe.shownKind = GetKind(foe);
        foe.shownRow = row;
        foe.generation = portPm64Generation();
        StartAnims(foe, sprite, row);
    } else {
        for (Pm64Anim& anim : foe.anims) {
            if (anim.sprite != nullptr) {
                portPm64AnimStep(&anim, pouch::g_PouchData->fieldTimeStep);
            }
        }
    }
    const int palette = p.chargedPal > 0 && foe.charged != 0 ? p.chargedPal - 1 : p.barrierPal > 0 && foe.hasBarrier && fmodf(s_Time, 0.6f) < 0.12f ? p.barrierPal - 1 : p.palette;
    foe.stand->Update(body, GetColored(Join(foe), palette));
}

void ShowProp(Foe& foe) {
    if (foe.propFrames <= 0.0f) {
        return;
    }
    wld::base::Model* const body = GetBody(foe.unit);
    foe.propTime += pouch::g_PouchData->fieldTimeStep;
    if (foe.prop == nullptr) {
        foe.prop = std::make_unique<StandIn>(true);
    }
    const f32 t = foe.propTime / foe.propFrames;
    if (t >= 1.0f || body == nullptr) {
        foe.propFrames = 0.0f;
        foe.prop->Stand(body, nullptr, Vec3(), 1.0f);
        return;
    }
    const Vec3 at = foe.propFrom + (foe.propTo - foe.propFrom) * t + Vec3(0.0f, 4.0f * foe.propArc * t * (1.0f - t), 0.0f);
    // One of the characters' lengths is as long as the body's own is now.
    const f32 length = GetLength(foe, body);
    if (foe.propFile != nullptr) {
        Figure& figure = GetFigure(GetKind(foe), foe.propFile);
        std::shared_ptr<const Picture> picture;
        if (figure.IsReady()) {
            const int anim = std::max(FindAnim(figure, foe.propName), 0);
            float bottom, top;
            figure.GetHeights(&bottom, &top);
            View view;
            view.size = top - bottom > 28.0f ? 28.0f / (top - bottom) : 1.0f;
            picture = figure.GetPicture(anim, fmodf(foe.propTime, std::max(figure.GetLength(anim), 1.0f)), view);
        }
        foe.prop->Stand(body, picture, (at - Vec3(0.0f, 10.0f, 0.0f)) * bui::g_DispScale, length);
        return;
    }
    portPm64AnimStep(&foe.propAnim, pouch::g_PouchData->fieldTimeStep);
    foe.prop->Stand(body, GetSpritePicture(foe.propAnim), at * bui::g_DispScale, length);
}

AfterWorld s_Show([] {
    const bool isOn = g_BattleWork != nullptr && g_BattleWork->m_Active;
    if (!isOn) {
        if (IsOn()) {
            if (s_Fight.number >= 0) {
                portSsMusicOverride(nullptr, 1);
                portSpmSfxStopLoops();
            }
            s_Fight = Fight();
            s_Tower = Tower();
            s_Steps.clear();
            s_New.clear();
            s_Acting = nullptr;
            for (Foe& foe : s_Foes) {
                foe = Foe();
            }
        }
        return;
    }
    if (!IsOn()) {
        return;
    }
    for (Foe& foe : s_Foes) {
        if (foe.unit == nullptr) {
            continue;
        }
        if (g_BattleWork->m_Units[foe.unit->m_Id] != foe.unit) {
            foe = Foe();
            continue;
        }
        const Pm64Boss& p = Table(foe);
        if (p.douse > 0 && (p.hazard & HZ_FIRE)) {
            // Frozen, its fire is out, and it stays so for a while.
            const bool isFrozen = foe.unit->m_Status.m_FreezeTurn > 0;
            if (isFrozen != foe.isDoused) {
                foe.isDoused = isFrozen;
                ArmHazard(foe, foe.armed);
                if (isFrozen) {
                    foe.unit->m_Status.m_FreezeTurn = std::max<s32>(foe.unit->m_Status.m_FreezeTurn, p.douse);
                }
            }
        }
        ShowFoe(foe);
        ShowProp(foe);
    }
});

// ---- The battle's group ----

const data::BattleGroupData* GetGroups() {
    wld::res::ResElf* const file = data::g_DisposRes.get() != nullptr ? data::g_DisposRes.getAs<wld::res::ResElf>() : nullptr;
    return file != nullptr ? static_cast<const data::BattleGroupData*>(file->m_File->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
}

/** Where each is fought: an area whose stage is like his own place. */
const char* GetArea(int fight) {
    static const char* const PM64[] = {"hei", "gon", "gon", "jin", "tou", "muj", "win", "bom", "las", "las", "gon"};
    static const char* const SPM[] = {"tik", "gon", "eki", "win", "tou", "las", "bom", "las", "aji"};
    static const char* const SS[] = {"hei", "gon", "muj", "win", "bom", "jin", "tou", "las"};
    if (fight < PM64_FIGHTS) {
        return PM64[fight];
    }
    if (fight >= FIGHT_SS) {
        return SS[std::min(fight - FIGHT_SS, 7)];
    }
    return fight >= FIGHT_SPM ? SPM[std::min(fight - FIGHT_SPM, 8)] : "tou";
}

}  // namespace

bool IsThere(int fight) {
    if (GetUnitOf(fight) < 0) {
        return false;
    }
    switch (s_Units[GetUnitOf(fight)].game) {
        case GAME_PM64: return portPm64Linked() != PM64_NONE;
        case GAME_SPM: return portSpmLinked() != 0;
        default: return portSsLinked() != 0;
    }
}

const char* GetEnglishName(int fight) {
    if (fight == PM64_FIGHT_KOOPA_BROS_REMATCH) {
        return "Koopa Bros. (rematch)";
    }
    if (fight == PM64_FIGHT_KOOPA_BROS) {
        return "Koopa Bros.";
    }
    const int b = GetUnitOf(fight);
    return b < 0 ? "" : s_Units[b].game == GAME_PM64 ? s_Units[b].boss.english : s_Units[b].cast->name;
}
std::string GetName(int fight) {
    const int b = GetUnitOf(fight);
    // (that game has a name for each of the four Koopa Bros. and none for all)
    return b < 0 ? "" : b == GetUnitOf(PM64_FIGHT_KOOPA_BROS) ? portTr(GetEnglishName(fight)) : GetUnitName(b);
}
int GetHp(int fight, const Options& options) {
    const int b = GetUnitOf(fight);
    return b < 0 ? 0 : GetUnitHp(options.isFirst && Table(b).early1 > 0 ? Table(b).early1 - 1 : b, GetScale(fight, options));
}
const Pm64Boss* GetLead(int fight, bool isFirst) {
    const int b = GetUnitOf(fight);
    return b < 0 ? nullptr : &Table(isFirst && Table(b).early1 > 0 ? Table(b).early1 - 1 : b);
}
const Cast* GetCast(int fight) {
    const int b = GetUnitOf(fight);
    return b < 0 ? nullptr : s_Units[b].cast;
}
/** The word of the player's file that says so. */
std::string GetTattledWord(int fight) { return "tattled_" + std::to_string(fight); }
bool IsTattled(int fight) { return linked::GetKept(GetTattledWord(fight)) != 0; }
bool PutBossOnIcon(::gfx::models::DefaultObj* icon, int fight) {
    const int b = GetUnitOf(fight);
    const Cast* const cast = b < 0 ? nullptr : s_Units[b].cast;
    if (cast == nullptr || !IsThere(fight)) {
        return false;
    }
    Figure& figure = s_Units[b].game == GAME_SPM ? Figure::GetSpm(cast->file) : Figure::GetStickerStar(cast->file);
    return figure.IsReady() && PutFigureOnIcon(icon, figure, FindAnim(figure, cast->anims[Table(b).idle]));
}
const Pm64Boss* GetPm64Unit(int i) {
    MakeTables();
    return i >= 0 && i < static_cast<int>(s_Units.size()) && s_Units[i].game == GAME_PM64 ? &s_Units[i].boss : nullptr;
}
std::string GetBattleName(int fight, const Options& options) {
    return std::string(GetArea(fight)) + "_linked_" + std::to_string(fight) + (options.isFirst ? "e" : "") + (options.isScaled ? "s" : "");
}
int GetFightOf(const char* battle) {
    const char* const at = battle != nullptr ? strstr(battle, "_linked_") : nullptr;
    const int fight = at != nullptr ? atoi(at + 8) : -1;
    return GetUnitOf(fight) >= 0 ? fight : -1;
}
int GetCurrent() { return s_Fight.number; }
bool IsGuest(const BTLUNIT* unit) { return s_Fight.isGuests && GetFoe(unit) != nullptr; }
std::string GetPageOf(const BTLUNIT* unit) {
    const Foe* const foe = GetFoe(unit);
    if (foe == nullptr || s_Fight.isGuests) {
        return std::string();
    }
    return s_Units[foe->kind].game == GAME_PM64 ? linked::GetBossPage(Table(foe->kind)) : "BOSS_" + std::to_string(GetCurrent());
}

std::string GetText(const char* tag) { return FindText(tag); }

void SetLossFinal(bool isFinal) { s_IsLossFinal = isFinal; }

bool HasBarrier() {
    if (s_Fight.number < 0 || g_BattleWork == nullptr) {
        return false;
    }
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        const Foe* const foe = unit != nullptr && unit->m_Hp > 0 ? GetFoe(unit) : nullptr;
        if (foe != nullptr && foe->hasBarrier) {
            return true;
        }
    }
    return false;
}

bool BeamBarriers(bool isPeach) {
    if (s_Fight.number < 0) {
        return true;
    }
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        Foe* const foe = unit != nullptr && unit->m_Hp > 0 ? GetFoe(unit) : nullptr;
        if (foe == nullptr || !foe->hasBarrier) {
            continue;
        }
        if (!isPeach) {
            foe->hasBounced = foe->hasFailedBeam = true;
            return false;
        }
        foe->hasBarrier = foe->hasBounced = false;
        foe->hasBroken = true;
        foe->brokeTurn = foe->turn;
        SetDefence(*foe, GetDefence(GetKind(*foe)));
    }
    return true;
}

struct Portrait::State {
    Foe foe;  // one that has no unit: only what is drawn of it
    std::unique_ptr<StandIn> stand;
    std::unique_ptr<Actor> actor;
    float size = 1.0f, top = 0.0f;
};
Portrait::Portrait(int fight, bool isFirst, float size) : m_State(new State) {
    m_State->foe.kind = GetLeadUnit(fight, isFirst);
    m_State->size = size;
}
Portrait::~Portrait() = default;
float Portrait::GetTop() const { return m_State->top; }
void Portrait::Update(wld::base::Model* character) {
    Foe& foe = m_State->foe;
    m_State->top = 0.0f;
    if (foe.kind < 0) {
        return;
    }
    const Pm64Boss& p = Table(foe);
    const Unit& unit = s_Units[foe.kind];
    if (unit.game != GAME_PM64) {
        if (m_State->actor == nullptr) {
            m_State->actor = std::make_unique<Actor>(false);
        }
        Figure& figure = GetFigure(foe.kind, unit.cast->file);
        View view;
        int anim = -1;
        if (character != nullptr && figure.IsReady()) {
            anim = std::max(FindAnim(figure, unit.cast->anims[p.idle]), 0);
            float bottom, top;
            GetStandingHeights(figure, foe.kind, &bottom, &top);
            view.size = (top - bottom > p.height ? p.height / (top - bottom) : 1.0f) * m_State->size;
            if (const std::shared_ptr<const Picture> shown = figure.GetPicture(anim, 0.0f, view)) {
                m_State->top = shown->top;
            }
        }
        m_State->actor->Update(character, &figure, anim, 1.0f, view);
        return;
    }
    if (m_State->stand == nullptr) {
        m_State->stand = std::make_unique<StandIn>(false);
    }
    const Pm64Sprite* const sprite = character != nullptr && portPm64Linked() != PM64_NONE ? portPm64NpcSprite(p.sprite) : nullptr;
    if (sprite == nullptr || p.idle >= portPm64SpriteAnimCount(sprite)) {
        m_State->stand->Update(character, nullptr);
        return;
    }
    if (foe.shownRow != p.idle || foe.generation != portPm64Generation()) {
        foe.shownRow = p.idle;
        foe.generation = portPm64Generation();
        StartAnims(foe, sprite, p.idle);
    } else {
        for (Pm64Anim& anim : foe.anims) {
            if (anim.sprite != nullptr) {
                portPm64AnimStep(&anim, pouch::g_PouchData->fieldTimeStep);
            }
        }
    }
    const std::shared_ptr<const Picture> shown = GetColored(Join(foe), p.palette);
    m_State->top = shown != nullptr ? shown->top : 0.0f;
    m_State->stand->Update(character, shown);
}

std::string FindSong(const char* track) {
    // (asked for as the battle is being set up: s_IdFight is it already)
    const Cast* const cast = GetCast(s_Fight.number >= 0 ? s_Fight.number : s_IdFight);
    const bool isBattle = g_BattleWork != nullptr && (g_BattleWork->m_Active || s_Fight.number >= 0);
    if (!isBattle || cast == nullptr || cast->song == nullptr || strcmp(track, PM64_BOSS_TRACK) != 0) {
        return "";
    }
    const bool isSpm = s_Units[GetUnitOf(s_Fight.number >= 0 ? s_Fight.number : s_IdFight)].game == GAME_SPM;
    const int count = isSpm ? portSpmFileCount() : 0;
    for (int i = 0; i < count; i++) {
        const std::string path = portSpmFilePath(i);
        const size_t slash = path.find_last_of('/');
        const std::string name = path.substr(slash == std::string::npos ? 0 : slash + 1);
        if (name.compare(0, strlen(cast->song), cast->song) == 0 && name.size() > 6 && name.compare(name.size() - 6, 6, ".brstm") == 0) {
            const std::string yours = FindYoursForSpm(path);
            return yours.empty() ? "spm:" + path : yours;
        }
    }
    return "";
}

namespace {

/** The streams of the battle that is on. Added before linked_music.cpp's finder, so that a boss's own theme comes first. */
bool FindStream(const std::string& stream, pce::audio::MusicReplacement* replacement) {
    if (s_Fight.number < 0 && s_IdFight < 0) {
        return false;
    }
    const size_t slash = stream.find_last_of("/\\");
    std::string name = stream.substr(slash == std::string::npos ? 0 : slash + 1);
    name = name.substr(0, name.find('.'));
    const auto strip = [&name](const std::string& end) {
        const bool has = name.size() > end.size() && name.compare(name.size() - end.size(), end.size(), end) == 0;
        name.resize(name.size() - (has ? end.size() : 0));
        return has;
    };
    strip("_opus");
    if (name.compare(0, 8, "BGM_BTL_") != 0) {
        return false;
    }
    bool isOpening = false;
    for (const char* end : {"_Intro_Enemy", "_Intro_Mario", "_intro_enemy", "_intro_mario", "_Intro", "_intro"}) {
        isOpening = isOpening || strip(end);
    }
    const char* const track = GetTrackOf(name, "");
    const std::string song = track != nullptr ? FindSong(track) : "";
    if (song.empty()) {
        return false;
    }
    replacement->path = isOpening ? "silence:" : song;
    replacement->loopStart = replacement->loopEnd = 0;
    return true;
}
const bool s_IsFinder = (pce::audio::AddMusicFinder(FindStream), true);

}  // namespace

}  // namespace fights
}  // namespace linked

using namespace linked::fights;

const wld::btl::data::BattleGroupData* pce_FindLinkedGroup(const char* id) {
    const int fight = GetFightOf(id);
    if (fight < 0 || !IsThere(fight)) {
        return nullptr;
    }
    const data::BattleGroupData* base = nullptr;
    for (const data::BattleGroupData* group = GetGroups(); group != nullptr && group->name != nullptr; group++) {
        if (group->unitNum > 0 && (base == nullptr || (base->flags != 0 && group->flags == 0))) {
            base = group;
        }
    }
    if (base == nullptr) {
        fprintf(stderr, "[linked fight] no stage for %s\n", id);
        return nullptr;
    }
    // This game's name for PM64_BOSS_TRACK, which the linked games' songs take the place of.
    static const char SONG[] = "BGM_BTL_MiddleBoss";
    const std::string text = id;
    if (fight >= FIGHT_DOJO) {
        portDiscoverUsed(fight >= FIGHT_SS ? "ss_bosses" : fight >= FIGHT_SPM ? "spm_bosses" : "pm64_dojo");
    }
    s_IdFight = fight;
    s_IdOptions.isFirst = text.find('e', text.find("_linked_") + 8) != std::string::npos;
    s_IdOptions.isScaled = text.back() == 's';
    s_Id = id;
    static data::ENTRYUNIT s_Entries[8];
    static data::BattleGroupData s_Group;
    static std::string s_Name;
    memset(static_cast<void*>(s_Entries), 0, sizeof(s_Entries));
    s32 count = 0;
    for (const Start& start : GetStart(fight, s_IdOptions)) {
        data::ENTRYUNIT& entry = s_Entries[count++];
        entry.m_Name = BODY;
        entry.m_Alliance = unit::BTL_BELONG_MONSTER;
        entry.m_AttackPhase = seq::UNITMOVEPHASE_MONSTER;
        entry.m_Position = start.place;
    }
    s_Name = id;
    s_Group = *base;
    s_Group.name = s_Name.c_str();
    s_Group.unitNum = count;
    s_Group.units = reinterpret_cast<const data::BattleGroupData::Unit*>(s_Entries);
    s_Group.flags |= BATTLESET_FLAG_BOSS | BATTLESET_FLAG_NO_POSSESSION_ITEM;
    s_Group.setItem = "ITEM_NULL";  // (as the game writes it for none)
    fprintf(stderr, "[linked fight] on the stage of %s, to %s\n", base->name, SONG);
    s_Group.bgm = SONG;
    const Pm64Boss* const lead = GetLead(fight);
    portPm64MusicBossSong(fight < FIGHT_SPM && lead->song > 0 ? lead->song : -1);
    portSsMusicOverride(fight >= FIGHT_SS ? GetCast(fight)->song : nullptr, 1);
    s_IsPinch = false;
    return &s_Group;
}

void pce_LinkedFightEnters(BTLUNIT* unit) {
    if (unit == nullptr || unit->m_Belong != unit::BTL_BELONG_MONSTER || pouch::g_PouchData == nullptr) {
        return;
    }
    const FieldBattleInfo* const info = g_BattleWork->m_FieldBattleInfo;
    const auto* const group = info != nullptr && info->m_SetData != nullptr ? reinterpret_cast<const data::BattleGroupData*>(info->m_SetData->m_Group) : nullptr;
    if (group == nullptr || group->name == nullptr || s_Id != group->name) {
        return;
    }
    if (s_Fight.coming.empty()) {
        // The first of a battle, or of the same one fought again.
        Prepare(s_IdFight, s_IdOptions);
        if (s_IsLossFinal) {
            g_BattleWork->m_FieldBattleInfo->m_SetData->m_Flags &= ~BATTLESET_FLAG_LOSS_ALLOWED;
        }
    }
    const std::pair<int, int> one = s_Fight.coming.front();
    s_Fight.coming.pop_front();
    Enter(unit, one.first, one.second);
}

void pce_LinkedGuestEnters(BTLUNIT* unit) {
    int scale;
    const char* const english = unit != nullptr && s_Fight.number < 0 ? linked::GetNewcomerOf(unit, &scale) : nullptr;
    if (english == nullptr) {
        return;
    }
    MakeTables();
    for (int b = s_StoryFoes; b < s_StoryFoesEnd; b++) {
        if (strcmp(s_Units[b].boss.english, english) == 0) {
            EnterGuest(unit, b, scale);
            return;
        }
    }
}

bool pce_LinkedFightActs(BTLUNIT* unit) {
    Foe* const foe = GetFoe(unit);
    if (foe == nullptr || !IsOn()) {
        return false;
    }
    if (foe->guestScale > 0) {
        s_Fight.scale = foe->guestScale;
    }
    if (s_Acting != unit) {
        const unit::UnitStatus& status = unit->m_Status;
        const bool isStopped = status.m_SleepTurn != 0 || status.m_StopTurn != 0 || status.m_FreezeTurn != 0 || !IsStanding(*foe);
        s_Acting = unit;
        s_IsOut = s_IsMissed = false;
        s_Steps.clear();
        s_New.clear();
        g_BattleWork->m_UIManager->getUI<bui::UIAC>()->m_AddAudience = true;
        g_BattleWork->m_BattleFlags |= BATTLE_FLAG_GUARD;
        ACWork* const ac = g_BattleWork->m_AC;
        ac->m_ResultACDefence = 0;
        ac->m_GuardInputCount = 0;
        ac->m_GuardInputTime = 0;
        memset(&ac->m_GuardInput, 0, sizeof(ac->m_GuardInput));
        if (!isStopped) {
            unit->m_AttackCount++;
            if (unit->m_WaitEventContext.get() != nullptr) {
                as::g_Manager->stopContext(unit->m_WaitEventContext, true);
                unit->m_WaitEventContext = as::ContextHandle();
            }
            TakeTurn(*foe);
        }
    }
    if (!RunSteps()) {
        return true;
    }
    s_Acting = nullptr;
    if (IsThereStill(unit) && IsStanding(*GetFoe(unit))) {
        unit->m_Position = unit->m_HomePosition;
        unit::ChangeStayPose(unit->m_Id);
        if (unit->m_WaitEvent.m_Func.m_Type == unit::UNITWORK_STRING) {
            unit->startWaitEvent();
        }
    }
    g_BattleWork->m_Command->m_ActWaitTime = 4.0f;
    g_BattleWork->m_SeqAct = BTLSEQ_ACT_ATTACK_WAIT;
    return true;
}

bool pce_LinkedFightIsBusy() {
    if (!IsOn() || s_Acting != nullptr) {
        return false;
    }
    if (s_Steps.empty() && s_New.empty() && !React()) {
        return false;
    }
    return !RunSteps() || React();
}

s32 pce_LinkedFightDamage(BTLUNIT* target, s32 damage, u32* result, u32 specialFlags) {
    Foe* const foe = GetFoe(target);
    if (foe == nullptr || !IsOn()) {
        return damage;
    }
    const auto nothing = [&] {
        *result = (*result & ~(0xffu | BTL_CODE_FLAG_FATAL | BTL_CODE_FLAG_FATAL_UNDEAD)) | BTL_CODE_DMG_NOTHING;
        return 0;
    };
    const Pm64Boss& p = Table(*foe);
    if (const Cast* const cast = s_Units[GetKind(*foe)].cast; cast != nullptr && cast->isMirror) {
        const data::WEAPON* const weapon = target->m_DamageWeaponId.empty() ? nullptr : data::GetWeapon(target->m_DamageWeaponId.c_str());
        const std::string name = weapon != nullptr ? target->m_DamageWeaponId.c_str() : "";
        const int kind = name.find("JUMP") != std::string::npos ? 1 : name.find("HAMMER") != std::string::npos ? 2 : 8;
        foe->seen = kind | (kind < 8 && weapon->m_ItemValue > 0 ? 4 : 0);
    }
    if (p.illusory) {
        foe->isVanishing = true;
        return nothing();
    }
    if (p.tower && FindInTower(*foe) >= 0) {
        if (!s_Tower.isTipped) {
            s_Tower.isTipped = true;
            s_Tower.sayOver = !s_Tower.saidOver;
        } else {
            Topple();
        }
        return nothing();
    }
    if (foe->hasFallen) {
        return nothing();  // the rest of the act that brought the tower down
    }
    if (foe->hasBarrier) {
        const data::WEAPON* const weapon = target->m_DamageWeaponId.empty() ? nullptr : data::GetWeapon(target->m_DamageWeaponId.c_str());
        if ((weapon != nullptr && weapon->m_SpCost > 0) || pce::own_moves::GetPlayedStars() > 0) {
            foe->hasBarrier = false;
            foe->hasBroken = true;
            foe->brokeTurn = foe->turn;
            SetDefence(*foe, GetDefence(GetKind(*foe)));
        } else {
            foe->hasBounced = true;
        }
        return nothing();
    }
    if ((p.tower || p.flips) && foe->toppled == 0 && (specialFlags & data::WEAPON_SPECIAL_FLAG_TURN) != 0) {
        foe->isFlipped = true;
        foe->toppled = p.flips > 0 ? p.flips : 2;
        SetDefence(*foe, 0);
    }
    if (damage <= 0) {
        return damage;
    }
    // Those that he had made of himself are gone with the first hit on him.
    for (Foe* const clone : FindFoes(*foe, COUNT_CLONES)) {
        clone->isVanishing = Table(*clone).illusory;
    }
    foe->isShed = p.shed1 > 0;
    if (p.spawn1 <= 0) {
        if (damage >= target->m_Hp && foe->slot == 0 && !p.tower) {
            s_Fight.isLeadDown = true;
        }
        return damage;
    }
    if (foe->isGoing) {
        return nothing();
    }
    const int at = p.phaseAt == 0 ? 10 : p.phaseAt;
    bool isOver = at < 0 ? damage >= target->m_Hp : (target->m_Hp - damage) * 100 <= at * target->m_MaxHp;
    if (p.leaveHits > 0) {
        if (foe->lastHitTurn != GetRound()) {
            foe->lastHitTurn = GetRound();
            foe->hitTurns++;
        }
        isOver = isOver || foe->hitTurns >= p.leaveHits;
    }
    if (isOver && p.exit == EXIT_BEATEN) {
        // A wave: the next one comes with its last.
        for (const Foe* const other : GetStanding()) {
            if (other != foe && Table(*other).spawn1 == p.spawn1 && !other->isGoing) {
                return damage;
            }
        }
    }
    if (isOver) {
        damage = std::min<s32>(damage, target->m_Hp - 1);
        foe->isGoing = true;
        *result &= ~(BTL_CODE_FLAG_FATAL | BTL_CODE_FLAG_FATAL_UNDEAD);
    }
    return damage;
}

const char* pce_LinkedFightTattle(const BTLUNIT* unit, const char* label) {
    static std::string s_Label;
    const Foe* const foe = GetFoe(unit);
    if (foe == nullptr || !IsOn() || foe->guestScale > 0) {
        return label;
    }
    SetTattle(GetKind(*foe), unit->m_MaxHp);
    s_Label = GetLabel(GetKind(*foe)) + "_TATTLE";
    return s_Label.c_str();
}

/** One blow at everybody has one sound of a guard: two at once would be too loud, on top of the blow's own. */
bool pce_HasGuardSound(s32 type) {
    static std::map<s32, s32> s_Last;
    const auto last = s_Last.find(type);
    const bool isSecond = s_IsForAll && last != s_Last.end() && s_Frame - last->second < 5;
    if (!isSecond) {
        s_Last[type] = s_Frame;
    }
    return !isSecond;
}

/** The card has the picture and the numbers of this game's enemy, which would be wrong for one of a linked game's. */
bool pce_HasNoTattleCard(const BTLUNIT* unit) { return unit != nullptr && (GetFoe(unit) != nullptr || linked::IsCousin(unit)); }

bool pce_LinkedFightTattled(BTLUNIT* unit) {
    const Foe* const foe = GetFoe(unit);
    if (foe == nullptr || !IsOn() || foe->guestScale > 0) {
        return false;
    }
    if (s_Units[foe->kind].game == GAME_PM64) {
        linked::SetBossTattled(Table(foe->kind), true);
    } else if (GetCurrent() >= 0) {
        linked::Keep(GetTattledWord(GetCurrent()), 1);
    }
    return true;
}
