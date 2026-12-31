#pragma once
// The files of a zip (core/mods/zip_read.cpp; stored or deflated entries, no zip64), read where it is: its directory once,
// each file as it is asked for. port/mods.h's portModsReadZip and portModsZipList are the short way in.
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace portzip {

// the zip's own bytes
class Bytes {
public:
  virtual ~Bytes() = default;
  virtual int64_t size() = 0; // below 0: not known
  virtual bool read(int64_t at, void* out, size_t bytes) = 0; // all of them, or false
};

// How a zip's path is opened (null: it can't be): plain files by a UTF-8 path (portFopen) unless a game sets its own, for
// the paths that are no file (Android's content:// documents). Set before main, or before the first zip is read.
using OpenBytes = std::unique_ptr<Bytes> (*)(const std::string& path);
void setOpen(OpenBytes open);

// The one top-level folder a mod's (or a language pack's) files are in, "folder/", or "" when they are at the top
std::string topFolder(const std::map<std::string, uint32_t>& files);

class Zip {
public:
  static std::unique_ptr<Zip> open(const std::string& path, std::string& error);

  // every file by its path from the zip's top, with its size
  const std::map<std::string, uint32_t>& files() const { return mFiles; }
  // one of them whole. Thread safe, and never throws.
  bool read(const std::string& name, std::vector<uint8_t>& out) const;

private:
  struct Entry {
    uint16_t method;
    uint32_t compressed;
    uint32_t size;
    uint32_t localHeader;
    uint32_t crc;
  };
  std::string mPath;
  uint64_t mSize = 0; // the zip's file size
  // the biggest file a mod's zip may hold (a disc file is at most a few hundred MB)
  static constexpr uint32_t kEntryMax = 1024u * 1024u * 1024u;
  std::map<std::string, uint32_t> mFiles;
  std::unordered_map<std::string, Entry> mEntries;

  bool readDirectory(std::string& error);
  bool readEntry(const Entry& entry, std::vector<uint8_t>& out) const;
};

} // namespace portzip
