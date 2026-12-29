// Reads a made-up save of the GameCube version in each kind of file. Needs nothing of the game:
//   clang++ -std=c++17 -Ifeatures tests/features/import_saves/gamecube_save_test.cpp features/import_saves/gamecube_save.cpp
#include <stdio.h>
#include <string.h>

#include <utility>

#include "import_saves/gamecube_save.h"

using namespace pce::import_saves;
typedef std::vector<uint8_t> Bytes;

static int s_Failed = 0;
#define CHECK(what)                                              \
    if (!(what)) {                                               \
        printf("line %d: %s\n", __LINE__, #what), s_Failed++;    \
    }

static void Put(Bytes& to, size_t at, uint64_t value, int size) {
    for (int i = 0; i < size; i++) {
        to[at + static_cast<size_t>(i)] = static_cast<uint8_t>(value >> (8 * (size - 1 - i)));
    }
}

static void Sign(Bytes& save, size_t slot) {
    memcpy(&save[slot + 0x3ff0], "010", 4);
    Put(save, slot + 0x3ff4, 0x2260, 4);
    uint32_t sum = 0;
    for (size_t i = 0; i < 0x2260; i++) {
        sum += save[slot + i];
    }
    Put(save, slot + 0x3ff8, sum, 4);
    Put(save, slot + 0x3ffc, ~sum, 4);
}

int main() {
    Bytes save(0x22040);
    memcpy(&save[0], "G8ME01", 6);
    strcpy(reinterpret_cast<char*>(&save[8]), "mariost_save_file");
    Put(save, 0x38, 17, 2);
    const size_t slot = 0x2040 + 0x4000;  // file 2
    const size_t global = slot + 8, pouch = slot + 0x13e0;
    Put(save, global + 0x174, 23, 4);
    strcpy(reinterpret_cast<char*>(&save[global + 0x12c]), "gor_01");
    Put(save, global + 0x178 + 4, 1u << 5, 4);  // flag 37
    save[global + 0x578 + 33] = 50;
    Put(save, global + 0x20, 40500000ull * 3600, 8);
    Put(save, pouch + 0xe, 1, 2);  // the first partner
    Put(save, pouch + 0x78, 123, 2);
    Put(save, pouch + 0x192, 0x94, 2);
    save[pouch + 0x51a] = 16;
    Put(save, pouch + 0x580, 1u << 16, 4);
    strcpy(reinterpret_cast<char*>(&save[pouch + 0x5c0]), "Jos\xe9");
    Sign(save, slot);
    save[0x2040 + 2 * 0x4000 + 100] = 1;  // file 3: something, without checksums

    std::vector<GameCubeSave> found = FindGameCubeSaves(save);
    CHECK(found.size() == 1 && found[0].release == 'E');
    if (found.empty()) {
        return 1;
    }
    CHECK(ReadGameCubeFile(found[0], 0).state == GameCubeFile::EMPTY);
    CHECK(ReadGameCubeFile(found[0], 2).state == GameCubeFile::DAMAGED);
    const GameCubeFile file = ReadGameCubeFile(found[0], 1);
    CHECK(file.state == GameCubeFile::GOOD);
    CHECK(file.story == 23 && file.map == "gor_01" && file.seconds == 3600.0);
    CHECK(file.GetFlag(37) && !file.GetFlag(36) && file.GetWord(33) == 50);
    CHECK(file.party[1].joined && file.coins == 123 && file.items[0] == 0x94);
    CHECK(file.letters.size() == 1 && file.letters[0].number == 16 && !file.letters[0].opened);
    CHECK(file.yoshi == "Jos\xc3\xa9");

    // The second copy counts when the first is damaged.
    Bytes copied = save;
    memcpy(&copied[slot + 4 * 0x4000], &save[slot], 0x4000);
    copied[slot + 200] ^= 1;
    found = FindGameCubeSaves(copied);
    CHECK(found.size() == 1 && ReadGameCubeFile(found[0], 1).coins == 123);

    // Paper Cut's lines in a slot: a randomizer's file is told apart from one without.
    Bytes randomized = save;
    strcpy(reinterpret_cast<char*>(&randomized[slot + 0x3800]), "pcx1\nid=1\nrun.rando=-\nrun.ap=-\n");
    CHECK(ReadGameCubeFile(FindGameCubeSaves(randomized)[0], 1).state == GameCubeFile::GOOD);
    strcpy(reinterpret_cast<char*>(&randomized[slot + 0x3800]), "pcx1\nid=1\nrun.rando=seed\nrun.ap=-\n");
    CHECK(ReadGameCubeFile(FindGameCubeSaves(randomized)[0], 1).state == GameCubeFile::RANDOMIZED);

    Bytes shark(0x110);
    memcpy(&shark[0], "GCSAVE", 6);
    shark.insert(shark.end(), save.begin(), save.end());
    CHECK(FindGameCubeSaves(shark).size() == 1);

    Bytes replay(0x80);
    memcpy(&replay[0], "DATELGC_SAVE", 12);
    replay.insert(replay.end(), save.begin(), save.end());
    std::swap(replay[0x80 + 6], replay[0x80 + 7]);
    for (size_t i = 0x2c; i < 0x40; i += 2) {
        std::swap(replay[0x80 + i], replay[0x80 + i + 1]);
    }
    CHECK(FindGameCubeSaves(replay).size() == 1);

    CHECK(FindGameCubeSaves(Bytes(1000)).empty());
    CHECK(FindGameCubeSaves(Bytes(64 * 0x2000)).empty());
    printf(s_Failed == 0 ? "good\n" : "%d failed\n", s_Failed);
    return s_Failed;
}
