#include "battle_music.h"

#include <stdio.h>
#include <string.h>

#include <iterator>

#include "paper_cut/comfort_setting.h"
#include "port/postgame_areas.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "soundtrack/soundtrack.h"

namespace pce {
namespace battle_music {
namespace {

/** The music of a battle, by the choices of Paper Cut's rows from the second on. The first nine are areas' own. */
const struct {
    const char* track;
    const char* name;
} THEMES[] = {
    {"BGM_BTL_Normal_S1", "Petal Meadows"},
    {"BGM_BTL_Normal_S2", "Boggly Woods"},
    {"BGM_BTL_Normal_S3", "Glitzville"},
    {"BGM_BTL_Normal_S4", "Twilight Town"},
    {"BGM_BTL_Normal_S5", "Keelhaul Key"},
    {"BGM_BTL_Normal_S6", "Excess Express"},
    {"BGM_BTL_Normal_S7", "Fahr Outpost"},
    {"BGM_BTL_Normal_S7_moo", "The Moon"},
    {"BGM_BTL_Normal_etc", "The Pit of 100 Trials"},
    {"BGM_BTL_SmallBoss", "Strong foe"},
    {"BGM_BTL_MiddleBoss", "Big battle"},
    {"BGM_BTL_Boss_S1", "Hooktail"},
    {"BGM_BTL_Boss_S2", "Magnus von Grapple"},
    {"BGM_BTL_Witch", "The Three Shadows"},
    {"BGM_BTL_Champion", "Rawk Hawk"},
    {"BGM_BTL_Boss_S3", "Macho Grubba"},
    {"BGM_BTL_Atomic_Boo", "Atomic Boo"},
    {"BGM_BTL_Boss_S4", "Doopliss"},
    {"BGM_BTL_Boss_S5", "Cortez"},
    {"BGM_BTL_Boss_Xnaut_S5", "Lord Crump"},
    {"BGM_BTL_Boss_S6", "Smorg"},
    {"BGM_BTL_Boss_S7", "Magnus von Grapple 2.0"},
    {"BGM_BTL_Grodus", "Sir Grodus"},
    {"BGM_BTL_Bowser", "Bowser"},
    {"BGM_BTL_ShadowQueen_A", "The Shadow Queen"},
    {"BGM_BTL_ShadowQueen_C", "The Shadow Queen's last stand"},
};
const int THEME_COUNT = static_cast<int>(std::size(THEMES));
const int AREA_THEMES = 9;

const paper_cut::Setting s_Picks[] = {
    paper_cut::Setting("pg_battle_theme_0"),
    paper_cut::Setting("pg_battle_theme_1"),
    paper_cut::Setting("pg_battle_theme_2"),
    paper_cut::Setting("pg_battle_theme_3"),
    paper_cut::Setting("pg_battle_theme_4"),
    paper_cut::Setting("pg_battle_theme_5"),
    paper_cut::Setting("pg_battle_theme_6"),
    paper_cut::Setting("pg_battle_theme_7"),
    paper_cut::Setting("pg_battle_theme_8"),
    paper_cut::Setting("pg_battle_theme_9"),
};
static_assert(std::size(s_Picks) == PORT_PG_THEME_AREAS, "a setting for each area");

bool s_IsReplaced = false;

/** The place in portPgAreas of the map Mario is on, or -1. */
int GetArea() {
    const char* map = pouch::g_PouchData->mapName.c_str();
    for (int i = 0; i < PORT_PG_THEME_AREAS; i++) {
        for (const char* start : portPgAreas[i].areas) {
            if (start != nullptr && strncmp(map, start, 3) == 0) {
                return i;
            }
        }
    }
    return -1;
}

}  // namespace
}  // namespace battle_music
}  // namespace pce

const char* pce_GetBattleMusic(const char* music) {
    using namespace pce::battle_music;
    s_IsReplaced = false;
    // The bosses keep theirs. The old name is what battles without a name of their own get.
    if (music == nullptr || (strncmp(music, "BGM_BTL_Normal", 14) != 0 && strcmp(music, "BGM_ZAKO_BATTLE1") != 0)) {
        return music;
    }
    const int area = GetArea();
    const int pick = area >= 0 ? s_Picks[area].Get() : 0;
    if (pick > 0 && pick <= THEME_COUNT) {
        s_IsReplaced = true;
        return THEMES[pick - 1].track;
    }
    if (pce::soundtrack::IsShuffled()) {
        s_IsReplaced = true;
        if (pce::soundtrack::ChooseBattleFile(music, AREA_THEMES)) {
            return music;
        }
        return THEMES[pce::soundtrack::Shuffle(music, AREA_THEMES)].track;
    }
    return music;
}

const char* pce_GetFallbackBattleMusic(const char* music) {
    using namespace pce::battle_music;
    const bool isBoss = strstr(music, "BOSS") != nullptr || strstr(music, "Boss") != nullptr;
    const int area = GetArea();
    const char* const known = isBoss ? "BGM_BTL_MiddleBoss" : area >= 0 && area < AREA_THEMES ? THEMES[area].track : "BGM_BTL_Normal_etc";
    fprintf(stderr, "[battle_music] no battle music \"%s\": %s plays\n", music, known);
    return known;
}

bool pce_IsBattleMusicReplaced() { return pce::battle_music::s_IsReplaced; }

extern "C" {

int portPgBattleThemeCount(void) { return pce::battle_music::THEME_COUNT + 1; }
const char* portPgBattleThemeName(int i) {
    // (asked while the program's global objects are made: too early to look for a translation)
    if (i > 0 && i <= pce::battle_music::THEME_COUNT && strcmp(pce::battle_music::THEMES[i - 1].track, "BGM_BTL_Witch") == 0) {
        return "The Three Shadows";  // this game's name for the Shadow Sirens
    }
    return i == 0 ? "The game's own" : i > 0 && i <= pce::battle_music::THEME_COUNT ? pce::battle_music::THEMES[i - 1].name : "";
}

}  // extern "C"
