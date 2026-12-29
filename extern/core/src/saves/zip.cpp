#include "zip.h"

#include <algorithm>
#include <fstream>

#include "../base/system.h"
#include "disk.h"
#include "hash.h"
#include "pcc/file.h"

namespace pcc {
namespace saves {
namespace {

const uint32_t LOCAL = 0x04034b50, CENTRAL = 0x02014b50, END = 0x06054b50;
const size_t LOCAL_SIZE = 30, CENTRAL_SIZE = 46, END_SIZE = 22;
const uint64_t MAX_SIZE = 0xFFFFFFF0u;  // (no zip64)
const uint32_t MAX_TEXT = 64 << 20;
const char* const DAMAGED = "the zip is damaged";

void Put16(std::string* text, uint32_t value) {
    *text += char(value & 0xff);
    *text += char((value >> 8) & 0xff);
}

void Put32(std::string* text, uint32_t value) {
    Put16(text, value & 0xffff);
    Put16(text, value >> 16);
}

uint32_t Get16(const uint8_t* bytes) { return uint32_t(bytes[0]) | uint32_t(bytes[1]) << 8; }
uint32_t Get32(const uint8_t* bytes) { return Get16(bytes) | Get16(bytes + 2) << 16; }

bool ReadAt(std::ifstream* file, uint64_t offset, uint8_t* bytes, size_t size) {
    file->clear();
    file->seekg(std::streamoff(offset));
    return bool(file->read(reinterpret_cast<char*>(bytes), std::streamsize(size)));
}

/** The fields that a local header and the central one share: from the version to the length of the extra field. */
std::string GetFields(const std::string& name, uint32_t crc, uint32_t size) {
    std::string fields;
    Put16(&fields, 20);      // version
    Put16(&fields, 0x0800);  // names are UTF-8
    Put16(&fields, 0);       // not packed
    Put16(&fields, 0);
    Put16(&fields, 0x21);  // 1980-01-01
    Put32(&fields, crc);
    Put32(&fields, size);
    Put32(&fields, size);
    Put16(&fields, uint32_t(name.size()));
    Put16(&fields, 0);
    return fields;
}

class ZipWriter {
public:
    bool Open(const std::string& zip) { return writer_.Open(zip, ".part") || Fail(writer_.GetError()); }

    bool AddText(const ZipText& text) {
        return Begin(text.name, AddCrc32(0, text.text.data(), text.text.size()), text.text.size()) &&
               (writer_.Write(text.text.data(), text.text.size()) || Fail(writer_.GetError()));
    }

    /** Reads the file twice, in pieces: for its CRC, then its bytes. Never all of it in memory. */
    bool AddFile(const ZipFile& entry, const std::function<void(size_t)>& onCopied) {
        FILE* file = OpenFile(entry.path, "rb");
        if (file == nullptr) {
            return Fail("couldn't read " + entry.name);
        }
        const bool ok = CopyFile(entry.name, file, onCopied);
        fclose(file);
        return ok;
    }

    bool Finish(std::string* error) {
        std::string end;
        Put32(&end, END);
        Put32(&end, 0);
        Put16(&end, uint32_t(count_));
        Put16(&end, uint32_t(count_));
        Put32(&end, uint32_t(directory_.size()));
        Put32(&end, uint32_t(offset_));
        Put16(&end, 0);
        std::string why;
        if (!writer_.Write(directory_.data(), directory_.size()) || !writer_.Write(end.data(), end.size()) || !writer_.Close()) {
            why = writer_.GetError();
        } else if (!CheckZip(writer_.GetTempPath(), count_, &why)) {
            why = "it didn't read back whole (" + why + ")";
        } else if (!writer_.Finish()) {
            why = writer_.GetError();
        }
        SetError(error, why);
        return why.empty();
    }

    const std::string& GetError() const { return error_; }

private:
    bool Fail(const std::string& why) {
        error_ = why;
        return false;
    }

    bool Begin(const std::string& name, uint32_t crc, uint64_t size) {
        if (count_ == 0xffff) {
            return Fail("there are too many files for one backup");
        }
        if (name.size() > 0xffff || size > MAX_SIZE || offset_ + directory_.size() + size + 2 * name.size() + 1024 > MAX_SIZE) {
            return Fail(name + " is too big for this backup");
        }
        const std::string fields = GetFields(name, crc, uint32_t(size));
        std::string local;
        Put32(&local, LOCAL);
        local += fields + name;
        Put32(&directory_, CENTRAL);
        Put16(&directory_, 20);  // made by
        directory_ += fields;
        directory_.append(10, '\0');  // no comment, disk 0, no attributes
        Put32(&directory_, uint32_t(offset_));
        directory_ += name;
        offset_ += local.size() + size;
        count_++;
        return writer_.Write(local.data(), local.size()) || Fail(writer_.GetError());
    }

