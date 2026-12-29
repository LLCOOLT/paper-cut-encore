# Playing together on one PC

`features/coop` lets players 2 to 4 join on controllers of their own. This page says how its parts fit together, and
where to go on.

## Controllers and players

    host/src/input.cpp  ->  pce/pads.h  ->  features/coop/players.cpp  ->  hid::Manager
    (Windows)               (by number)     (whose is which)                (what the game reads)

The host tells what every controller holds, by its number. Player 1 has the keyboard and the first controller, as
without co-op. Plus on any other controller makes its holder the next player (on the settings page with the players A as well); the host then keeps player 1 off it
(`SetTakenPads`). With "First controller: Player 2", player 1 has the keyboard only.

A controller that Windows has no number for (PlayStation's, or the one of another kind that was set up) takes the last free number.
One that goes away keeps its player's place for a minute (`GetKeptSeconds`), with the character at Mario's side. When it is player 1's,
`lost_pad.cpp` holds the game until Plus is pressed on any.

Players 2 to 4 have a layout of their own (`buttons.cpp`): what each button does, the sticks changed over, or everything on one half of
the controller. They set it on their card, page Controls; the settings are `p2_button_a` and so on.

Two players can trade their controllers, player 1 with them (`TradeControllers`). The host goes on reading its one controller for player
1; the game then has another in its place (`input::SetStandIn`), and the first is `HOST_PAD` to `players.cpp`.

The game's one shaking goes to every controller that plays. A cue that is about one player's press goes to theirs alone
(`TellController`). In tests the log says what each gets: lines that begin with `[rumble]`.

A player's controller is a `hid::BasePad`, the game's own class, so that presses and repeats are worked out as the game
does it. `coop::GetPlayerPad(player)` gives it; players are counted from 0.

The game reads one controller everywhere. So there is one place where another player's takes over: `pce_CoopInput`, after
the input manager has read player 1's. While it is player 2's turn in a battle, all menus and action commands get player
2's buttons without knowing it. What was held as the turn changed does not count until it is let go.

A mode that puts player 1's controller down for a player asks `GetRawPad` for what is really held.

`AddOthers` adds the A and B of others to that: everybody's while nobody chooses anything in a battle (its beginning and end, its texts,
BINGO; the choice of a new level is player 1's), and in a talk on the field also the cursor of the one who began it (`GetTalkPlayer`).

## The field

A partner has states that stand, walk, run, step up and fall by the distance to the one it follows, and a place it heads
for. `pce_CoopWalk`, called once in its update, gives it a distance and a place from the player's stick instead. Walls,
floors, spikes and water stay the game's own business.

It follows Mario as always until its player moves it, after Y (player 1's Y calls all of them), when the camera has left it behind, and whenever Mario
isn't free (scenes, doors, talks, an ability of the partner).

Players 3 and 4 have a partner who is not out, made with the game's `party::Manager` and following behind the last. While
Mario has none to spare they get one whom he hasn't met (`lent.h`), in a light tint of the player's colour, who has no ability and doesn't
fight; before the first partner joins, player 2 has one as well (`HasNobodyYet`). Who goes with Mario for a while in the story is walked by the first of them instead (`GetGuest`). They are not in the save and are hidden during scenes. In the next room each is the same partner again (`s_Chosen` in `field.cpp`).

What they meet is in `world.cpp`. The game knows by the places at which a thing was hit (`Chr::m_HitPlaceFlags`) what happens
to it, and only Mario hits; so a character of players 2 to 4 (Luigi too) hits at the same places, and the rest is the game's
own: items are picked up, B works a block, a bush or a switch or strikes an enemy first, and enemies run after whoever is
nearest (`pce_CoopQuarry`) and start the battle at him. A script that asks for Mario's place gets the one it is about
(`pce_CoopStandIn`), and one that asks who touched the enemy, the block or the chest gets yes (`pce_CoopTouchesAt`; the save block does nothing else). An
ordinary talk begins with the person's own state (`Talk` in `actions.cpp`), one that the room set up with its case. Important things stay Mario's.

A blow of theirs begins the battle with a first strike, and `pce_CoopFirstStriker` gives it to whoever struck: Luigi by jump or
hammer, Koops with his shell, Bobbery with his blast; any other partner's is made by Mario. The two blue switches that count down
together are Mario's and his partner's: nobody else works them.

Luigi's own moves are in `features/brothers/brothers.cpp` and `hammer.cpp`: A talks, opens or jumps (a block over his head is hit, an
enemy under him is a first strike), B swings Mario's hammer. X, L and R do nothing for him. While Mario stands he has a place of his own
beside him, across from the partner, and left alone for two and a half seconds he goes back there. He is out of sight while Mario is a
plane, a boat or a tube, in a pipe, on Yoshi or hidden (`IsMarioAway`), and stands beside Mario in scenes. In the partner's place he walks there
and the partner is unseen; the partner comes out for his ability, a scene or when he is chosen, and goes again (`UpdatePartner`). In Rogueport between the chapters he is the story's own Luigi, so that there is only one.

While Peach or Bowser is played there are no partners: `interludes.cpp` gives the players 2 to 4 a Peach of light each, or one of Bowser's
minions, whom L and R change. They are figures of the game's, moved as Luigi is.

`player_card.cpp` reads each controller before anybody else (`ReadPad`): Plus opens the player's card, ZL held the wheel of the
emotes (`emotes.cpp`; player 1: the left stick pressed in and held, and with Plus the card, as ZL and Plus are the game's), Minus held aims a ping with the right stick. What these take the rest never sees. The card has the character,
who is who (a trade of controllers with another player; player 1 is asked first), the emotes, the controls and, with "Co-op players' own badges",
the badges. In calm moments a bar for each player stands along the bottom of the picture. The sprint is Paper Cut's own binding, asked for each player (`pce_CoopSprint`).

The camera (`camera.cpp`) works out its own view first; then the point it looks at moves to the side, and it goes back
by up to a quarter, until everyone fits.

### Split screen and player 2's window

With "Split screen" or "Second window" on, players 2 to 4 may leave the picture. `split.cpp` decides each frame whether there is a
second view; when the views part and meet is Paper Cut's rule (`port/split_rule.h`). The second view looks from as far beside Mario's as
the room's own road camera would stand for the others (`pce_CoopRoad`), so it keeps to the room's ends.

`features/stereo_3d` then draws the frame's scene twice, as it does for two eyes, with the matrices that `MoveCamera` gives. In halves, each
view is skewed until whom it follows is in the middle of its half, and `host/src/vulkan/shaders/stereo.glsl` takes a half of each;
side by side, the scene's passes leave out most of the other half (`pce_NarrowToHalf`). For the
window, the others' view is drawn first, without the display, and `present.cpp` reads it back at half its size for Paper Cut's window
(`features/paper_cut/online_second_window.cpp`). What is placed on the screen by a point of the scene asks `pce_SplitScreenPos`.

It is one picture in battles, scenes, photo mode, with two eyes and online. The pictures in between (docs/FRAME_INTERPOLATION.md) blend both views.
`PCE_SECOND_WINDOW=file` writes the window's picture for a test.

## Battles

Player 1 has Mario. The partner belongs to player 2; with more players it goes round, a turn for each. `GetPlayerOf(unit)`
answers whose a unit is, for turns, for guards and for Buddy mode. A mode in which a person has other units needs
an answer there first.

With four players and one partner the partner's turns go round from turn 1, player 2 first (`IsRelayOn`); whoever has a companion plays
the turn with that one (`pce_CoopRelayChange`), and after the battle Mario has his own partner again.

### Four fighters

`fighters.cpp` enters a partner of their own for players 3 and 4. The game looks for one partner and leaves out units with
`UNITFLAG_NoPartyCharactor`. So every partner on the stage but one carries that flag, and the one without it is the one the
moment is about: whose turn it is (`pce_CoopUnitMoves`), or whom an attack hits (`pce_CoopTarget`, which also puts his
guard times in the place of the partner's). The game's scripts find "the partner" and get the right one. The guards of a
frame run once more for each of them (`pce_CoopGuardFighters`).

### Own partners

With `own_partners.cpp` players 2 to 4 have a partner who is never Mario's, and a level, HP, FP and BP. Player 2 then has a
companion on the field like players 3 and 4, and in battle he takes the place of Mario's partner (`pce_CoopChoosePartner`,
`pce_CoopBattleEnds`). `pce_CoopHasOwnStats` is asked wherever the game takes Mario's FP for a partner: a new such place
needs the question too. The numbers, and the badges chosen on the page of the players (`page.cpp`), are words in the game's
own list of story words (`pouch::Switch`), named `PCE_COOP_P2_...`, so they are in the save and follow it everywhere.

### Brothers

`features/brothers` enters a second unit of Mario's kind. The trick is that of the four fighters: the game finds Mario by
`UNITKIND_MARIO`, so only the brother whom the moment is about has that kind (`SetActive`), and the other is a partner with
`UNITFLAG_NoPartyCharactor`. With him, player 3 has Mario's partner, on the field and in battle, and only player 4 a partner of
their own. In the partner's place he has a partner's strength: 10 HP and 5 for each better pair of boots and hammer, the badges for
partners and moves of his own. `pce_CoopTarget` and `pce_CoopGuardFighters` do for the brothers what they do for the fighters.
On the field Luigi is one of the game's figures, made by `brothers.as` and put each frame where Mario was a moment ago.

### Dungeon master

With `features/dungeon_master` another player picks what the enemies do. An enemy's script decides its move while it runs, so
`look_ahead.cpp` runs it ahead many times with other dice, without letting it change anything, and notes which moves and
targets come out. The player chooses among those, and the real run gets the dice that lead there. It stands on
`pce_WatchCalls` (`game/include/encore/script_calls.h`), which sees each call from a script into the game and can leave it
out. A new native function that changes something must be left out in a look ahead: see the lists in `look_ahead.cpp`.

### Duo moves

`features/duo_moves` adds its moves to the game's lists as weapons of its own, so choosing, aiming and paying are the game's.
The attack is no script: `pce_PlayDuoMove` stands in for the attack event, moves both units frame by frame and hits with
`BattleCheckDamage`. A new move is a line in `MOVES` and its two texts. The Bros. Attacks are lines
whose partner is `BROTHER`.

### Versus

`features/versus` is one fight, `features/showdown` a row of them; the C++ is in `versus.cpp` for both. The other side is
the game's own copy of Mario from chapter 4. A mode can lend the enemies to a player with `coop::LendEnemies`, whatever the
dungeon master's option says. The scripts start the battles themselves, because a bout that Mario loses must not end the mode.

### The Pit

`features/pit_together` is a mode in which Mario walks (`play` in docs/FEATURES.md). It counts floors and time.

### The raid boss

`features/raid` is a mode for two to four players. `raid.cpp` changes the weapon and the damage of each hit by the phase
(`pce_RaidWeapon`, `pce_RaidDamage`); the week's boss is a line of `BOSSES`, the borrowed attacks are lines of `BORROWS`.

## Tags, talking, changing partners

`tags.cpp` draws "1P" to "4P" over the characters on the field, and in battle while a command is chosen, with the layer of
`features/hud`. `GetPlayerColor` has the colours. `actions.cpp` lets B start what stands near a player's character, as if
Mario had, and L and R change that character. The abilities are written for Mario's own partner; so with "Moves for all" a
companion whose player presses X changes places with the partner where both stand (`ChangePlaces`), so nothing is seen of it. As soon as the
ability is over they change back (`UpdateTraded`). One trade at a time: another player's X only buzzes.

## Missing underneath

- **Luigi's side in versus battles**: menus, partners, badges and items for the enemies' side. The command menu, its lists
  and the display take Mario's side for granted.

## Trying it with one person

`PCE_INPUT2`, `PCE_INPUT3` and `PCE_INPUT4` play buttons on the controllers of players 2 to 4, as `PCE_INPUT` does for
player 1: `PCE_INPUT2="60:PLUS 62-64:RIGHT 65:A"`. The log's lines begin with `[coop]`.
