#include "disc_audio.h"

#include <ctype.h>
#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>

#include "pcc/audio.h"
#include "pce/audio.h"
#include "shared/shared.h"

namespace pce {
namespace other_soundtracks {
namespace {

namespace stdfs = std::filesystem;

constexpr char DISC_CFG_FILE[] = "other_soundtracks_gc_disc.txt";
constexpr size_t MAX_CATALOG_TRACKS = 1024;
constexpr size_t MAX_DSP_BYTES = 96u << 20;

struct DiscStore {
    std::mutex mutex;
    bool loaded = false;
    std::string folder;
    std::vector<DiscTrackEntry> catalog;
};

DiscStore& GetDiscStore() {
    static DiscStore s_Store;
    return s_Store;
}

std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

uint16_t ReadBe16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }

uint32_t ReadBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

int16_t ReadBeS16(const uint8_t* p) { return static_cast<int16_t>(ReadBe16(p)); }

uint32_t NibbleToSample(uint32_t nibble) {
    const uint32_t frame = nibble / 16u;
    const uint32_t pos = nibble % 16u;
    return frame * 14u + (pos >= 2u ? pos - 2u : 0u);
}

std::vector<uint8_t> ReadFileBytes(const stdfs::path& path, size_t maxBytes) {
    std::vector<uint8_t> data;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return data;
    const std::streamoff end = file.tellg();
    if (end <= 0 || static_cast<size_t>(end) > maxBytes) return data;
    data.resize(static_cast<size_t>(end));
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(data.data()), end)) {
        data.clear();
    }
    return data;
}

/** Adapter wrapping pcc::audio::Stream (BRSTM) to pce::audio::MusicFile with linear 48 kHz resampling. */
class BrstmMusicFile final : public audio::MusicFile {
public:
    BrstmMusicFile(std::unique_ptr<pcc::audio::Stream> stream, std::shared_ptr<std::ifstream> file)
        : m_Stream(std::move(stream)), m_File(std::move(file)) {
        const pcc::audio::StreamInfo& info = m_Stream->GetInfo();
        m_Rate = info.rate > 0 ? info.rate : audio::SAMPLE_RATE;
        m_LengthOut = static_cast<int64_t>(static_cast<double>(info.length) * audio::SAMPLE_RATE / m_Rate);
    }

    int Read(float (*out)[2], int count) override {
        if (!m_Stream || count <= 0) return 0;
        const double step = static_cast<double>(m_Rate) / audio::SAMPLE_RATE;
        int written = 0;
        while (written < count) {
            const size_t idx = static_cast<size_t>(m_Cursor);
            const size_t have = m_Pcm.size() / 2;
            if (idx + (step == 1.0 ? 0 : 1) >= have) {
                if (!Refill(idx < have ? idx : have)) break;
                continue;
            }
            const float frac = static_cast<float>(m_Cursor - static_cast<double>(idx));
            for (int c = 0; c < 2; c++) {
                const float a = static_cast<float>(m_Pcm[idx * 2 + c]) / 32768.0f;
                const float b = (step == 1.0) ? a : static_cast<float>(m_Pcm[(idx + 1) * 2 + c]) / 32768.0f;
                out[written][c] = a + (b - a) * frac;
            }
            m_Cursor += step;
            written++;
        }
        return written;
    }

    bool Seek(int64_t frame) override {
        if (!m_Stream || frame < 0) return false;
        const uint32_t srcFrame = static_cast<uint32_t>(static_cast<double>(frame) * m_Rate / audio::SAMPLE_RATE);
        if (!m_Stream->Seek(srcFrame)) return false;
        m_Pcm.clear();
        m_Cursor = 0.0;
        return true;
    }

    int64_t GetLength() const override { return m_LengthOut; }

private:
    bool Refill(size_t consumed) {
        if (consumed > 0) {
            m_Pcm.erase(m_Pcm.begin(), m_Pcm.begin() + static_cast<ptrdiff_t>(consumed * 2));
            m_Cursor -= static_cast<double>(consumed);
        }
        int16_t chunk[1024 * 2];
        const size_t got = m_Stream->Read(chunk, 1024);
        if (got == 0) return false;
        m_Pcm.insert(m_Pcm.end(), chunk, chunk + got * 2);
        return true;
    }

