#pragma once
// Paper Cut's keys that mean the same as an option this game has. Such a value is kept once, in settings.txt, and either
// menu shows and changes it. A link sleeps while the option's feature isn't ready (framework/ready.h): then the
// key is an ordinary one of Paper Cut's.

namespace pce {
namespace paper_cut {

struct Link {
    const char* key;
    const char* option;
    /**
     * Pairs "KEY:OPTION" where the numbers differ, or null where they are the same. Reading takes the first pair with the
     * option's value, and writing the first with the key's; a value that no pair has isn't passed on.
     */
    const char* values;
};

const Link LINKS[] = {
    {"input_display", "input_display.corner", nullptr},
    // The program and its window
    {"launcher_skip", "launcher_prefs.skip", nullptr},
    {"launcher_sounds", "launcher_prefs.sounds", nullptr},
    {"fullscreen", "window.mode", nullptr},
    {"window_display", "window.screen", nullptr},
    {"window_remember", "window.remember", nullptr},
    {"window_on_top", "window.on_top", nullptr},
    {"pause_unfocused", "window.pause", nullptr},
    // (landscape held one way only is an option of this game alone: landscape there)
    {"orientation", "mobile_display.orientation", "0:0 1:1 2:4 1:2 1:3"},
    {"safe_area", "mobile_display.safe_area", nullptr},
    {"system_bars", "mobile_display.system_bars", nullptr},
    // The picture
    {"bloom", "bloom.strength", nullptr},
    // The controls
    {"rumble", "controllers.rumble", nullptr},
    {"rumble_strength", "controllers.rumble_strength", nullptr},
    {"background_input", "controllers.background", nullptr},
    {"touchpad_scroll", "controllers.touchpad", nullptr},
    {"touch_opacity", "touch.opacity", nullptr},
    {"touch_size", "touch.size", nullptr},
    {"touch_haptics", "touch.haptics", nullptr},
    {"touch_colours", "touch.colours", nullptr},
    {"touch_dpad", "touch.dpad", "1:1 0:1 2:0"},
    {"touch_photo_button", "touch.photo_button", nullptr},
    {"touch_edit_button", "touch.edit_button", nullptr},
    {"auto_run", "touch.auto_run", nullptr},
    {"stick_fixed", "touch.stick_fixed", nullptr},
    {"tap_a", "touch.tap_a", nullptr},
    {"playable_luigi", "play_as.who", nullptr},
    {"luigi_high_jump", "play_as.high_jump", nullptr},
    {"fun_big_heads", "fun.big_heads", nullptr},
    {"fun_moon_gravity", "fun.moon_gravity", nullptr},
    {"fun_spin", "fun.spinning_paper", nullptr},
    {"lua_dev", "code_mods.dev", nullptr},
    {"daily_specials", "shopping.specials", nullptr},
    // More to do in the world, and what other releases had
    {"pg_rawk_hawk", "after_story.rawk_hawk", nullptr},
    {"moon_cannon", "after_story.moon_cannon", nullptr},
    {"pg_boo_quiz", "after_story.boo_quiz", nullptr},
    {"pg_newsletter", "after_story.newsletter", nullptr},
    {"pg_buy_tokens", "after_story.buy_tokens", nullptr},
    {"pg_hide_toadsworth", "after_story.hide_toadsworth", nullptr},
    {"pg_jp_hooktail_frogs", "gamecube_versions.frogs", nullptr},
    {"rs_xnaut_crowd", "gamecube_versions.crowd", nullptr},
    {"rs_jp_flashes", "gamecube_versions.flashes", nullptr},
    {"lab_inn_chats", "inn_chats.on", nullptr},
    {"zess_orders", "kitchen.orders", nullptr},
    {"recipe_cook", "kitchen.book", nullptr},
    {"new_game_plus", "new_game_plus.keep", nullptr},
    {"new_game_plus_from", "new_game_plus.from", nullptr},
    {"pc_badges", "new_items.badges", nullptr},
    {"badge_builder", "new_items.folding", nullptr},
    {"badge_stall_on", "new_items.stall", nullptr},
    {"pc_recipes", "new_items.dishes", nullptr},
    {"heal_all_partners", "partner_care.heal_all", nullptr},
    {"partner_revive", "partner_care.never_zero", nullptr},
    {"photo_jobs", "photo_jobs.on", nullptr},
    {"postcards", "postcards.on", nullptr},
    {"puzzle_help", "puzzle_help.offers", nullptr},
    {"rankup_preview", "rank_up_moves.shows", nullptr},
    {"rules_legend_rank", "rank_up_moves.legend_rank", nullptr},
    {"shared_storage", "shared_storage.shares", nullptr},
    {"spring_jump_standing", "spring_jump.standing_only", nullptr},
    {"star_finder", "star_finder.on", nullptr},
    {"pg_dark_boo", "story_extras.dark_boo", nullptr},
    {"pg_express_dusk", "story_extras.express_dusk", nullptr},
    {"express_mysteries", "story_extras.express_mysteries", nullptr},
    {"field_study", "story_extras.field_study", nullptr},
    {"field_trials", "story_extras.field_trials", nullptr},
    {"partners_home", "visits.partners_home", nullptr},
    {"glitz_champ_pass", "visits.champion_pass", nullptr},
    {"chaos_mode", "chaos_mode.on", nullptr},
    {"badge_try", "badge_try.on", nullptr},
    {"wanted_posters", "side_jobs.posters", nullptr},
    {"treasure_maps", "side_jobs.treasure", nullptr},
    {"fun_cool", "fun.cool_mode", nullptr},
    // The Journal
    {"journal_books", "adventure_book.books", nullptr},
    {"tattle_counts", "adventure_book.defeats", nullptr},
    {"shop_ledger", "adventure_book.sold", nullptr},
    {"clue_notebook", "adventure_book.clues", nullptr},
    {"lab_scrapbook", "adventure_book.scrapbook", nullptr},
    {"lab_adventure_numbers", "adventure_book.chapters", nullptr},
    {"directors_cut", "directors_cut.on", nullptr},
};

}  // namespace paper_cut
}  // namespace pce
