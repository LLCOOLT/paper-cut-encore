#include "trouble.h"

#include <stdlib.h>
#include <string.h>

namespace pce {
namespace troubles {

const std::vector<Requester> REQUESTERS = {
    {"YOUR_TROUBLES_WHO_0", "キノピオ", "gor_01", 300, 0, 330},   {"YOUR_TROUBLES_WHO_1", "キノピオ女", "gor_01", -430, 0, 250},
    {"YOUR_TROUBLES_WHO_2", "キノピオ", "nok_00", 200, 0, 150},   {"YOUR_TROUBLES_WHO_3", "キノピオ女", "nok_00", 300, 0, 60},
    {"YOUR_TROUBLES_WHO_4", "キノピオ", "tou_01", 200, 0, 160},   {"YOUR_TROUBLES_WHO_5", "キノピオ", "usu_00", 150, 0, 150},
    {"YOUR_TROUBLES_WHO_6", "NPCテレサ", "jin_00", -140, 20, 40}, {"YOUR_TROUBLES_WHO_7", "マフィア", "gor_03", -270, 155, -180},
};
const std::vector<Place> PLACES = {
    {"YOUR_TROUBLES_PLACE_0", "hei_00", false, 0, 0, 0},      {"YOUR_TROUBLES_PLACE_1", "nok_00", true, -260, 0, 130},
    {"YOUR_TROUBLES_PLACE_2", "gon_00", false, 0, 0, 0},      {"YOUR_TROUBLES_PLACE_3", "win_00", false, 0, 0, 0},
    {"YOUR_TROUBLES_PLACE_4", "mri_00", true, 135, 0, -30},   {"YOUR_TROUBLES_PLACE_5", "tou_01", true, 100, 0, 390},
    {"YOUR_TROUBLES_PLACE_6", "usu_00", true, -180, 0, 40},   {"YOUR_TROUBLES_PLACE_7", "jin_00", true, -640, 0, 0},
    {"YOUR_TROUBLES_PLACE_8", "muj_00", true, 1386, 35, 40},  {"YOUR_TROUBLES_PLACE_9", "pik_00", true, -195, 0, 310},
    {"YOUR_TROUBLES_PLACE_10", "bom_02", true, 120, 0, 225},  {"YOUR_TROUBLES_PLACE_11", "tik_01", true, -65, 0, 105},
};
const std::vector<const char*> ITEMS = {
    "ITEM_USE_KINOKO",      "ITEM_USE_SUPER_KINOKO",   "ITEM_USE_HONEY_SYRUP",      "ITEM_USE_MAPLE_SYRUP",
    "ITEM_USE_FIRE_FLOWER", "ITEM_USE_KOORINO_IBUKI", "ITEM_USE_KAMINARI_DOKKAN", "ITEM_USE_POW_BLOCK",
};
const std::vector<const char*> BADGES = {
    "ITEM_BADGE_PINCH_DE_LUCKY", "ITEM_BADGE_TAMA_NI_LUCKY", "ITEM_BADGE_HAPPY_HEART",  "ITEM_BADGE_HAPPY_FLOWER",
    "ITEM_BADGE_CHARGE",         "ITEM_BADGE_TUGITUGI_JUMP", "ITEM_BADGE_RENZOKU_JUMP", "ITEM_BADGE_JISHIN_HAMMER",
};
const std::vector<const char*> ENEMIES = {
    "KURIBOO", "PATAKURI", "TOGEKURI", "NOKONOKO", "PATAPATA", "CHOROBON", "BORODO", "MONOCHROME_PAKKUN", "SINEMON", "TERESA",
};

namespace {

const char PREFIX[] = "PCTROUBLE1:";
const char LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
const int VERSION = 1;
const size_t DATA_SIZE = 18;  // a checksum of two bytes follows
const int MAX_PLACE = 4000;

template <typename T>
bool IsIn(int value, const std::vector<T>& list) {
    return value >= 0 && value < static_cast<int>(list.size());
}

unsigned GetChecksum(const std::vector<unsigned char>& data) {
    unsigned sum = 0xffff;
    for (size_t i = 0; i < DATA_SIZE; i++) {
        sum ^= static_cast<unsigned>(data[i]) << 8;
        for (int bit = 0; bit < 8; bit++) {
            sum = ((sum & 0x8000) != 0 ? sum << 1 ^ 0x1021 : sum << 1) & 0xffff;
        }
    }
    return sum;
}

/** What a goal has no use for is 0, so that the same Trouble always has the same code. */
Trouble GetPlain(Trouble trouble) {
    if (trouble.goal != GOAL_DEFEAT) {
        trouble.count = 0;
    }
    if (trouble.goal != GOAL_FIND) {
        trouble.place = 0;
        trouble.isOwnSpot = false;
    }
    if (!trouble.isOwnSpot) {
        trouble.x = trouble.y = trouble.z = 0;
    }
    return trouble;
}

}  // namespace

bool IsSound(const Trouble& trouble) {
    const auto isLine = [](int line) { return line >= 0 && line < LINE_COUNT; };
    if (!IsIn(trouble.requester, REQUESTERS) || !isLine(trouble.greeting) || !isLine(trouble.reason) || !isLine(trouble.thanks)) {
        return false;
    }
    switch (trouble.goal) {
    case GOAL_DELIVER:
        if (!IsIn(trouble.target, ITEMS)) {
            return false;
        }
        break;
    case GOAL_DEFEAT:
        if (!IsIn(trouble.target, ENEMIES) || trouble.count < 1 || trouble.count > MAX_COUNT) {
            return false;
        }
        break;
    case GOAL_REACH:
        if (!IsIn(trouble.target, PLACES)) {
            return false;
        }
        break;
    case GOAL_FIND:
        if (!IsIn(trouble.target, ITEMS) || !IsIn(trouble.place, PLACES) || (!trouble.isOwnSpot && !PLACES[trouble.place].hasSpot) ||
            abs(trouble.x) > MAX_PLACE || abs(trouble.y) > MAX_PLACE || abs(trouble.z) > MAX_PLACE) {
            return false;
        }
        break;
    default:
        return false;
    }
    switch (trouble.reward) {
    case REWARD_COINS:
        return trouble.value >= 1 && trouble.value <= MAX_COINS;
    case REWARD_ITEM:
        return IsIn(trouble.value, ITEMS);
    case REWARD_BADGE:
        return IsIn(trouble.value, BADGES);
    default:
        return false;
    }
}

std::string Encode(const Trouble& trouble) {
    const Trouble plain = GetPlain(trouble);
    std::vector<unsigned char> data;
    const auto add = [&data](int value) { data.push_back(static_cast<unsigned char>(value & 0xff)); };
    for (const int value : {VERSION, plain.requester, plain.goal, plain.target, plain.count, plain.place, plain.isOwnSpot ? 1 : 0}) {
        add(value);
    }
    for (const int value : {plain.x, plain.y, plain.z}) {
        add(value);
        add(value >> 8);
    }
    for (const int value : {plain.reward, plain.value, plain.greeting, plain.reason, plain.thanks}) {
        add(value);
    }
    const unsigned sum = GetChecksum(data);
    add(static_cast<int>(sum >> 8));
    add(static_cast<int>(sum));
    std::string code = PREFIX;
    unsigned value = 0;
    int bits = 0;
    for (const unsigned char byte : data) {
        value = value << 8 | byte;
        bits += 8;
        while (bits >= 6) {
            code += LETTERS[value >> (bits - 6) & 63];
            bits -= 6;
        }
    }
    if (bits > 0) {
        code += LETTERS[value << (6 - bits) & 63];
    }
    return code;
}

bool Decode(const std::string& text, Trouble* trouble) {
    const size_t start = text.find(PREFIX);
    if (start == std::string::npos) {
        return false;
    }
    std::vector<unsigned char> data;
    unsigned value = 0;
    int bits = 0;
    // Other text may follow the code.
    for (size_t i = start + strlen(PREFIX); i < text.size() && data.size() < DATA_SIZE + 2; i++) {
        if (isspace(static_cast<unsigned char>(text[i]))) {
            continue;
        }
        const char* letter = strchr(LETTERS, text[i]);
        if (letter == nullptr) {
            break;
        }
        value = value << 6 | static_cast<unsigned>(letter - LETTERS);
        bits += 6;
        if (bits >= 8) {
            data.push_back(static_cast<unsigned char>(value >> (bits - 8)));
            bits -= 8;
        }
    }
    if (data.size() != DATA_SIZE + 2 || GetChecksum(data) != static_cast<unsigned>(data[DATA_SIZE] << 8 | data[DATA_SIZE + 1]) || data[0] != VERSION) {
        return false;
    }
    const auto getWord = [&data](size_t at) { return static_cast<int>(static_cast<short>(data[at] | data[at + 1] << 8)); };
    Trouble read;
    read.requester = data[1];
    read.goal = data[2];
    read.target = data[3];
    read.count = data[4];
    read.place = data[5];
    read.isOwnSpot = data[6] != 0;
    read.x = getWord(7);
    read.y = getWord(9);
    read.z = getWord(11);
    read.reward = data[13];
    read.value = data[14];
    read.greeting = data[15];
    read.reason = data[16];
    read.thanks = data[17];
    if (!IsSound(read)) {
        return false;
    }
    *trouble = read;
    return true;
}

}  // namespace troubles
}  // namespace pce
