#include "ready.h"

#include <stdlib.h>
#include <string.h>

namespace pce {
namespace features {
namespace {

// Plain texts, because the global objects of other files ask before main.
const char* const READY[] = {
    // What the others stand on.
    "framework", "battle_ui", "game_ui", "hud", "pages", "shared", "tool_kit",
    // The program on its devices: the launcher, the window, the controls and the picture as the game makes it.
    "launcher", "launcher_prefs", "window", "mobile_display", "safe_graphics", "game_files", "save_folder",
    "touch", "bindings", "bindings_pad", "bindings_second", "controllers", "picture_quality", "bloom",
    // Paper Cut's own code (extern/paper_cut), and the options of what runs from it.
    "paper_cut", "input_display", "pause_tabs",
    // What the game does behind Paper Cut's settings, modes and pages.
    "mods", "code_mods", "levels", "badge_draft",
    "adventure_book", "adventure_core", "adventure_setup", "after_story", "album", "audience_requests", "auto_battle", "auto_pages", "autosave",
    "backups", "badge_sets", "badge_try", "balanced_badges", "battery_saver", "battle_comfort", "battle_cues",
    "battle_info", "battle_kit", "battle_retry", "battle_rewards", "battle_speed", "boss_rush", "brothers",
    "button_prompts", "calm_camera", "captions", "challenge_seals", "challenges", "chaos_mode", "chapter_select",
    "colour_filter", "coop", "crash_snapshots", "curtain_call", "day_night", "difficulty", "directors_cut", "dungeon_master", "duo_moves",
    "easy_first_strike", "enemy_hp", "enemy_maker", "exact_numbers", "exhibition", "export_characters", "explore_aids", "fast_forward",
    "field_trials", "fight_preview", "file_records", "file_settings", "foes_stay_beaten", "frame_times", "frame_timing",
    "free_camera", "fun", "gallery", "game_speed", "gamecube_versions", "gentle_effects", "ghost_races", "glitz_career",
    "gold_look", "guard_notes", "guide", "haptics", "hardcore", "hazard_outline", "hold_assist", "hold_spring",
    "hud_size", "import_saves", "inn_chats", "install_expiry", "kitchen", "lent_moves", "level_sync", "linked_logs", "list_window", "luigi_challenge",
    "menu_buttons", "menu_language", "menu_mouse", "menu_speed", "message_pages", "mirror", "mode_kit",
    "music_comfort", "new_game_plus", "new_items", "one_switch", "owed_scenes", "online", "pace", "paper_pose", "paper_tower",
    "parlor_league", "partner_care", "partner_voices", "partner_wheel", "peach_hair", "photo_jobs", "photo_mode",
    "picture_filter", "pit_1000", "pit_extras", "pit_return", "play_as", "play_as_anims", "postcards", "puzzle_help", "quick_moments",
    "quick_resume", "quiz_party", "raid", "rank_up_moves", "remix", "replays", "rewind", "roguelike",
    "rogueport_start", "room_transitions", "run_rules", "runs", "save_backups", "save_library", "save_notice", "save_states",
    "save_storage", "save_sync", "scene_look", "screening_room", "screenshot", "second_language", "send_saves",
    "shared_storage", "sharpness", "shopping", "showdown", "side_bars", "side_jobs", "simulated_lag", "skip_intro",
    "skip_scenes", "smooth_play", "sorry", "sleep_save", "slower_games", "smart_enemies", "smooth_motion", "sound_guide", "soundtrack",
    "special_places", "speech", "speedrun_timer", "spring_jump", "star_finder", "star_haven", "stat_caps", "stereo_3d", "stickers", "stylish_replay",
    "story_extras", "story_recap", "switch_saves", "tattle_alert", "tattle_cards", "text_packs", "text_size",
    "text_speed", "texture_quality", "time_trials", "timing_assist", "timing_notes", "title_menu", "town_offers", "travel",
    "trophy_room", "troubles", "versus", "visits", "volume", "wardrobe", "wardrobe_costumes", "wardrobe_skins",
    "warps", "whats_new", "who_speaks", "wide_audience", "wide_picture", "world_entrances", "your_troubles",
};

bool TakesAll() {
    static const bool s_TakesAll = [] {
        const char* value = getenv("PCE_ALL_FEATURES");
        return value != nullptr && strcmp(value, "1") == 0;
    }();
    return s_TakesAll;
}

}  // namespace

bool IsReady(const std::string& folder) {
    if (TakesAll()) {
        return true;
    }
    for (const char* ready : READY) {
        if (folder == ready) {
            return true;
        }
    }
    return false;
}

bool IsReadyFile(const char* file) {
    std::string path = file;
    for (char& c : path) {
        c = c == '\\' ? '/' : c;
    }
    const char FOLDER[] = "features/";
    const size_t at = path.rfind(FOLDER);
    if (at == std::string::npos) {
        return true;
    }
    const size_t begin = at + strlen(FOLDER);
    return IsReady(path.substr(begin, path.find('/', begin) - begin));
}

}  // namespace features
}  // namespace pce
