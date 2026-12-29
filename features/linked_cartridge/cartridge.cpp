#include "cartridge.h"

#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "sprites.h"

namespace pce {
namespace cartridge {
namespace {

const size_t ICON_ARCHIVE_SIZE = 0x31ea0;
const size_t MOVE_SIZE = 0x14;
const size_t MOVE_COUNT = 0xb9;
const size_t MOVE_KNOWN = 0x83;
const size_t ITEM_SIZE = 0x20;
const size_t ITEM_COUNT = 0x16d;

// Exact segment offsets from the unmodified US, Japan, and Europe PM64 releases.
const Release RELEASES[] = {
    {"US", "3837f44cda784b466c9a2d99df70d77c322b97a0", 'E', 0x1943000,
     {{0x1b83000, 0x1c84d30}, {0, 0}, {0, 0}, {0, 0}}, 0x0f00000, 0x1942c40, 0x1cc310, ICON_ARCHIVE_SIZE},
    {"Japan", "b9cca3ff260b9ff427d981626b82f96de73586d3", 'J', 0x1a40000,
     {{0x1d40000, 0x1ddbe60}, {0, 0}, {0, 0}, {0, 0}}, 0x0fc0000, 0x1a01af0, 0x1d4720, ICON_ARCHIVE_SIZE},
    {"Europe", "2111d39265a317414d359e35a7d971c4dfa5f9e1", 'P', 0x1df0000,
     {{0x2030000, 0x21b0000}, {0x21b0000, 0x2330000}, {0x2330000, 0x24b0000}, {0x24b0000, 0x2600000}},
     0x13a0000, 0x1de2c40, 0x1da1e0, ICON_ARCHIVE_SIZE},
};
const char GAME_CODE[] = "NMQ";  // the release's letter follows
const size_t HEADER_CODE = 0x3b;

const size_t SMALLEST_FILE = 0x1000;
const size_t LARGEST_FILE = 64 << 20;

// The sprite section's head: four offsets from 0x10 on, the last of them its end.
const size_t SPRITES_HEAD = 0x20;

uint32_t RotateLeft(uint32_t value, int bits) { return value << bits | value >> (32 - bits); }

/** One block of 64 bytes (FIPS 180-1). */
void AddBlock(uint32_t (&hash)[5], const uint8_t* block) {
    uint32_t w[80];
    for (int i = 0; i < 80; i++) {
        w[i] = i < 16 ? View(block, 64).U32(i * 4) : RotateLeft(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }
    uint32_t a = hash[0], b = hash[1], c = hash[2], d = hash[3], e = hash[4];
    for (int i = 0; i < 80; i++) {
        uint32_t mixed;
        if (i < 20) {
            mixed = ((b & c) | (~b & d)) + 0x5a827999;
        } else if (i < 40) {
            mixed = (b ^ c ^ d) + 0x6ed9eba1;
        } else if (i < 60) {
            mixed = ((b & c) | (b & d) | (c & d)) + 0x8f1bbcdc;
        } else {
            mixed = (b ^ c ^ d) + 0xca62c1d6;
        }
        const uint32_t next = RotateLeft(a, 5) + mixed + e + w[i];
        e = d;
        d = c;
        c = RotateLeft(b, 30);
        b = a;
        a = next;
    }
    hash[0] += a;
    hash[1] += b;
    hash[2] += c;
    hash[3] += d;
    hash[4] += e;
}

void AppendUtf8(uint32_t code, std::string* out) {
    if (code < 0x80) {
        out->push_back(static_cast<char>(code));
    } else if (code < 0x800) {
        out->push_back(static_cast<char>(0xc0 | (code >> 6)));
        out->push_back(static_cast<char>(0x80 | (code & 0x3f)));
    } else if (code < 0x10000) {
        out->push_back(static_cast<char>(0xe0 | (code >> 12)));
        out->push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
        out->push_back(static_cast<char>(0x80 | (code & 0x3f)));
    }
}

bool FindMovesSlice(const View& rom, char region, size_t* outOffset, size_t* outSize) {
    // Only scan US/PAL by default using the known Headbonk 1 message signature.
    if (region == 'J') {
        return false;
    }
    const uint32_t shortDesc = 0x00280002u;
    const uint32_t fullDesc = 0x00280007u;
    const uint32_t nameSec = 0x002bu;
    for (size_t at = 8; at + 16 <= rom.size(); at += 4) {
        if (rom.U32(at) == shortDesc && rom.U32(at + 4) == fullDesc && (rom.U32(at - 8) >> 16) == nameSec) {
            const size_t entry = at - 8;
            const size_t tableBytes = MOVE_COUNT * MOVE_SIZE;
            const size_t headBytes = MOVE_KNOWN * MOVE_SIZE;
            if (entry >= headBytes && entry - headBytes + tableBytes <= rom.size()) {
                *outOffset = entry - headBytes;
                *outSize = tableBytes;
                return true;
            }
        }
    }
    return false;
}

bool FindItemsSlice(const View& rom, size_t* outOffset, size_t* outSize) {
    static const struct {
        size_t index;
        int8_t a;
        int8_t b;
    } kSig[] = {{0x8a, 5, 0}, {0xbe, 40, 40}, {0xbb, 20, 20}, {0xc3, 0, 7}, {0xd1, 0, 64}};
    const size_t tableBytes = ITEM_COUNT * ITEM_SIZE;
    for (size_t at = 0; at + tableBytes <= rom.size(); at += 4) {
        const uint32_t sec = rom.U32(at + 0xc3 * ITEM_SIZE) >> 16;
        if (sec == 0) {
            continue;
        }
        bool match = true;
        for (const auto& sig : kSig) {
            const size_t off = at + sig.index * ITEM_SIZE;
            const int8_t a = static_cast<int8_t>(rom.U8(off + 0x1b));
            const int8_t b = static_cast<int8_t>(rom.U8(off + 0x1c));
            if (a != sig.a || b != sig.b || (rom.U32(off) >> 16) != sec) {
                match = false;
                break;
            }
        }
        if (match) {
            *outOffset = at;
            *outSize = tableBytes;
            return true;
        }
    }
    return false;
}

View SbnFileAt(const View& sbn, uint32_t index, uint32_t expectedFormat) {
    if (!sbn.Has(0, 0x40) || memcmp(sbn.data(), "SBN ", 4) != 0) {
        return View();
    }
    const uint32_t tableOff = sbn.U32(0x10);
    const uint32_t fileCount = sbn.U32(0x14);
    if (index >= fileCount || !sbn.Has(static_cast<size_t>(tableOff) + static_cast<size_t>(index) * 8, 8)) {
        return View();
    }
    const size_t entryAt = static_cast<size_t>(tableOff) + static_cast<size_t>(index) * 8;
    const uint32_t off = sbn.U32(entryAt) & 0x00ffffffu;
    const uint32_t data = sbn.U32(entryAt + 4);
    const uint32_t fmt = data >> 24;
    const uint32_t size = data & 0x00ffffffu;
    if (fmt != expectedFormat || off == 0) {
        return View();
    }
    return sbn.Part(off, size);
}

}  // namespace

ByteOrder FindByteOrder(const View& file) {
    // Every cartridge begins with the same word.
    switch (file.U32(0)) {
    case 0x80371240: return ORDER_BIG;
    case 0x37804012: return ORDER_SWAPPED;
    case 0x40123780: return ORDER_LITTLE;
    default: return ORDER_UNKNOWN;
    }
}

bool MakeBigEndian(Bytes* file) {
    if (file->size() < SMALLEST_FILE || file->size() % 4 != 0) {
        return false;
    }
    const ByteOrder order = FindByteOrder(View(*file));
    if (order == ORDER_UNKNOWN) {
        return false;
    }
    const size_t step = order == ORDER_SWAPPED ? 2 : 4;
    for (size_t i = 0; order != ORDER_BIG && i < file->size(); i += step) {
        std::reverse(file->begin() + i, file->begin() + i + step);
    }
    return true;
}

std::string GetSha1(const View& data) {
    uint32_t hash[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
    size_t at = 0;
    for (; data.size() - at >= 64; at += 64) {
        AddBlock(hash, data.data() + at);
    }
    // The rest, a set bit, zeros, and the length in bits.
    uint8_t last[128] = {};
    const size_t rest = data.size() - at;
    if (rest != 0) {
        memcpy(last, data.data() + at, rest);
    }
    last[rest] = 0x80;
    const size_t end = rest < 56 ? 64 : 128;
    const uint64_t bits = static_cast<uint64_t>(data.size()) * 8;
    for (int i = 0; i < 8; i++) {
        last[end - 1 - i] = static_cast<uint8_t>(bits >> (8 * i));
    }
    for (size_t block = 0; block < end; block += 64) {
        AddBlock(hash, last + block);
    }
    std::string text;
    for (uint32_t word : hash) {
        for (int shift = 28; shift >= 0; shift -= 4) {
            text += "0123456789abcdef"[word >> shift & 15];
        }
    }
    return text;
}

const Release* FindRelease(const std::string& sha1) {
    for (const Release& release : RELEASES) {
        if (sha1 == release.sha1) {
            return &release;
        }
    }
    return nullptr;
}

const Release* FindReleaseByName(const std::string& name) {
    for (const Release& release : RELEASES) {
        if (name == release.name) {
            return &release;
        }
    }
    return nullptr;
}

const Release* FindClaimedRelease(const View& file) {
    for (size_t i = 0; i < 3; i++) {
        if (file.U8(HEADER_CODE + i) != static_cast<uint8_t>(GAME_CODE[i])) {
            return nullptr;
        }
    }
    for (const Release& release : RELEASES) {
        if (file.U8(HEADER_CODE + 3) == static_cast<uint8_t>(release.region)) {
            return &release;
        }
    }
    return nullptr;
}

bool Unpack(const View& packed, Bytes* out, size_t limit) {
    out->clear();
    if (!packed.Has(0, 16) || memcmp(packed.data(), "Yay0", 4) != 0) {
        return false;
    }
    const size_t size = packed.U32(4);
    size_t bitsAt = 16, repeatAt = packed.U32(8), byteAt = packed.U32(12);
    if (size == 0 || size > limit) {
        return false;
    }
    out->reserve(size);
    uint32_t bits = 0;
    for (int left = 0; out->size() < size; left--, bits <<= 1) {
        if (left == 0) {
            if (!packed.Has(bitsAt, 4)) {
                break;
            }
            bits = packed.U32(bitsAt);
            bitsAt += 4;
            left = 32;
        }
        if ((bits & 0x80000000) != 0) {
            if (!packed.Has(byteAt, 1)) {
                break;
            }
            out->push_back(packed.U8(byteAt++));
            continue;
        }
        if (!packed.Has(repeatAt, 2)) {
            break;
        }
        const uint32_t repeat = packed.U16(repeatAt);
        repeatAt += 2;
        size_t count = (repeat >> 12) + 2;
        if (count == 2) {  // a long one: its length is among the bytes
            if (!packed.Has(byteAt, 1)) {
                break;
            }
            count = packed.U8(byteAt++) + 0x12;
        }
        const size_t distance = (repeat & 0xfff) + 1;
        if (distance > out->size()) {
            break;
        }
        for (; count != 0 && out->size() < size; count--) {
            const uint8_t value = (*out)[out->size() - distance];
            out->push_back(value);
        }
    }
    if (out->size() != size) {
        out->clear();
        return false;
    }
    return true;
}

bool IsUtf8(const std::string& text) {
    const View bytes(reinterpret_cast<const uint8_t*>(text.data()), text.size());
    for (size_t at = 0; at < bytes.size();) {
        const uint32_t first = bytes.U8(at++);
        if (first < 0x80) {
            continue;
        }
        const int more = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : 1;
        if (first < 0xc2 || first > 0xf4 || !bytes.Has(at, more)) {
            return false;
        }
        uint32_t code = first & (0x3f >> more);
        for (int i = 0; i < more; i++) {
            const uint32_t next = bytes.U8(at++);
            if ((next & 0xc0) != 0x80) {
                return false;
            }
            code = code << 6 | (next & 0x3f);
        }
        // Longer than it need be, half of a pair, or past the last character.
        if ((more == 2 && code < 0x800) || (more == 3 && code < 0x10000) || (code >= 0xd800 && code < 0xe000) || code > 0x10ffff) {
            return false;
        }
    }
    return true;
}

LinkError Cartridge::Open(const std::string& path) {
    Close();
    if (!IsUtf8(path)) {
        return LINK_NOT_READABLE;
    }
    const std::filesystem::path file = std::filesystem::u8path(path);
    std::error_code error;
    const uintmax_t size = std::filesystem::file_size(file, error);
    if (error) {
        return LINK_NOT_READABLE;
    }
    if (size < SMALLEST_FILE || size > LARGEST_FILE) {
        return LINK_NOT_A_CARTRIDGE;
    }
    Bytes bytes(static_cast<size_t>(size));
    std::ifstream stream(file, std::ios::binary);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
        return LINK_NOT_READABLE;
    }
    return Open(std::move(bytes));
}

LinkError Cartridge::Open(Bytes&& file) {
    Close();
    if (!MakeBigEndian(&file)) {
        return LINK_NOT_A_CARTRIDGE;
    }
    const View view(file);
    const Release* release = FindRelease(GetSha1(view));
    if (release == nullptr) {
        return FindClaimedRelease(view) != nullptr ? LINK_CHANGED_COPY : LINK_UNKNOWN_GAME;
    }
    m_File = std::move(file);
    m_Release = release;
    if (GetSprites().size() == 0) {
        Close();
        return LINK_DAMAGED;
    }
    return LINK_OK;
}

void Cartridge::Close() {
    Bytes().swap(m_File);
    m_Release = nullptr;
    m_ScannedMoves = false;
    m_MovesOffset = 0;
    m_MovesSize = 0;
    m_ScannedItems = false;
    m_ItemsOffset = 0;
    m_ItemsSize = 0;
}

View Cartridge::GetRaw() const { return m_Release != nullptr ? View(m_File) : View(); }

View Cartridge::GetSprites() const {
    if (m_Release == nullptr) {
        return View();
    }
    const View file(m_File);
    const View head = file.Part(m_Release->sprites, SPRITES_HEAD);
    return head.size() == 0 ? View() : file.Part(m_Release->sprites, static_cast<size_t>(head.U32(0x1c)) + 0x10);
}

View Cartridge::GetMessages(int lang) const {
    if (m_Release == nullptr || lang < 0 || lang >= 4) {
        return View();
    }
    const size_t start = m_Release->messages[lang][0];
    const size_t end = m_Release->messages[lang][1];
    if (start == 0 || end <= start) {
        return View();
    }
    return View(m_File).Part(start, end - start);
}

View Cartridge::GetAudioSbn() const {
    if (m_Release == nullptr || m_Release->audioEnd <= m_Release->audioStart) {
        return View();
    }
    return View(m_File).Part(m_Release->audioStart, m_Release->audioEnd - m_Release->audioStart);
}

View Cartridge::GetIcons() const {
    if (m_Release == nullptr || m_Release->iconsSize == 0) {
        return View();
    }
    return View(m_File).Part(m_Release->iconsStart, m_Release->iconsSize);
}

View Cartridge::GetMoves() const {
    if (m_Release == nullptr) {
        return View();
    }
    if (!m_ScannedMoves) {
        m_ScannedMoves = true;
        FindMovesSlice(View(m_File), m_Release->region, &m_MovesOffset, &m_MovesSize);
    }
    return m_MovesSize > 0 ? View(m_File).Part(m_MovesOffset, m_MovesSize) : View();
}

View Cartridge::GetItems() const {
    if (m_Release == nullptr) {
        return View();
    }
    if (!m_ScannedItems) {
        m_ScannedItems = true;
        FindItemsSlice(View(m_File), &m_ItemsOffset, &m_ItemsSize);
    }
    return m_ItemsSize > 0 ? View(m_File).Part(m_ItemsOffset, m_ItemsSize) : View();
}

bool Cartridge::GetIconPicture(uint32_t offset, int paletteVariant, Picture* out) const {
    if (out == nullptr) {
        return false;
    }
    const View icons = GetIcons();
    const size_t pxBytes = 32 * 32 / 2;  // 0x200 bytes CI4
    const size_t palSize = 16 * 2;       // 0x20 bytes RGBA5551
    const size_t palOff = static_cast<size_t>(offset) + pxBytes + (paletteVariant > 0 ? palSize : 0);
    if (!icons.Has(offset, pxBytes) || !icons.Has(palOff, palSize)) {
        return false;
    }
    out->width = 32;
    out->height = 32;
    out->pixels.resize(32 * 32 * 4);
    for (size_t i = 0; i < 32 * 32; i++) {
        const uint8_t packed = icons.U8(offset + i / 2);
        const int idx4 = (i % 2 == 0) ? (packed >> 4) : (packed & 15);
        const uint16_t colour = icons.U16(palOff + static_cast<size_t>(idx4) * 2);
        uint8_t* dst = &out->pixels[i * 4];
        dst[0] = static_cast<uint8_t>(((colour >> 11) & 31) * 255 / 31);
        dst[1] = static_cast<uint8_t>(((colour >> 6) & 31) * 255 / 31);
        dst[2] = static_cast<uint8_t>(((colour >> 1) & 31) * 255 / 31);
        dst[3] = (colour & 1) != 0 ? 255 : 0;
    }
    return true;
}

bool Cartridge::GetSoundbankInfo(SoundbankInfo* out) const {
    if (out == nullptr) {
        return false;
    }
    *out = SoundbankInfo();
    const View sbn = GetAudioSbn();
    if (!sbn.Has(0, 0x40) || memcmp(sbn.data(), "SBN ", 4) != 0) {
        return false;
    }
    out->valid = true;
    out->sbnSize = static_cast<uint32_t>(sbn.size());
    out->fileCount = sbn.U32(0x14);
    const uint32_t initOff = sbn.U32(0x24);
    if (initOff == 0 || !sbn.Has(initOff, 0x20)) {
        return true;
    }
    const View init(sbn.data() + initOff, sbn.size() - initOff);
    const uint16_t bankList = init.U16(0x08);
    const uint16_t bankSize = init.U16(0x0a);
    const uint16_t songList = init.U16(0x0c);
    const uint16_t songSize = init.U16(0x0e);
    const uint16_t extraOff = init.U16(0x10);
    if (init.Has(bankList, bankSize)) {
        for (uint32_t i = 0; i + 4 <= bankSize && i < 80 * 4; i += 4) {
            if (init.U16(bankList + i) == 0xffff) {
                break;
            }
            out->bankEntryCount++;
        }
    }
    if (init.Has(songList, songSize)) {
        const uint32_t count = songSize / 8;
        out->songCount = count;
        out->songBgmIndices.reserve(std::min<uint32_t>(count, 256));
        for (uint32_t i = 0; i < count && i < 256; i++) {
            out->songBgmIndices.push_back(init.U16(songList + i * 8));
        }
    }
    if (init.Has(extraOff, 2)) {
        out->extraCount = 1;
        const uint16_t sefIndex = init.U16(extraOff);
        const View sef = SbnFileAt(sbn, sefIndex, 0x20);
        if (sef.Has(0, 0x22) && memcmp(sef.data(), "SEF ", 4) == 0) {
            out->sefSize = static_cast<uint32_t>(sef.size());
        }
    }
    return true;
}

bool Cartridge::ReadMessageUtf8(uint32_t msgId, int lang, std::string* out) const {
    if (out == nullptr || m_Release == nullptr || m_Release->region == 'J') {
        return false;
    }
    out->clear();
    const View msg = GetMessages(lang);
    if (msg.size() < 8) {
        return false;
    }
    const uint32_t section = msgId >> 16;
    const uint32_t index = msgId & 0xffffu;
    const uint32_t secOffset = msg.U32(static_cast<size_t>(section) * 4);
    if (secOffset == 0 || !msg.Has(secOffset, (static_cast<size_t>(index) + 1) * 4)) {
        return false;
    }
    const uint32_t msgOffset = msg.U32(static_cast<size_t>(secOffset) + static_cast<size_t>(index) * 4);
    if (msgOffset == 0 || msgOffset >= msg.size()) {
        return false;
    }
    // PM64 standard font mapping for 0x5F..0x8F and quotes 0xA2..0xA5.
    static const uint16_t kLatin[] = {
        0x00b0, 0x00c0, 0x00c1, 0x00c2, 0x00c4, 0x00c7, 0x00c8, 0x00c9, 0x00ca, 0x00cb, 0x00cc, 0x00cd, 0x00ce,
        0x00cf, 0x00d1, 0x00d2, 0x00d3, 0x00d4, 0x00d6, 0x00d9, 0x00da, 0x00db, 0x00dc, 0x00df, 0x00e0, 0x00e1,
        0x00e2, 0x00e4, 0x00e7, 0x00e8, 0x00e9, 0x00ea, 0x00eb, 0x00ec, 0x00ed, 0x00ee, 0x00ef, 0x00f1, 0x00f2,
        0x00f3, 0x00f4, 0x00f6, 0x00f9, 0x00fa, 0x00fb, 0x00fc, 0x00a1, 0x00bf, 0x00aa};
    static const uint16_t kQuotes[] = {0x201c, 0x201d, 0x2018, 0x2019};
    const size_t kLimit = 2048;
    for (size_t at = msgOffset; at < msg.size() && out->size() < kLimit;) {
        const uint8_t b = msg.U8(at++);
        if (b == 0xfd) {  // end of message
            break;
        } else if (b == 0xf0) {  // newline
            out->push_back('\n');
        } else if (b == 0xf1) {  // wait
            if (!out->empty() && out->back() != '\n') {
                out->push_back(' ');
            }
        } else if (b == 0xf7) {  // space
            out->push_back(' ');
        } else if (b == 0xfc) {  // function tag: skip opcode & args safely
            if (at < msg.size()) {
                const uint8_t fn = msg.U8(at++);
                if (fn == 0x05 || fn == 0x08 || fn == 0x0b || fn == 0x0c || fn == 0x16 || fn == 0x17) {
                    at += 1;
                } else if (fn == 0x04 || fn == 0x09 || fn == 0x0d || fn == 0x10 || fn == 0x11 || fn == 0x12 || fn == 0x15) {
                    at += 2;
                }
            }
        } else if (b == 0xfe) {  // extended byte
            if (at < msg.size()) {
                at++;
            }
        } else if (b >= 0xf2 && b <= 0xfb) {
            if (b == 0xf2 && at < msg.size()) {
                at++;
            }
        } else if (b == 0xff) {  // style/control command with 1 arg
            if (at < msg.size()) {
                const uint8_t sub = msg.U8(at++);
                if (sub == 0x04 || sub == 0x05 || sub == 0x06 || sub == 0x07 || sub == 0x0e || sub == 0x18 || sub == 0x24) {
                    at += 1;
                } else if (sub == 0x0c || sub == 0x14 || sub == 0x20 || sub == 0x21) {
                    at += 2;
                }
            }
        } else if (b < 0x5f) {
            // PM64 standard font is ASCII + 0x20 offset!
            const char c = static_cast<char>(b + 0x20);
            if (c >= 0x20 && c < 0x7f) {
                out->push_back(c);
            }
        } else if (b <= 0x8f) {
            const size_t idx = static_cast<size_t>(b - 0x5f);
            if (idx < sizeof(kLatin) / sizeof(kLatin[0])) {
                AppendUtf8(kLatin[idx], out);
            }
        } else if (b >= 0xa2 && b <= 0xa5) {
            AppendUtf8(kQuotes[b - 0xa2], out);
        } else if (b == 0x9e) {
            out->append("[X]");
        }
    }
    return !out->empty();
}

bool Cartridge::GetMoveRecord(int index, MoveRecord* out) const {
    if (out == nullptr || index < 0) {
        return false;
    }
    const View moves = GetMoves();
    const size_t off = static_cast<size_t>(index) * MOVE_SIZE;
    if (!moves.Has(off, MOVE_SIZE)) {
        return false;
    }
    out->nameMsg = moves.U32(off);
    out->flags = moves.U32(off + 4);
    out->shortDescMsg = moves.U32(off + 8);
    out->fullDescMsg = moves.U32(off + 12);
    out->category = static_cast<int8_t>(moves.U8(off + 16));
    out->costFp = static_cast<int8_t>(moves.U8(off + 17));
    out->costBp = static_cast<int8_t>(moves.U8(off + 18));
    out->costSp = static_cast<int8_t>(moves.U8(off + 19));
    return true;
}

bool Cartridge::GetItemRecord(int index, ItemRecord* out) const {
    if (out == nullptr || index < 0) {
        return false;
    }
    const View items = GetItems();
    const size_t off = static_cast<size_t>(index) * ITEM_SIZE;
    if (!items.Has(off, ITEM_SIZE)) {
        return false;
    }
    out->nameMsg = items.U32(off);
    out->sellValue = items.S16(off + 0x0c);
    out->fullDescMsg = items.U32(off + 0x10);
    out->shortDescMsg = items.U32(off + 0x14);
    out->typeFlags = items.S16(off + 0x18);
    out->moveId = items.U8(off + 0x1a);
    out->potencyA = static_cast<int8_t>(items.U8(off + 0x1b));
    out->potencyB = static_cast<int8_t>(items.U8(off + 0x1c));
    return true;
}

}  // namespace cartridge
}  // namespace pce
