/* Finding features (core/include/port/discover.h): the list of them and the marks each has, kept in discover.txt. No game
 * here: when a feature is ready and the notice are the game's own (discover_pc.c; another game's file). */
#include "port/discover.h"
#include "port/discover_list.h"
#include "port/bg_write.h"
#include "port/file_pc.h"
#include "port/labs.h"
#include "port/mode_lending.h"
#include "port/settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The features. Each line is English (a portTr key) and says what it is and where, in plain words. Show me goes to
   the Start menu's Settings page tab, the cursor on the row label (pause_settings_aurora.c's portPauseSettingsGoTo).
   Ready: polled (pollReady) or said by the feature (portDiscoverReady). */
static const PortDiscoverInfo kInfo[] = {
    {"your_games", "Link your own Paper Mario 64, Super Paper Mario or the remake for more: Settings, Games and mods, Your games.",
     "Games and mods", "Link your games", NULL},
    {"pm64_linked", "Your Paper Mario 64 is linked: its partners appear on their own page in the Party tab, and bosses/music are in Settings.",
     "Games and mods", "Everything Paper Mario 64", "Needs your own Paper Mario 64 linked: Settings, Games and mods, Your games."},
    {"super_blocks", "Super Blocks make a Paper Mario partner stronger: hit one with your hammer.",
     "Games and mods", "Everything Paper Mario 64", "Needs your own Paper Mario 64 linked: Settings, Games and mods, Your games."},
    {"spm_linked", "Your Super Paper Mario is linked: its music and Pixls are in Settings, Games and mods, Super Paper Mario.",
     "Games and mods", "Link Super Paper Mario", "Needs your own Super Paper Mario linked: Settings, Games and mods, Your games."},
    {"ss_linked", "Your Sticker Star is linked: its music is in Settings, Audio, Soundtrack.",
     "Audio", "Soundtrack", "Needs your own Sticker Star linked: Settings, Games and mods, Sticker Star."},
    /* (the Pixls' own notice and page are spm_pixl_party_pc.c's: it says it with portDiscoverReady("pixls")) */
    {"pixls", "Pixls of your Super Paper Mario join you on their own page in the Party tab as you beat their bosses in Star Haven.",
     "Games and mods", "Pixls", "Needs your own Super Paper Mario linked: Settings, Games and mods, Your games."},
    /* (Luigi's partners, off by default and a pack of the presets: ready in Rogueport like Play as; on counts as used) */
    {"luigi_friends", "Turn on Luigi's partners and his friends in Rogueport can join you: Settings, Adventure, or the Luigi's partners pack in Presets.",
     "Adventure", "Luigi's partners", NULL, "luigi_partners"},
    {"pixl_ranks", "Pixls grow stronger with each Crystal Star.",
     "Games and mods", "Pixls", "Needs your own Super Paper Mario linked: Settings, Games and mods, Your games."},
    /* (said by spm_bosses_aurora.c once one of them stands in Star Haven) */
    {"spm_bosses", "Super Paper Mario's bosses wait in Star Haven, reached from Rogueport's plaza, and free its Pixls: Settings, Games and mods, Super Paper Mario.",
     "Games and mods", "Super Paper Mario bosses", "Needs your own Super Paper Mario linked: Settings, Games and mods, Your games."},
    /* (said by pm64_haven_aurora.c the first time Mario is in Rogueport's plaza with Star Haven open; used once he
       is there) */
    {"haven_pipe", "A gold pipe in a corner of Rogueport's plaza leads to Star Haven.",
     "Games and mods", "Link your games", NULL},
    /* (said by spm_foes_aurora.c once a mode's fight has them) */
    {"spm_foes", "Super Paper Mario's enemies join the modes' fights, Tippi's Tattles with them: Settings, Games and mods, Super Paper Mario.",
     "Games and mods", "Super Paper Mario foes", "Needs your own Super Paper Mario linked: Settings, Games and mods, Your games."},
    /* (said by ss_looks_pc.c once the first foe is drawn as its Sticker Star cousin) */
    {"ss_looks", "Foes are drawn as their Sticker Star selves: Settings, Games and mods, Sticker Star.",
     "Games and mods", "Sticker Star looks", "Needs your own Sticker Star linked: Settings, Games and mods, Sticker Star."},
    /* (said by ss_things_aurora.c once the Thing collector stands in Star Haven) */
    {"ss_things", "A Toad in Star Haven, above the clouds, reached from Rogueport's plaza, sells your Sticker Star's Things: Settings, Games and mods, Sticker Star.",
     "Games and mods", "Sticker Star Things", "Needs your own Sticker Star linked: Settings, Games and mods, Sticker Star."},
    /* (said by dark_boo_pc.c once its story point is reached: the story over, the Atomic Boo beaten) */
    {"pg_dark_boo", "A stronger Atomic Boo waits in Creepy Steeple's hall: Settings, Extras, Story extras.",
     "Extras", "Atomic Dark Boo", "Needs the story finished and the Atomic Boo beaten in Creepy Steeple."},
    /* (said by ss_bosses_aurora.c once one of them stands in Star Haven) */
    {"ss_bosses", "Sticker Star's bosses wait in Star Haven, above the clouds, reached from Rogueport's plaza: Settings, Games and mods, Sticker Star.",
     "Games and mods", "Sticker Star bosses", "Needs your own Sticker Star linked: Settings, Games and mods, Sticker Star."},
    /* (said by pixl_flip3d_pc.c once Tippi is out with Mario) */
    {"flip_3d", "With Tippi out, hold {X} to flip the view to 3D, as in Super Paper Mario.",
     "Games and mods", "Flip to 3D", "Needs Tippi out with Mario: the Pixls on, Tippi in Goombella's place."},
    /* (the remake look in three: its characters and menus on once linked, its rooms Experimental; the rooms named only while
       labs.h PORT_REMAKE_ROOMS is 1) */
#if PORT_REMAKE_ROOMS
    {"remake_look", "Your remake's files are linked: its characters and menus are on, and its rooms can join them. Settings, Graphics.",
#else
    {"remake_look", "Your remake's files are linked: its characters and menus are on. Settings, Graphics.",
#endif
     "Graphics", "Remake characters",
     "Needs the files of your own remake linked: Settings, Games and mods, Your games."},
#if PORT_REMAKE_ROOMS
    /* (Auto stepped down after measuring the first remake room: remake_look.cpp; said by it, once) */
    {"remake_auto_rooms", "Remake rooms set to lighter, to keep this device smooth: Settings, Graphics.", "Graphics",
     "Remake rooms", "Needs Remake rooms on Auto."},
    {"remake_auto_rooms_off", "Remake rooms set to their base light, to keep this device smooth: Settings, Graphics.",
     "Graphics", "Remake rooms", "Needs Remake rooms on Auto."},
    {"remake_auto_rooms_gone", "Remake rooms turned off, to keep this device smooth: Settings, Graphics.",
     "Graphics", "Remake rooms", "Needs Remake rooms on Auto."},
#endif
    {"remake_auto_chars", "Remake characters set to lighter, to keep this device smooth: Settings, Graphics.",
     "Graphics", "Remake characters", "Needs Remake characters on Auto."},
    {"play_as", "Play as Luigi, Peach or Bowser: Settings, Adventure, Style and hero, Play as.", "Adventure", "Play as",
     NULL, "playable_luigi"},
    {"brothers", "Brothers mode: Luigi comes along on the adventure, for one player or two. Settings, Multiplayer.",
     "Multiplayer", "Brothers mode", NULL, "brothers_mode"},
    {"item_wheel", "Hold {Z} in the field (or {R}) for the item wheel: point at an item and let go.", "Controls",
     "Item wheel", NULL},
    /* (off by default, no ROM needed since 0.6.0: on counts as used) */
    {"spin_dash", "Spin Dash: a tap of {L} and Mario dashes forward spinning. Settings, Adventure.", "Adventure",
     "Spin Dash", NULL, "pm64_spin"},
    /* (on by default: ready with a Paper Mario 64 partner in the party, used on a good press: pm64_partner_pc.c) */
    {"pm64_stylish", "Paper Mario 64 partners have Stylish moves too: press {A} as they land or bounce back after an attack. Settings, Games and mods.",
     "Games and mods", "Stylish moves", "Needs a Paper Mario 64 partner in your party."},
    /* (no key: Sprint is on by default; used once it is held, gameplus2_pc.c) */
    {"sprint", "Hold {BOOST} to sprint: Mario runs faster. Settings, Helpers, Speed.", "Helpers", "Sprint", NULL},
    /* (GitHub #129, on by default: ready with the Super Hammer or Tube Mode, used once a spin is turned for the player:
       assist_pc.c) */
    {"stick_spin", "Tube Mode and the spin hammer without spinning the stick: hold {B} or {R} and let go of it. Settings, Accessibility, Ways to play.",
     "Accessibility", "Hold to spin", "Needs the Super Hammer or Tube Mode.", NULL},
    /* (shop_bag_badges.cpp's four: off by default, on counts as used) */
    {"shop_qty", "Buy several at once: choose how many in shops, with the total. Settings, Helpers, Saving and collecting.",
     "Helpers", "Buy several at once", NULL, "shop_qty"},
    {"full_bag_store", "With the bag full, the item you leave behind can go to storage: Settings, Helpers, Saving and collecting.",
     "Helpers", "Send it to storage", NULL, "full_bag_store"},
    {"badge_favs", "Star your favourite badges and show one kind in Find on the Badges list: Settings, Helpers, Partners and badges.",
     "Helpers", "Badge favourites", NULL, "badge_favs"},
    {"pm64_save_gift", "Rowf can give you the badges your own Paper Mario 64 save owned: Settings, Games and mods, Paper Mario 64.",
     "Games and mods", "Rowf's parcel", "Needs your own Paper Mario 64 linked: Settings, Games and mods, Your games.",
     "pm64_save_gift"},
    /* (ideas M batch: ready when the feature itself says so) */
    {"ss_kersti", "Kersti floats beside Mario: ask her about a room with {KERSTI}, or click or tap her. Settings, Games and mods, Sticker Star.",
     "Games and mods", "Kersti", "Needs your own Sticker Star linked: Settings, Games and mods, Sticker Star."},
    /* (said by pm64_dojo_aurora.c once The Master stands in Star Haven) */
    {"pm64_dojo", "The Master's dojo from Paper Mario 64 is open in Star Haven, reached from Rogueport's plaza: Settings, Games and mods, PM64: foes and more.",
     "Games and mods", "PM64 dojo", "Needs your own Paper Mario 64 linked: Settings, Games and mods, Your games."},
    {"pm64_reunions", "Your Paper Mario 64 partners and their TTYD partners can meet at an inn: Settings, Games and mods, Paper Mario 64.",
     "Games and mods", "PM64 reunions", "Needs your own Paper Mario 64 linked: Settings, Games and mods, Your games."},
    /* (pm64_spirits_pc.c: ready once a Crystal Star has brought a Star Spirit's power) */
    {"pm64_spirit_moves", "The Star Spirits lend Mario their powers: new Specials in battle, one with each Crystal Star. Settings, Games and mods.",
     "Games and mods", "Star Spirit moves", "Needs your own Paper Mario 64 linked and a Crystal Star."},
    /* (pm64_spirits_pc.c: ready once the seven Crystal Stars bring the Star Beam) */
    {"pm64_star_beam", "The Star Spirits' Star Beam ends every enemy's boosts: the last Special in battle. Settings, Games and mods.",
     "Games and mods", "Star Beam", "Needs your own Paper Mario 64 linked and all seven Crystal Stars."},
    {"theatre_frame", "A paper theatre's curtains can fill the black bars beside the picture: Settings, Graphics, Paper and 3D.",
     "Graphics", "Theatre frame", NULL, "theatre_frame"},
    /* (ballot 2 #9, on by default: ready once a Tattle card shows its notes; guard_notes_pc.c) */
    {"guard_notes", "A Tattle card in the Journal lists the moves of that foe you've seen, with their Superguards: the Journal, Tattle Log.",
     "Accessibility", "Guard notes", "Needs a foe in the Tattle Log.", NULL},
    /* (ballot 2 #82, on by default: ready in a battle with fans in the wings of a wide picture; wide_audience_pc.c) */
    {"wide_audience", "On a battle picture wider than 16:9, the audience goes on beside the theatre: Settings, Display, Picture.",
     "Graphics", "Wide audience", "Needs a battle wider than 16:9: Display, Bars where a scene ends off.", NULL},
    {"remake_chapter_cards", "With the remake's menus on, chapter cards hang down as the remake's do: Settings, Graphics, Remake look and HD.",
     "Graphics", "Chapter cards", "Needs the remake linked and Remake menus on."},
    {"flip_secrets", "Some rooms hide things only Flip to 3D shows: flip with Tippi and look down the room. Settings, Games and mods, Super Paper Mario.",
     "Games and mods", "Flip secrets", "Needs Tippi: your own Super Paper Mario linked."},
    {"battle_maker", "Make a battle of your own and share it as a code: Settings, Modes, Battles, Battle maker.",
     "Modes", "Battle maker", NULL},
    {"more_music", "Another Paper Mario's music can play here, from files of your own copy: Settings, Audio, Soundtrack.",
     "Audio", "Other soundtracks", "Needs music files you extracted from your own copy, in the music folder."},
    {"partner_wheel", "Hold {SWAP} for the partner wheel: point at a partner and let go.",
     "Controls", "Partner wheel", "Needs two partners."},
    {"photo_mode", "{PHOTO}: Photo mode, the game held still, the camera all the way round, a picture taken. Settings, Tools, Streaming.",
     "Tools", "Photo mode", NULL},
    {"fast_travel", "Fast travel: go to a place you've been from the Journal's map. Settings, Helpers, Travel and maps.",
     "Helpers", "Fast travel", "Needs a few places visited."},
    {"special_places", "More rooms can join the Journal map's Special places: Settings, Helpers, Travel and maps.", "Helpers",
     "More Special places", NULL, NULL}, /* (on by default: no key) */
    /* (battle aids and Who's speaking, each its own setting: ready in a battle; battle_aids_pc.c) */
    {"damage_preview", "See the damage a move would do as you pick its target: Settings, Accessibility, Battle info.",
     "Accessibility", "Damage preview", NULL, "damage_preview"},
    {"battle_retry", "Start a battle over from its first turn, from Tactics: Settings, Helpers, Battle.",
     "Helpers", "Retry this battle", NULL, "battle_retry"},
    {"calm_camera", "A gentler battle camera, for motion sickness: Settings, Accessibility, Seeing.", "Accessibility",
     "Calmer camera", NULL, "calm_camera"},
    {"who_speaks", "Name tags on speech balloons say who's talking: Settings, Accessibility, Hearing and reading.",
     "Accessibility", "Who's speaking", NULL, "who_speaks"},
    /* (ballot 2's battle aids, on by default: no key; battle_aids_pc.c, battle_badges_pc.c) */
    {"status_odds", "Picking a target, see a move's chance to make it sleep, dizzy and the like: Settings, Accessibility, "
                    "Battle info.",
     "Accessibility", "Status odds", "Needs a battle.", NULL},
    {"battle_badges", "Tactics has Badges: see what you're wearing, or change badges for a turn. Settings, "
                      "Accessibility, Battle info.",
     "Accessibility", "Badges in battle", "Needs a battle.", NULL},
    {"easy_first_strike", "Your hammer and stomps reach field enemies a little farther, for easier First Strikes: "
                          "Settings, Adventure, Style and hero.",
     "Adventure", "Easier First Strikes", "Needs the hammer.", NULL},
    {"danger_lines", "With Power Rush, Last Stand or the like on, a bar under the HP marks Danger and Peril: Settings, "
                     "Accessibility, Battle info.",
     "Accessibility", "Danger lines", "Needs a Danger or Peril badge on.", NULL},
    /* (Scene descriptions, its own setting: ready in Rogueport or with Read text aloud on; scene_describe_aurora.c) */
    {"scene_describe", "With Read text aloud on, hear what happens on screen in the story's scenes: Settings, "
     "Accessibility, Hearing and reading.", "Accessibility", "Scene descriptions", NULL, "scene_describe"},
    /* (Find your way by sound, its own setting: ready in the field, sound_guide_pc.c) */
    {"sound_guide", "Sounds that point to the ways out, people and items, and the room read aloud: Settings, Accessibility, Finding your way.",
     "Accessibility", "Sound guide", NULL, "sound_guide"},
    /* (idea ballot 2's helpers for exploring, core/include/port/explore_aids.h: each ready where it first shows or can;
       the ones on by default are used once they have been seen at work, the others once turned on) */
    {"landing_marker", "A paper dot under Mario in the air shows where he lands: Settings, Accessibility, Finding your way.",
     "Accessibility", "Landing marker", NULL, NULL},
    {"corner_map", "A small live map of the area can sit in a corner of the picture: Settings, Accessibility, Finding your way.",
     "Accessibility", "Corner map", NULL, "corner_map"},
    {"signposts", "Pipes and doors you've used say where they lead as you pass: Settings, Accessibility, Finding your way.",
     "Accessibility", "Signposts", NULL, NULL},
    {"partner_aids", "Guides on the floor for Bobbery's fuse, Yoshi's flutter, Flurrie's gust and Koops's shell: Settings, Accessibility, Finding your way.",
     "Accessibility", "Partner aids", "Needs Koops, Flurrie, Yoshi or Bobbery in your party.", "partner_aids"},
    {"stay_beaten", "Foes you beat stay away for your next three visits to their room: Settings, Helpers, Travel and maps.",
     "Adventure", "Foes stay beaten", NULL, NULL},
    {"quick_moments", "Item-get poses, chests, Save Blocks and pipes can go by twice as fast: turn on Quicker moments in Settings, Helpers, Speed.", "Helpers",
     "Quicker moments", NULL, NULL},
    {"wheel_abilities", "On the partner wheel, point at a partner and press {X}: out they come, using their ability. Settings, Controls, Mouse and more.",
     "Controls", "Partner wheel/Wheel abilities", "Needs two partners in your party.", NULL},
    /* (idea ballot 2's helps for stuck players: Puzzle help ready in a puzzle's room, used once a hint is taken;
       Partner spots ready in a room with a spot, used once on: puzzle_help_aurora.c, partner_spots_aurora.c) */
    {"puzzle_help", "Stuck on a room's puzzle? Your partner offers hints, and can solve it for you: Settings, Accessibility, Finding your way.",
     "Accessibility", "Puzzle help", NULL, NULL},
    {"partner_spots", "Faint partner faces can mark the spots where a partner can help: Settings, Accessibility, Finding your way.",
     "Accessibility", "Partner spots", "Needs Koops, Yoshi, Flurrie, Bobbery or Vivian in your party.", "partner_spots"},
    {"audience_requests", "Let the crowd call out wishes in battle, for fans and Star Power: Settings, Adventure, Twists.",
     "Adventure", "Audience requests", NULL, "audience_requests"},
    /* (battle notes, port/include/port/battle_notes.h: ready in a battle, Fight preview once Goombella has joined;
       battle_notes_pc.c. Stylish cue is off by default, its own setting the key; the others are on, used when seen) */
    {"stylish_cue", "A star can show when a press would make a move Stylish: Settings, Accessibility, Action commands.",
     "Accessibility", "Stylish cue", NULL, "stylish_cue"},
    {"battle_log", "Read what happened in a battle, turn by turn: Tactics, Battle log (or {BATTLELOG}).",
     "Accessibility", "Battle log", NULL, NULL},
    {"audience_notes", "Find out what each kind in the crowd does: point at one, or pick The crowd in Tactics.",
     "Accessibility", "Audience notes", NULL, NULL},
    {"fight_preview", "Near a foe you've Tattled, a card shows the group its fight brings: Settings, Accessibility, Battle info.",
     "Accessibility", "Fight preview", "Needs a foe's kind in the Tattle Log.", NULL},
    /* (a difficulty option, off by default: ready in a battle, smart_foes_pc.c) */
    {"smart_foes", "Enemies can choose better: the weaker of you two first, a heal when low. Settings, Adventure, Difficulty and battle rules.",
     "Adventure", "Smarter enemies", NULL, "smart_foes"},
    /* (next release, on by default: ready at a chapter's first postcard, or once in Rogueport; used when looked at) */
    {"postcards", "Each chapter's end sends a postcard of it, from a picture you took there: the Journal's Scrapbook.",
     "Journal", "Postcards", NULL},
    {"challenge_seals", "Finish a chapter with a challenge rule on from its start for a seal on the file: Settings, Adventure, Challenges, Rule sets.",
     "Adventure", "Challenge seals", NULL},
    {"title_follows", "The title screen follows your last saved file: its chapter's sky and its partners on stage.",
     "Extras", "Title follows your file", NULL},
    /* (ballot 2: the run rules, run_rules_pc.c; ready in Rogueport, used once one is on) */
    {"partner_permadeath", "A partner knocked out is gone for the file, as in a Nuzlocke run: Settings, Adventure, "
     "Challenges.", "Adventure", "Partner permadeath", NULL, "challenge_permadeath"},
    {"more_rules", "No level-ups, one partner only or no badges, kept honest: Settings, Adventure, Challenges.",
     "Adventure", "More rules", NULL},
    {"luigi_challenge", "No level-ups, but every badge costs 1 BP: Settings, Adventure, Challenges, Rule sets.",
     "Adventure", "Luigi's challenge", NULL, "challenge_luigi"},
    /* (pit_return_aurora.c: ready once a rest floor's pipe keeps a floor) */
    {"pit_return", "Leave the Pit of 100 Trials by a rest floor's pipe, and your next visit can start there.",
     "Extras", "Back to your Pit floor", NULL},
    /* (rando_seeds.cpp: ready once a randomizer file is played) */
    {"rando_importance", "A randomizer find's notice says whether the seed needs it to win: Settings, Adventure, "
     "Randomizer.", "Adventure", "Importance colours", NULL},
    {"seeds_played", "The seeds you've played, to play again or share: Settings, Adventure, Randomizer.", "Adventure",
     "Seeds you've played", NULL},
    {"shine_hunt", "The open world can ask for Shine Sprites instead of Crystal Stars: Settings, Adventure, Randomizer.",
     "Adventure", "Built-in randomizer", NULL},
    /* (Device check: a button, no setting of its own; device_check.cpp) */
    {"device_check", "Let the game suggest graphics settings for this device: Settings, Graphics, Quality, Device check.",
     "Graphics", "Device check", NULL, NULL},
    /* (Minigame assists: three choices, Show me lands on the first; minigame_assist_pc.c) */
    {"minigame_assists", "The Pianta Parlor's games, Peach's dance and Bowser's stages can play slower: Settings, "
     "Accessibility, Ways to play.", "Accessibility", "Pianta Parlor speed", NULL, "minigame_parlor_speed"},
    /* (Skip the tutorials and Pause during scenes, each its own setting: tutorials_pc.c, scene_skip_pc.c) */
    {"skip_tutorials", "On a second run, leave the story's lessons out: Settings, Helpers, Skip and rewind.", "Helpers",
     "Skip the tutorials", NULL, "skip_tutorials"},
    {"scene_pause", "Hold a scene and its music with {START}: Settings, Helpers, Skip and rewind.", "Helpers",
     "Pause during scenes", NULL, "scene_pause"},
    /* (playing together, more ways: play_together.h. Buddy mode ready with two players, the watchers' seat online,
       the rest in Rogueport; the two on by default have no key) */
    {"buddy_mode", "Buddy mode: a young co-op player's character takes no damage and guards by itself. Settings, Multiplayer, Co-op.",
     "Multiplayer", "Buddy mode", "Needs a second player.", "buddy_mode"},
    /* (ready when player 3 or 4 joins: second_player_pc.c; used at their first strike, Tattle or relay switch) */
    {"coop_p34", "Players 3 and 4: B on an enemy strikes first, Goombella's X tattles, and battles pass them the partner: Settings, Multiplayer.",
     "Multiplayer", "Idle players in the crowd", "Needs a third player.", NULL},
    {"watch_crowd", "People watching your online battles cheer from the crowd and toss a Mushroom now and then: Settings, Multiplayer, Brothers and teams.",
     "Multiplayer", "Watchers in the crowd", "Needs an online room.", NULL},
    {"relay_play", "Relay playthrough: friends play one save a chapter each, and the Journal keeps who played which. Settings, Multiplayer, Notes and echoes.",
     "Saves", "Relay playthrough", NULL, "relay_play"},
    {"send_resume", "Send saves to another device also sends where you stopped, to continue there: Settings, Saves.",
     "Saves", "Send where you stopped", NULL, NULL},
#ifdef __ANDROID__
    {"android_sync", "Saves can follow you between this phone and your computer through a synced folder: Settings, Saves.",
     "Saves", "Sync saves through a folder", NULL, NULL},
#endif
    /* (on by default, each its own row: their files say when they're ready and used; world_people_aurora.c's) */
    {"album", "Every badge, item and key item, with hints for the missing ones: the Journal's Progress book, Album.",
     "Journal", "Album", NULL},
    {"pc_guide", "A guide in Rogueport's plaza tells you what's new in Paper Cut: talk to the Toad there.", "Journal",
     "Paper Cut guide", NULL},
    {"missable_headsup", "A card warns you when a foe may never be met again: Settings, Helpers, Saving and collecting.",
     "Helpers", "Tattle heads-up", NULL},
    {"field_study", "Professor Frankly can set up fights with the foes your Tattle Log is missing: visit his house.",
     "Extras", "Field studies", NULL},
    {"partners_home", "Your partners wait around the world after the story: talk to one to swap them in.", "Extras",
     "Partners at home", NULL},
    /* (small comforts, each its own setting: ready in Rogueport, Warp home with Fast travel on; niceties_pc.c) */
    {"warp_home", "Warp home: {Z} on the Journal's map takes Mario straight to Rogueport. Settings, Helpers, Travel and maps.",
     "Helpers", "Warp home", "Needs Fast travel on.", "travel_home"},
    {"see_enemy_hp", "See every enemy's HP before it's Tattled: Settings, Accessibility, Battle info.", "Display",
     "See enemy HP", NULL, "see_enemy_hp"},
    {"longer_timers", "Twice the time on the story's countdowns: Settings, Accessibility, Ways to play.",
     "Accessibility", "Longer timers", NULL, "countdown_more_time"},
    {"music_carry_on", "An area's music can pick up where it left off: Settings, Audio, Soundtrack.", "Audio",
     "Music carries on", NULL, "music_carry_on"},
    {"music_map", "Hear each place's music on the Journal's map: Settings, Audio, Soundtrack.", "Audio",
     "Music on the map", NULL, "music_map_preview"},
    {"partner_voices", "Partners can make sounds of their own as they join a fight or level up: Settings, Audio, Volume.",
     "Audio", "Partner voices", NULL, "volume_partner_voices"},
    /* (idea ballot 2: accessibility, each its own setting or key; access_more.cpp) */
    {"auto_pages", "Message pages can turn themselves after time to read them: Settings, Accessibility, Hearing and "
     "reading.", "Accessibility", "Auto-turn pages", NULL, "auto_pages"},
    {"hazard_outline", "Spikes, water that hurts, fire bars and Bullet Bills can be marked in a bright colour: Settings, "
     "Accessibility, Seeing.", "Accessibility", "Hazard outlines", NULL, "hazard_outline"},
    {"battle_status", "In a battle, B (or a tap on Mario's HP) reads everyone's HP and status aloud: Settings, "
     "Controls, Controllers, Bindings.", "Controls", "Bindings", "Needs a battle.", NULL},
    /* (idea ballot 2: mods; creations.cpp) */
    {"new_mod", "Make a mod of your own in a press: Settings, Games and mods, Mods, New mod.", "Games and mods",
     "Mods", NULL, NULL},
    {"bundle_creations", "Share your levels, Troubles, battles and enemies as one mod: Settings, Games and mods, Mods.",
     "Games and mods", "Mods", "Needs something made in a maker.", NULL},
    /* (ballot 2, quality of life: each its own setting, on by default) */
    {"recipe_cook", "At Zess T.'s counter, cook a dish again straight from your recipe book.", "Extras",
     "Cook from the book", "Needs a dish cooked at Zess T.'s.", NULL},
    {"exact_numbers", "Item and badge descriptions show their numbers: in the Start menu's Items and Badges pages, shops and battle.",
     "Accessibility", "Exact numbers", NULL, NULL},
    {"badge_totals", "The worn badges' totals: on the Start menu's Badges page, in its help on All Badges and Equipped Badges.",
     "Helpers", "Badge loadouts", NULL, NULL},
    {"rankup_preview", "Rank-up moves: Merlon's partner list shows the move each partner learns next, its FP and what it does. Settings, Helpers, Partners and badges.",
     "Helpers", "Legend rank", NULL, NULL},
    {"badge_try", "Try a badge before you buy: Try it first at the Howz of Badges or Dazzle's. Settings, Extras, New badges and dishes.",
     "Extras", "Try badges first", NULL, NULL},
    {"settings_moment", "Before a boss or in the Pianta Parlor, the Start menu's Settings starts with the few settings that fit: Settings, General, Tips.",
     "General", "Settings for now", NULL, NULL},
    {"loadout_codes", "Share a badge loadout as a code, or load a friend's: the Badges page's Loadouts.", "Helpers",
     "Badge loadouts", NULL, NULL},
    /* (side jobs in the world, each its own setting, on by default: core/include/port/side_jobs.h) */
    {"parlor_league", "The Pianta Parlor's games have medals and a weekly target: read the Parlor's ranking board.",
     "Extras", "Parlor league", NULL, NULL},
    {"zess_orders", "Zess T. posts a dish of the day in Rogueport's plaza: bring it to her that day.", "Extras",
     "Zess T.'s orders", "Needs Zess T.'s kitchen open.", NULL},
    {"photo_jobs", "A reporter in Rogueport's plaza pays for pictures: talk to him for a photo job.", "Extras",
     "Photo assignments", "Needs chapter 1 begun.", NULL},
    /* (ballot 2's adventure extras: core/include/port/b2_adventure.h) */
    {"wanted_posters", "A Toad by Rogueport's wanted posters has a bounty for you: talk to him to read the newest one.",
     "Extras", "Wanted posters", "Needs chapter 1 finished.", NULL},
    {"treasure_maps", "This week's treasure map is at the Rogueport shop: talk to the keeper, then dig at the X.",
     "Extras", "Treasure maps", "Needs chapter 1 finished.", NULL},
    {"prince_mush", "Prince Mush waits in the Glitz Pit's backstage hall for an Exhibition Match: talk to him.",
     "Extras", "Prince Mush", "Needs Jolene's trouble done, and his letter.", NULL},
    {"field_trials",
     "A Toad coach in the first room under Rogueport times each partner's field skill in the game's own rooms. Medals "
     "pay coins and badges.",
     "Extras", "Field trials coach", "Needs chapter 1 finished.", NULL},
    /* (ballot 2, each its own setting, on by default: troubles_more_pc.c and clue_notebook_pc.c say them ready) */
    {"troubles_more", "The Trouble Center lets you hold up to three Troubles at once: take more from its board.",
     "Extras", "Several Troubles", "Needs a Trouble taken.", NULL},
    {"trouble_notes", "Each Trouble you hold has a note on the Journal's map, where the one who asked is.", "Extras",
     "Troubles on the map", "Needs a Trouble taken.", NULL},
    {"clue_notebook", "Clues you've read, like codes and riddles, are kept in the Journal's Notes.", "Journal",
     "Clue notebook", "Needs a clue read.", NULL},
    {"rando_readings", "In a randomizer file, Merluvlee under Rogueport tells where a partner or a key item landed.",
     "Adventure", "Merluvlee's readings", "Needs a randomizer or Archipelago file.", NULL},
    {"chapter_boards", "Each chapter has its own leaderboard, and the Playbill can race the board's best ghost.",
     "Modes", "Chapter boards", "Needs the story finished.", NULL},
    /* (each its own switch: Show me lands on the switch, kLabs' name for it; the Scrapbook's is on by default,
       so it has no key, the rest are off by default) */
    {"scrapbook", "The Scrapbook keeps a picture of each of the story's big moments: Settings, Journal, Progress.",
     "Journal", "Scrapbook", NULL, NULL},
    {"inn_chats", "Partners can chat about the chapter while Mario sleeps at an inn: Settings, Extras, Just for fun.",
     "Extras", "Partner chats at inns", NULL, "lab_inn_chats"},
    {"screening_room", "The screening room plays any scene you've seen again: a Toad in the trophy room shows you in. Settings, Modes, Story.",
     "Modes", "Screening room", "Needs the Thousand-Year Door opened.", "lab_screening_room"},
    {"legend_rank", "Legend rank: a fourth partner rank after Ultra, a new move for each partner. Settings, Helpers, Partners and badges.",
     "Helpers", "Legend rank", NULL, "rules_legend_rank"},
    {"badge_builder", "Combine two badges into one that does both: Settings, Extras, New badges and dishes.",
     "Extras", "Fuse badges", NULL, "badge_builder"},
    {"badge_draft", "Badge draft: each chapter's title card offers three badges to pick one from. Settings, Adventure, Twists.",
     "Adventure", "Badge draft", NULL, "remix_badge_draft"},
    {"remix", "Remix: new enemy groups, traits and bosses with new phases in the story. Settings, Adventure, Twists.",
     "Adventure", "Remix", NULL, "lab_remix_v2"}, /* (its preset row stays on Twists with the switch off, 0.7.1) */
    /* (story points: after chapter 3, after the credits) */
    {"after_story", "Small changes after the story: the Moon cannon, Rawk Hawk in the locker room, dusk rides on the Excess Express. Settings, Extras, After the story.",
     "Extras", "After-the-story touches", "Needs chapter 3 cleared.", "pg_rawk_hawk"},
    /* (on by default: used once a door opens for it, glitz_champ_pass_pc.c) */
    {"champ_pass", "After chapter 3, the Glitz Pit's guards let the champion into every room but the ring: Settings, Extras, After the story.",
     "Extras", "Champion's pass", "Needs chapter 3 cleared.", NULL},
    {"directors_cut", "The Director's Cut: new rooms and changes after the credits. Settings, Adventure, Twists.",
     "Adventure", "Director's Cut", "Needs the story cleared.", "directors_cut"},
    {"chapters2", "Chapter select: each chapter's stamp, best time and a fair kit. Settings, Modes, Story.",
     "Modes", "Chapter select", "Needs the story cleared.", NULL},
    {"exhibition_medals", "Champions' medals: three medals a team in the exhibition matches, and a gauntlet. Settings, Modes, Battles.",
     "Modes", "Champions' medals", "Needs the story cleared.", "lab_exhibition_medals"},
    /* (playing with others) */
    {"split_screen", "With players apart in co-op, the screen can split in two: Settings, Multiplayer, Co-op.",
     "Multiplayer", "Split screen", "Needs a second player.", "split_screen"},
    {"echoes", "Paper echoes: faint shapes of other players passing through your room. Settings, Multiplayer.",
     "Multiplayer", "Paper echoes", NULL, "paper_echoes"},
    {"online_rooms", "A room can go on without its host, be passed to a guest, or let each play their own game: Settings, Multiplayer.",
     "Multiplayer", "Pass the room", "Needs an online room played.", "lab_handoff"},
    /* (other ways to play) */
    {"randomizer", "A shuffled adventure on a new file: items and badges in new places. Settings, Adventure, Randomizer.",
     "Adventure", "Built-in randomizer", NULL},
    {"archipelago", "Archipelago: one adventure shared with other games and players, no mod needed. Settings, Adventure, Randomizer.",
     "Adventure", "Archipelago", NULL},
    /* (the ambers: there in Settings, but nothing in the game says so) */
    {"accessibility", "Help with action commands, text size, reading aloud and more: Settings, Accessibility.",
     "Accessibility", "Action commands: attacks", NULL},
    {"mods", "Mods and texture packs from the mods folder: Settings, Games and mods, Mods.", "Games and mods", "Texture packs", NULL},
    /* (Mods > Browse: the manager's own tab, beside Installed; Show me lands on its Downloads switch's row) */
    {"mod_browse", "Find mods to download, and gameplay mods picked by hand: Settings, Games and mods, Mods, Browse.",
     "Games and mods", "Watch the Downloads folder", NULL},
    {"bros_attacks", "Bros. Attacks: Mario and Luigi's combo moves, from the Bros. entry in battle. Settings, Multiplayer.",
     "Multiplayer", "Bros. Attacks", "Needs Brothers mode on."},
    {"curtain_call", "The cast can take a bow after the credits, your adventure summed up: Settings, Modes, Story.",
     "Modes", "Modes shown/Curtain call", "Needs chapter 8 reached.", "lab_curtain_call"},
    /* (a ticket held: the prizes take real days; the editor sets the next draw, no clock change: Discord 11-26) */
    {"lottery", "No need to change your clock for the Happy Lottery: Settings, Tools, Edit the file, Lottery editor.",
     "Tools", "Lottery editor", "Needs a lottery ticket."},
    /* (Tools > Edit the file's Items: a tester found it only by search, Discord #testers 11-26; used once one is given,
       practice_tools_pc.c) */
    {"item_editor", "Give Mario any item, badge or key item (counts as practice): Settings, Tools, Edit the file, Items.",
     "Tools", "Items", NULL},
    /* (the Start menu's Save state and Load state, core/include/port/quick_states.h: used once it's on) */
    {"quick_states", "Save and load the game in quick slots from the Start menu: Settings, Tools, Practice states, Quick states.",
     "Tools", "Quick states", NULL, "quick_states"},
    /* (core/include/port/changed_settings.h: ready at Rogueport, used once one is put back) */
    {"changed_settings", "A dot marks each setting you've changed: Settings, General, Changed settings puts them back.",
     "General", "Changed settings", NULL},
    /* (core/include/port/try_changes.h: ready at Rogueport, used once its card is answered) */
    {"try_changes", "Change how the game looks or sounds, play a few seconds, then Keep or Undo: Settings, General, Try changes.",
     "Display", "Try changes", NULL},
    /* (clip_that.cpp: the last half minute kept as a video, on a key: used once it's on) */
    {"clip_that", "Save the last half minute of play as a video on one key: Settings, Tools, Clip that.",
     "Tools", "Clip that", NULL, "clip_that"},
    /* (said by char_pack_pc.c once a partner's character pack loads) */
    {"partner_packs", "A partner's character pack is in: wear it from the Wardrobe, that partner's Skin row.",
     "Games and mods", "Character packs", NULL},
    /* (mod_sets.cpp: inside the Mods panel) */
    {"mod_sets", "Keep the mods you have on as a named set, and share it as a list: Settings, Games and mods, Mods, Mod sets.",
     "Games and mods", "Mod sets", NULL},
    /* (loop_finder.cpp: inside the Music folder panel) */
    {"loop_finder", "Find a clean loop point for your own music files: Settings, Audio, Soundtrack, Music folder.",
     "Audio", "Loop finder", NULL},
    /* (ready with Paper Mario 64 or Super Paper Mario linked; used once a player's file plays for one: music_pc.c) */
    {"linked_music_files", "Your own music files can replace Paper Mario 64's and Super Paper Mario's songs too, boss battles included: Settings, Audio, Soundtrack, Music folder.",
     "Audio", "Music folder", "Needs your own Paper Mario 64 or Super Paper Mario linked: Settings, Games and mods, Your games."},
    /* (community_goal.cpp: opt-in, nothing sent until it's on) */
    {"weekend_goal", "Help one shared goal with everyone each weekend, for a Wardrobe theme: Settings, Multiplayer, Weekend goal.",
     "Multiplayer", "Weekend goal", NULL, "community_goal"},
    /* (rando_plan.cpp) */
    {"rando_plan", "Pick where some randomizer items go and share the plan: Settings, Adventure, Randomizer, Plan your own.",
     "Adventure", "Plan your own", NULL},
    /* (ballot 2, presentation and audio: ready when the feature itself says so) */
    {"remake_gallery", "The trophy room's wall has a page of the remake's art, opened by the Star Pieces you find: Settings, Games and mods, Remake.",
     "Games and mods", "Art gallery", "Needs the files of your own remake linked: Settings, Games and mods, Your games.", "remake_gallery"},
    {"place_music", "Pick the music each place plays from another soundtrack you linked: Settings, Audio, Soundtrack.",
     "Audio", "Places' music", "Needs another soundtrack linked: Settings, Audio, Soundtrack.", "place_music"},
    {"nostalgic_tunes", "Dazzle has a badge that brings the game's own music back while worn: Settings, Audio, Soundtrack.",
     "Audio", "Nostalgic Tunes", "Needs another soundtrack chosen: Settings, Audio, Soundtrack.", "nostalgic_tunes"},
    /* (star_finder_pc.c: ready while Dazzle has it; used once it is worn) */
    {"star_finder", "Dazzle has a badge that chimes near Star Pieces and Shine Sprites not found yet: Settings, Extras, "
     "New badges and dishes.", "Extras", "Star Finder", NULL, NULL},
    {"side_bar_info", "The bars beside the picture can show the party's HP, the map and the Trouble taken: Settings, Display, HUD and pop-ups.",
     "Display", "Side bar info", NULL, "side_bar_info"},
    {"side_bar_counters", "The bars beside the picture count your Star Pieces, Shine Sprites, badges and Tattles: Settings, Display, HUD and pop-ups.",
     "Display", "Side bar counters", NULL, "side_bar_counters"},
    /* (ballot 2: rando_tracker.cpp, move_items_pc.c, ap_yaml.cpp) */
    {"rando_why", "Why can I reach this? In the Journal's Tracker, point at a place: the help box says what the logic counted on.",
     "Adventure", "Built-in randomizer", "Needs a randomizer file with logic (the open world)."},
    {"rando_moves", "Partner moves: the randomizer can hide each partner's rank-up moves around the world. Settings, Adventure, Randomizer.",
     "Adventure", "Partner moves", NULL},
    {"ap_yaml", "Make your Archipelago YAML in the game, from a few choices: Settings, Adventure, Randomizer, Archipelago.",
     "Adventure", "Save the YAML", NULL},
};
#define COUNT ((int)(sizeof(kInfo) / sizeof(kInfo[0])))

enum { READY = 1, TOLD = 2, LOOKED = 4, USED = 8, HINT_A = 16, HINT_B = 32 };
#define MARKS 63u
static unsigned char sState[COUNT];
static int sLoaded;

int portDiscoverCount(void) {
    return COUNT;
}

const PortDiscoverInfo* portDiscoverAt(int i) {
    return i >= 0 && i < COUNT ? &kInfo[i] : NULL;
}

int portDiscoverFind(const char* id) {
    int i;
    for (i = 0; id != NULL && i < COUNT; i++) {
        if (strcmp(kInfo[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

static void path(char* out, size_t size) {
    const char* dir = portSettingsUserPath();
    snprintf(out, size, "%s/discover.txt", dir != NULL && dir[0] != '\0' ? dir : ".");
}

/* discover.txt: a line per feature with any mark, "<id> <marks>" (READY 1, TOLD 2, LOOKED 4, USED 8; 16 and 32
   the two hints of it done with, portDiscoverHintDone) */
static void load(void) {
    char p[512], line[128], id[64];
    unsigned marks;
    FILE* f;
    if (sLoaded) {
        return;
    }
    sLoaded = 1;
    path(p, sizeof(p));
    f = portFopen(p, "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (sscanf(line, "%63s %u", id, &marks) == 2) {
            const int i = portDiscoverFind(id);
            if (i >= 0) {
                sState[i] = (unsigned char)(marks & MARKS);
            }
        }
    }
    fclose(f);
}

/* (written whole by the writer thread, port/bg_write.h: the marks come at a room's load and its first frames, and the
   file's open and close on the game thread held them, up to a second on a PC, 12-05) */
void portDiscoverSave(void) {
    static const char kHead[] = "# Paper Cut: features found (Things to try, the ready notices). Delete to start again.\n";
    char p[512];
    char* text;
    size_t cap = sizeof(kHead), n;
    int i;
    path(p, sizeof(p));
    for (i = 0; i < COUNT; i++) {
        cap += sState[i] != 0 ? strlen(kInfo[i].id) + 16 : 0;
    }
    text = (char*)malloc(cap);
    if (text == NULL) {
        return;
    }
    memcpy(text, kHead, sizeof(kHead) - 1);
    n = sizeof(kHead) - 1;
    for (i = 0; i < COUNT; i++) {
        if (sState[i] != 0) {
            n += (size_t)snprintf(text + n, cap - n, "%s %u\n", kInfo[i].id, (unsigned)sState[i]);
        }
    }
    portBgReplace(p, text, n);
    free(text);
}

/* 1: the line is of a stashed feature (core/include/port/labs.h portLabStashed: Sticker Star's, while
   PORT_STICKER_STAR is 0): never ready, never told, left out of Things to try and the guide's lists; what discover.txt
   has of it is kept for when it comes back. Read once per line. */
static int stashed(int i) {
    static signed char sStashed[COUNT]; /* 0 not read yet, 1 stashed, -1 not */
    if (i < 0 || i >= COUNT) {
        return 0;
    }
    if (sStashed[i] == 0) {
        /* (ss_linked is the link's own line: its Lab is ss_link) */
        const char* lab = strcmp(kInfo[i].id, "ss_linked") == 0 ? "ss_link" : kInfo[i].id;
        sStashed[i] = portLabStashed(lab) ? 1 : -1;
    }
    return sStashed[i] > 0;
}

static void mark(const char* id, unsigned what, const char* said) {
    const int i = portDiscoverFind(id);
    load();
    if (i < 0) {
        printf("[discover] %s %s: not listed\n", said, id != NULL ? id : "(null)");
        fflush(stdout);
        return;
    }
    if (stashed(i)) {
        return; /* (stashed: labs.h) */
    }
    if (sState[i] & what) {
        static unsigned char sSaid[COUNT]; /* (said once a session: the poll asks every second) */
        if (what == READY && (sState[i] & TOLD) && !sSaid[i]) {
            sSaid[i] = 1;
            printf("[discover] ready %s: told already\n", id);
            fflush(stdout);
        }
        return;
    }
    sState[i] |= (unsigned char)what;
    portDiscoverSave();
    printf("[discover] %s %s\n", said, id);
    fflush(stdout);
}

static int sTestReadying; /* testReady's own call */

int (*gPortDiscoverHere)(const struct PortDiscoverInfo* feature);

/* ready by how far the story is, or by the partners, the hammer and the Star Powers, while a visit, a level or a mode lends
   its own (port/mode_lending.h): not this file's. (These are asked again and again; a feature that says it once a run looks
   for itself) */
static int byLent(const char* id) {
    static const struct {
        const char* id;
        int what; /* PORT_LEND_* */
    } kBy[] = {
        {"photo_jobs", PORT_LEND_WORDS},     {"wanted_posters", PORT_LEND_WORDS},
        {"treasure_maps", PORT_LEND_WORDS},  {"parlor_league", PORT_LEND_WORDS},
        {"chapter_boards", PORT_LEND_WORDS}, {"field_trials", PORT_LEND_WORDS | PORT_LEND_POUCH},
        {"fight_preview", PORT_LEND_POUCH},  {"stylish_cue", PORT_LEND_POUCH},
        {"partner_aids", PORT_LEND_POUCH},   {"wheel_abilities", PORT_LEND_POUCH},
        {"easy_first_strike", PORT_LEND_POUCH},
    };
    size_t i;
    if (!portGameLends(PORT_LEND_WORDS | PORT_LEND_POUCH)) {
        return 0;
    }
    for (i = 0; i < sizeof(kBy) / sizeof(kBy[0]); i++) {
        if (strcmp(kBy[i].id, id) == 0) {
            return portGameLends(kBy[i].what);
        }
    }
    return 0;
}

void portDiscoverReady(const char* id) {
    /* ($TTYD_DISCOVER_POLL=0 with a list: only the test's listed ones, not the features' own readies either, so a
       Show me row's feature is the panel's first) */
    static int sOnlyListed = -1;
    if (sOnlyListed < 0) {
        const char* e = getenv("TTYD_DISCOVER_POLL");
        sOnlyListed = e != NULL && atoi(e) == 0 && getenv("TTYD_DISCOVER_READY") != NULL;
    }
    if (!sTestReadying && (sOnlyListed || (id != NULL && byLent(id)))) {
        return;
    }
    if (gPortDiscoverHere != NULL && portDiscoverFind(id) >= 0 && !gPortDiscoverHere(portDiscoverAt(portDiscoverFind(id)))) {
        return;
    }
    mark(id, READY, "ready");
}

void portDiscoverUsed(const char* id) {
    mark(id, USED, "used");
}

void portDiscoverLooked(const char* id) {
    mark(id, LOOKED, "looked at");
}

void portDiscoverHintDone(const char* id, int which) {
    mark(id, which ? HINT_B : HINT_A, which ? "hint 2 done:" : "hint 1 done:");
}

int portDiscoverHintIsDone(const char* id, int which) {
    const int i = portDiscoverFind(id);
    load();
    return i >= 0 && (sState[i] & (which ? HINT_B : HINT_A)) != 0;
}

int portDiscoverIsReady(int i) {
    load();
    return i >= 0 && i < COUNT && (sState[i] & READY) != 0 && !stashed(i);
}

int portDiscoverIsUsed(int i) {
    load();
    return i >= 0 && i < COUNT && ((sState[i] & USED) != 0 || stashed(i)); /* (stashed: out of every list) */
}

int portDiscoverIsLooked(int i) {
    load();
    return i >= 0 && i < COUNT && (sState[i] & LOOKED) != 0;
}

int portDiscoverNewCount(void) {
    int i, n = 0;
    load();
    for (i = 0; i < COUNT; i++) {
        n += (sState[i] & (READY | LOOKED | USED)) == READY && !stashed(i);
    }
    return n;
}

void portDiscoverReset(void) {
    int i;
    load();
    for (i = 0; i < COUNT; i++) {
        sState[i] &= READY;
    }
    portDiscoverSave();
    printf("[discover] shown again from now\n");
    fflush(stdout);
}

void portDiscoverReadyInTest(const char* id) {
    sTestReadying = 1;
    portDiscoverReady(id);
    sTestReadying = 0;
}

int portDiscoverWaits(int i) {
    load();
    return i >= 0 && i < COUNT && (sState[i] & (READY | TOLD | USED)) == READY && !stashed(i);
}

void portDiscoverTold(int i) {
    if (i >= 0 && i < COUNT) {
        sState[i] |= TOLD;
    }
}
