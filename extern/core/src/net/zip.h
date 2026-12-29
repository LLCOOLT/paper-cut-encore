#pragma once
// Reading a package: a zip with stored or deflated entries (no zip64, no passwords), and the sums over its files.

#include <stddef.h>
#include <stdint.h>

#include <istream>
#include <string>
#include <vector>

namespace pcc {

struct ZipEntry {
    std::string name;  // with '/' between its parts
    uint16_t method, madeBy;
    uint32_t crc, compressed, size, local, attributes;

    /** The file's Unix mode, its kind included; 0: made on a system without one. */
    unsigned GetMode() const { return (madeBy >> 8) == 3 ? attributes >> 16 : 0; }
};

/** The entries of the zip. False: `why` says what is wrong with it. */
bool ReadZipEntries(std::istream& zip, std::vector<ZipEntry>* out, std::string* why);
/** An entry's bytes, checked against its CRC. */
bool ReadZipEntry(std::istream& zip, const ZipEntry& entry, std::vector<uint8_t>* out, std::string* why);

/** Unpacks deflated data (RFC 1951, no zlib or gzip header) that gives exactly `size` bytes. False: it is damaged. */
bool Inflate(const uint8_t* data, size_t dataSize, uint8_t* out, size_t size);
/** The CRC-32 that zips use. */
uint32_t GetCrc32(const uint8_t* data, size_t size);

}  // namespace pcc
