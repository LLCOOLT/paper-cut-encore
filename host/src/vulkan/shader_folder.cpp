// The translated shaders on disk, as tools/shaders writes them.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#endif

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include "pce/gfx.h"

namespace pce {
namespace gfx {

uint64_t HashShaderCode(const void* code, size_t size) {
    const uint8_t* bytes = static_cast<const uint8_t*>(code);
    uint64_t h = size * 0x9e3779b97f4a7c15ull + 1;
    size_t at = 0;
    for (; at + 8 <= size; at += 8) {
        uint64_t word;
        memcpy(&word, bytes + at, 8);
        h = (h ^ word) * 0xff51afd7ed558ccdull;
        h ^= h >> 32;
    }
    for (; at < size; at++) {
        h = (h ^ bytes[at]) * 0xff51afd7ed558ccdull;
        h ^= h >> 32;
    }
    return h != 0 ? h : 1;
}

namespace {

struct Place {
    uint64_t offset;
    uint32_t size;
};

struct ShaderKey {
    uint64_t code;
    uint64_t pixel;
    int32_t stage;
    int32_t pad = 0;

    bool operator==(const ShaderKey& other) const {
        return code == other.code && pixel == other.pixel && stage == other.stage;
    }
};

struct ShaderKeyHash {
    size_t operator()(const ShaderKey& k) const {
        uint64_t h = (k.code ^ (static_cast<uint64_t>(k.stage) * 0x9e3779b97f4a7c15ull)) * 0xff51afd7ed558ccdull;
        h ^= h >> 32;
        h = (h ^ k.pixel) * 0xc4ceb9fe1a85ec53ull;
        h ^= h >> 32;
        return static_cast<size_t>(h);
    }
};

uint64_t ParseDec(const char* begin, const char* end) {
    uint64_t v = 0;
    for (const char* p = begin; p < end; ++p) {
        const unsigned c = static_cast<unsigned>(*p) - '0';
        if (c > 9) {
            break;
        }
        v = v * 10 + c;
    }
    return v;
}

uint64_t ParseHex(const char* begin, const char* end) {
    uint64_t v = 0;
    for (const char* p = begin; p < end; ++p) {
        const unsigned char ch = static_cast<unsigned char>(*p);
        unsigned digit;
        if (ch >= '0' && ch <= '9') {
            digit = ch - '0';
        } else if (ch >= 'a' && ch <= 'f') {
            digit = ch - 'a' + 10;
        } else if (ch >= 'A' && ch <= 'F') {
            digit = ch - 'A' + 10;
        } else {
            break;
        }
        v = (v << 4) | digit;
    }
    return v;
}

struct Folder {
    ~Folder() {
#if !defined(_WIN32)
        if (fd >= 0) {
            close(fd);
        }
#else
        if (modules != nullptr) {
            fclose(modules);
        }
#endif
    }
#if !defined(_WIN32)
    int fd = -1;
#else
    std::mutex mutex;
    FILE* modules = nullptr;
#endif
    std::unordered_map<ShaderKey, Place, ShaderKeyHash> places;
};

/** Opens a file to read; the path is UTF-8. */
FILE* Open(const std::string& path) {
#if defined(_WIN32)
    return _wfopen(std::filesystem::u8path(path).c_str(), L"rb");
#else
    return fopen(path.c_str(), "rb");
#endif
}

/** Reads a TSV file and calls `use(cols, count)` with zero-allocation string_view columns. */
template <class Use>
bool ReadTable(const std::string& path, Use use) {
    FILE* file = Open(path);
    if (file == nullptr) {
        return false;
    }
    fseek(file, 0, SEEK_END);
    const long fileLen = ftell(file);
    fseek(file, 0, SEEK_SET);
    std::string text;
    if (fileLen > 0) {
        text.reserve(static_cast<size_t>(fileLen));
    }
    char buffer[0x10000];
    for (size_t size; (size = fread(buffer, 1, sizeof(buffer), file)) != 0;) {
        text.append(buffer, size);
    }
    fclose(file);
    std::string_view cols[8];
    size_t count = 0;
    const char* data = text.data();
    const char* end = data + text.size();
    const char* start = data;
    for (const char* p = data; p < end; ++p) {
        if (*p == '\t' || *p == '\n') {
            if (count < 8) {
                const char* colEnd = (*p == '\n' && p > start && p[-1] == '\r') ? p - 1 : p;
                cols[count++] = std::string_view(start, static_cast<size_t>(colEnd - start));
            }
            start = p + 1;
            if (*p == '\n') {
                use(cols, count);
                count = 0;
            }
        }
    }
    return true;
}

}  // namespace

bool UseShaderFolder(const std::string& path) {
    std::shared_ptr<Folder> folder = std::make_shared<Folder>();
    std::unordered_map<std::string, Place> units;
    units.reserve(32768);
    folder->places.reserve(32768);
    std::string keyBuf;
    const bool hasUnits = ReadTable(path + "/units.tsv", [&](const std::string_view* c, size_t n) {
        if (n >= 6 && !(c[4].size() == 1 && c[4][0] == '0')) {
            keyBuf.assign(c[0].data(), c[0].size());
            units[keyBuf] = {ParseDec(c[5].data(), c[5].data() + c[5].size()),
                             static_cast<uint32_t>(ParseDec(c[4].data(), c[4].data() + c[4].size()))};
        }
    });
    const bool hasIndex = ReadTable(path + "/index.tsv", [&](const std::string_view* c, size_t n) {
        if (n < 4) {
            return;
        }
        keyBuf.assign(c[3].data(), c[3].size());
        auto unit = units.find(keyBuf);
        if (unit != units.end()) {
            const ShaderKey key{ParseHex(c[1].data(), c[1].data() + c[1].size()),
                                ParseHex(c[2].data(), c[2].data() + c[2].size()),
                                static_cast<int32_t>(ParseDec(c[0].data(), c[0].data() + c[0].size())), 0};
            folder->places[key] = unit->second;
        }
    });
#if !defined(_WIN32)
    folder->fd = open((path + "/modules.bin").c_str(), O_RDONLY);
    if (!hasUnits || !hasIndex || folder->fd < 0) {
        return false;
    }
#else
    folder->modules = Open(path + "/modules.bin");
    if (!hasUnits || !hasIndex || folder->modules == nullptr) {
        return false;
    }
#endif
    SetShaderSource([folder](const ShaderRequest& request, std::vector<uint32_t>* spirv) {
        const ShaderCode& code = request.stages[request.stage];
        const ShaderCode& pixel = request.stages[4];
        const uint64_t pixelHash =
            request.stage == 0 && pixel.code != nullptr ? HashShaderCode(pixel.code, pixel.codeSize) : 0;
        const ShaderKey key{HashShaderCode(code.code, code.codeSize), pixelHash, request.stage, 0};
        auto place = folder->places.find(key);
        if (place == folder->places.end()) {
            return false;
        }
        const size_t totalBytes = place->second.size;
        spirv->resize(totalBytes / 4);
#if !defined(_WIN32)
        uint8_t* dst = reinterpret_cast<uint8_t*>(spirv->data());
        size_t remaining = totalBytes;
        off_t offset = static_cast<off_t>(place->second.offset);
        while (remaining > 0) {
            const ssize_t got = pread(folder->fd, dst, remaining, offset);
            if (got <= 0) {
                return false;
            }
            dst += got;
            offset += got;
            remaining -= static_cast<size_t>(got);
        }
        return true;
#else
        std::lock_guard<std::mutex> lock(folder->mutex);
        _fseeki64(folder->modules, static_cast<int64_t>(place->second.offset), SEEK_SET);
        return fread(spirv->data(), 4, spirv->size(), folder->modules) == spirv->size();
#endif
    });
    return true;
}

}  // namespace gfx
}  // namespace pce
