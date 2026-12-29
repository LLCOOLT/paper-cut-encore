#pragma once
// Zip files: written without packing (saves are small, and a file that isn't packed can be got out of a damaged zip),
// read with or without.

#include <stdint.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "inflate.h"

namespace pcc {
namespace saves {

struct ZipEntry {
    std::string name;
    uint32_t crc = 0, packedSize = 0, size = 0, offset = 0;
    int method = 0;
};

struct ZipFile {
    std::string name;  // in the zip
    std::string path;
};
struct ZipText {
    std::string name;
    std::string text;
};

/** The zip is read back whole before it gets its name. `progress`, if given, gets percents. */
bool WriteZip(const std::string& zip, const std::vector<ZipText>& texts, const std::vector<ZipFile>& files,
              const std::function<void(int)>& progress, std::string* error);
bool ListZip(const std::string& zip, std::vector<ZipEntry>* entries, std::string* error);
/** Every entry reads back whole, and there are `count` of them (-1: any number). */
bool CheckZip(const std::string& zip, int count, std::string* error);
/** Gives an entry's bytes to `sink`; only true says that they were whole. */
bool ReadZipEntry(const std::string& zip, const ZipEntry& entry, const Sink& sink, std::string* error);
/** Writes an entry to a file, whole or not at all. */
bool ExtractZipEntry(const std::string& zip, const ZipEntry& entry, const std::string& path, std::string* error);
/** At most 64 MB of it: a small packed file can hold gigabytes. */
bool ReadZipText(const std::string& zip, const std::string& name, std::string* text, std::string* error);

}  // namespace saves
}  // namespace pcc
