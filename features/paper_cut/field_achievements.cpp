// What Paper Cut's achievements, lifetime stats and Journal ask of this game (port/achievements_game.h, stats_game.h,
// gameplus.h): the file's flags and pouch read, and the field and the battles watched for the counters.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>

#include "achievements/achievements.h"
#include "brothers/brothers.h"
#include "controllers_item_wheel.h"
#include "field_game.h"
#include "field_numbers.h"
#include "field_scenes.h"
#include "fights_recap.h"
#include "linked_items.h"
#include "linked_logs/linked_logs.h"
#include "linked_members.h"
#include "online/online.h"
#include "port/achievements.h"
#include "port/achievements_game.h"
#include "port/battle_aids.h"
#include "port/battlex.h"
#include "port/toggles.h"
#include "port/gameplus.h"
#include "port/haven_rivals.h"
#include "port/overlay_place.h"
#include "port/party.h"
#include "port/play_as_text.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/postgame_extra.h"
#include "port/remix2.h"
#include "port/player_menu.h"
#include "port/players.h"
#include "port/stats.h"
#include "port/stats_game.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "fights_rules.h"
#include "linked_flip.h"
#include "tool_kit/tools.h"
#include "encore/allies.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/target.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"

bool pce_IsGuestFile();  // features/online/world.cpp
#include "wld/btl/unit/constants.h"
#include "wld/fld/player/player.h"

extern "C" {
int portSettingsIsOpen(void);
int portMenuOpen(void);
void portShotRequest(const char* name);
}

namespace wld {
namespace btl {
extern const char* g_SuperActionWeapons[16];
}  // namespace btl
}  // namespace wld

