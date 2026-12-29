# core: what Paper Cut shares with Paper Cut Encore

Paper Cut's own features that need nothing of the GameCube game. Paper Cut builds them from here. Paper Cut Encore, the
same features on the Switch game, takes this folder at a commit of its choice and builds the same files.

- The paths below `core/` are those the files had below `port/`: `include/port/`, `settings/`, `settings/features/`.
- Nothing here includes the game's or the SDK's headers, or a file outside this folder. A header here may name a function
  that each game answers for itself (`portInputDisplayPad`: what the controller says).
- A change here changes both games. A feature that is moved here is moved whole, with the headers it includes.
