# The built-in randomizer

A single-player item randomizer built into Paper Cut Encore. From a seed, it shuffles the game's collectible items among the places the game hands them out. It needs no Archipelago server, no patched game files and no seed file. The same seed with the same choices gives the same game on every computer and phone, so seeds can be shared.

It works on both versions of the game (1.0.0 and 1.0.1). The seeds, the logic and the settings are Paper Cut's own (`extern/paper_cut/archipelago`); Paper Cut Encore finds each place in the Switch game's data and puts the seed's item there.

## Playing a seed

1. Go to Settings > Adventure > Randomizer > **Built-in randomizer**, in the launcher or in the game.
2. Turn on **Randomize the game from the next start**.
3. Type a seed, or press **New seed** for a random one. Leave it empty and one is made at the start and kept.
4. Choose what is shuffled (below). **Check this seed** makes the seed then and there and says how many places take part and how many items moved, without changing anything.
5. Start the game (or restart it, if it is running) and begin a **new file**.

A file keeps the randomizer it was started with. Loading a file whose own isn't this start's begins the game again for it.

The settings are kept in `randomizer.json` in the save folder.

## What is shuffled

- **Badges**
- **Items**: consumables, cooking ingredients and, in the open world, coins.
- **Star Pieces**
- **Shine Sprites**
- **Trouble rewards**: the troubles that hand over an item take part like the other places. The ones that pay coins stay as they are.
- **Shop stock**: the shops' items swap shelves among all the shops, each at its new item's own price. Badges in shops stay out.
- **Mystery items**: an item lying in a place shows as a Mystery until it is picked up.
- **Partner moves**: each partner's Super and Ultra rank moves wait at places around the world instead. Merlon's ranks still raise HP and power.
- **PM64 partners** (with a Paper Mario 64 ROM linked): eight places each hold one of the Paper Mario 64 partners, who joins once that place is found.

Each place whose own item is of a chosen kind takes part, and gets one of the chosen kinds' items. The number of each item stays as the game has it.

## Paper Cut's open world (chapters 1 to 8)

Key items and partners move too, and after the prologue every chapter opens by its items, in whatever order they allow. The goal is the number of Crystal Stars that you choose, or a Shine Sprite hunt. It is the file's, not the run's: each new file started while this is on takes the seed, and other files stay as they are.

## The logic

**Glitchless**, **Tricks** or **No logic**. With the first two, the items that a seed needs are placed where the logic says they can be reached, so that every seed should be possible to finish. That has not been proven by playing: see [the limits](#limits-and-what-is-not-verified-yet).

## Permalinks and presets

**Copy the permalink** gives the seed and its choices as one line to share, which the other player pastes and uses. A preset keeps a set of choices under a name.

## The spoiler log

With **Write a spoiler log** on, `randomizer/spoiler_<seed>.txt` in the save folder says where every item went.

## How it is built

- `features/paper_cut/world_places.cpp` finds the places in the game's data, and `world_placing.cpp` writes the seed's items into a map's data after it is loaded and before anything is made from it. The rest is the game's own work.
- `world_gifts.cpp` changes what somebody hands over in a scene; `world_open.cpp` and its neighbours are the open world.

## Archipelago

The client is Paper Cut's (`extern/paper_cut/archipelago`), and `features/paper_cut/world_archipelago.cpp` answers for this game. It
plays the slots of two worlds: the TTYD world ([ArchipelagoTTYD](https://github.com/jamesbrq/ArchipelagoTTYD)), whose places are the
game's, and Paper Cut's own (`tools/archipelago/papercut`), whose checks are achievements and Special places. The second is the same
file for Paper Cut and Paper Cut Encore: `python tools/archipelago/pack.py papercut.apworld` packs it, and its `docs/setup_en.md`
says how to use it. What a slot expects that this game hasn't counts as done as soon as the slot is played.

An Archipelago seed takes precedence over the built-in randomizer.

## Limits and what is not verified yet

- No seed has been played from beginning to end yet.
- Some rewards that a scene gives may still be the game's own.
