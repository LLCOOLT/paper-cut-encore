// The enemies behind Paper Cut's tattle cards (port/party.h, port/cards_deck.h): this game's own Tattle Log, with its own
// numbers, flags and names. What a card is worth and the deck are Paper Cut's (src/common/cards_deck_pc.c), as are the card
// players' records (cards_journey_pc.c); the duel is in features/tattle_cards. Its kinds are the GameCube game's numbers, which gamecube_tables.inc has by their
// flags of the Tattle Log.
#include <string.h>

#include <array>
#include <string>
#include <unordered_map>

#include "characters_cards.h"
#include "mode_kit/kit.h"
#include "port/cards_journey_list.h"
#include "port/party.h"
#include "port/spm_foes.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"

namespace {

using namespace pce;

struct Pair {
    int number;
    const char* name;
};
struct StoryFlag {
    const char* event;
    const char* flag;
};
#include "import_saves/gamecube_tables.inc"

const int TATTLE_BASE = 4474;  // the flag of kind k is this and k
const char TATTLE_FLAG[] = "GSWF_BTL_MONOSIRI_UNITKIND_ENEMY_";

/** "KURIBOO" for 1; null for a number that is no enemy of the log. */
const char* GetKind(int unit) {
    static const std::array<const char*, PORT_PARTY_UNITS> s_Kinds = [] {
        std::array<const char*, PORT_PARTY_UNITS> kinds = {};
        const size_t length = strlen(TATTLE_FLAG);
        for (const Pair& flag : FLAGS) {
            const int number = flag.number - TATTLE_BASE;
            if (number > 0 && number < PORT_PARTY_UNITS && strncmp(flag.name, TATTLE_FLAG, length) == 0) {
                kinds[static_cast<size_t>(number)] = flag.name + length;
            }
        }
        return kinds;
    }();
    return unit > 0 && unit < PORT_PARTY_UNITS ? s_Kinds[static_cast<size_t>(unit)] : nullptr;
}

}  // namespace

const char* pce::paper_cut::GetEnemyKind(int unit) { return GetKind(unit); }

extern "C" {

const PortCardStats* portPartyStats(int unit) {
    // The game's tables are there once a file is played; each enemy of the log keeps its numbers from then on.
    static std::unordered_map<int, PortCardStats> s_Stats;
    const char* const kind = GetKind(unit);
    if (kind == nullptr) {
        return nullptr;
    }
    if (s_Stats.empty()) {
        std::unordered_map<std::string, const modes::Enemy*> enemies;
        for (const modes::Enemy& enemy : modes::GetEnemies()) {
            enemies[enemy.kind] = &enemy;
        }
        for (int i = 1; i < PORT_PARTY_UNITS && !enemies.empty(); i++) {
            const char* const name = GetKind(i);
            const auto found = name != nullptr ? enemies.find(name) : enemies.end();
            if (found != enemies.end()) {
                const modes::Enemy& enemy = *found->second;
                // Missing: the level; no card asks for it.
                s_Stats[i] = {static_cast<short>(i), static_cast<short>(enemy.hp), static_cast<short>(enemy.attack),
                              static_cast<short>(enemy.defense), 0};
            }
        }
    }
    const auto found = s_Stats.find(unit);
    return found != s_Stats.end() ? &found->second : nullptr;
}

int portPartyEnemyListed(int unit) {
    // As the log lists them: the second forms of Beldam (31), Marilyn (32), Doopliss (77) and Bowser (63) are one entry with
    // the first.
    return unit != 31 && unit != 32 && unit != 77 && unit != 63 && portPartyStats(unit) != nullptr;
}

int portPartyEnemyTattled(int unit) {
    return pouch::g_Switch != nullptr && portPartyEnemyListed(unit) && modes::IsTattled(GetKind(unit));
}

// (in place of the empty one in battle_state.cpp)
const char* portPartyEnemyName(int unit) {
    static std::unordered_map<int, std::string> s_Names;
    if (portPartyStats(unit) == nullptr) {
        return "";
    }
    std::string& name = s_Names[unit];
    name = modes::GetEnemyName(GetKind(unit));  // (asked again: the language may have changed)
    return name.c_str();
}

// Missing: how often Whacka was hit. His place among the card players counts as done in the GameCube game once he is gone.
int portCardsJourneyWhackaGone(void) { return 0; }

}  // extern "C"
