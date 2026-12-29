// Writes a file of the title screen into a save of the GameCube version, as ReadGameCubeFile (gamecube_save.cpp) reads one.
#include <string.h>

#include <algorithm>

#include "gamecube_save.h"

namespace pce {
namespace import_saves {
namespace {

// The places are those of gamecube_save.cpp.
const size_t BLOCK = 0x2000, ENTRY = 0x40, SLOT = 0x4000, SAVE_SIZE = ENTRY + 17 * BLOCK;
const size_t GLOBAL = 0x8, POUCH = 0x13e0, SHOPS = 0x1eb4, PARLOR = 0x1fd8;
const size_t VERSION = 0x3ff0, DATA_SIZE = 0x3ff4, CHECKSUM = 0x3ff8;
const double TICKS = 40500000.0;

void Put16(uint8_t* p, int value) {
    p[0] = static_cast<uint8_t>(value >> 8);
    p[1] = static_cast<uint8_t>(value);
}
void Put32(uint8_t* p, uint32_t value) {
    Put16(p, static_cast<int>(value >> 16));
    Put16(p + 2, static_cast<int>(value & 0xffff));
}
void Put64(uint8_t* p, int64_t value) {
    Put32(p, static_cast<uint32_t>(static_cast<uint64_t>(value) >> 32));
    Put32(p + 4, static_cast<uint32_t>(value));
}
void PutFloat(uint8_t* p, float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    Put32(p, bits);
}
void PutText(uint8_t* p, size_t size, const std::string& text) { memcpy(p, text.data(), std::min(text.size(), size - 1)); }
void PutList(uint8_t* p, size_t count, const std::vector<int>& list) {
    for (size_t i = 0; i < count && i < list.size(); i++) {
        Put16(p + i * 2, list[i]);
    }
}

/** The badge shops' stock of a new game: two bits for each item, how many are there. */
const struct Shop {
    size_t place;
    int first;  // the item that its bits begin with
    int items[17];
} NEW_STOCK[] = {
    {0x00, 0xf0, {250, 240, 324, 325, 297, 272, 273, 294, 258}},                                           // the Lovely Howz of Badges
    {0x32, 0xf0, {318, 320, 301, 292, 294, 293, 314, 311, 312, 309, 308, 281, 282, 260, 261}},             // Dazzle
    {0x4b, 0x01, {130, 133, 134, 136, 140, 150, 156, 152, 288, 289, 290, 317, 323, 266, 310, 328}},        // Charlieton
    {0xa0, 0x01, {149, 172, 258, 305}},                                                                    // the Pianta Parlor
};
const size_t RESTOCK = 0x114;

/** Flags that say what was added to the shops later on: off, so that the game adds it to the new stock by the story. */
const int FIRST_CARD_FLAG = 246, LAST_CARD_FLAG = 249;
const int CHARLIETON_WORDS = 118;  // which four of his things he has now

}  // namespace

bool WriteGameCubeFile(GameCubeSave* save, int index, const GameCubeFile& file) {
    if (index < 0 || index >= GAMECUBE_FILES || save->bytes.size() != SAVE_SIZE || file.state != GameCubeFile::GOOD) {
        return false;
    }
    const bool isJapanese = save->release == 'J';
    std::vector<uint8_t> slot(SLOT);
    uint8_t* const global = &slot[GLOBAL];
    Put32(global + 0x4, save->release == 'P' ? 50 : 60);  // pictures a second
    Put64(global + 0x20, static_cast<int64_t>(file.seconds * TICKS));
    for (size_t clock = 0x38; clock <= 0x60; clock += 8) {
        Put64(global + clock, static_cast<int64_t>(file.seconds * TICKS));
    }
    // How the picture fades from room to room and from area to area: nothing sets it before the first door.
    for (size_t fade = 0xf8; fade < 0x118; fade += 16) {
        Put32(global + fade, 9);
        Put32(global + fade + 4, 300);
        Put32(global + fade + 8, 10);
        Put32(global + fade + 12, 300);
    }
    PutText(global + 0x12c, 0x10, file.map);
    PutText(global + 0x13c, 0x20, file.map.substr(0, 3));
    Put16(global + 0x170, 608);  // the picture's size
    Put16(global + 0x172, 480);
    Put32(global + 0x174, static_cast<uint32_t>(file.story));
    std::copy_n(file.flags.begin(), std::min<size_t>(file.flags.size(), 0x400), global + 0x178);
    std::copy_n(file.words.begin(), std::min<size_t>(file.words.size(), 0x800), global + 0x578);
    for (int flag = FIRST_CARD_FLAG; flag <= LAST_CARD_FLAG; flag++) {
        global[0x178 + flag / 32 * 4 + 3 - flag % 32 / 8] &= static_cast<uint8_t>(~(1 << flag % 8));
    }
    for (int i = 0; i < 4; i++) {
        global[0x578 + CHARLIETON_WORDS + i] = static_cast<uint8_t>(i);
    }
    Put32(global + 0x11b8, static_cast<uint32_t>(index));
    Put32(global + 0x11d0, static_cast<uint32_t>(index));
    PutFloat(global + 0x11d4, file.x);
    PutFloat(global + 0x11d8, file.y);
    PutFloat(global + 0x11dc, file.z);
    Put32(global + 0x11e0, static_cast<uint32_t>(file.partner));
    Put64(global + 0x11e8, static_cast<int64_t>(static_cast<double>(file.saveTime) * TICKS));
    Put32(global + 0x11f0, 1);

    uint8_t* const pouch = &slot[POUCH];
    for (size_t i = 0; i < 8; i++) {
        const GameCubePartner& partner = file.party[i];
        uint8_t* const to = pouch + i * 0xe;
        Put16(to, (partner.joined ? 1 : 0) | (partner.away ? 2 : 0) | partner.color << 13);
        Put16(to + 2, partner.maxHp);
        Put16(to + 4, partner.baseMaxHp);
        Put16(to + 6, partner.hp);
        Put16(to + 8, partner.level);
        Put16(to + 10, partner.level);  // his attacks' and his moves' levels, which rise together
        Put16(to + 12, partner.level);
    }
    const int numbers[][2] = {
        {0x70, file.hp},          {0x72, file.maxHp},     {0x74, file.fp},          {0x76, file.maxFp},      {0x78, file.coins},
        {0x7a, file.starPower},   {0x7c, file.maxStarPower}, {0x88, file.rank},     {0x8a, file.level},      {0x8c, file.stars},
        {0x8e, file.baseMaxHp},   {0x90, file.baseMaxFp}, {0x92, file.freeBp},      {0x94, file.maxBp},      {0x96, file.starPoints},
        {0x9a, file.starPieces},  {0x9c, file.shineSprites}, {0x9e, file.jumpRecord}, {0x5b0, file.shopPoints},
    };
    for (const auto& number : numbers) {
        Put16(pouch + number[0], number[1]);
    }
    PutFloat(pouch + 0x84, file.audience);
    pouch[0x98] = static_cast<uint8_t>(file.bootsLevel);
    pouch[0x99] = static_cast<uint8_t>(file.hammerLevel);
    PutList(pouch + 0xa0, 121, file.keyItems);
    PutList(pouch + 0x192, 20, file.items);
    PutList(pouch + 0x1ba, 32, file.storedItems);
    PutList(pouch + 0x1fa, 200, file.badges);
    PutList(pouch + 0x38a, 200, file.wornBadges);
    for (size_t i = 0; i < file.letters.size() && i < 100; i++) {
        const int number = file.letters[i].number;
        pouch[0x51a + i] = static_cast<uint8_t>(number);
        const size_t byte = static_cast<size_t>(number / 32 * 4 + 3 - number % 32 / 8);
        pouch[0x580 + byte] |= static_cast<uint8_t>(1 << number % 8);
        pouch[0x590 + byte] |= static_cast<uint8_t>(file.letters[i].opened ? 1 << number % 8 : 0);
    }
    Put32(pouch + 0x5b4, file.shopRewards);
    pouch[0x5b8] = static_cast<uint8_t>(file.charmCount);
    pouch[0x5b9] = static_cast<uint8_t>(file.charmTurns);
    pouch[0x5ba] = static_cast<uint8_t>(file.charmKind);
    pouch[0x5bb] = static_cast<uint8_t>(file.bowserCoins);
    Put32(pouch + 0x5bc, file.bowserScore);
    PutText(pouch + 0x5c0, 16, file.yoshi);  // (in the game's own letters: MakeGameCubeFile)

    for (const Shop& shop : NEW_STOCK) {
        for (const int item : shop.items) {
            if (item != 0) {
                slot[SHOPS + shop.place + static_cast<size_t>((item - shop.first) / 4)] |= static_cast<uint8_t>(1 << (item - shop.first) % 4 * 2);
            }
        }
    }
    Put16(&slot[SHOPS + RESTOCK], 1);
    Put32(&slot[PARLOR + 4], static_cast<uint32_t>(file.parlorKept));
    Put32(&slot[PARLOR + 8], static_cast<uint32_t>(file.parlorTokens));

    const uint32_t size = isJapanese ? 0x2140 : 0x2260;
    memcpy(&slot[VERSION], isJapanese ? "009" : "010", 4);
    Put32(&slot[DATA_SIZE], size);
    uint32_t sum = 0;
    for (uint32_t i = 0; i < size; i++) {
        sum += slot[i];
    }
    Put32(&slot[CHECKSUM], sum);
    Put32(&slot[CHECKSUM + 4], ~sum);
    for (int copy = 0; copy < 2; copy++) {
        std::copy(slot.begin(), slot.end(), save->bytes.begin() + static_cast<ptrdiff_t>(ENTRY + BLOCK + static_cast<size_t>(index + copy * GAMECUBE_FILES) * SLOT));
    }
    return true;
}

}  // namespace import_saves
}  // namespace pce
