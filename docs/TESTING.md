# Testing

There is no check that runs by itself on a push. These run on your own computer; none opens a window, and those that play need your own
copy of the game (`PCE_ROM`, the folder; `PCE_SHADERS`, the translated shaders).

| Check | What it does |
|---|---|
| `python tools/check_all.py` | the next three, and nothing of the game, no keys and no private folder in the source; with `--tests` also the tests of the parts |
| `python tools/check_features.py` | the options, texts and scripts of `features/` fit together |
| `python tools/licences.py --check` | every library that is linked has its licence text |
| `python tools/release.py --check` | RecompLauncher's settings are the program's own |
| `python tools/recomp_achievements.py --check` | RecompLauncher's list of achievements is the game's own |
| `tests/*/build.sh`, `run.py` | small programs for one part each: sound, files, fonts, models, scripts |
| `tests/features/live.py` | plays the game from a list of steps: `start FOLDER`, then `do FOLDER "STEP" ...` |

The steps of the player are listed at the top of `game/src/encore/pilot_checks.cpp`: warping to a map, starting a battle, opening a page of
the settings, holding a key or a controller's buttons, taking a picture.

A change to what is drawn is only proven by looking at the picture, with the option on and off.
