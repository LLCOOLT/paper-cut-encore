#pragma once
// Reads the save files of the GameCube version. It knows only the format, nothing of this game.
//
// A memory card keeps the four files of the title screen in one save: a directory entry of 0x40 bytes, 0x2000 bytes of
// names and pictures, then eight slots of 0x4000 bytes, the four files and a second copy of each. The numbers are
// big-endian. A slot ends in its version, its size and two checksums, and is read only if they hold.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace pce {
namespace import_saves {

const int GAMECUBE_FILES = 4;

struct GameCubeSave {
    char release = 0;  // 'E' North America, 'P' Europe, 'J' Japan
    std::vector<uint8_t> bytes;  // with the directory entry, as Dolphin's .gci
};

/**
 * The saves of the game in a file, by its contents: a .gci of Dolphin, a .gcs of GameShark, a .sav of Action Replay, or
 * the image of a whole memory card, which can hold one of each release.
 */
std::vector<GameCubeSave> FindGameCubeSaves(const std::vector<uint8_t>& file);

struct GameCubePartner {
    bool joined = false, away = false;
    int color = 0;
    int maxHp = 0, baseMaxHp = 0, hp = 0, level = 0;
};

/** One file of the title screen. The numbers of items, letters, flags and words are the GameCube version's. */
struct GameCubeFile {
    enum State {
        EMPTY,
        DAMAGED,     // neither copy has the right checksums
        RANDOMIZED,  // of a randomizer: its flags mean other things
        GOOD,
    } state = EMPTY;

    int story = 0;
    std::string map;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int partner = 0;
    double seconds = 0.0;  // played
    int64_t saveTime = 0;  // seconds since 2000, by the console's clock

    GameCubePartner party[8];
    int hp = 0, maxHp = 0, fp = 0, maxFp = 0, coins = 0, starPower = 0, maxStarPower = 0;
    float audience = 0.0f;
    int rank = 0, level = 0, stars = 0, baseMaxHp = 0, baseMaxFp = 0, freeBp = 0, maxBp = 0, starPoints = 0;
    int starPieces = 0, shineSprites = 0, jumpRecord = 0;
    std::vector<int> keyItems, items, storedItems, badges, wornBadges;  // place by place, 0 for none
    struct Letter {
        int number;
        bool opened;
    };
    std::vector<Letter> letters;  // in the order they came
    int shopPoints = 0;
    uint32_t shopRewards = 0;
    int charmCount = 0, charmTurns = 0, charmKind = 0;
    int bowserCoins = 0;
    uint32_t bowserScore = 0;
    std::string yoshi;  // UTF-8; empty when it is in the Japanese encoding
    int parlorKept = 0, parlorTokens = 0;
    std::vector<std::string> settings;  // "KEY=NUMBER", Paper Cut's own of this file (docs/SAVE_FILES.md there)
    int bootsLevel = 0, hammerLevel = 0;  // only written: read, they follow from the items

    bool GetFlag(int number) const;
    int GetWord(int number) const;

    std::vector<uint8_t> flags, words;
};

/** `index` is 0 to 3. */
GameCubeFile ReadGameCubeFile(const GameCubeSave& save, int index);

/**
 * Writes `file` into the place `index` of the save (write_gamecube.cpp), with its second copy and the checksums. What the file
 * doesn't say is as in a new game: full badge shops, no records. False: the save isn't one that is known.
 */
bool WriteGameCubeFile(GameCubeSave* save, int index, const GameCubeFile& file);

}  // namespace import_saves
}  // namespace pce