namespace {

using namespace pce;
using pouch::g_PouchData;

// Paper Cut's lengths are ten times this game's, and this game has half as many frames.
const f32 UNITS = 10.0f;
const f32 LONGEST_STEP = 60.0f;  // in Paper Cut's lengths: a longer one is a warp or another room
const int PAPER_CUT_FRAMES = 2;

const int BADGE_SET = 30, BADGE_SETS = 4;  // the counters "worn0" to "worn3" have a bit for each badge
const int FIRST_BADGE = 0xF0;
const int CHAPTERS = 8;
const int CHAPTER_1_WON = 56, CHAPTER_3_WON = 165;  // the story as their last battles are won (STG1_17, STG3_33)
const int TOAST_WAIT = 30;  // frames after a battle's opening

/** The chapters' bosses, by the GameCube game's numbers of its enemies. */
const int BOSSES[] = {8, 20, 23, 31, 34, 64, 65, 79, 93, 99, 107, 121, 132, 133, 135, 144, 146, 150, 171};

int CountNumbered(const char* format, int first, int last) {
    int count = 0;
    for (int i = first; i <= last; i++) {
        char name[48];
        snprintf(name, sizeof(name), format, i);
        count += field::IsSet(std::string(name));
    }
    return count;
}
/** The flags of Paper Cut's list whose event has another name here, or came with this game or with one of the features. */
const struct {
    int number;
    const char* flag;
} OWN_FLAGS[] = {
    {PORT_GSWF_PG_WHACKA_BEATEN, "GSWF_JON_KOBURON_KILLED"},
    {PORT_GSWF_PG_QUIZ_WON, "GSWF_PCE_BOO_QUIZ"},
    {PORT_GSWF_PG_NEWS_DONE, "GSWF_PCE_NEWS_DONE"},
    {PORT_GSWF_PG_CHAMPION_BEATEN, "GSWF_PCE_CHAMPION_BEATEN"},
    {PORT_GSWF_PG_NIGHTTAIL_BEATEN, "GSWF_PCE_NIGHTTAIL_BEATEN"},
};
const int RECIPES_BEGUN = 64;  // the GameCube game's flag for the first dish, which this game keeps in its list of dishes

int CountShines() { return CountNumbered("GSWF_SHINE_%02d", 0, 41); }

// ---------------------------------------------------------------------------------------------------------------------
// The field and the battles, watched
// ---------------------------------------------------------------------------------------------------------------------

/** The numbers of the battle that runs; the game forgets them as it ends. */
struct Battle {
    int turns = 0, jumps = 0, hammers = 0, specials = 0, partnerMoves = 0, items = 0, marioItems = 0;
    int fp = 0, appeals = 0, marioDamage = 0, damage = 0;
    int marioHp = 0;
    bool isDanger = false, hasBoss = false;
    int frames = 0;                        // of its turns
    bool isStanding[wld::btl::UNIT_MAX] = {};  // the enemies that had HP in the last frame
};
Battle s_Battle;
bool s_IsBattle = false;

int s_State = -1, s_Coins = -1;
bool s_HasPlace = false;
f32 s_X = 0.0f, s_Z = 0.0f, s_Step = 0.0f;
bool s_IsChapterFresh = true;

/** A Special Move has just been chosen: the targets were looked up for its weapon last. */
void CountSpecialMove() {
    for (int i = 0; i < 8; i++) {
        const char* const name = wld::btl::g_SuperActionWeapons[i];
        if (name != nullptr && wld::btl::g_WeaponTargetWork.m_Weapon == wld::btl::data::GetWeapon(name)) {
            fprintf(stderr, "[achievements] Special Move %d\n", i);
            portAchievementCounterBit("specials", i);
        }
    }
}

void LookAtBattle(const wld::btl::BattleWork& work) {
    Battle& now = s_Battle;
    now.turns = static_cast<int>(work.m_TurnCount);
    now.jumps = static_cast<int>(work.m_MarioJumpMoves);
    now.hammers = static_cast<int>(work.m_MarioHammerMoves);
    const int specials = static_cast<int>(work.m_MarioSpecialAttacks + work.m_MarioSpecialSupports);
    if (specials > now.specials && !portAchGameLending()) {
        CountSpecialMove();
    }
    now.specials = specials;
    now.partnerMoves = static_cast<int>(work.m_PartyAttackMoves + work.m_PartySupportMoves);
    now.marioItems = static_cast<int>(work.m_MarioAtItemUseCount + work.m_MarioSpItemUseCount);
    now.items = now.marioItems + static_cast<int>(work.m_PartyAtItemUseCount + work.m_PartySpItemUseCount);
    now.fp = static_cast<int>(work.m_MarioFpSpent + work.m_PartyFpSpent);
    now.appeals = static_cast<int>(work.m_MarioAppeals + work.m_PartyAppeals);
    now.marioDamage = static_cast<int>(work.m_MarioDamageTaken);
    now.damage = now.marioDamage + static_cast<int>(work.m_PartyDamageTaken);
    now.frames = work.m_SeqStage == wld::btl::BATTLE_STAGE_TURN ? now.frames + 1 : 0;
    if (const wld::btl::unit::BTLUNIT* const mario = const_cast<wld::btl::BattleWork&>(work).getMario()) {
        now.marioHp = mario->m_Hp;
        now.isDanger = (mario->m_StatusFlags & (wld::btl::unit::STATUSFLAG_PINCH | wld::btl::unit::STATUSFLAG_DANGER)) != 0;
    }
    for (s32 i = 0; i < wld::btl::UNIT_MAX; i++) {
        const wld::btl::unit::BTLUNIT* const unit = work.m_Units[i];
        const bool isEnemy = unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER;
        if (isEnemy && unit->m_Hp > 0 && !now.isStanding[i]) {
            const int number = field::GetEnemyNumber(unit->m_Kind);
            now.hasBoss = now.hasBoss || std::find(std::begin(BOSSES), std::end(BOSSES), number) != std::end(BOSSES);
        } else if (isEnemy && unit->m_Hp <= 0 && now.isStanding[i]) {
            portStatsEnemyDefeated(field::GetEnemyNumber(unit->m_Kind));
        }
        now.isStanding[i] = isEnemy && unit->m_Hp > 0;
    }
}

void EndBattle(int result) {
    const Battle& battle = s_Battle;
    // (the numbers of the results are the same in both games: 1 won, 3 lost, 4 fled)
    portStatsBattleOver(result, pce::fights::GetWonRecap(), battle.jumps, battle.hammers, battle.specials, battle.partnerMoves,
                        battle.items, battle.fp, battle.appeals, battle.turns, battle.damage);
    if (result != wld::btl::BATTLERESULT_WIN || !portAchievementsCounting() || portAchGameLending()) {
        return;
    }
    if (battle.hasBoss && battle.marioDamage == 0) {
        portAchievementCounterMax("boss_flawless", 1);
    }
    if (battle.marioHp == 1) {
        portAchievementCounterMax("win_1hp", 1);
    }
    if (battle.isDanger) {
        portAchievementCounterMax("win_danger", 1);
    }
    if (battle.turns <= 1) {
        portAchievementCounterMax("win_one_turn", 1);
    }
    if (battle.hammers > 0 && battle.jumps == 0 && battle.specials == 0 && battle.marioItems == 0) {
        portAchievementCounterMax("hammer_only", 1);
    }
}

/** Jumps, hammer swings and the ground covered. */
void WatchField() {
    wld::fld::player::Player* const mario = tools::GetMario();
    if (s_IsBattle || mario == nullptr) {
        s_State = -1;
        s_HasPlace = false;
        return;
    }
    namespace player = wld::fld::player;
    const int state = mario->getStateId();
    if (s_State >= 0 && state != s_State) {
        if (state == player::STATE_JUMP) {
            portStatsAdd(PORT_STAT_FIELD_JUMPS, 1);
        } else if (state == player::STATE_HIP_ATTACK) {
            portStatsAdd(PORT_STAT_SPIN_JUMPS, 1);
        } else if (state == player::STATE_HAMMER || state == player::STATE_KAITEN_HAMMER_SWING) {
            portStatsAdd(PORT_STAT_FIELD_HAMMERS, 1);
        }
    }
    s_State = state;
    const math::Vec3 at = mario->getPos();
    const f32 x = at.get_x() * UNITS, z = at.get_z() * UNITS;
    const f32 step = s_HasPlace ? hypotf(x - s_X, z - s_Z) : 0.0f;
    if (step > 0.01f && step < LONGEST_STEP) {
        s_Step += step;
        portStatsAdd(PORT_STAT_DISTANCE, static_cast<long long>(s_Step));
        s_Step -= floorf(s_Step);
    }
    s_X = x;
    s_Z = z;
    s_HasPlace = true;
}

const int LUIGI_KEPT = 60 * 30;  // frames: he is out of the picture in a chapter's last scenes
int s_SinceLuigi = LUIGI_KEPT;
bool s_IsSkipping = false;

/** What the features do, seen from outside: their counters only go up while the file counts. */
void WatchFeatures() {
    const bool isSkipping = field::IsSkippingScene();
    if (isSkipping && !s_IsSkipping) {
        portAchievementCounterAdd("scene_skips", 1);
    }
    s_IsSkipping = isSkipping;
    const bool hasLuigi = brothers::GetLuigi() != nullptr || brothers::GetFigure(nullptr);
    s_SinceLuigi = hasLuigi ? 0 : std::min(s_SinceLuigi + 1, LUIGI_KEPT);
    if (linked::IsFlipped3D()) {
        portAchievementCounterMax("flip_3d", 1);
    }
}

bool HasPouch() { return g_PouchData != nullptr && pouch::g_Switch != nullptr; }

}  // namespace

