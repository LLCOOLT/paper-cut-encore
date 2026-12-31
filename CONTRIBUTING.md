# Contributing to Paper Cut Encore

Thanks for wanting to help! Paper Cut Encore is a reimplementation of the platform that the decompilation of the Switch version of
Paper Mario: The Thousand-Year Door runs on, built on the [decompilation](https://github.com/LLCOOLT/ttyd-nx). Bug reports, ideas,
translations, fixes and features are all welcome.

## Before you start

- **Bugs and crashes:** open an issue with the [templates](https://github.com/LLCOOLT/paper-cut-encore/issues/new/choose).
  A crash report from Settings > General > Crash reports helps most.
- **New features:** open an idea issue first, so we can agree on the shape before you spend time on it.
- **Small fixes** (typos, docs, an obvious bug): a pull request is fine without an issue.

## The hard rules

These protect the project. A pull request that breaks one can't be merged, however good it is.

1. **No Nintendo assets in the repo.** No textures, models, sounds, music, text dumps or other files copied
   from the game, in any form (raw, converted, re-encoded or "cleaned up"), and no console keys. What a feature needs from the
   game it reads from the player's own copy at runtime; only the code is committed.
2. **No downloads of game assets.** Paper Cut Encore never fetches texture packs, mods or text packs on its own.
   Players add those themselves.
3. **The other Paper Mario games:** the player's own copies are read on their device only. No code or data
   extracted from them goes into the repo; plain facts (a move's FP cost, a name) typed in by hand are fine.
4. **Licences:** Paper Cut Encore is MIT. Don't copy code from GPL projects (including other mods, randomizers and ports
   of the game), from anything leaked or proprietary, or from anything without a compatible licence. Third-party code goes in
   [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).
5. **The original game stays the original.** New behaviour goes behind a setting, and a new setting is off
   until the player turns it on. A few small extras are on from the start (the Star Finder badge, for one); if you think yours
   should be, say so in its issue first.

## Building and testing

- Build: see [docs/BUILDING.md](docs/BUILDING.md). To play and to run most tests you need your own copy of the game.
- Code in `game/` is the game's decompiled code: changes there go inside `#if ENCORE` and are as small as can be.
- Paper Cut Encore's own code lives in `features/`, `host/` and `sdk/`. [docs/FEATURES.md](docs/FEATURES.md) shows how to add a feature.
- Code in `extern/paper_cut/` is shared with Paper Cut: a change there has to keep Paper Cut as it is.
- Tests: [docs/TESTING.md](docs/TESTING.md). Run the ones your change touches. None opens a window.

## Text and translations

- The text shared with Paper Cut lives in `extern/paper_cut/assets/lang/<language>/`, a feature's own in its `texts/<language>.txt`,
  in English and up to twelve translations (German, Spanish, French, Italian, Japanese, Korean, Dutch, Polish, Portuguese, Russian, and Chinese in simplified and traditional letters). English stands in for a text
  that isn't translated yet. After editing, run `tools/check_features.py` to check the features' files.
- Use the game's own terms in each language (item, badge and character names as that release of the game says
  them).
- Text must fit its box in every language.

## Pull requests

- A clear title, and unrelated changes in separate pull requests when you can (it makes review quicker).
- Say what you tested (game version, platforms) and add screenshots for anything visible.
- Reference the issue it fixes ("Fixes #123").
- Keep commits tidy; we may squash on merge.
- By contributing, you agree your work is released under the project's [MIT licence](LICENSE).

## Be kind

Be respectful and patient with everyone here. Harassment or personal attacks aren't tolerated.
