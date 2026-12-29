#include "sound_format.h"

#include <string.h>

namespace pce {
namespace snd {

namespace {

// Tables larger than this are taken to be damaged.
const uint32_t MAX_COUNT = 0x20000;
const uint32_t NO_OFFSET = 0xffffffff;

bool IsMagic(const Source& s, uint64_t offset, const char* magic) {
    char found[4];
    return s.Read(offset, found, 4) && memcmp(found, magic, 4) == 0;
}

// The number of entries of a table at `table`, 0 when it is not there.
uint32_t Count(const Source& s, uint64_t table) {
    bool ok = true;
    uint32_t count = s.U32(table, &ok);
    return ok && count <= MAX_COUNT ? count : 0;
}

// Follows the reference at `ref` ({u16 type, u16 pad, s32 offset}) from `origin`.
bool Follow(const Source& s, uint64_t ref, uint64_t origin, uint64_t* target, uint16_t* type = nullptr) {
    bool ok = true;
    uint16_t kind = s.U16(ref, &ok);
    uint32_t offset = s.U32(ref + 4, &ok);
    if (!ok || offset == NO_OFFSET) {
        return false;
    }
    if (type != nullptr) {
        *type = kind;
    }
    *target = origin + static_cast<int64_t>(static_cast<int32_t>(offset));
    return true;
}

// Entry `index` of the INFO block's table number `table` (the order of the block's references).
bool InfoEntry(const Source& info, int table, uint32_t index, uint64_t* entry) {
    uint64_t start;
    if (!IsMagic(info, 0, "INFO") || !Follow(info, 8 + table * 8, 8, &start) || index >= Count(info, start)) {
        return false;
    }
    return Follow(info, start + 4 + index * 8ull, start, entry);
}

// The order of the references at the start of the INFO block.
enum { TABLE_SOUND = 0, TABLE_WAVE_ARCHIVE = 3, TABLE_PLAYER = 5, TABLE_FILE = 6 };

// The bits of a sound's option flags that are read.
enum { OPTION_PAN = 1, OPTION_3D = 8, OPTION_USER_PARAM = 31 };

// The value of option `bit`: the options of the set bits follow the flags in ascending order.
bool ReadOption(const Source& s, uint64_t flagsAt, int bit, uint32_t* value) {
    bool ok = true;
    uint32_t flags = s.U32(flagsAt, &ok);
    if (!ok || (flags & (1u << bit)) == 0) {
        return false;
    }
    int before = __builtin_popcount(flags & ((1u << bit) - 1));
    *value = s.U32(flagsAt + 4 + before * 4ull, &ok);
    return ok;
}

}  // namespace

Source Source::Memory(const void* data, uint64_t size) {
    Source s;
    s.memory = static_cast<const uint8_t*>(data);
    s.size = data != nullptr ? size : 0;
    return s;
}

bool Source::Read(uint64_t offset, void* out, size_t count) const {
    if (offset > size || count > size - offset) {
        return false;
    }
    if (memory != nullptr) {
        memcpy(out, memory + base + offset, count);
        return true;
    }
    return read != nullptr && read(context, base + offset, out, count);
}

Source Source::Sub(uint64_t offset, uint64_t count) const {
    Source s = *this;
    if (offset > size) {
        s.size = 0;
        return s;
    }
    s.base += offset;
    s.size = count < size - offset ? count : size - offset;
    return s;
}

uint8_t Source::U8(uint64_t offset, bool* ok) const {
    uint8_t v = 0;
    *ok &= Read(offset, &v, 1);
    return v;
}
uint16_t Source::U16(uint64_t offset, bool* ok) const {
    uint16_t v = 0;
    *ok &= Read(offset, &v, 2);
    return v;
}
uint32_t Source::U32(uint64_t offset, bool* ok) const {
    uint32_t v = 0;
    *ok &= Read(offset, &v, 4);
    return v;
}

bool FindBlock(const Source& file, const char* magic, uint16_t id, Block* block) {
    if (!IsMagic(file, 0, magic)) {
        return false;
    }
    bool ok = true;
    uint16_t count = file.U16(0x10, &ok);
    for (uint32_t i = 0; ok && i < count && i < 16; i++) {
        uint64_t at = 0x14 + i * 12ull;
        if (file.U16(at, &ok) == id) {
            block->offset = file.U32(at + 4, &ok);
            block->size = file.U32(at + 8, &ok);
            return ok && block->offset != NO_OFFSET;
        }
    }
    return false;
}

bool ReadSoundEntry(const Source& info, uint32_t itemId, SoundEntry* out) {
    uint64_t at;
    if (itemId >> 24 != 1 || !InfoEntry(info, TABLE_SOUND, itemId & 0xffffff, &at)) {
        return false;
    }
    bool ok = true;
    SoundEntry e;
    e.fileId = info.U32(at, &ok);
    e.playerId = info.U32(at + 4, &ok);
    e.volume = info.U8(at + 8, &ok);
    uint64_t detail;
    uint16_t type = 0;
    if (!ok || !Follow(info, at + 12, at, &detail, &type)) {
        return false;
    }
    switch (type) {
    case 0x2201: {
        e.kind = Kind_Stream;
        e.streamChannels = info.U16(detail + 2, &ok);
        uint64_t tracks, track, extension;
        if (Follow(info, detail + 4, detail, &tracks) && Count(info, tracks) != 0 &&
            Follow(info, tracks + 4, tracks, &track)) {
            e.trackVolume = info.U8(track, &ok);
        }
        // Behind the reference: the file's kind (3: Opus), whether it loops, and the loop.
        bool found = true;
        if (Follow(info, detail + 24, detail, &extension) && info.U8(extension + 1, &found) != 0 && found) {
            e.streamLoopStart = info.U32(extension + 4, &found);
            e.streamLoopEnd = info.U32(extension + 8, &found);
            e.streamLoop = found && e.streamLoopStart < e.streamLoopEnd;
        }
        break;
    }
    case 0x2202:
        e.kind = Kind_Wave;
        e.waveIndex = info.U32(detail, &ok);
        break;
    case 0x2203: e.kind = Kind_Sequence; break;
    default: return false;
    }
    uint32_t value;
    if (ReadOption(info, at + 20, OPTION_PAN, &value)) {
        e.panBalance = (value & 0xff) != 0;
        e.panCurve = value >> 8 & 0xff;
    }
    if (ReadOption(info, at + 20, OPTION_3D, &value)) {
        uint64_t p = at + value;
        bool ok3d = true;
        e.flags3d = info.U32(p, &ok3d);
        uint32_t ratio = info.U32(p + 4, &ok3d);
        memcpy(&e.decayRatio, &ratio, 4);
        e.decayCurve = info.U8(p + 8, &ok3d);
        e.dopplerFactor = info.U8(p + 9, &ok3d);
        e.has3d = ok3d;
    }
    e.hasUserParam = ReadOption(info, at + 20, OPTION_USER_PARAM, &e.userParam);
    *out = e;
    return ok;
}

bool ReadFileEntry(const Source& info, uint32_t fileId, FileEntry* out) {
    uint64_t at, detail;
    uint16_t type = 0;
    if (!InfoEntry(info, TABLE_FILE, fileId, &at) || !Follow(info, at, at, &detail, &type)) {
        return false;
    }
    FileEntry e;
    if (type == 0x220d) {
        e.external = true;
        for (uint64_t i = 0; i < 0x200; i++) {
            char c;
            if (!info.Read(detail + i, &c, 1)) {
                return false;
            }
            if (c == '\0') {
                *out = e;
                return true;
            }
            e.path += c;
        }
        return false;
    }
    if (type != 0x220c) {
        return false;
    }
    bool ok = true;
    uint32_t offset = info.U32(detail + 4, &ok);
    uint32_t size = info.U32(detail + 8, &ok);
    // A file that only group files hold has no place in the archive.
    e.inArchive = ok && offset != NO_OFFSET && size != NO_OFFSET;
    e.offset = e.inArchive ? offset : 0;
    e.size = e.inArchive ? size : 0;
    *out = e;
    return ok;
}

bool ReadWaveArchiveFileId(const Source& info, uint32_t waveArchiveId, uint32_t* fileId) {
    uint64_t at;
    if (!InfoEntry(info, TABLE_WAVE_ARCHIVE, waveArchiveId & 0xffffff, &at)) {
        return false;
    }
    bool ok = true;
    *fileId = info.U32(at, &ok);
    return ok;
}

bool ReadPlayerLimit(const Source& info, uint32_t playerId, uint32_t* limit) {
    uint64_t at;
    bool ok = true;
    if (playerId >> 24 != 4 || !InfoEntry(info, TABLE_PLAYER, playerId & 0xffffff, &at)) {
        return false;
    }
    *limit = info.U32(at, &ok);
    return ok;
}

bool ReadLabels(const Source& strings, std::unordered_map<std::string, uint32_t>* ids,
                std::unordered_map<uint32_t, std::string>* labels) {
    uint64_t table, tree;
    if (!IsMagic(strings, 0, "STRG") || !Follow(strings, 8, 8, &table) || !Follow(strings, 16, 8, &tree)) {
        return false;
    }
    std::vector<std::string> names;
    uint32_t count = Count(strings, table);
    for (uint32_t i = 0; i < count; i++) {
        uint64_t at;
        std::string name;
        if (Follow(strings, table + 4 + i * 12ull, table, &at)) {
            char c;
            while (name.size() < 0x200 && strings.Read(at + name.size(), &c, 1) && c != '\0') {
                name += c;
            }
        }
        names.push_back(name);
    }
    // The leaves of the search tree pair a string with an item.
    uint32_t nodes = Count(strings, tree + 4);
    for (uint32_t i = 0; i < nodes; i++) {
        uint64_t at = tree + 8 + i * 20ull;
        bool ok = true;
        uint16_t flags = strings.U16(at, &ok);
        uint32_t string = strings.U32(at + 12, &ok);
        uint32_t item = strings.U32(at + 16, &ok);
        if (!ok) {
            return false;
        }
        if ((flags & 1) != 0 && string < names.size()) {
            (*ids)[names[string]] = item;
            (*labels)[item] = names[string];
        }
    }
    return true;
}

bool ReadStreamInfo(const Source& file, WaveInfo* out) {
    Block block;
    uint64_t stream;
    if (!FindBlock(file, "FSTM", 0x4000, &block) || !Follow(file, block.offset + 8ull, block.offset + 8ull, &stream)) {
        return false;
    }
    bool ok = true;
    WaveInfo w;
    w.loop = file.U8(stream + 1, &ok) != 0;
    w.sampleRate = static_cast<int32_t>(file.U32(stream + 4, &ok));
    w.loopStart = file.U32(stream + 8, &ok);
    w.frames = file.U32(stream + 12, &ok);
    if (!ok || w.sampleRate <= 0 || w.frames <= 0 || w.loopStart >= w.frames) {
        return false;
    }
    *out = w;
    return true;
}

bool ReadWaveFileInfo(const Source& file, WaveInfo* out) {
    Block block;
    if (!FindBlock(file, "FWAV", 0x7000, &block)) {
        return false;
    }
    uint64_t at = block.offset + 8ull;
    bool ok = true;
    WaveInfo w;
    w.loop = file.U8(at + 1, &ok) != 0;
    w.sampleRate = static_cast<int32_t>(file.U32(at + 4, &ok));
    w.loopStart = file.U32(at + 8, &ok);
    w.frames = file.U32(at + 12, &ok);
    if (!ok || w.sampleRate <= 0 || w.frames <= 0 || w.loopStart >= w.frames) {
        return false;
    }
    *out = w;
    return true;
}

bool ReadWaveData(const void* data, uint64_t size, WaveData* out) {
    Source file = Source::Memory(data, size);
    Block info, body;
    WaveData w;
    if (!ReadWaveFileInfo(file, &w.info) || !FindBlock(file, "FWAV", 0x7000, &info) ||
        !FindBlock(file, "FWAV", 0x7001, &body)) {
        return false;
    }
    uint64_t at = info.offset + 8ull;
    bool ok = true;
    w.codec = file.U8(at, &ok);
    uint64_t table = at + 20;
    w.channels = static_cast<int>(Count(file, table));
    uint64_t bytes;
    switch (w.codec) {
    case Codec_Pcm8: bytes = w.info.frames; break;
    case Codec_Pcm16: bytes = w.info.frames * 2; break;
    // Frames of a header byte and 14 samples of 4 bits.
    case Codec_Adpcm: bytes = w.info.frames / 14 * 8 + (w.info.frames % 14 != 0 ? 1 + (w.info.frames % 14 + 1) / 2 : 0); break;
    default: return false;
    }
    if (!ok || w.channels < 1 || w.channels > WAVE_CHANNELS_MAX) {
        return false;
    }
    for (int i = 0; i < w.channels; i++) {
        uint64_t channel, samples, adpcm;
        if (!Follow(file, table + 4 + i * 8ull, table, &channel) ||
            !Follow(file, channel, body.offset + 8ull, &samples) || samples > size || bytes > size - samples) {
            return false;
        }
        w.channel[i].samples = static_cast<const uint8_t*>(data) + samples;
        if (w.codec == Codec_Adpcm) {
            WaveData::Adpcm& a = w.channel[i].adpcm;
            static_assert(sizeof(a) == 44, "as in the file");
            if (!Follow(file, channel + 8, channel, &adpcm) || !file.Read(adpcm, &a, sizeof(a))) {
                return false;
            }
        }
    }
    *out = w;
    return true;
}

bool ReadOpusFile(const Source& file, OpusFile* out) {
    bool ok = true;
    if (file.U32(0, &ok) != 0x80000001 || !ok) {
        return false;
    }
    OpusFile o;
    o.channels = file.U8(9, &ok);
    o.sampleRate = static_cast<int>(file.U32(0xc, &ok));
    uint32_t data = file.U32(0x10, &ok);
    o.preSkip = file.U16(0x1c, &ok);
    if (!ok || file.U32(data, &ok) != 0x80000004) {
        return false;
    }
    uint32_t size = file.U32(data + 4ull, &ok);
    o.packets = data + 8ull;
    o.end = o.packets + size;
    if (o.end > file.size) {
        o.end = file.size;
    }
    if (!ok || o.channels < 1 || o.channels > 2 || o.sampleRate != 48000) {
        return false;
    }
    *out = o;
    return true;
}

bool ReadWaveSound(const Source& file, uint32_t index, uint32_t* waveArchiveId, uint32_t* waveIndex) {
    Block block;
    if (!FindBlock(file, "FWSD", 0x6800, &block)) {
        return false;
    }
    uint64_t body = block.offset + 8ull;
    uint64_t waveIds, sounds, sound, notes, note;
    if (!Follow(file, body, body, &waveIds) || !Follow(file, body + 8, body, &sounds) ||
        index >= Count(file, sounds) || !Follow(file, sounds + 4 + index * 8ull, sounds, &sound) ||
        !Follow(file, sound + 16, sound, &notes) || Count(file, notes) == 0 ||
        !Follow(file, notes + 4, notes, &note)) {
        return false;
    }
    bool ok = true;
    uint32_t wave = file.U32(note, &ok);
    if (!ok || wave >= Count(file, waveIds)) {
        return false;
    }
    *waveArchiveId = file.U32(waveIds + 4 + wave * 8ull, &ok);
    *waveIndex = file.U32(waveIds + 8 + wave * 8ull, &ok);
    return ok;
}

bool FindWaveInArchive(const Source& file, uint32_t index, Source* wave) {
    Block info, data;
    if (!FindBlock(file, "FWAR", 0x6800, &info) || !FindBlock(file, "FWAR", 0x6801, &data) ||
        index >= Count(file, info.offset + 8ull)) {
        return false;
    }
    uint64_t at = info.offset + 12ull + index * 12ull;
    bool ok = true;
    uint32_t offset = file.U32(at + 4, &ok);
    uint32_t size = file.U32(at + 8, &ok);
    if (!ok || offset == NO_OFFSET) {
        return false;
    }
    *wave = file.Sub(data.offset + 8ull + offset, size);
    return !wave->Empty();
}

bool ReadGroup(const Source& file, std::vector<GroupItem>* items) {
    Block info, data;
    if (!FindBlock(file, "FGRP", 0x7800, &info) || !FindBlock(file, "FGRP", 0x7801, &data)) {
        return false;
    }
    uint64_t table = info.offset + 8ull;
    uint32_t count = Count(file, table);
    for (uint32_t i = 0; i < count; i++) {
        uint64_t entry;
        if (!Follow(file, table + 4 + i * 8ull, table, &entry)) {
            continue;
        }
        bool ok = true;
        uint32_t fileId = file.U32(entry, &ok);
        uint32_t offset = file.U32(entry + 8, &ok);
        uint32_t size = file.U32(entry + 12, &ok);
        uint64_t start = data.offset + 8ull + offset;
        if (ok && offset != NO_OFFSET && size != NO_OFFSET && start + size <= file.size) {
            items->push_back({fileId, static_cast<uint32_t>(start), size});
        }
    }
    return true;
}

}  // namespace snd
}  // namespace pce
