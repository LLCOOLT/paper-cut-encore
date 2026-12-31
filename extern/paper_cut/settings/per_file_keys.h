#pragma once
// The settings kept with each save file ("Settings per save file", settings_per_file).
#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

// the settings that belong to each save file: the Enhancements (gameplus_pc.c,
// gameplus2_pc.c; Play as Luigi stays the player's), difficulty and the
// challenge rules (challenge_pc.c, the Challenges tab's rules)
inline const char* const kPerFile[] = {
    "quick_swap", "bigger_bag", "partner_revive", "levelup_dpad", "heal_all_partners", "shared_partner_hp", "save_no_prompt",
    "difficulty", "difficulty_enemy_hp", "difficulty_enemy_attack", "ac_attack_assist", "ac_guard_assist",
    "remake_balance", "fast_battle_menus", "gameover_retry", "skip_scenes", "fast_travel", "new_game_plus",
    "pit_plus", "glitz_pit_kind", "battle_popups", "free_tattle", "new_game_plus_from", "badge_loadouts",
    "storage_anywhere", "walk_boost", "walk_boost_speed", "coin_multiplier", "exp_multiplier",
    "collectible_tracker", "collectible_tracker_scope", "fast_field_text", "sell_helper", "challenge_ohko", "challenge_guard",
    "challenge_commands", "challenge_no_battle_items", "remix_enemies", "remix_badge_draft", "remix_seed",
    "coin_cap", "full_bag_use", "levelup_heal_party", // (qol_pc.c)
    "stat_caps", // (gameplus_pc.c, 0.6.0)
    "remix2_fights", "remix2_traits", "remix2_bosses", // (remix2.cpp, 0.6.0)
    // (Adventure setup's step 2, 0.6.0: the hero, the world turned round, the cut content put back. Play as's key
    // is still playable_luigi: gameplus.cpp)
    "playable_luigi", "mirror_mode", "directors_cut",
    "luigi_partners", // (luigi_partners.cpp, 0.7.0: on the Adventure tab, so the file's)
};

// the remake's rules (remake_rules.inc, Settings > Remake rules), per file since 0.6.0: too many for a line each in
// the block's 2032 bytes, so one line holds them all, a digit each in the list's order (kRemakeLine, below)
inline const char* const kRemakeKeys[] = {
#define REMAKE_RULE(key, value) key,
#define REMAKE_RULE_DIGIT_ONLY(key) key,
#include "features/remake_rules.inc"
#undef REMAKE_RULE_DIGIT_ONLY
#undef REMAKE_RULE
};
// one of the list that is no file's (REMAKE_RULE_DIGIT_ONLY): its digit is written "-" and never read
inline bool digitOnly(const char* key) { return std::strcmp(key, "remake_place_names") == 0; }
inline constexpr int kRemakeCount = static_cast<int>(sizeof(kRemakeKeys) / sizeof(kRemakeKeys[0]));
inline constexpr int kRules070 = 63; // 0.6.0's and 0.7.0's list: its first ones

inline bool inPerFile(const char* key) {
  for (const char* k : kPerFile) {
    if (std::strcmp(k, key) == 0) {
      return true;
    }
  }
  return false;
}

// every setting kept per file: kPerFile's (a line each), then the remake's rules not among them (the packed line)
inline const std::vector<const char*>& allKeys() {
  static const std::vector<const char*> keys = [] {
    std::vector<const char*> v(std::begin(kPerFile), std::end(kPerFile));
    for (const char* k : kRemakeKeys) {
      if (!digitOnly(k) && !inPerFile(k) && std::find_if(v.begin(), v.end(), [&](const char* o) { return !std::strcmp(o, k); }) == v.end()) {
        v.push_back(k);
      }
    }
    return v;
  }();
  return keys;
}
