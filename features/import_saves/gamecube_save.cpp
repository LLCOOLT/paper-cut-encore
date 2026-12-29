#include "gamecube_save.h"

#include <string.h>

#include <algorithm>
#include <utility>

namespace pce {
namespace import_saves {
namespace {

typedef std::vector<uint8_t> Bytes;

const size_t BLOCK = 0x2000;
const size_t ENTRY = 0x40;
const size_t SLOT = 0x4000;
const size_t SAVE_BLOCKS = 17;
const size_t SAVE_SIZE = ENTRY + SAVE_BLOCKS * BLOCK;
const char FILE_NAME[] = "mariost_save_file";
const size_t CARD_MAX = 16 << 20;
const size_t FIRST_BLOCK = 5;  // of the files on a card; before it are the header, two directories and two block maps

// Places in a slot.
const size_t GLOBAL = 0x8;
const size_t POUCH = 0x13e0;
const size_t PARLOR = 0x1fd8;
const size_t FLAGS_SIZE = 0x400;
const size_t WORDS_SIZE = 0x800;
const size_t VERSION = 0x3ff0;
const size_t DATA_SIZE = 0x3ff4;
const size_t CHECKSUM = 0x3ff8;
// What Paper Cut adds to a slot, past what the game uses: lines "NAME=VALUE" and a 0.
const size_t PAPER_CUT = 0x3800;
const size_t PAPER_CUT_SIZE = 0x7f0;

const double TICKS = 40500000.0;  // the console's clock, a second

uint16_t Get16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
int GetS16(const uint8_t* p) { return static_cast<int16_t>(Get16(p)); }
uint32_t Get32(const uint8_t* p) { return static_cast<uint32_t>(Get16(p)) << 16 | Get16(p + 2); }
int64_t Get64(const uint8_t* p) { return static_cast<int64_t>(static_cast<uint64_t>(Get32(p)) << 32 | Get32(p + 4)); }
float GetFloat(const uint8_t* p) {
    const uint32_t bits = Get32(p);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

/** The text at `p`, which may fill its place without a 0. */
std::string GetText(const uint8_t* p, size_t size) {
    return std::string(reinterpret_cast<const char*>(p), std::find(p, p + size, 0) - p);
}

bool IsOurEntry(const uint8_t* entry) {
    return memcmp(entry, "G8M", 3) == 0 && (entry[3] == 'E' || entry[3] == 'P' || entry[3] == 'J') &&
           memcmp(entry + 8, FILE_NAME, sizeof(FILE_NAME)) == 0;
}

/** The checksums of a memory card's own blocks. */
bool IsCardBlockGood(const uint8_t* data, size_t size, const uint8_t* sums) {
    uint16_t sum = 0, inverse = 0;
    for (size_t i = 0; i < size; i += 2) {
        const uint16_t word = Get16(data + i);
        sum = static_cast<uint16_t>(sum + word);
        inverse = static_cast<uint16_t>(inverse + (word ^ 0xffff));
    }
    return Get16(sums) == (sum == 0xffff ? 0 : sum) && Get16(sums + 2) == (inverse == 0xffff ? 0 : inverse);
}

void AddSave(const uint8_t* bytes, size_t size, bool isSwapped, std::vector<GameCubeSave>* saves) {
    if (size != SAVE_SIZE) {
        return;
    }
    GameCubeSave save;
    save.bytes.assign(bytes, bytes + size);
    if (isSwapped) {
        // Action Replay turns the entry's numbers of two bytes round.
        std::swap(save.bytes[6], save.bytes[7]);
        for (size_t i = 0x2c; i < ENTRY; i += 2) {
            std::swap(save.bytes[i], save.bytes[i + 1]);
        }
    }
    if (IsOurEntry(save.bytes.data())) {
        save.release = static_cast<char>(save.bytes[3]);
        saves->push_back(std::move(save));
    }
}

void FindOnCard(const Bytes& card, std::vector<GameCubeSave>* saves) {
    if (card.size() <= FIRST_BLOCK * BLOCK || card.size() % BLOCK != 0 || card.size() > CARD_MAX) {
        return;
    }
    const size_t blocks = card.size() / BLOCK;
    // There are two directories and two block maps. The newer good one of each counts.
    const uint8_t* directory = nullptr;
    const uint8_t* map = nullptr;
    for (size_t copy = 0; copy < 2; copy++) {
        const uint8_t* next = &card[(1 + copy) * BLOCK];
        if (IsCardBlockGood(next, 0x1ffc, next + 0x1ffc) &&
            (directory == nullptr || static_cast<int16_t>(Get16(next + 0x1ffa) - Get16(directory + 0x1ffa)) > 0)) {
            directory = next;
        }
        next = &card[(3 + copy) * BLOCK];
        if (IsCardBlockGood(next + 4, BLOCK - 4, next) &&
            (map == nullptr || static_cast<int16_t>(Get16(next + 4) - Get16(map + 4)) > 0)) {
            map = next;
        }
    }
    if (directory == nullptr) {
        return;
    }
    for (size_t i = 0; i < BLOCK / ENTRY - 1; i++) {
        const uint8_t* entry = directory + i * ENTRY;
        if (!IsOurEntry(entry) || Get16(entry + 0x38) != SAVE_BLOCKS) {
            continue;
        }
        Bytes save(entry, entry + ENTRY);
        size_t block = Get16(entry + 0x36);
        // A chain of a damaged map can lead anywhere; its length is fixed, so it ends all the same.
        for (size_t n = 0; n < SAVE_BLOCKS && block >= FIRST_BLOCK && block < blocks; n++) {
            save.insert(save.end(), card.begin() + static_cast<ptrdiff_t>(block * BLOCK),
                        card.begin() + static_cast<ptrdiff_t>((block + 1) * BLOCK));
            block = map != nullptr ? Get16(map + 0x0a + (block - FIRST_BLOCK) * 2) : block + 1;
        }
        AddSave(save.data(), save.size(), false, saves);
    }
}

bool IsSlotGood(const uint8_t* slot, char release) {
    const uint32_t size = release == 'J' ? 0x2140 : 0x2260;
    if (memcmp(slot + VERSION, release == 'J' ? "009" : "010", 4) != 0 || Get32(slot + DATA_SIZE) != size) {
        return false;
    }
    uint32_t sum = 0;
    for (uint32_t i = 0; i < size; i++) {
        sum += slot[i];
    }
    return Get32(slot + CHECKSUM) == sum && Get32(slot + CHECKSUM + 4) == ~sum;
}

bool HasAny(const uint8_t* p, size_t size) { return std::any_of(p, p + size, [](uint8_t byte) { return byte != 0; }); }

/** Whether one of the lines in `text` gives `name` a value; "-" is none. */
bool HasValue(const std::string& text, const std::string& name) {
    const std::string start = "\n" + name + "=";
    const size_t at = text.find(start);
    if (at == std::string::npos) {
        return false;
    }
    const size_t begin = at + start.size();
    const std::string value = text.substr(begin, text.find('\n', begin) - begin);
    return value != "-";
}

/**
 * Paper Cut's open world and Archipelago keep their marks in words that the game doesn't use, its other randomizers in
 * its own lines.
 */
bool IsRandomized(const uint8_t* slot, const uint8_t* words) {
    if (memcmp(words + 1920, "PCOW", 4) == 0 || HasAny(words + 1792, 4) || HasAny(words + 1916, 4)) {
        return true;
    }
    const std::string lines = GetText(slot + PAPER_CUT, PAPER_CUT_SIZE);
    return lines.compare(0, 5, "pcx1\n") == 0 && (HasValue(lines, "run.rando") || HasValue(lines, "run.ap"));
}

/** The settings that Paper Cut keeps with the file: its lines "s.KEY=NUMBER". */
std::vector<std::string> GetSettings(const uint8_t* slot) {
    std::vector<std::string> settings;
    const std::string lines = GetText(slot + PAPER_CUT, PAPER_CUT_SIZE);
    if (lines.compare(0, 5, "pcx1\n") != 0) {
        return settings;
    }
    for (size_t at = 5; at < lines.size();) {
        const size_t end = std::min(lines.find('\n', at), lines.size());
        const size_t equals = lines.find('=', at);
        if (lines.compare(at, 2, "s.") == 0 && equals != std::string::npos && equals < end &&
            lines.find_first_not_of("0123456789-", equals + 1) >= end) {
            settings.push_back(lines.substr(at + 2, end - at - 2));
        }
        at = end + 1;
    }
    return settings;
}

std::vector<int> GetList(const uint8_t* p, size_t count) {
    std::vector<int> list(count);
    for (size_t i = 0; i < count; i++) {
        list[i] = GetS16(p + i * 2);
    }
    return list;
}

/** The western releases have a byte for a letter, as Latin-1. */
std::string FromLatin(const std::string& text) {
    std::string out;
    for (const char c : text) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte < 0x80) {
            out += c;
        } else {
            out += static_cast<char>(0xc0 | byte >> 6);
            out += static_cast<char>(0x80 | (byte & 0x3f));
        }
    }
    return out;
}

}  // namespace

std::vector<GameCubeSave> FindGameCubeSaves(const Bytes& file) {
    std::vector<GameCubeSave> saves;
    if (file.size() > 0x110 && memcmp(file.data(), "GCSAVE", 6) == 0) {
        AddSave(&file[0x110], file.size() - 0x110, false, &saves);
    } else if (file.size() > 0x80 && memcmp(file.data(), "DATELGC_SAVE", 12) == 0) {
        AddSave(&file[0x80], file.size() - 0x80, true, &saves);
    } else {
        AddSave(file.data(), file.size(), false, &saves);
        if (saves.empty()) {
            FindOnCard(file, &saves);
        }
    }
    return saves;
}

bool GameCubeFile::GetFlag(int number) const {
    const size_t at = static_cast<size_t>(number / 32 * 4);
    return at + 4 <= flags.size() && (Get32(&flags[at]) >> (number % 32) & 1) != 0;
}

int GameCubeFile::GetWord(int number) const {
    return static_cast<size_t>(number) < words.size() ? words[static_cast<size_t>(number)] : 0;
}

GameCubeFile ReadGameCubeFile(const GameCubeSave& save, int index) {
    GameCubeFile file;
    if (index < 0 || index >= GAMECUBE_FILES || save.bytes.size() != SAVE_SIZE) {
        return file;
    }
    const uint8_t* first = &save.bytes[ENTRY + BLOCK + static_cast<size_t>(index) * SLOT];
    const uint8_t* second = first + GAMECUBE_FILES * SLOT;
    const uint8_t* slot = IsSlotGood(first, save.release) ? first : IsSlotGood(second, save.release) ? second : nullptr;
    if (slot == nullptr) {
        file.state = HasAny(first, SLOT) || HasAny(second, SLOT) ? GameCubeFile::DAMAGED : GameCubeFile::EMPTY;
        return file;
    }
    if ((Get16(slot) & 1) != 0) {
        return file;  // the game's mark for a file that was never used, or was erased
    }

    const uint8_t* global = slot + GLOBAL;
    file.flags.assign(global + 0x178, global + 0x178 + FLAGS_SIZE);
    file.words.assign(global + 0x578, global + 0x578 + WORDS_SIZE);
    file.settings = GetSettings(slot);
    if (IsRandomized(slot, file.words.data())) {
        file.state = GameCubeFile::RANDOMIZED;
        return file;
    }
    file.state = GameCubeFile::GOOD;
    file.story = static_cast<int>(Get32(global + 0x174));
    file.map = GetText(global + 0x12c, 0x10);
    file.x = GetFloat(global + 0x11d4);
    file.y = GetFloat(global + 0x11d8);
    file.z = GetFloat(global + 0x11dc);
    file.partner = static_cast<int>(Get32(global + 0x11e0));
    file.seconds = static_cast<double>(Get64(global + 0x20)) / TICKS;
    file.saveTime = static_cast<int64_t>(static_cast<double>(Get64(global + 0x11e8)) / TICKS);

    const uint8_t* pouch = slot + POUCH;
    for (size_t i = 0; i < 8; i++) {
        const uint8_t* from = pouch + i * 0xe;
        GameCubePartner& partner = file.party[i];
        partner.joined = (Get16(from) & 1) != 0;
        partner.away = (Get16(from) & 2) != 0;
        partner.color = Get16(from) >> 13;
        partner.maxHp = GetS16(from + 2);
        partner.baseMaxHp = GetS16(from + 4);
        partner.hp = GetS16(from + 6);
        partner.level = GetS16(from + 8);
    }
    file.hp = GetS16(pouch + 0x70);
    file.maxHp = GetS16(pouch + 0x72);
    file.fp = GetS16(pouch + 0x74);
    file.maxFp = GetS16(pouch + 0x76);
    file.coins = GetS16(pouch + 0x78);
    file.starPower = GetS16(pouch + 0x7a);
    file.maxStarPower = GetS16(pouch + 0x7c);
    file.audience = GetFloat(pouch + 0x84);
    file.rank = GetS16(pouch + 0x88);
    file.level = GetS16(pouch + 0x8a);
    file.stars = Get16(pouch + 0x8c);
    file.baseMaxHp = GetS16(pouch + 0x8e);
    file.baseMaxFp = GetS16(pouch + 0x90);
    file.freeBp = GetS16(pouch + 0x92);
    file.maxBp = GetS16(pouch + 0x94);
    file.starPoints = GetS16(pouch + 0x96);
    file.starPieces = GetS16(pouch + 0x9a);
    file.shineSprites = GetS16(pouch + 0x9c);
    file.jumpRecord = Get16(pouch + 0x9e);
    file.keyItems = GetList(pouch + 0xa0, 121);
    file.items = GetList(pouch + 0x192, 20);
    file.storedItems = GetList(pouch + 0x1ba, 32);
    file.badges = GetList(pouch + 0x1fa, 200);
    file.wornBadges = GetList(pouch + 0x38a, 200);
    // Past the letters that came the list holds anything, so a letter counts only once and with its bit set.
    for (size_t i = 0; i < 100; i++) {
        const int number = pouch[0x51a + i];
        const auto isSet = [&](size_t bits) { return (Get32(pouch + bits + static_cast<size_t>(number / 32) * 4) >> (number % 32) & 1) != 0; };
        if (number < 100 && isSet(0x580)) {
            const bool isNew = std::none_of(file.letters.begin(), file.letters.end(),
                                            [&](const GameCubeFile::Letter& letter) { return letter.number == number; });
            if (isNew) {
                file.letters.push_back({number, isSet(0x590)});
            }
        }
    }
    file.shopPoints = GetS16(pouch + 0x5b0);
    file.shopRewards = Get32(pouch + 0x5b4);
    file.charmCount = pouch[0x5b8];
    file.charmTurns = static_cast<int8_t>(pouch[0x5b9]);
    file.charmKind = pouch[0x5ba];
    file.bowserCoins = pouch[0x5bb];
    file.bowserScore = Get32(pouch + 0x5bc);
    const std::string yoshi = GetText(pouch + 0x5c0, 16);
    const bool isAscii = std::all_of(yoshi.begin(), yoshi.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
    if (save.release != 'J' || isAscii) {
        file.yoshi = FromLatin(yoshi);
    }
    file.parlorKept = static_cast<int>(Get32(slot + PARLOR + 4));
    file.parlorTokens = static_cast<int>(Get32(slot + PARLOR + 8));
    return file;
}

}  // namespace import_saves
}  // namespace pce