    std::unique_ptr<pcc::audio::Stream> m_Stream;
    std::shared_ptr<std::ifstream> m_File;
    std::vector<int16_t> m_Pcm;
    int m_Rate = audio::SAMPLE_RATE;
    int64_t m_LengthOut = 0;
    double m_Cursor = 0.0;
};

/** Decodes Nintendo GameCube standard DSP-ADPCM (.dsp) and simple stereo .stm ADPCM buffers to 48 kHz float stereo. */
class AdpcmMemoryMusicFile final : public audio::MusicFile {
public:
    AdpcmMemoryMusicFile(std::vector<float> stereo48, int64_t frames)
        : m_Samples(std::move(stereo48)), m_Frames(frames) {}

    int Read(float (*out)[2], int count) override {
        if (count <= 0 || m_Pos >= m_Frames) return 0;
        const int64_t avail = std::min<int64_t>(count, m_Frames - m_Pos);
        for (int64_t i = 0; i < avail; i++) {
            out[i][0] = m_Samples[static_cast<size_t>((m_Pos + i) * 2)];
            out[i][1] = m_Samples[static_cast<size_t>((m_Pos + i) * 2 + 1)];
        }
        m_Pos += avail;
        return static_cast<int>(avail);
    }

    bool Seek(int64_t frame) override {
        if (frame < 0 || frame > m_Frames) return false;
        m_Pos = frame;
        return true;
    }

    int64_t GetLength() const override { return m_Frames; }

private:
    std::vector<float> m_Samples;
    int64_t m_Frames = 0;
    int64_t m_Pos = 0;
};

std::vector<float> ResampleStereoTo48k(const int16_t* src, size_t srcFrames, int srcRate) {
    if (srcFrames == 0 || srcRate < 8000 || srcRate > 192000) return {};
    const size_t dstFrames = static_cast<size_t>(static_cast<double>(srcFrames) * audio::SAMPLE_RATE / srcRate);
    std::vector<float> out(dstFrames * 2);
    const double step = static_cast<double>(srcRate) / audio::SAMPLE_RATE;
    for (size_t i = 0; i < dstFrames; i++) {
        const double pos = static_cast<double>(i) * step;
        const size_t idx = std::min(static_cast<size_t>(pos), srcFrames - 1);
        const size_t next = std::min(idx + 1, srcFrames - 1);
        const float frac = static_cast<float>(pos - static_cast<double>(idx));
        for (int c = 0; c < 2; c++) {
            const float a = static_cast<float>(src[idx * 2 + c]) / 32768.0f;
            const float b = static_cast<float>(src[next * 2 + c]) / 32768.0f;
            out[i * 2 + c] = a + (b - a) * frac;
        }
    }
    return out;
}

bool DecodeDspChannel(const uint8_t* data, size_t dataSize, uint32_t numSamples, const int16_t coefs[16],
                      int16_t yn1, int16_t yn2, std::vector<int16_t>* outPcm) {
    outPcm->clear();
    outPcm->reserve(numSamples);
    uint32_t decoded = 0;
    size_t off = 0;
    int16_t last = yn1;
    int16_t before = yn2;
    int16_t frameOut[14];
    while (decoded < numSamples && off + 8 <= dataSize) {
        const int take = static_cast<int>(std::min<uint32_t>(14u, numSamples - decoded));
        pcc::audio::DecodeAdpcm(data + off, coefs, &last, &before, frameOut, take);
        outPcm->insert(outPcm->end(), frameOut, frameOut + take);
        decoded += static_cast<uint32_t>(take);
        off += 8;
    }
    return !outPcm->empty();
}

