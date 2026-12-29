# The game's data in a mod

`mods/NAME/patches/*.txt` changes numbers and names in the game's own tables, one change in a line:

    # what comes after this sign is a note
    items[ITEM_USE_KINOKO].hp = 10
    shops[gor_01_goods_list/ITEM_USE_KINOKO].price = 2
    units[kuriboo].hp = 7
    attacks[ENEMY_WEAPON_KURIBOO_ATTACK].power[0] = 2
    items[*].price = 1

A line is `table[row].field = value`. `*` as the row means all of them, `LIST/*` all of one list. A field that has several
numbers needs one of them, from 0, or `[*]`. A value is a whole number, a number such as `1.5`, `true`, `false` or `"text"`.
Items may also have the names of Paper Cut for the GameCube game (`ITEM_MUSHROOM`).

A changed table counts from when the game loads it next: from the next room or battle, or at once if it is loaded. Turned off,
the game's own values are back. Where two mods change the same place, the upper one counts. The Mods page shows the first line
that can't be used, and the log (`[mods]`) all of them. Units, attacks,
defences and so on are in several files, so a name there that no file has changes nothing and isn't reported. To look at a
value, type a target such as `units[kuriboo].hp` into the
watch of the Mods page.

## items

Items and badges, by their names (Paper Cut's `itemDataTable` works, too).

    items[ITEM_USE_KINOKO].name

Fields: `name`, `description`, `menu_description`, `price`, `badge_shop_price`, `star_piece_price`, `sort`, `bp`, `hp`, `fp`, `sp`, `in_field`, `in_battle`, `used_up`, `icon`, `model`, `attack`, `get_sound`, `use_sound`.

## units

Everyone who fights, by the name in their label (`kuriboo`) or the whole one (`UNITKIND_ENEMY_KURIBOO`).

    units[kuriboo].hp

Fields: `hp`, `fp`, `danger_hp`, `peril_hp`, `level`, `first_strike_level`, `star_points`, `coins`, `extra_coins`, `extra_coin_chance`, `escape_chance`, `turn_order`, `turn_order_variance`, `blow_away_chance`, `steal_gauge`, `jump_sound`, `land_sound`, `hurt_sound`, `defeat_sound`, `talk_sound`.

## defence

What an enemy takes off a hit, by the kind of the hit.

    defence[kuriboo].value

Fields: `value`, `normal`, `fire`, `ice`, `explosion`, `electric`.

## weakness

How a kind of hit works on an enemy: 0 as usual, 1 more damage, 2 no damage, 3 it heals, 4 no damage except from
Gulp-like hits that break iron.

    weakness[kuriboo].value

Fields: `value`, `normal`, `fire`, `ice`, `explosion`, `electric`.

## status

How often a status works on an enemy, in percent.

    status[kuriboo].sleep

Fields: `sleep`, `stop`, `dizzy`, `poison`, `confuse`, `electric`, `burn`, `freeze`, `huge`, `tiny`, `attack_up`, `attack_down`, `defence_up`, `defence_down`, `allergic`, `fright`, `gale`, `fast`, `slow`, `dodgy`, `invisible`, `ko`.

## attacks

Attacks, items in battle and special moves.

    attacks[ENEMY_WEAPON_KURIBOO_ATTACK].power

Fields: `power`, `fp_damage`, `accuracy`, `cost`, `sp_cost`, `element`, `damage_pattern`, `superguard`, `target_flags`, `attack_flags`, `special_flags`, `counter_flags`, `choice_flags`, `command_level`, `command_audience`, `stylish_audience`, `bingo_chance`, `sleep_chance`, `sleep_turns`, `stop_chance`, `stop_turns`, `dizzy_chance`, `dizzy_turns`, `poison_chance`, `poison_turns_least`, `poison_turns`, `poison_strength`, `confuse_chance`, `confuse_turns`, `electric_chance`, `electric_turns`, `dodgy_chance`, `dodgy_turns`, `burn_chance`, `burn_turns`, `freeze_chance`, `freeze_turns`, `size_chance`, `size_turns`, `size_strength`, `attack_chance`, `attack_turns`, `attack_strength`, `defence_chance`, `defence_turns`, `defence_strength`, `allergic_chance`, `allergic_turns`, `ko_chance`, `charge_turns`, `fast_chance`, `fast_turns`, `slow_chance`, `slow_turns`, `fright_chance`, `gale_chance`, `payback_turns`, `hold_fast_turns`, `invisible_chance`, `invisible_turns`, `hp_regen_turns`, `hp_regen_strength`, `fp_regen_turns`, `fp_regen_strength`, `wake_chance`, `name`, `description`, `icon`.

## shops

Shops: LIST/ITEM, or LIST/NUMBER for a place in the list, from 0.

    shops[gor_01_goods_list/ITEM_USE_KINOKO].item

Fields: `item`, `price`, `sold_out`.

## commands

The timing of the action commands.

    commands[NAME].value

Fields: `value`, `gauge`.

## drops

What enemies hold and leave: LIST/ITEM or LIST/NUMBER.

    drops[battle_item_gundan_zako/ITEM_USE_FIRE_FLOWER].item

Fields: `item`, `held_weight`, `drop_weight`.

## battles

Who stands in a battle: LIST/NUMBER.

    battles[btlparty_aji_zako/0].unit

Fields: `unit`, `position`, `work`.