void pce::field::WatchPlay() {
    const bool isBattle = tools::IsInBattle();
    if (isBattle && wld::btl::g_BattleWork != nullptr) {
        if (!s_IsBattle) {
            s_Battle = Battle();
        }
        LookAtBattle(*wld::btl::g_BattleWork);
    }
    const bool isOver = s_IsBattle && !isBattle;
    s_IsBattle = isBattle;
    if (isOver) {
        EndBattle(g_PouchData->encount.battleInfo.m_Result);
    }
    if (shared::IsInGame()) {
        WatchFeatures();
    }
    if (portStatsGameCounted() == 0) {
        portStatsGameFresh();
    } else {
        portStatsPlayed(GetStory(), PAPER_CUT_FRAMES);
        if (s_Coins >= 0 && g_PouchData->coin > s_Coins) {
            portStatsAdd(PORT_STAT_COINS, g_PouchData->coin - s_Coins);
        }
        s_Coins = g_PouchData->coin;
        WatchField();
    }
    if (!isBattle) {
        portStatsSaveDue(isOver ? 1 : 0);
    }
}

extern "C" {

// ---------------------------------------------------------------------------------------------------------------------
// Lifetime stats
// ---------------------------------------------------------------------------------------------------------------------

int (*gPortStatsSkip)(void) = nullptr;

// (a guest in the host's adventure: the device's totals only, never his own file's)
int portStatsGameCounted(void) {
    if (!field::IsOwnPlay() || strcmp(g_PouchData->gswEvent, "STG0_00") == 0 || (gPortStatsSkip != nullptr && gPortStatsSkip())) {
        return 0;
    }
    return pce_IsGuestFile() ? 2 : 3;
}

void portStatsGameFresh(void) {
    s_State = -1;
    s_Coins = -1;
    s_HasPlace = false;
}

int portStatsGameFileLoaded(void) { return field::IsNewFile() ? 1 : 0; }
int portStatsGameSeed(const char*, int) { return 0; }

// ---------------------------------------------------------------------------------------------------------------------
// Achievements: what is played
// ---------------------------------------------------------------------------------------------------------------------

int portAchGameReady(void) { return HasPouch() ? 1 : 0; }
int portAchGamePlayed(int) { return field::GetSlot() >= 0 && strcmp(g_PouchData->gswEvent, "STG0_00") != 0 ? 1 : 0; }
int portAchGameInField(void) { return shared::IsInGame() && !tools::IsInBattle() ? 1 : 0; }
int portAchGameInBattle(void) { return tools::IsInBattle() ? 1 : 0; }
int portAchGameSlot(void) { return field::GetSlot(); }

/** The files of this game have no names. */
void portAchGameName(char* out, size_t size) {
    if (size > 0) {
        out[0] = '\0';
    }
}

// A guest in the host's adventure has a record for it, named as the copy of that adventure is (online_copies.cpp), so that what the host's
// file has done doesn't count for his own file.
int portAchGameGuest(char* key, size_t keySize, char* host, size_t hostSize) {
    if (!pce_IsGuestFile() || !online::IsWorldShared() || online::GetWorldCopyName().empty()) {
        return 0;
    }
    snprintf(key, keySize, "%s", online::GetWorldCopyName().c_str());
    snprintf(host, hostSize, "%s", online::GetRoom().getPlayer(0).name.c_str());
    return 1;
}
int portAchGameGuestHeld(void) { return pce_IsGuestFile() ? 1 : 0; }
int portAchGameCopyPending(char* key, size_t size) {
    snprintf(key, size, "%s", online::GetPendingCopyName().c_str());
    return online::GetPendingCopyName().empty() ? 0 : 1;
}

int portAchGameLending(void) { return shared::IsInGame() && !field::IsOwnPlay() ? 1 : 0; }

// ---------------------------------------------------------------------------------------------------------------------
// Achievements: how far the file is
// ---------------------------------------------------------------------------------------------------------------------

int portAchGameProgress(int kind, int want, int* goal) {
    *goal = 0;
    if (!HasPouch()) {
        return 0;
    }
    const pouch::PouchData& pouch = *g_PouchData;
    int count = 0, total = 0;
    switch (kind) {
    case K_FLAG:
        for (const auto& own : OWN_FLAGS) {
            if (own.number == want) {
                *goal = 1;
                return field::IsSet(std::string(own.flag)) ? 1 : 0;
            }
        }
        if (want == RECIPES_BEGUN) {
            *goal = 1;
            return achievements::GetTotals().recipes.count > 0 ? 1 : 0;
        }
        // (0 when this game has no such flag: then it can't be told)
        *goal = field::GetFlagName(want) != nullptr ? 1 : 0;
        return field::IsSet(want) ? 1 : 0;
    case K_STAR_PIECES:
        count = CountNumbered("GSWF_STARPIECE_%02d", 0, 99);
        total = 100;
        break;
    case K_SHINES:
        count = CountShines();
        total = 42;
        break;
    case K_RECIPES:
        count = achievements::GetTotals().recipes.count;
        total = achievements::GetTotals().recipes.all;
        break;
    case K_BADGES:
        count = achievements::GetTotals().badges.count;
        total = achievements::GetTotals().badges.all;
        break;
    case K_TATTLES:
        count = achievements::GetTotals().tattles.count;
        total = achievements::GetTotals().tattles.all;
        break;
    case K_TROUBLES:
        count = CountNumbered("GSWF_IRI_COMP_%02d", 1, 30);
        total = 30;
        break;
    case K_PARTNERS:
        for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
            count += pouch.party[i].joined;
        }
        total = want;
        break;
    case K_LEVEL:
        *goal = want;
        return pouch.level;
    case K_COINS:
        *goal = want;
        return pouch.coin;
    case K_EMAILS:
        *goal = want;
        return static_cast<int>(std::count(std::begin(pouch.mailOpen), std::end(pouch.mailOpen), true));
    case K_STAR_POWER:
        *goal = 8;
        return pouch.maxAp / 100;
    case K_FULL_BAG:
        *goal = want;
        return static_cast<int>(std::count_if(std::begin(pouch.haveItems), std::end(pouch.haveItems), [](const std::string& item) {
            return !item.empty() && item != pouch::ITEM_NULL;
        }));
    case K_SHOP_PRIZE:
        *goal = 1;
        return pouch.shopPointExchanged != 0 ? 1 : 0;
    case K_BROKE:
        *goal = 1;
        return field::HasReached(CHAPTER_1_WON) && pouch.coin == 0 ? 1 : 0;
    case K_FLIP_SECRETS:
        *goal = want;
        return linked::GetFlipSecretsFound();
    case K_PM64_DISHES:
        linked_logs::CountDishes(&count, &total);
        break;
    case K_PM64_FOES:
        linked_logs::CountFoes(&count, &total);
        break;
    case K_PIPES:
        // This game has seven in one room, which open one after the other, and as the GameCube game the one to Twilight Town.
        *goal = 8;
        return std::clamp(pouch::g_Switch->getGsw("GSW_TIK_22_DOKAN_OPEN"), 0, 7) + field::IsSet(std::string("GSWF_TIK_08_DOKAN"));
    default:
        return 0;
    }
    *goal = want != 0 && want < total ? want : total;
    return count;
}