    bool CopyFile(const std::string& name, FILE* file, const std::function<void(size_t)>& onCopied) {
        std::vector<char> piece(1 << 20);
        uint32_t crc = 0;
        uint64_t size = 0, copied = 0;
        size_t got;
        while ((got = fread(piece.data(), 1, piece.size(), file)) > 0) {
            crc = AddCrc32(crc, piece.data(), got);
            size += got;
        }
        if (ferror(file) != 0) {
            return Fail("couldn't read " + name);
        }
        rewind(file);
        if (!Begin(name, crc, size)) {
            return false;
        }
        while ((got = fread(piece.data(), 1, piece.size(), file)) > 0) {
            if (!writer_.Write(piece.data(), got)) {
                return Fail(writer_.GetError());
            }
            copied += got;
            onCopied(got);
        }
        return (ferror(file) == 0 && copied == size) || Fail(name + " changed while it was read");
    }

    Writer writer_;
    std::string directory_, error_;
    uint64_t offset_ = 0;
    int count_ = 0;
};

}  // namespace

bool WriteZip(const std::string& zip, const std::vector<ZipText>& texts, const std::vector<ZipFile>& files,
              const std::function<void(int)>& progress, std::string* error) {
    uint64_t total = 0, written = 0;
    for (const ZipFile& file : files) {
        uint64_t size = 0;
        GetFileKind(file.path, &size);
        total += size;
    }
    int percent = -1;
    const auto onCopied = [&](size_t size) {
        written += size;
        const int now = total > 0 ? int(std::min(written, total) * 90 / total) : 0;  // (reading it back is the last tenth)
        if (progress && now != percent) {
            percent = now;
            progress(now);
        }
    };
    ZipWriter writer;
    bool ok = writer.Open(zip);
    for (const ZipText& text : texts) {
        ok = ok && writer.AddText(text);
    }
    for (const ZipFile& file : files) {
        ok = ok && writer.AddFile(file, onCopied);
    }
    if (!ok) {
        SetError(error, writer.GetError());
        return false;
    }
    return writer.Finish(error);
}

bool ListZip(const std::string& zip, std::vector<ZipEntry>* entries, std::string* error) {
    entries->clear();
    std::ifstream file(ToPath(zip), std::ios::binary);
    uint64_t size = 0;
    if (!file || GetFileKind(zip, &size) != KIND_FILE) {
        SetError(error, "the file can't be read");
        return false;
    }
    // the end's record is the last thing but for a comment
    std::vector<uint8_t> tail(size_t(std::min<uint64_t>(size, 0xffff + END_SIZE)));
    if (tail.size() < END_SIZE || !ReadAt(&file, size - tail.size(), tail.data(), tail.size())) {
        SetError(error, "it isn't a whole zip file (cut short?)");
        return false;
    }
    size_t at = tail.size() - END_SIZE;
    while (at > 0 && Get32(&tail[at]) != END) {
        at--;
    }
    if (Get32(&tail[at]) != END) {
        SetError(error, "it isn't a whole zip file (cut short?)");
        return false;
    }
    const uint32_t count = Get16(&tail[at + 10]), directorySize = Get32(&tail[at + 12]), directoryAt = Get32(&tail[at + 16]);
    std::vector<uint8_t> directory;
    bool ok = uint64_t(directoryAt) + directorySize <= size;
    if (ok) {
        directory.resize(directorySize);
        ok = directorySize == 0 || ReadAt(&file, directoryAt, directory.data(), directorySize);
    }
    size_t from = 0;
    for (uint32_t i = 0; ok && i < count; i++) {
        const uint8_t* head = directory.data() + from;
        if (from + CENTRAL_SIZE > directory.size() || Get32(head) != CENTRAL) {
            ok = false;
            break;
        }
        ZipEntry entry;
        entry.method = int(Get16(head + 10));
        entry.crc = Get32(head + 16);
        entry.packedSize = Get32(head + 20);
        entry.size = Get32(head + 24);
        entry.offset = Get32(head + 42);
        const size_t nameSize = Get16(head + 28);
        if (from + CENTRAL_SIZE + nameSize > directory.size() || uint64_t(entry.offset) + entry.packedSize > size) {
            ok = false;
            break;
        }
        entry.name.assign(reinterpret_cast<const char*>(head + CENTRAL_SIZE), nameSize);
        from += CENTRAL_SIZE + nameSize + Get16(head + 30) + Get16(head + 32);
        entries->push_back(entry);
    }
    if (!ok) {
        entries->clear();
        SetError(error, DAMAGED);
    }
    return ok;
}

bool ReadZipEntry(const std::string& zip, const ZipEntry& entry, const Sink& sink, std::string* error) {
    std::ifstream file(ToPath(zip), std::ios::binary);
    uint8_t head[LOCAL_SIZE];
    if (!file || !ReadAt(&file, entry.offset, head, sizeof(head)) || Get32(head) != LOCAL) {
        SetError(error, std::string(DAMAGED) + " at " + entry.name);
        return false;
    }
    file.seekg(std::streamoff(entry.offset + uint64_t(LOCAL_SIZE) + Get16(head + 26) + Get16(head + 28)));
    uint32_t left = entry.packedSize, crc = 0;
    uint64_t got = 0;
    bool isCutShort = false, isTooLong = false, isRefused = false;
    const Input input = [&](uint8_t* bytes, size_t size) {
        const size_t part = std::min<size_t>(left, size);
        if (part == 0) {
            return part;
        }
        if (!file.read(reinterpret_cast<char*>(bytes), std::streamsize(part))) {
            isCutShort = true;
            return size_t(0);
        }
        left -= uint32_t(part);
        return part;
    };
    const Sink count = [&](const uint8_t* bytes, size_t size) {
        crc = AddCrc32(crc, bytes, size);
        got += size;
        isTooLong = got > entry.size;  // (never unpacked past the size it says)
        isRefused = !isTooLong && !sink(bytes, size);
        return !isTooLong && !isRefused;
    };
    std::string why;
    if (entry.method == 0) {
        std::vector<uint8_t> piece(1 << 16);
        for (size_t size; (size = input(piece.data(), piece.size())) > 0;) {
            if (!count(piece.data(), size)) {
                break;
            }
        }
    } else if (entry.method == 8) {
        const InflateResult result = Inflate(input, count);
        isCutShort = isCutShort || result == INFLATE_CUT_SHORT;
        if (result == INFLATE_DAMAGED) {
            why = entry.name + " is damaged";
        }
    } else {
        why = entry.name + " is packed in a way this can't read";
    }
    if (isRefused) {
        why = "couldn't write " + entry.name;
    } else if (isCutShort) {
        why = entry.name + " is cut short";
    } else if (why.empty() && (got != entry.size || crc != entry.crc)) {
        why = entry.name + " doesn't read back whole (its CRC differs)";
    }
    SetError(error, why);
    return why.empty();
}

bool CheckZip(const std::string& zip, int count, std::string* error) {
    std::vector<ZipEntry> entries;
    if (!ListZip(zip, &entries, error)) {
        return false;
    }
    if (count >= 0 && int(entries.size()) != count) {
        SetError(error, std::to_string(entries.size()) + " entries of " + std::to_string(count));
        return false;
    }
    for (const ZipEntry& entry : entries) {
        if (!ReadZipEntry(zip, entry, [](const uint8_t*, size_t) { return true; }, error)) {
            return false;
        }
    }
    return true;
}

bool ExtractZipEntry(const std::string& zip, const ZipEntry& entry, const std::string& path, std::string* error) {
    Writer writer;
    if (!MakeFolders(GetFolder(path)) || !writer.Open(path)) {
        SetError(error, "couldn't make " + entry.name + (writer.GetError().empty() ? "" : ": " + writer.GetError()));
        return false;
    }
    std::string why;
    if (!ReadZipEntry(zip, entry, [&](const uint8_t* bytes, size_t size) { return writer.Write(bytes, size); }, &why) ||
        !writer.Finish()) {
        SetError(error, why + (why.empty() || writer.GetError().empty() ? "" : ": ") + writer.GetError());
        return false;
    }
    return true;
}

bool ReadZipText(const std::string& zip, const std::string& name, std::string* text, std::string* error) {
    std::vector<ZipEntry> entries;
    text->clear();
    if (!ListZip(zip, &entries, error)) {
        return false;
    }
    for (const ZipEntry& entry : entries) {
        if (entry.name == name) {
            if (entry.size > MAX_TEXT) {
                SetError(error, name + " is too large");
                return false;
            }
            return ReadZipEntry(zip, entry, [&](const uint8_t* bytes, size_t size) {
                text->append(reinterpret_cast<const char*>(bytes), size);
                return true;
            }, error);
        }
    }
    SetError(error, name + " isn't in it");
    return false;
}

}  // namespace saves
}  // namespace pcc