std::unique_ptr<audio::MusicFile> OpenDspFile(const stdfs::path& path) {
    const std::vector<uint8_t> bytes = ReadFileBytes(path, MAX_DSP_BYTES);
    if (bytes.size() < 0x60 + 8) return nullptr;
    const uint32_t numSamples = ReadBe32(bytes.data() + 0x00);
    const uint32_t sampleRate = ReadBe32(bytes.data() + 0x08);
    const uint16_t format = ReadBe16(bytes.data() + 0x0e);
    if (format != 0 || numSamples == 0 || sampleRate < 8000 || sampleRate > 192000) return nullptr;
    if (numSamples > static_cast<uint32_t>(sampleRate) * 600u) return nullptr;  // cap at 10 min safety guard

    int16_t coefs[16];
    for (int i = 0; i < 16; i++) coefs[i] = ReadBeS16(bytes.data() + 0x1c + i * 2);
    const int16_t yn1 = ReadBeS16(bytes.data() + 0x40);
    const int16_t yn2 = ReadBeS16(bytes.data() + 0x42);

    std::vector<int16_t> mono;
    if (!DecodeDspChannel(bytes.data() + 0x60, bytes.size() - 0x60, numSamples, coefs, yn1, yn2, &mono)) {
        return nullptr;
    }
    std::vector<int16_t> stereo(mono.size() * 2);
    for (size_t i = 0; i < mono.size(); i++) {
        stereo[i * 2] = mono[i];
        stereo[i * 2 + 1] = mono[i];
    }
    std::vector<float> resampled = ResampleStereoTo48k(stereo.data(), mono.size(), static_cast<int>(sampleRate));
    if (resampled.empty()) return nullptr;
    return std::unique_ptr<audio::MusicFile>(
        new AdpcmMemoryMusicFile(std::move(resampled), static_cast<int64_t>(resampled.size() / 2)));
}

std::unique_ptr<audio::MusicFile> OpenStmFile(const stdfs::path& path) {
    // Intelligent Systems / GameCube .stm stream header: 0x00 sampleRate (BE16), 0x02 channels (BE16),
    // 0x04 adpcmOffset (BE32), 0x08 loopStart, 0x0C loopEnd / sample info, followed by 0x60 DSP header(s) at 0x40.
    const std::vector<uint8_t> bytes = ReadFileBytes(path, MAX_DSP_BYTES);
    if (bytes.size() < 0x100) return nullptr;
    const uint16_t sampleRate = ReadBe16(bytes.data() + 0x00);
    const uint16_t channels = ReadBe16(bytes.data() + 0x02);
    const uint32_t dataStart = ReadBe32(bytes.data() + 0x04);
    if (channels < 1 || channels > 2 || sampleRate < 8000 || sampleRate > 96000) return nullptr;
    if (dataStart < 0x60 || dataStart >= bytes.size()) return nullptr;

    // Parse per-channel DSP metadata placed immediately after the 0x40-byte STM header.
    const size_t dspHdrSize = 0x60;
    if (0x40 + static_cast<size_t>(channels) * dspHdrSize > bytes.size()) return nullptr;
    const uint32_t numNibbles = ReadBe32(bytes.data() + 0x44);
    const uint32_t numSamples = std::min<uint32_t>(NibbleToSample(numNibbles), static_cast<uint32_t>(sampleRate) * 600u);
    if (numSamples == 0) return nullptr;

    int16_t coefs[2][16] = {};
    int16_t yn1[2] = {}, yn2[2] = {};
    for (int ch = 0; ch < channels; ch++) {
        const uint8_t* h = bytes.data() + 0x40 + static_cast<size_t>(ch) * dspHdrSize;
        for (int i = 0; i < 16; i++) coefs[ch][i] = ReadBeS16(h + 0x1c + i * 2);
        yn1[ch] = ReadBeS16(h + 0x40);
        yn2[ch] = ReadBeS16(h + 0x42);
    }

    const size_t payloadSize = bytes.size() - dataStart;
    const size_t perChannelSize = payloadSize / channels;
    std::vector<int16_t> chPcm[2];
    for (int ch = 0; ch < channels; ch++) {
        const uint8_t* chPtr = bytes.data() + dataStart + static_cast<size_t>(ch) * perChannelSize;
        if (!DecodeDspChannel(chPtr, perChannelSize, numSamples, coefs[ch], yn1[ch], yn2[ch], &chPcm[ch])) {
            return nullptr;
        }
    }
    const size_t frames = channels == 2 ? std::min(chPcm[0].size(), chPcm[1].size()) : chPcm[0].size();
    std::vector<int16_t> stereo(frames * 2);
    for (size_t i = 0; i < frames; i++) {
        stereo[i * 2] = chPcm[0][i];
        stereo[i * 2 + 1] = channels == 2 ? chPcm[1][i] : chPcm[0][i];
    }
    std::vector<float> resampled = ResampleStereoTo48k(stereo.data(), frames, static_cast<int>(sampleRate));
    if (resampled.empty()) return nullptr;
    return std::unique_ptr<audio::MusicFile>(
        new AdpcmMemoryMusicFile(std::move(resampled), static_cast<int64_t>(resampled.size() / 2)));
}