int portAchGameHas(const char*) { return 1; }  // (every one of them can be earned here)

void portAchGameFileLoaded(void) { s_IsChapterFresh = true; }
void portAchGameWatchFresh(void) { s_IsChapterFresh = true; }

/** The whole story on the difficulty Legend: the file keeps a mark from its first scene until Legend goes off or a chapter is left out. */
static void WatchLegend() {
    const char MARK[] = "GSWF_PCE_LEGEND_STORY";
    const int STORY_WON = 402, FARTHEST = 60;  // (STG8_END; no two steps of the story played in order lie farther apart)
    static int s_Before = -1, s_Notice = 0;
    if (s_Notice > 0) {
        s_Notice--;
        portUiPostNotice("legend-mark", PORT_UI_AT_TOP, PORT_UI_ENGLISH, "Legend is off: this file's Legend mark is gone.");
    }
    if (!HasPouch() || !shared::IsInGame() || field::GetSlot() < 0 || portAchGameLending()) {
        s_Before = -1;
        return;
    }
    const int story = field::GetStory();
    const bool isKnown = s_Before >= 0;
    const int before = isKnown ? s_Before : story;
    s_Before = story;
    if (strcmp(g_PouchData->gswEvent, "STG0_00") == 0) {
        if (field::IsNewFile() && field::IsSet(std::string(MARK)) != fights::IsLegend()) {
            pouch::g_Switch->setGswf(MARK, fights::IsLegend());
        }
        return;
    }
    if (!field::IsSet(std::string(MARK))) {
        return;
    }
    if (!fights::IsLegend() || story < before || story > before + FARTHEST) {
        fprintf(stderr, "[achievements] Legend's mark is gone at story %d, %d before\n", story, before);
        s_Notice = fights::IsLegend() ? 0 : 300;
        pouch::g_Switch->setGswf(MARK, false);
    } else if (before < STORY_WON && story >= STORY_WON) {
        portAchievementCounterMax("legend_story", 1);
    }
}

