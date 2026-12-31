// The files of a zip (port/include/port/zip_read.h; port/mods.h: portModsReadZip, portModsZipList). Nothing of the game.
#include "port/file_pc.h"
#include "port/mods.h"
#include "port/zip_read.h"

#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <new>
#include <stdexcept>
#include <utility>

namespace portzip {
namespace {

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0] | (p[1] << 8) | (p[2] << 16)) | (uint32_t(p[3]) << 24); }

bool seekTo(FILE* io, int64_t at) {
#if defined(_WIN32)
  return _fseeki64(io, at, SEEK_SET) == 0;
#else
  return fseeko(io, off_t(at), SEEK_SET) == 0;
#endif
}

// (what is read next is moved to first)
int64_t sizeOf(FILE* io) {
#if defined(_WIN32)
  return _fseeki64(io, 0, SEEK_END) == 0 ? _ftelli64(io) : -1;
#else
  return fseeko(io, 0, SEEK_END) == 0 ? int64_t(ftello(io)) : -1;
#endif
}

class PlainFile : public Bytes {
public:
  explicit PlainFile(FILE* file) : mFile(file) {}
  ~PlainFile() override { std::fclose(mFile); }
  int64_t size() override { return sizeOf(mFile); }
  bool read(int64_t at, void* out, size_t bytes) override {
    return seekTo(mFile, at) && std::fread(out, 1, bytes, mFile) == bytes;
  }

private:
  FILE* mFile;
};

std::unique_ptr<Bytes> openPlain(const std::string& path) {
  FILE* file = portFopen(path.c_str(), "rb");
  return file != nullptr ? std::make_unique<PlainFile>(file) : nullptr;
}

OpenBytes sOpen = openPlain; // (constant, so a game may set its own before main)

} // namespace

void setOpen(OpenBytes open) { sOpen = open != nullptr ? open : openPlain; }

std::string topFolder(const std::map<std::string, uint32_t>& files) {
  // A zip of a folder: the mod (or a language pack, zipped with its folder as docs/LANGUAGE_PACKS.md says to
  // share one) is in its one top-level folder.
  if (files.count("mod.json") == 0 && files.count("lang/pack.txt") == 0) {
    std::string top;
    bool single = true;
    for (const auto& [name, size] : files) {
      const size_t slash = name.find('/');
      const std::string first = slash == std::string::npos ? std::string() : name.substr(0, slash + 1);
      if (first.empty() || (!top.empty() && first != top)) {
        single = false;
        break;
      }
      top = first;
    }
    if (single && !top.empty() &&
        (files.count(top + "mod.json") != 0 || files.count(top + "lang/pack.txt") != 0)) {
      return top;
    }
  }
  return std::string();
}

std::unique_ptr<Zip> Zip::open(const std::string& path, std::string& error) {
  auto zip = std::make_unique<Zip>();
  zip->mPath = path;
  // A damaged zip's sizes fail here (a bad_alloc caught), as a zip that can't be read, never the start.
  try {
    if (!zip->readDirectory(error)) {
      return nullptr;
    }
  } catch (const std::bad_alloc&) {
    error = "damaged zip file (too big to read)";
    return nullptr;
  } catch (const std::length_error&) {
    error = "damaged zip file (too big to read)";
    return nullptr;
  }
  return zip;
}

