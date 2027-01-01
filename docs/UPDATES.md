# Updates from inside the game

At start Paper Cut Encore asks GitHub for the latest release of `LLCOOLT/paper-cut-encore` (Settings > General, **Check for updates at start**). It
sends nothing about you or your computer. Nothing is downloaded unless you press **Download and install**, or have turned on **Install updates
automatically** (off by default).

| Platform | What happens |
|---|---|
| Windows, macOS, Linux | **Download and install** fetches the package, compares it with the release's `SHA256SUMS.txt` and puts it in place at the next start |
| AppImage, Flatpak | AppImageUpdate fetches the next AppImage; for a Flatpak, install the newer file |
| Android | The package is fetched and checked the same way, then Android's own installer asks |
| iPhone, iPad | AltStore or SideStore does it, with the source from [INSTALL.md](INSTALL.md#iphone) |
| Started from RecompLauncher | The launcher keeps Paper Cut Encore up to date |

## Smaller downloads

Where a release has it, only the files that changed since your version are fetched; each file is compared with the release's list all the same.

## Your own files

What is yours stays: saves, settings, shaders and mods are not part of a package. If the new files can't all be put in place, the old
ones are put back.