/** In each frame: a chapter's end, and how it was played. */
void portAchGameWatchFrame(void) {
    WatchLegend();
    static PortChapterWatch s_Watch;
    const unsigned crossed =
        portAchievementChaptersCrossed(&s_Watch, "chapter_ends", s_IsChapterFresh ? 1 : 0, portAchGameInField());
    s_IsChapterFresh = false;
    for (int i = 0; i < CHAPTERS; i++) {
        if ((crossed & (1u << i)) == 0) {
            continue;
        }
        const int player = portPlayAs();
        if (player == PORT_PLAY_AS_LUIGI || player == PORT_PLAY_AS_PEACH || player == PORT_PLAY_AS_BOWSER) {
            portAchievementCounterBit("playas", player - 1);
        }
        if (player == PORT_PLAY_AS_LUIGI) {
            portAchievementCounterAdd("luigi_chapters", 1);
        }
        if (portCoopPlayers() >= 2) {
            portAchievementCounterMax("coop_chapter", 1);
        }
        if (s_SinceLuigi < LUIGI_KEPT) {
            portAchievementCounterMax("brothers_chapter", 1);
            if (brothers::IsOn() && brothers::IsPartner()) {
                portAchievementCounterMax("luigi_partner", 1);
            }
        }
        if (portFunOn(PORT_FUN_COOL)) {
            portAchievementCounterMax("cool_chapter", 1);
        }
        if (i == 0 && portAchievementCounter("quick_start") > 0) {
            portAchievementCounterMax("quick_start_ch1", 1);
        }
        if (portRemix2Fights() == PORT_RX_FIGHTS_MASTER) {
            portAchievementCounterMax("mq_chapter", 1);
            if (i == CHAPTERS - 1) {
                portAchievementCounterMax("mq_done", 1);
            }
        }
    }
}