std::unique_ptr<audio::MusicFile> OpenBrstmFile(const stdfs::path& path) {
    auto file = std::make_shared<std::ifstream>(path, std::ios::binary);
    if (!*file) return nullptr;
    auto ioMutex = std::make_shared<std::mutex>();
    pcc::audio::ReadFunction reader = [file, ioMutex](uint64_t offset, void* out, size_t size) -> size_t {
        std::lock_guard<std::mutex> lock(*ioMutex);
        file->clear();
        file->seekg(static_cast<std::streamoff>(offset), std::ios::beg);
        if (!*file) return 0;
        file->read(static_cast<char*>(out), static_cast<std::streamsize>(size));
        return static_cast<size_t>(file->gcount());
    };
    std::string err;
    std::unique_ptr<pcc::audio::Stream> stream = pcc::audio::OpenBrstm(reader, &err);
    if (!stream) return nullptr;
    return std::unique_ptr<audio::MusicFile>(new BrstmMusicFile(std::move(stream), std::move(file)));
}

bool ProbeHeader(const stdfs::path& path, const std::string& ext, DiscTrackEntry* entry) {
    entry->stemLower = ToLower(path.stem().u8string());
    entry->displayName = path.stem().u8string();
    entry->path = path.u8string();
    if (ext == ".brstm") {
        auto file = std::make_shared<std::ifstream>(path, std::ios::binary);
        if (!*file) return false;
        pcc::audio::ReadFunction reader = [file](uint64_t offset, void* out, size_t size) -> size_t {
            file->clear();
            file->seekg(static_cast<std::streamoff>(offset), std::ios::beg);
            if (!*file) return 0;
            file->read(static_cast<char*>(out), static_cast<std::streamsize>(size));
            return static_cast<size_t>(file->gcount());
        };
        auto stream = pcc::audio::OpenBrstm(reader, nullptr);
        if (!stream) return false;
        const pcc::audio::StreamInfo& info = stream->GetInfo();
        entry->format = "BRSTM";
        entry->sampleRate = info.rate;
        entry->channels = info.channels;
        entry->loops = info.loops;
        return true;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    uint8_t hdr[0x10] = {};
    if (!file.read(reinterpret_cast<char*>(hdr), sizeof(hdr))) return false;
    if (ext == ".dsp") {
        const uint32_t rate = ReadBe32(hdr + 0x08);
        const uint16_t loopFlag = ReadBe16(hdr + 0x0c);
        const uint16_t format = ReadBe16(hdr + 0x0e);
        if (format != 0 || rate < 8000 || rate > 192000) return false;
        entry->format = "DSP";
        entry->sampleRate = static_cast<int>(rate);
        entry->channels = 1;
        entry->loops = loopFlag != 0;
        return true;
    }
    if (ext == ".stm") {
        const uint16_t rate = ReadBe16(hdr + 0x00);
        const uint16_t channels = ReadBe16(hdr + 0x02);
        if (channels < 1 || channels > 2 || rate < 8000 || rate > 96000) return false;
        entry->format = "STM";
        entry->sampleRate = static_cast<int>(rate);
        entry->channels = static_cast<int>(channels);
        entry->loops = true;
        return true;
    }
    return false;
}

void EnsureDiscLoaded() {
    DiscStore& store = GetDiscStore();
    bool needScan = false;
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        if (!store.loaded) {
            store.loaded = true;
            const std::vector<std::string> lines = shared::ReadLines(shared::GetSaveFolder() / DISC_CFG_FILE);
            if (!lines.empty()) {
                store.folder = lines[0];
                needScan = !store.folder.empty();
            }
        }
    }
    if (needScan) {
        RescanDiscFolder();
    }
}

}  // namespace

