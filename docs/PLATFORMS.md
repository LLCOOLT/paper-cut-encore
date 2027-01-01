# Where Paper Cut Encore runs

Paper Cut Encore plays from your own copy of the Switch game on every platform; nothing from the game
comes with any download.

| Platform | How | Status |
| --- | --- | --- |
| Windows x64 | the zip | played and tested the most |
| Windows on ARM (Snapdragon X and others) | the arm64 zip | untested on a device |
| macOS (Apple silicon) | the universal zip | hardly tested |
| macOS (Intel) | the same universal zip | tried on a Mac with Apple silicon only, untested on a device |
| Linux x64 | the tar.gz, the AppImage or the Flatpak (glibc 2.35 or newer: Ubuntu 22.04, SteamOS) | hardly tested |
| Linux ARM64 (Raspberry Pi 5, Asahi Linux, Snapdragon laptops) | the same for arm64 | tried in a virtual machine on a Mac, untested on a device |
| Android phones, tablets and handhelds | the APK | tested in an emulator, untested on a device |
| Android TV / Google TV, Meta Quest, Chromebooks | the same APK, sideloaded; Chromebooks with an Intel or AMD processor take the x86_64 one | untested on a device |
| iPhone and iPad | the IPA through AltStore or SideStore | iPhone hardly tested; iPad untested |
| Steam Deck and Steam | General > More > Add to Steam: [STEAM_DECK.md](STEAM_DECK.md) | untested on a Deck |

It needs a graphics chip with Vulkan 1.3 (Metal on Apple's systems, through MoltenVK) and about 4 GB of memory. Many older phones and graphics cards don't have it and
are out. Linux handhelds
that only have OpenGL ES can't run it: the game's own shaders need more than that.

Not planned: Nintendo consoles, and store listings that would need rights to the game (Steam, the Microsoft Store, Google Play,
the App Store, the Meta Horizon Store).

## Package managers

There are no entries in winget, Scoop, Homebrew or the AUR.

Your saves and settings live in the `data` folder ([SAVE_FILES.md](SAVE_FILES.md)). On Windows that is beside the program: keep it when you
move or delete the program's folder.