/** Twice in a second: what the file and the room say now. */
void portAchGameWatch(void) {
    static const char* const SETS[BADGE_SETS] = {"worn0", "worn1", "worn2", "worn3"};
    if (!HasPouch()) {
        return;
    }
    if (online::IsTogether()) {
        const online::Room& room = online::GetRoom();
        if (room.getPlayerCount() >= 4) {
            portAchievementCounterMax("online_four", 1);
        }
        if (room.getSeat() >= 1) {
            portAchievementCounterMax("online_guest", 1);
        }
    }
    if (portCoopPlayers() >= 4) {
        portAchievementCounterMax("coop_four", 1);
    }
    for (int player = 1; player <= 3; player++) {
        const int partner = portCoopCharacterOf(player);
        if (partner >= 1 && partner < pouch::PARTY_COUNT && !g_PouchData->party[partner].joined) {
            portAchievementCounterMax("lent_partner", 1);  // one who hasn't joined yet
        }
    }
    for (int i = 0; i < PORT_DUEL_PLAYER; i++) {
        if (portCardsWins(i) > 0) {
            portAchievementCounterMax("cards_won", 1);
        }
    }
    if (field::IsSet(std::string("GSWF_TOU_PRINCE_1ST_WIN"))) {
        portAchievementCounterMax("prince_mush", 1);
    }
    for (int i = 0; portPm64Linked() != PM64_NONE && i < PM64_BOSS_RUSH_FIGHTS; i++) {
        if (portPm64BossBeaten(i) != 0) {
            portAchievementCounterBit("pm64_bosses", i);
        }
    }
    const int friendPm64 = linked::GetWornPm64(g_PouchData->followingParty);
    if (friendPm64 > 0) {
        portAchievementCounterBit("pm64_party", friendPm64);
    }
    for (int i = 0; portPm64Linked() != PM64_NONE && i < portPm64BadgeCount(); i++) {
        const std::string badge = linked::GetBadgeId(i);
        if (std::any_of(std::begin(g_PouchData->haveBadges), std::end(g_PouchData->haveBadges), [&badge](const std::string& has) { return has == badge; })) {
            portAchievementCounterBit("pm64_rowf", i);
        }
    }
    if (linked::GetWornPixl(g_PouchData->followingParty) > 0) {
        portAchievementCounterMax("pixl_out", 1);
    }
    for (const std::string& badge : g_PouchData->equipBadges) {
        const int number = field::GetItemNumber(badge.c_str()) - FIRST_BADGE;
        if (number >= 0 && number < BADGE_SETS * BADGE_SET) {
            portAchievementCounterBit(SETS[number / BADGE_SET], number % BADGE_SET);
        }
    }
    if (!field::HasReached(CHAPTER_3_WON)) {
        portAchievementCounterMax("shines_early", CountShines());
    }
}

