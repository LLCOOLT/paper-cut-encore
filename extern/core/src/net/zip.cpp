#include "zip.h"

#include <algorithm>

namespace pcc {
namespace {

uint16_t GetU16(const uint8_t* at) { return uint16_t(at[0] | at[1] << 8); }
uint32_t GetU32(const uint8_t* at) { return uint32_t(at[0] | at[1] << 8 | at[2] << 16) | uint32_t(at[3]) << 24; }

bool ReadAt(std::istream& zip, uint64_t at, void* out, size_t size) {
    zip.clear();
    return zip.seekg(std::streamoff(at)) && (size == 0 || zip.read(static_cast<char*>(out), std::streamsize(size)));
}

bool SetWhy(std::string* why, const char* text) {
    *why = text;
    return false;
}

const char* const NO_ZIP = "the download isn't a zip";
const char* const DAMAGED = "the zip is damaged";

}  // namespace

bool ReadZipEntries(std::istream& zip, std::vector<ZipEntry>* out, std::string* why) {
    zip.seekg(0, std::ios::end);
    const std::streamoff end = zip.tellg();
    const uint64_t fileSize = end > 0 ? uint64_t(end) : 0;
    std::vector<uint8_t> tail(size_t(std::min<uint64_t>(fileSize, 22 + 65535)));
    if (tail.size() < 22 || !ReadAt(zip, fileSize - tail.size(), tail.data(), tail.size())) {
        return SetWhy(why, NO_ZIP);
    }
    size_t at = tail.size() - 22;
    while (GetU32(&tail[at]) != 0x06054B50) {
        if (at-- == 0) {
            return SetWhy(why, NO_ZIP);
        }
    }
    const uint32_t count = GetU16(&tail[at + 10]), size = GetU32(&tail[at + 12]), offset = GetU32(&tail[at + 16]);
    // within the file: a stray end record in a damaged download gives any size
    if (uint64_t(offset) + size > fileSize) {
        return SetWhy(why, DAMAGED);
    }
    std::vector<uint8_t> list(size);
    if (!ReadAt(zip, offset, list.data(), list.size())) {
        return SetWhy(why, DAMAGED);
    }
    at = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (at + 46 > list.size() || GetU32(&list[at]) != 0x02014B50) {
            return SetWhy(why, DAMAGED);
        }
        const uint8_t* head = &list[at];
        const size_t nameSize = GetU16(head + 28);
        const size_t next = at + 46 + nameSize + GetU16(head + 30) + GetU16(head + 32);
        if (next > list.size()) {
            return SetWhy(why, DAMAGED);
        }
        ZipEntry entry;
        entry.name.assign(reinterpret_cast<const char*>(head + 46), nameSize);
        std::replace(entry.name.begin(), entry.name.end(), '\\', '/');
        entry.madeBy = GetU16(head + 4);
        entry.method = GetU16(head + 10);
        entry.crc = GetU32(head + 16);
        entry.compressed = GetU32(head + 20);
        entry.size = GetU32(head + 24);
        entry.attributes = GetU32(head + 38);
        entry.local = GetU32(head + 42);
        if ((GetU16(head + 8) & 1) != 0 || (entry.method != 0 && entry.method != 8) || entry.size == 0xFFFFFFFF) {
            return SetWhy(why, "the zip has an entry this can't unpack");
        }
        // sizes the file and deflate can hold (about 1032 to 1 at most), so that nothing is reserved from a damaged head
        if (uint64_t(entry.local) + 30 + entry.compressed > fileSize ||
            (entry.method == 0 ? entry.size != entry.compressed
                               : uint64_t(entry.size) > uint64_t(entry.compressed) * 1032 + 1024)) {
            return SetWhy(why, DAMAGED);
        }
        out->push_back(std::move(entry));
        at = next;
    }
    return true;
}

bool ReadZipEntry(std::istream& zip, const ZipEntry& entry, std::vector<uint8_t>* out, std::string* why) {
    uint8_t head[30];
    std::vector<uint8_t> data(entry.compressed);
    if (!ReadAt(zip, entry.local, head, sizeof(head)) || GetU32(head) != 0x04034B50 ||
        !ReadAt(zip, uint64_t(entry.local) + 30 + GetU16(head + 26) + GetU16(head + 28), data.data(), data.size())) {
        return SetWhy(why, DAMAGED);
    }
    if (entry.method == 0) {
        *out = std::move(data);
    } else if (entry.size == 0) {
        out->clear();  // nothing to unpack, whatever the packer wrote for it
    } else {
        out->resize(entry.size);
        if (!Inflate(data.data(), data.size(), out->data(), out->size())) {
            return SetWhy(why, DAMAGED);
        }
    }
    if (GetCrc32(out->data(), out->size()) != entry.crc) {
        return SetWhy(why, "the zip is damaged (a file's checksum)");
    }
    return true;
}

}  // namespace pcc