bool IsDiscAudioPath(const std::string& path) {
    const std::string ext = ToLower(stdfs::u8path(path).extension().u8string());
    return ext == ".brstm" || ext == ".dsp" || ext == ".stm";
}

std::unique_ptr<audio::MusicFile> OpenDiscMusicFile(const std::string& path) {
    const stdfs::path fsPath = stdfs::u8path(path);
    const std::string ext = ToLower(fsPath.extension().u8string());
    if (ext == ".brstm") return OpenBrstmFile(fsPath);
    if (ext == ".dsp") return OpenDspFile(fsPath);
    if (ext == ".stm") return OpenStmFile(fsPath);
    return nullptr;
}

int SetDiscFolder(const std::string& folder) {
    {
        std::lock_guard<std::mutex> lock(GetDiscStore().mutex);
        GetDiscStore().loaded = true;
        GetDiscStore().folder = folder;
        if (folder.empty()) {
            GetDiscStore().catalog.clear();
        }
    }
    if (folder.empty()) {
        std::error_code ec;
        stdfs::remove(shared::GetSaveFolder() / DISC_CFG_FILE, ec);
        return 0;
    }
    shared::WriteLines(shared::GetSaveFolder() / DISC_CFG_FILE, {folder});
    return RescanDiscFolder();
}

int RescanDiscFolder() {
    std::string folder;
    {
        std::lock_guard<std::mutex> lock(GetDiscStore().mutex);
        folder = GetDiscStore().folder;
    }
    std::vector<DiscTrackEntry> entries;
    if (!folder.empty()) {
        std::error_code ec;
        const stdfs::path root = stdfs::u8path(folder);
        if (stdfs::is_directory(root, ec)) {
            for (stdfs::recursive_directory_iterator it(root, stdfs::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end && entries.size() < MAX_CATALOG_TRACKS; it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                const std::string ext = ToLower(it->path().extension().u8string());
                if (ext != ".brstm" && ext != ".dsp" && ext != ".stm") continue;
                DiscTrackEntry entry;
                if (ProbeHeader(it->path(), ext, &entry)) {
                    entries.push_back(std::move(entry));
                }
            }
        }
    }
    std::sort(entries.begin(), entries.end(),
              [](const DiscTrackEntry& a, const DiscTrackEntry& b) { return a.stemLower < b.stemLower; });
    std::lock_guard<std::mutex> lock(GetDiscStore().mutex);
    GetDiscStore().catalog = std::move(entries);
    return static_cast<int>(GetDiscStore().catalog.size());
}

std::string GetDiscFolder() {
    EnsureDiscLoaded();
    std::lock_guard<std::mutex> lock(GetDiscStore().mutex);
    return GetDiscStore().folder;
}

int GetDiscTrackCount() {
    EnsureDiscLoaded();
    std::lock_guard<std::mutex> lock(GetDiscStore().mutex);
    return static_cast<int>(GetDiscStore().catalog.size());
}

std::vector<DiscTrackEntry> GetDiscCatalog() {
    EnsureDiscLoaded();
    std::lock_guard<std::mutex> lock(GetDiscStore().mutex);
    return GetDiscStore().catalog;
}

bool FindDiscTrack(const std::string& stemLower, audio::MusicReplacement* out) {
    EnsureDiscLoaded();
    std::lock_guard<std::mutex> lock(GetDiscStore().mutex);
    for (const DiscTrackEntry& entry : GetDiscStore().catalog) {
        if (entry.stemLower == stemLower) {
            if (out != nullptr) {
                out->path = entry.path;
                out->loopStart = 0;
                out->loopEnd = 0;
            }
            return true;
        }
    }
    return false;
}

}  // namespace other_soundtracks
}  // namespace pce