int portAchGameIcon(int item) { return paper_cut::GetItemIconName(paper_cut::ICON_ITEMS + item) != nullptr ? paper_cut::ICON_ITEMS + item : -1; }

// ---------------------------------------------------------------------------------------------------------------------
// Achievements: when a toast may show
// ---------------------------------------------------------------------------------------------------------------------

int portAchGameBattleEnding(void) {
    return tools::IsInBattle() && wld::btl::g_BattleWork != nullptr &&
                   wld::btl::g_BattleWork->m_SeqStage >= wld::btl::BATTLE_STAGE_END
               ? 1
               : 0;
}

int portAchGameToastHeld(void) {
    if (portMenuOpen() || portSpeechWindowUp() || portSettingsIsOpen()) {
        return 1;
    }
    // (over the wheel of commands it would lie above Mario's head)
    return tools::IsInBattle() && (s_Battle.frames < TOAST_WAIT || portBattleHudDown() == 0) ? 1 : 0;
}

int portAchGameSceneUp(void) { return shared::IsInGame() && !field::IsLoading() ? 1 : 0; }

double portAchGameFastSeconds(void) {
    static double s_Seconds = 0.0;
    return s_Seconds += 1.0 / 30.0;
}
void portAchGameShot(const char* name) { portShotRequest(name); }

// ---------------------------------------------------------------------------------------------------------------------
// The Journal
// ---------------------------------------------------------------------------------------------------------------------

void portJournalCounts(int* tattles, int* tattleTotal, int* badges, int* badgeTotal, int* recipes, int* recipeTotal) {
    const achievements::Totals totals = HasPouch() ? achievements::GetTotals() : achievements::Totals();
    *tattles = totals.tattles.count;
    *tattleTotal = totals.tattles.all;
    *badges = totals.badges.count;
    *badgeTotal = totals.badges.all;
    *recipes = totals.recipes.count;
    *recipeTotal = totals.recipes.all;
}

int portJournal(PortJournal* out) {
    memset(out, 0, sizeof(*out));
    if (!shared::IsInGame() || !HasPouch()) {
        return 0;
    }
    out->story = field::GetStory();
    out->troublesTotal = 30;
    std::string open;
    for (int i = 1; i <= out->troublesTotal; i++) {
        char flag[24];
        snprintf(flag, sizeof(flag), "GSWF_IRI_COMP_%02d", i);
        if (field::IsSet(std::string(flag))) {
            out->troubles++;
        } else {
            open += (open.empty() ? "" : ", ") + std::to_string(i);
        }
    }
    field::Copy(open, out->troublesOpen, sizeof(out->troublesOpen));
    portJournalCounts(&out->tattles, &out->tattlesTotal, &out->badges, &out->badgesTotal, &out->recipes, &out->recipesTotal);
    out->starPieces = g_PouchData->starPiece;
    out->shineSprites = g_PouchData->superCoin;
    out->crystalStars = __builtin_popcount((g_PouchData->starStones >> 1) & 0x7F);
    return 1;
}

}  // extern "C"

void pce_FirstStrike(wld::btl::unit::BTLUNIT*, wld::btl::unit::BTLUNIT*, s32 kind) {
    // Mario's own, with his jumps and hammers.
    if (kind >= wld::btl::FIRSTATTACK_MARIO_NORMAL_JUMP && kind <= wld::btl::FIRSTATTACK_MARIO_ULTRA_HAMMER && !portAchGameLending()) {
        fprintf(stderr, "[achievements] a first strike, kind %d\n", kind);
        portAchievementCounterAdd("first_strikes", 1);
    }
}
