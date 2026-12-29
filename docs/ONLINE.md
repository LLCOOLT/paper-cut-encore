# Playing together online

`features/online` and the `online_*` files of `features/paper_cut` let up to four games on different computers play together. For players
the settings page says what each part does (Settings, Multiplayer, "How multiplayer works"); this page is for who works on it. It is not finished, and it has only been tried with games on one computer.

## Rooms

One player hosts a room and gets a code of eight letters. The others join by the code, by an invite link or its QR code, or from the list
of open rooms if the host has put it there. Everything goes through a relay (`features/online/net`); what is said in a room is sealed
with a key made from the code, so the relay can't read it unless the room is listed.

If both allow it, two games find a direct way to each other (`extern/libjuice`, the setting Direct connection); the relay stays behind it.
A room can also be hosted and joined by address, without the relay. That is untested: hosting so waits for connections from the
network, and Windows may ask by a dialog whether its firewall shall let the game do that. When the line is lost, the room comes back by itself and everybody keeps their seat. When the host leaves, the next player hosts.

Each kind of message has a number, all of them in one list in `features/online/online.h` (`MESSAGE_*`). `BUILD` there has to be changed
whenever a message gets another form: games of two builds don't share a room.

**Whatever arrives was written by another program.** Every reader takes it from a `Reader`, asks `isGood` before it uses anything, and
checks each number that becomes a place in a table and each name that becomes a file, an item or a unit.

## What others see of you

The relay is Paper Cut's, a Cloudflare Worker. What it keeps, and for how long, is in the Privacy part of
[Paper Cut's page](https://github.com/LLCOOLT/paper-cut/blob/main/docs/ONLINE_RELAY.md#privacy). In short:

- **Your internet address:** Cloudflare sees it with every connection. The relay keeps it only as a salted hash, for its limits, and never
  tells it to the other players.
- **What is said in a room** is sealed between the players. The relay sees that they met, when, and how much they sent. Of a listed room it
  also has the whole code and the host's name, so there the sealing doesn't hold against the relay itself.
- **Your name** is shown with a listed room and with what you send to a board that everybody can read.
- **Direct connection** (Settings, Multiplayer) is off until you choose it. When you and the other player both allow it, **the other
  player's game is told your internet address**, and the addresses your computer has on its own networks. It asks a server of Cloudflare's
  (`stun.cloudflare.com`) for your public address. It is always between the host and one guest.
- **By address,** without the relay, nothing is sealed, and the host and the player who joins see each other's address.

## The adventure

The host's file is the room's. A guest who says yes gets a copy of it, and his own file back when he leaves (`world.cpp`). From then on
every game tells what changed in its file: coins and lists of items as differences, everything else as it is now. A copy of the
adventure stays with the guest (Settings, Saves, Co-op copies; or L on an empty file of the file select).

With "Each in their own game" nobody's file is replaced, but the files are brought together (`own_share.cpp`): at a join each takes what
the other has more of (the story, flags, coins, key items and badges it never had, partners, the level), and afterwards every change
goes to all. A copy of the file is made before the first change (Co-op copies). Files with different randomizer seeds, and Archipelago
files, stay apart. `records.cpp` tells tattles, finds and the gallery even then.

A guest plays the partner, Luigi or another companion in the host's game, or has a Mario of his own beside the host's, or only watches
(`online_seats.cpp`). With a character of the host's he sees the host's picture: his buttons go to the host and count there.

Enemies and people of a map belong to the player who has been in it the longest; the others draw them where he has them
(`online_room.cpp`). Scenes are played in the host's game and shown in the others (`online_scene.cpp`).

A guest also sees the host's open list and the counter of a shop (`host_list.cpp`), the name entry and the Pianta Parlor's ranking
(`host_pages.cpp`), the inside of a house whose door the host went through (`houses.cpp`) and the other player's battle menu
(`battle_menu.cpp`). A talk, a list or the name entry is worked by whoever's character began it, else by who plays Mario; if that is a
guest who presses nothing for twelve seconds, the host's own controller counts as well (`coop/players.cpp`).
A roguelike run started by the host is everybody's (`roguelike/shared_run.cpp`): each game plays the same run from the same seed, and
the answers to its windows come from the host. The rooms of a chapter's floor are walked across by everybody with his own Mario. Whoever
meets an enemy there calls the others into that battle (`SetRoomWalk`), and all go on once the host is through.

## Battles

Each game runs the whole battle by itself (`battle.cpp`). Before every act they wait for each other, and the leader, who touched the enemy,
tells the HP and states of all units and the numbers that chance begins with. Who plays a unit tells his choice, his buttons and how his
action command went. Games that differ go on alone, and the leader's coins and items count.

Who comes to the map while a battle is on is called into it and comes in at the start of its next turn.

## Trying it on one computer

    python tests/online/relay.py 8787
    python tests/features/live.py start F1 --env TTYD_ONLINE_RELAY=ws://127.0.0.1:8787 PCE_LIVE_RUNS=1 PCE_ROOM=host

The log says the room's code; the second game gets it as `PCE_ROOM=CODE`. `tests/features/checks_online.py` has the checks. Its first lines
say how to run them.
