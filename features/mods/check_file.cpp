#include "check_file.h"

#include <elf.h>
#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <fstream>
#include <vector>

#include "../../extern/zstd/lib/zstd.h"
#include "check_font.h"

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

const size_t HEAD = 0x60;
const uint64_t SIZE_UNKNOWN = ~0ull;

struct Kind {
    const char* ending;
    const char* mark;
    int sizeAt;  // where the header has the length of the file in 32 bits; -1: nowhere
};
const Kind KINDS[] = {
    {".bfres", "FRES", 0x1c}, {".bntx", "BNTX", 0x1c}, {".bfsha", "FSHA", 0x1c}, {".ptcl", "VFXB", 0x1c}, {".bffnt", "FFNT", 0x0c},
    {".msbt", "MsgStdBn", 0x12}, {".msbp", "MsgPrjBn", 0x12}, {".bfsar", "FSAR", 0x0c}, {".elf", "\x7f" "ELF", -1}, {".cam", "\x7f" "ELF", -1},
};

template <class T>
T Read(const std::vector<uint8_t>& bytes, size_t at) {
    T value = {};
    if (at + sizeof(T) <= bytes.size()) {
        memcpy(&value, &bytes[at], sizeof(T));
    }
    return value;
}

const uint64_t FONT_MAX = 64ull << 20;

bool HasFontEnding(const std::string& name) {
    const auto ends = [&name](const char* ending) { return name.size() > strlen(ending) && name.compare(name.size() - strlen(ending), strlen(ending), ending) == 0; };
    return ends(".ttf") || ends(".otf") || ends(".bfotf") || ends(".bfttf");
}

bool Say(std::string* why, const char* text) {
    *why = text;
    return false;
}

/** The first bytes of a packed file's contents and their whole length, if it says so. False: it isn't whole. */
bool ReadPacked(const std::vector<char>& file, std::vector<uint8_t>* head, uint64_t* size) {
    const size_t frame = ZSTD_findFrameCompressedSize(file.data(), file.size());
    if (file.empty() || ZSTD_isError(frame) || frame > file.size()) {
        return false;
    }
    const unsigned long long whole = ZSTD_getFrameContentSize(file.data(), file.size());
    *size = whole == ZSTD_CONTENTSIZE_UNKNOWN || whole == ZSTD_CONTENTSIZE_ERROR ? SIZE_UNKNOWN : whole;
    head->assign(HEAD, 0);
    ZSTD_DStream* const stream = ZSTD_createDStream();
    ZSTD_inBuffer in = {file.data(), file.size(), 0};
    ZSTD_outBuffer out = {head->data(), head->size(), 0};
    bool isGood = true;
    while (isGood && out.pos < out.size && in.pos < in.size) {
        const size_t before = in.pos + out.pos, left = ZSTD_decompressStream(stream, &out, &in);
        isGood = !ZSTD_isError(left);
        if (left == 0 || in.pos + out.pos == before) {
            break;
        }
    }
    ZSTD_freeDStream(stream);
    head->resize(out.pos);
    return isGood;
}

}  // namespace

bool IsFileSound(const stdfs::path& path, std::string* why) {
    std::error_code error;
    std::string name = path.filename().u8string();
    for (char& c : name) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    const uint64_t onDisk = stdfs::file_size(path, error);
    std::ifstream file(path, std::ios::binary);
    if (error || !file) {
        return Say(why, "it can't be opened");
    }
    uint64_t size = onDisk;
    std::vector<uint8_t> head;
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".zst") == 0) {
        name.resize(name.size() - 4);
        std::vector<char> packed(static_cast<size_t>(onDisk));
        file.read(packed.data(), static_cast<std::streamsize>(packed.size()));
        if (!file || !ReadPacked(packed, &head, &size)) {
            return Say(why, "it is cut short or damaged");
        }
        if (HasFontEnding(name)) {
            std::vector<uint8_t> font(size <= FONT_MAX ? static_cast<size_t>(size) : 0);
            const size_t length = ZSTD_decompress(font.data(), font.size(), packed.data(), packed.size());
            return !font.empty() && length == font.size() ? IsFontSound(font.data(), font.size(), why) : Say(why, "it is cut short or damaged");
        }
    } else if (HasFontEnding(name)) {
        std::vector<uint8_t> font(onDisk <= FONT_MAX ? static_cast<size_t>(onDisk) : 0);
        file.read(reinterpret_cast<char*>(font.data()), static_cast<std::streamsize>(font.size()));
        return !font.empty() && file ? IsFontSound(font.data(), font.size(), why) : Say(why, "it can't be read, or is too large for a font");
    } else {
        head.resize(static_cast<size_t>(std::min<uint64_t>(HEAD, onDisk)));
        file.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
    }
    if (size == 0) {
        return Say(why, "it is empty");
    }
    for (const Kind& kind : KINDS) {
        const size_t ending = strlen(kind.ending);
        if (name.size() < ending || name.compare(name.size() - ending, ending, kind.ending) != 0) {
            continue;
        }
        const size_t mark = strlen(kind.mark);
        if (head.size() < HEAD || memcmp(head.data(), kind.mark, mark) != 0) {
            return Say(why, "it isn't the kind of file its name says");
        }
        if (kind.sizeAt >= 0 && size != SIZE_UNKNOWN && Read<uint32_t>(head, static_cast<size_t>(kind.sizeAt)) > size) {
            return Say(why, "it is cut short or damaged");
        }
        if (kind.sizeAt < 0 && size != SIZE_UNKNOWN) {
            const Elf64_Ehdr header = Read<Elf64_Ehdr>(head, 0);
            if (header.e_shoff > size || header.e_shnum * sizeof(Elf64_Shdr) > size - header.e_shoff || header.e_shstrndx >= std::max<int>(header.e_shnum, 1)) {
                return Say(why, "it is cut short or damaged");
            }
        }
    }
    return true;
}

}  // namespace mods
}  // namespace pce