bool Zip::readDirectory(std::string& error) {
  std::unique_ptr<Bytes> io = sOpen(mPath);
  if (io == nullptr) {
    error = "can't open the file";
    return false;
  }
  const int64_t fileSize = io->size();
  // The end-of-central-directory record: in the last 22 + 65535 bytes.
  const int64_t tail = std::min<int64_t>(fileSize, 22 + 65535);
  std::vector<uint8_t> buf(size_t(tail > 0 ? tail : 0));
  bool ok = tail >= 22 && io->read(fileSize - tail, buf.data(), buf.size());
  int64_t eocd = -1;
  for (int64_t i = int64_t(buf.size()) - 22; ok && i >= 0; i--) {
    if (le32(&buf[size_t(i)]) == 0x06054B50) {
      eocd = i;
      break;
    }
  }
  if (eocd < 0) {
    error = "not a zip file";
    return false;
  }
  const uint8_t* e = &buf[size_t(eocd)];
  const uint32_t count = le16(e + 10);
  const uint32_t cdSize = le32(e + 12);
  const uint32_t cdOffset = le32(e + 16);
  // (a damaged or hostile directory's sizes are checked against the file before anything is
  // allocated for them: a stray end record in a truncated download gives any size)
  if (cdOffset == 0xFFFFFFFF || int64_t(cdOffset) + int64_t(cdSize) > fileSize) {
    error = "zip64 or damaged zip file";
    return false;
  }
  mSize = uint64_t(fileSize);
  std::vector<uint8_t> cd(cdSize);
  ok = io->read(cdOffset, cd.data(), cd.size());
  io.reset();
  if (!ok) {
    error = "zip64 or damaged zip file";
    return false;
  }
  size_t at = 0;
  for (uint32_t i = 0; i < count; i++) {
    if (at + 46 > cd.size() || le32(&cd[at]) != 0x02014B50) {
      error = "damaged zip directory";
      return false;
    }
    const uint8_t* h = &cd[at];
    const uint16_t flags = le16(h + 8);
    Entry entry{le16(h + 10), le32(h + 20), le32(h + 24), le32(h + 42), le32(h + 16)};
    const uint16_t nameLen = le16(h + 28);
    const size_t next = at + 46 + nameLen + le16(h + 30) + le16(h + 32);
    if (next > cd.size()) {
      error = "damaged zip directory";
      return false;
    }
    std::string name(reinterpret_cast<const char*>(h + 46), nameLen);
    std::replace(name.begin(), name.end(), '\\', '/');
    at = next;
    if (name.empty() || name.back() == '/') {
      continue; // a folder
    }
    if ((flags & 1) != 0 || (entry.method != 0 && entry.method != 8) || entry.size == 0xFFFFFFFF) {
      error = "\"" + name + "\" is encrypted, zip64 or not deflated";
      return false;
    }
    // its data inside the file, and a size its data can give (deflate packs at most about
    // 1032 to 1; stored is as it is), no bigger than a mod's file can be: what a read
    // allocates is never more than that
    if (uint64_t(entry.localHeader) + 30 + entry.compressed > mSize ||
        (entry.method == 0 ? entry.size != entry.compressed
                           : uint64_t(entry.size) > uint64_t(entry.compressed) * 1032 + 1024) ||
        entry.size > kEntryMax) {
      error = "\"" + name + "\" is damaged (its sizes don't fit the zip)";
      return false;
    }
    mFiles[name] = entry.size;
    mEntries[name] = entry;
  }
  return true;
}

// (Aurora's texture workers and the DVD overlay's thread read through it: a bad_alloc there was a terminate)
bool Zip::read(const std::string& name, std::vector<uint8_t>& out) const {
  const auto it = mEntries.find(name);
  try {
    return it != mEntries.end() && readEntry(it->second, out);
  } catch (const std::bad_alloc&) {
    out.clear();
    return false;
  }
}

bool Zip::readEntry(const Entry& entry, std::vector<uint8_t>& out) const {
  if (entry.size > kEntryMax || uint64_t(entry.localHeader) + 30 + entry.compressed > mSize) {
    return false;
  }
  if (entry.size == 0) {
    // an empty file (deflated or stored): nothing to inflate (zlib refuses
    // a null output buffer, which an empty vector's is)
    out.clear();
    return true;
  }
  std::unique_ptr<Bytes> io = sOpen(mPath);
  if (io == nullptr) {
    return false;
  }
  // (the file can have changed since its directory was read: its size checked again)
  if (int64_t(entry.localHeader) + 30 + int64_t(entry.compressed) > io->size()) {
    return false;
  }
  uint8_t header[30];
  std::vector<uint8_t> data(entry.compressed);
  const bool ok = io->read(entry.localHeader, header, 30) && le32(header) == 0x04034B50 &&
                  io->read(int64_t(entry.localHeader) + 30 + le16(header + 26) + le16(header + 28), data.data(),
                           data.size());
  io.reset();
  if (!ok) {
    return false;
  }
  // (a file with flipped bytes is no file: a stored one had nothing else to tell by. A list that says 0 has no
  // checksum to go by)
  const auto whole = [&entry](const std::vector<uint8_t>& bytes) {
    return entry.crc == 0 || uint32_t(crc32(0, bytes.data(), uInt(bytes.size()))) == entry.crc;
  };
  if (entry.method == 0) {
    out = std::move(data);
    return whole(out);
  }
  out.resize(entry.size);
  z_stream z{};
  if (inflateInit2(&z, -MAX_WBITS) != Z_OK) {
    return false;
  }
  z.next_in = data.data();
  z.avail_in = uInt(data.size());
  z.next_out = out.data();
  z.avail_out = uInt(out.size());
  const int result = inflate(&z, Z_FINISH);
  inflateEnd(&z);
  return result == Z_STREAM_END && z.total_out == entry.size && whole(out);
}

} // namespace portzip

bool portModsReadZip(const std::string& zip, const std::string& member, std::vector<uint8_t>& out) {
  std::string error;
  const auto src = portzip::Zip::open(zip, error);
  return src != nullptr && src->read(portzip::topFolder(src->files()) + member, out);
}

bool portModsZipList(const std::string& zip, std::vector<std::pair<std::string, uint32_t>>& out, std::string& why) {
  const auto src = portzip::Zip::open(zip, why);
  if (src == nullptr) {
    return false;
  }
  for (const auto& [name, size] : src->files()) {
    out.emplace_back(name, size);
  }
  return true;
}
