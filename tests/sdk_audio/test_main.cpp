// Tests of the sound layer without a device, a film that can't be read and nn::nlib's JSON. No game files: the sound archive is made here.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "movie/Buffer.h"
#include "movie/Common.h"
#include "pce/testing.h"
#include "nn/atk/atk_EffectDelay.h"
#include "nn/atk/atk_SoundArchivePlayer.h"
#include "nn/audio/audio_AudioOut.h"
#include "nn/audio/audio_Voice.h"
#include "nn/fs/fs_File.h"
#include "nn/nlib/MemoryStream.h"
#include "nn/nlib/msgpack/JsonStreamGenerator.h"
#include "nn/nlib/msgpack/JsonStreamParser.h"
#include "nn/nlib/msgpack/MpObject.h"
#include "nn/os/os_Event.h"
#include "nn/os/os_Thread.h"
#include "snd/target/audio_system.h"

extern "C" [[noreturn]] void pce_missing(const char* what) {
    printf("pce_missing: %s\n", what);
    abort();
}

// ---- a file system in memory, standing in for nn::fs ----

static std::map<std::string, std::vector<uint8_t>> s_Files;

namespace nn {
namespace fs {
Result OpenFile(FileHandle* handle, const char* path, int) {
    auto found = s_Files.find(path);
    Result result;
    if (found == s_Files.end()) {
        unsigned value = 2 | 1 << 9;
        memcpy(&result, &value, 4);
        return result;
    }
    handle->handle = &found->second;
    return Result();
}
void CloseFile(FileHandle) {}
Result GetFileSize(int64_t* size, FileHandle handle) {
    *size = static_cast<std::vector<uint8_t>*>(handle.handle)->size();
    return Result();
}
Result ReadFile(FileHandle handle, int64_t offset, void* buffer, size_t size) {
    auto* file = static_cast<std::vector<uint8_t>*>(handle.handle);
    Result result;
    if (offset + size > file->size()) {
        unsigned value = 2 | 3 << 9;
        memcpy(&result, &value, 4);
        return result;
    }
    memcpy(buffer, file->data() + offset, size);
    return Result();
}
}  // namespace fs
}  // namespace nn

static int s_Failures;
static int s_Checks;
#define CHECK(x)                                          \
    do {                                                  \
        s_Checks++;                                       \
        if (!(x)) {                                       \
            s_Failures++;                                 \
            printf("FAIL line %d: %s\n", __LINE__, #x);   \
        }                                                 \
    } while (0)

// ---- building sound files ----

struct Bytes {
    std::vector<uint8_t> data;
    size_t size() const { return data.size(); }
    size_t U8(uint32_t v) { data.push_back(v); return size() - 1; }
    size_t U16(uint32_t v) { size_t at = size(); U8(v & 0xff); U8(v >> 8); return at; }
    size_t U32(uint32_t v) { size_t at = size(); U16(v & 0xffff); U16(v >> 16); return at; }
    void Put32(size_t at, uint32_t v) { memcpy(&data[at], &v, 4); }
    void Text(const char* s) { while (*s) U8(*s++); }
    void Add(const Bytes& b) { data.insert(data.end(), b.data.begin(), b.data.end()); }
    void Align() { while (size() % 4) U8(0); }
    // A reference; returns where its offset is, to be set later.
    size_t Ref(uint16_t type) { U16(type); U16(0); return U32(0xffffffff); }
};

// A file of blocks: {id, contents after the 8-byte block header}.
static Bytes SoundFile(const char* magic, const std::vector<std::pair<uint16_t, Bytes>>& blocks,
                       const std::vector<const char*>& blockMagics) {
    Bytes out;
    out.Text(magic);
    out.U16(0xfeff);
    size_t headerSize = 0x14 + blocks.size() * 12;
    out.U16(headerSize);
    out.U32(0x00020000);
    size_t fileSize = out.U32(0);
    out.U16(blocks.size());
    out.U16(0);
    size_t at = headerSize;
    for (auto& block : blocks) {
        out.U16(block.first);
        out.U16(0);
        out.U32(at);
        out.U32(block.second.size() + 8);
        at += block.second.size() + 8;
    }
    for (size_t i = 0; i < blocks.size(); i++) {
        out.Text(blockMagics[i]);
        out.U32(blocks[i].second.size() + 8);
        out.Add(blocks[i].second);
    }
    out.Put32(fileSize, out.size());
    return out;
}

// A tone in 16-bit samples.
static Bytes Wave(bool loop, uint32_t rate, uint32_t loopStart, uint32_t frames) {
    Bytes info, samples;
    info.U8(1);
    info.U8(loop);
    info.U16(0);
    info.U32(rate);
    info.U32(loopStart);
    info.U32(frames);
    info.U32(0);
    size_t table = info.size();
    info.U32(1);
    size_t ref = info.Ref(0x7100);
    info.Put32(ref, info.size() - table);
    size_t data = info.Ref(0x1f00);
    info.Put32(data, 0);
    info.Ref(0);
    for (uint32_t i = 0; i < frames; i++) {
        samples.U16(static_cast<uint16_t>(static_cast<int16_t>(8000 * sin(i * 0.05))));
    }
    return SoundFile("FWAV", {{0x7000, info}, {0x7001, samples}}, {"INFO", "DATA"});
}

// Packets of 20 ms without contents: the decoder makes silence of them.
static Bytes Stream(uint32_t packets) {
    Bytes out;
    out.U32(0x80000001);
    out.U32(0x18);
    out.U8(0);
    out.U8(2);
    out.U16(0);
    out.U32(48000);
    out.U32(0x20);
    out.U32(0);
    out.U32(0);
    out.U16(120);
    out.U16(0);
    out.U32(0x80000004);
    out.U32(packets * 9);
    for (uint32_t i = 0; i < packets; i++) {
        out.U32(0x01000000);
        out.U32(0);
        out.U8(0xfc);
    }
    return out;
}

static Bytes WaveArchive(const std::vector<Bytes>& waves) {
    Bytes info, file;
    info.U32(waves.size());
    for (const Bytes& w : waves) {
        info.U16(0x1f00);
        info.U16(0);
        info.U32(file.size());
        info.U32(w.size());
        file.Add(w);
    }
    return SoundFile("FWAR", {{0x6800, info}, {0x6801, file}}, {"INFO", "FILE"});
}

// One wave sound per wave of wave archive 0.
static Bytes WaveSoundFile(uint32_t count) {
    Bytes info;
    size_t idRef = info.Ref(0x100);
    size_t soundRef = info.Ref(0x101);
    info.Put32(idRef, info.size());
    info.U32(count);
    for (uint32_t i = 0; i < count; i++) {
        info.U32(0x05000000);
        info.U32(i);
    }
    size_t table = info.size();
    info.Put32(soundRef, table);
    info.U32(count);
    std::vector<size_t> refs;
    for (uint32_t i = 0; i < count; i++) {
        refs.push_back(info.Ref(0x4900));
    }
    for (uint32_t i = 0; i < count; i++) {
        size_t sound = info.size();
        info.Put32(refs[i], sound - table);
        info.Ref(0x4901);
        info.Ref(0x101);
        size_t notes = info.Ref(0x101);
        size_t noteTable = info.size();
        info.Put32(notes, noteTable - sound);
        info.U32(1);
        size_t noteRef = info.Ref(0x4903);
        info.Put32(noteRef, info.size() - noteTable);
        info.U32(i);
    }
    return SoundFile("FWSD", {{0x6800, info}}, {"INFO"});
}

struct TestSound {
    const char* label;
    int kind;  // 2 stream, 3 wave
    uint32_t waveIndex;
    const char* path;  // streams
};

static Bytes Archive(const std::vector<TestSound>& sounds, const Bytes& wsd, const Bytes& war) {
    // Files: 0 the wave sound file, 1 the wave archive, then one per stream.
    Bytes info;
    size_t tables[8];
    for (int i = 0; i < 8; i++) {
        tables[i] = info.Ref(0x2100 + i);
    }
    // INFO references are relative to the block's body.
    size_t soundTable = info.size();
    info.Put32(tables[0], soundTable);
    info.U32(sounds.size());
    std::vector<size_t> refs;
    for (size_t i = 0; i < sounds.size(); i++) {
        refs.push_back(info.Ref(0x2200));
    }
    uint32_t stream = 2;
    for (size_t i = 0; i < sounds.size(); i++) {
        size_t entry = info.size();
        info.Put32(refs[i], entry - soundTable);
        info.U32(sounds[i].kind == 3 ? 0 : stream++);
        info.U32(0x04000000);
        info.U8(96);
        info.U8(0);
        info.U16(0);
        size_t detail = info.Ref(sounds[i].kind == 2 ? 0x2201 : 0x2202);
        info.U32(1u << 8 | 1u << 31);  // 3D info and user parameter
        size_t at3d = info.U32(0);
        info.U32(0x1234);
        info.Put32(at3d, info.size() - entry);
        info.U32(5);
        float ratio = 0.5f;
        uint32_t bits;
        memcpy(&bits, &ratio, 4);
        info.U32(bits);
        info.U8(1);
        info.U8(0);
        info.U16(0);
        info.Put32(detail, info.size() - entry);
        info.U32(sounds[i].waveIndex);
    }
    size_t warTable = info.size();
    info.Put32(tables[3], warTable);
    info.U32(1);
    size_t warRef = info.Ref(0x2207);
    info.Put32(warRef, info.size() - warTable);
    info.U32(1);

    size_t fileTable = info.size();
    info.Put32(tables[6], fileTable);
    info.U32(stream);
    std::vector<size_t> fileRefs;
    for (uint32_t i = 0; i < stream; i++) {
        fileRefs.push_back(info.Ref(0x220a));
    }
    Bytes files;
    const Bytes* internal[2] = {&wsd, &war};
    for (uint32_t i = 0; i < stream; i++) {
        size_t entry = info.size();
        info.Put32(fileRefs[i], entry - fileTable);
        size_t ref = info.Ref(i < 2 ? 0x220c : 0x220d);
        info.Put32(ref, info.size() - entry);
        if (i < 2) {
            info.Ref(0x1f00);
            info.data.resize(info.size() - 4);
            info.U32(files.size());
            info.U32(internal[i]->size());
            files.Add(*internal[i]);
        } else {
            uint32_t n = 2;
            for (const TestSound& s : sounds) {
                if (s.kind == 2 && n++ == i) {
                    info.Text(s.path);
                    info.U8(0);
                }
            }
            info.Align();
        }
    }

    Bytes strings;
    size_t tableRef = strings.Ref(0x2400);
    size_t treeRef = strings.Ref(0x2401);
    size_t table = strings.size();
    strings.Put32(tableRef, table);
    strings.U32(sounds.size());
    std::vector<size_t> names;
    for (const TestSound& s : sounds) {
        names.push_back(strings.Ref(0x1f01));
        strings.U32(strlen(s.label) + 1);
    }
    for (size_t i = 0; i < sounds.size(); i++) {
        strings.Put32(names[i], strings.size() - table);
        strings.Text(sounds[i].label);
        strings.U8(0);
    }
    strings.Align();
    strings.Put32(treeRef, strings.size());
    strings.U32(0);
    strings.U32(sounds.size());
    for (size_t i = 0; i < sounds.size(); i++) {
        strings.U16(1);
        strings.U16(0);
        strings.U32(0);
        strings.U32(0);
        strings.U32(i);
        strings.U32(0x01000000 + i);
    }
    return SoundFile("FSAR", {{0x2000, strings}, {0x2001, info}, {0x2002, files}}, {"STRG", "INFO", "FILE"});
}

// ---- sound tests ----

static void Sleep(int ms) { nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(ms)); }

static int s_Callbacks;
static void OnFrame(uintptr_t) { s_Callbacks++; }

static void TestSounds() {
    using namespace nn::atk;
    // 0.2 s once; 0.1 s looped from 0.05 s.
    Bytes war = WaveArchive({Wave(false, 32000, 0, 6400), Wave(true, 48000, 2400, 4800)});
    Bytes bfsar = Archive({{"SE_ONCE", 3, 0, nullptr},
                           {"SE_LOOP", 3, 1, nullptr},
                           {"BGM_SHORT", 2, 0, "stream/short.opus"},
                           {"BGM_GONE", 2, 0, "stream/gone.opus"}},
                          WaveSoundFile(2), war);
    s_Files["contents:/sound/sound.bfsar"] = bfsar.data;
    s_Files["contents:/sound/stream/short.opus"] = Stream(15).data;

    SoundSystem::SoundSystemParam param;
    SoundSystem::InitializeBufferSet buffers = {};
    CHECK(SoundSystem::Initialize(param, buffers));
    SoundSystem::SetSoundFrameUserCallback(OnFrame, 0);
    auto* audio = snd::target::AudioSystem::GetInstance();
    u64 frames = audio->GetFrameCount();
    Sleep(500);
    printf("frame callbacks in 500 ms: %d (100 expected), renderer frames %d\n", s_Callbacks,
           static_cast<int>(audio->GetFrameCount() - frames));
    CHECK(s_Callbacks > 80 && s_Callbacks < 120);
    SoundSystem::SetSoundFrameUserCallback(nullptr, 0);

    FsSoundArchive archive;
    CHECK(archive.Open("contents:/sound/sound.bfsar"));
    std::vector<uint8_t> header(archive.GetHeaderSize()), labels(archive.GetLabelStringDataSize());
    CHECK(archive.LoadHeader(header.data(), header.size()));
    CHECK(archive.LoadLabelStringData(labels.data(), labels.size()));
    CHECK(archive.GetItemId("SE_ONCE") == 0x01000000);
    CHECK(archive.GetItemId("nothing") == SoundArchive::InvalidId);
    CHECK(strcmp(archive.GetItemLabel(0x01000002), "BGM_SHORT") == 0);
    CHECK(archive.GetSoundType(0x01000000) == SoundType_Wave);
    CHECK(archive.GetSoundType(0x01000002) == SoundType_Stream);
    SoundArchive::Sound3DInfo info3d;
    CHECK(archive.ReadSound3DInfo(&info3d, 0x01000000) && info3d.decayRatio == 0.5f && info3d.flags == 5);
    uint32_t user = 0;
    CHECK(archive.ReadSoundUserParam(&user, 0x01000000, 0) && user == 0x1234);
    SoundArchive::FileInfo file;
    CHECK(archive.detail_ReadFileInfo(archive.GetItemFileId(0x01000002), &file));
    CHECK(file.address != nullptr && strcmp(static_cast<const char*>(file.address), "stream/short.opus") == 0);

    SoundDataManager data;
    CHECK(data.Initialize(&archive, nullptr, 0));
    CHECK(!data.IsDataLoaded(0x01000000, 0xffffffff));
    data.LoadData(0x01000000, nullptr, 0xffffffff, 0);
    CHECK(data.IsDataLoaded(0x01000000, 0xffffffff));
    SoundArchivePlayer player;
    SoundArchivePlayer::InitializeParam init;
    init.soundArchive = &archive;
    init.soundDataManager = &data;
    CHECK(player.Initialize(init));
    auto* voices = detail::driver::VoiceManager::GetInstance();

    SoundHandle once, loop, stream, gone, bad;
    CHECK(player.StartSound(&once, 0x01000000, nullptr, nullptr) == 0);
    CHECK(player.StartSound(&loop, 0x01000001, nullptr, nullptr) == 0);
    CHECK(player.PrepareSound(&stream, 0x01000002, nullptr, nullptr) == 0);
    CHECK(player.PrepareSound(&gone, 0x01000003, nullptr, nullptr) == 0);
    CHECK(player.StartSound(&bad, 0x01000009, nullptr, nullptr) != 0 && !bad.IsAttachedSound());
    CHECK(once.IsAttachedSound() && once.m_pSound->IsPrepared() && once.GetId() == 0x01000000);
    CHECK(voices->GetActiveCount() == 4);
    Sleep(100);
    {
        detail::WaveSoundRef wave(&once);
        CHECK(wave.m_Sound != nullptr);
        nn::atk::SoundInfo info;
        CHECK(wave.m_Sound->ReadSoundInfo(&info) && info.sampleRate == 32000 && info.loopEnd == 6400);
        int64_t at = wave.m_Sound->GetPlaySamplePosition(true);
        printf("position after 100 ms at 32 kHz: %d\n", static_cast<int>(at));
        CHECK(at > 2200 && at < 5000);
        detail::StreamSoundRef none(&once);
        CHECK(none.m_Sound == nullptr);
    }
    SoundParamCalculationValues values;
    once.SetVolume(0.5f);
    once.CalculateSoundParamCalculationValues(&values);
    CHECK(values.volume == 0.5f && values.output.volume == 1.0f);
    Sleep(180);
    CHECK(!once.IsAttachedSound());  // 0.2 s are over
    CHECK(loop.IsAttachedSound());
    {
        detail::WaveSoundRef wave(&loop);
        int64_t at = wave.m_Sound->GetPlaySamplePosition(true);
        CHECK(at >= 0 && at < 4800);
    }
    CHECK(stream.IsAttachedSound());  // prepared: it has not run
    stream.m_pSound->StartPrepared();
    Sleep(200);
    CHECK(stream.IsAttachedSound());
    stream.m_pSound->Pause(true, 0);
    Sleep(200);
    CHECK(stream.IsAttachedSound());
    stream.m_pSound->Pause(false, 0);
    Sleep(200);
    CHECK(!stream.IsAttachedSound());  // 0.3 s of play
    CHECK(gone.IsAttachedSound() && gone.m_pSound->IsPrepared());
    gone.m_pSound->StartPrepared();  // no file: over at once
    loop.m_pSound->Stop(20);           // 100 ms
    Sleep(40);
    CHECK(loop.IsAttachedSound());
    Sleep(120);
    CHECK(!loop.IsAttachedSound());
    CHECK(!gone.IsAttachedSound());
    CHECK(voices->GetActiveCount() == 0);

    // A held sound lasts while it is held.
    SoundHandle held;
    for (int i = 0; i < 20; i++) {
        player.HoldSound(&held, 0x01000001, nullptr, nullptr);
        Sleep(16);
    }
    CHECK(held.IsAttachedSound() && voices->GetActiveCount() == 1);
    Sleep(200);
    CHECK(!held.IsAttachedSound());

    // A detached sound plays on and frees itself; an actor starts through the player.
    SoundHandle handle;
    Sound3DActor actor(&player, nullptr);
    CHECK(actor.StartSound(&handle, 0x01000000, nullptr, nullptr) == 0);
    handle.DetachSound();
    CHECK(voices->GetActiveCount() == 1);
    Sleep(300);
    CHECK(voices->GetActiveCount() == 0);

    EffectDelay delay;
    CHECK(SoundSystem::AppendEffect(0, &delay, nullptr, 0) && delay.m_IsActive && !delay.SetChannelMode(EffectBase::ChannelMode_2Ch));
    SoundSystem::RemoveEffect(0, &delay);
    CHECK(!delay.m_IsActive && delay.IsRemovable());

    // Damaged archives are refused and never crash.
    for (size_t cut = 0; cut < bfsar.size(); cut += 7) {
        std::vector<uint8_t> broken(bfsar.data.begin(), bfsar.data.begin() + cut);
        broken.resize(bfsar.size(), 0xff);
        s_Files["contents:/sound/broken.bfsar"] = broken;
        FsSoundArchive b;
        if (b.Open("contents:/sound/broken.bfsar")) {
            std::vector<uint8_t> h(b.GetHeaderSize()), l(b.GetLabelStringDataSize());
            b.LoadHeader(h.data(), h.size());
            b.LoadLabelStringData(l.data(), l.size());
            SoundDataManager d;
            d.Initialize(&b, nullptr, 0);
            SoundArchivePlayer p;
            SoundArchivePlayer::InitializeParam ip;
            ip.soundArchive = &b;
            ip.soundDataManager = &d;
            p.Initialize(ip);
            for (uint32_t id = 0; id < 5; id++) {
                SoundHandle any;
                p.StartSound(&any, 0x01000000 + id, nullptr, nullptr);
                any.DetachSound();
            }
        }
    }
    CHECK(true);

    player.Finalize();
    SoundSystem::Finalize();
    frames = audio->GetFrameCount();
    Sleep(30);
    CHECK(audio->GetFrameCount() == frames);
}

static void TestOutputs() {
    using namespace nn::audio;
    AudioOut out{};
    nn::os::SystemEvent event;
    AudioOutParameter parameter;
    InitializeAudioOutParameter(&parameter);
    parameter.channelCount = 6;
    CHECK(OpenDefaultAudioOut(&out, &event, parameter).IsSuccess());
    static uint8_t samples[2][4096];
    AudioOutBuffer buffers[2];
    for (int i = 0; i < 2; i++) {
        SetAudioOutBufferInfo(&buffers[i], samples[i], 4096, 2880 * 10);  // 50 ms
        CHECK(AppendAudioOutBuffer(&out, &buffers[i]));
    }
    StartAudioOut(&out);
    CHECK(GetReleasedAudioOutBuffer(&out) == nullptr);
    Sleep(70);
    CHECK(GetReleasedAudioOutBuffer(&out) == &buffers[0]);
    CHECK(GetReleasedAudioOutBuffer(&out) == nullptr);
    CHECK(event.TryWait());
    StopAudioOut(&out);
    CHECK(GetReleasedAudioOutBuffer(&out) == &buffers[1]);
    CHECK(GetReleasedAudioOutBuffer(&out) == nullptr);
    CloseAudioOut(&out);

    AudioRendererConfig config;
    VoiceType voice;
    CHECK(AcquireVoiceSlot(&config, &voice, 48000, 1, SampleFormat_PcmInt16, 0, nullptr, 0));
    WaveBuffer wave = {};
    wave.endSampleOffset = 2400;  // 50 ms
    CHECK(AppendWaveBuffer(&voice, &wave));
    CHECK(GetReleasedWaveBuffer(&voice) == nullptr);
    Sleep(70);
    CHECK(GetVoicePlayedSampleCount(&voice) == 2400);
    CHECK(GetReleasedWaveBuffer(&voice) == &wave);
    CHECK(GetWaveBufferCount(&voice) == 0);
    ReleaseVoiceSlot(&config, &voice);
    CHECK(!IsVoiceValid(&voice));
}

// (the host's, which the sound layer calls in a test of the whole game)
void pce::testing::Say(const char*, const std::u16string&) {}

// The movie player's path with a film that can't be read: one video track, one output buffer marked as the end.
static void TestMovie() {
    using namespace movie;
    Extractor extractor(ContainerType_WebM, CacheSize_Default);
    int32_t count = 0;
    extractor.SetDataSource("x", 1);
    extractor.GetTrackCount(&count);
    CHECK(count == 1);
    MediaData data;
    CHECK(extractor.GetTrackConfiguration(0, &data) == 0);
    const char* mime = "";
    int32_t width = 0;
    CHECK(data.FindString("mime", &mime) && strstr(mime, "video/x-vnd.on2.vp9") != nullptr);
    CHECK(data.FindInt32("width", &width) && width > 0);
    Decoder decoder(DecoderType_VideoVp9, DecoderOutputFormat_VideoColorNv12, DecoderMode_Cpu, 16);
    nn::os::EventType events[4];
    for (auto& e : events) {
        nn::os::InitializeEvent(&e, false, nn::os::EventClearMode_ManualClear);
    }
    DecoderEvents decoderEvents = {&events[0], &events[1], &events[2], &events[3]};
    decoder.RegisterClientEvents(&decoderEvents);
    decoder.Configure(&data);
    for (int time = 0; time < 2; time++) {  // the second time as a restarted movie
        decoder.Start();
        CHECK(nn::os::TryWaitEvent(&events[1]) && !nn::os::TryWaitEvent(&events[0]));
        nn::os::ClearEvent(&events[1]);
        int32_t index, remaining;
        int64_t at;
        uint32_t flags = 0;
        CHECK(decoder.DequeueOutputBuffer(&index, &at, &flags, &remaining) == 0);
        CHECK(flags == BufferFlag_EndOfStream && remaining == 0);
        CHECK(decoder.DequeueOutputBuffer(&index, &at, &flags, &remaining) != 0);
        decoder.Flush();
    }
    Buffer owned(16);
    owned.SetInt64Data(7);
    Buffer copy(owned);
    CHECK(copy.Base() != owned.Base() && copy.Capacity() == 16 && copy.GetInt64Data() == 7);
    uint8_t raw[8];
    Buffer view(raw, 8);
    Buffer view2;
    view2 = view;
    CHECK(view2.Base() == raw && view2.Size() == 8 && view2.Offset() == 0);
}

// ---- JSON ----

using nn::nlib::msgpack::MpObject;
using nn::nlib::msgpack::MpObjectPtr;

static int s_Error;
static MpObjectPtr Parse(const std::string& text, size_t maxDepth = 16) {
    nn::nlib::MemoryInputStream stream(text.data(), text.size());
    nn::nlib::msgpack::JsonStreamParser parser;
    nn::nlib::msgpack::JsonStreamParserSettings settings = {};
    settings.max_array_size = 0x2000;
    settings.max_map_size = 0x8000;
    settings.token_buffer_size = 0x800;
    settings.max_depth = maxDepth;
    parser.Init(settings);
    parser.Open(&stream);
    MpObjectPtr result = nn::nlib::msgpack::JsonStreamParser::Parse(&parser, nullptr);
    s_Error = parser.m_Error;
    parser.Close();
    return result;
}

static void TestJson() {
    using nn::nlib::msgpack::Unbox;
    {
        // Followed by zeros and junk, as the save buffers are.
        std::string text = "{\"a\":1,\"b\":-2,\"c\":true,\"d\":false,\"e\":1.5,\"f\":\"h\\u00e9\\ud83d\\ude00\\n\","
                           "\"g\":[1,2,3],\"h\":{},\"i\":null,\"j\":18446744073709551615,"
                           "\"k\":-9223372036854775808,\"l\":18446744073709551616,\"m\":[]}";
        text += std::string(5, '\0') + "junk";
        MpObjectPtr root = Parse(text);
        CHECK(s_Error == 0 && root.get() != nullptr && root.get()->IsMap());
        MpObject* o = root.get();
        int v = 0;
        CHECK(Unbox(o->GetMapObject("a"), &v) == 0 && v == 1);
        CHECK(Unbox(o->GetMapObject("b"), &v) == 0 && v == -2);
        bool flag = false;
        Unbox(o->GetMapObject("c"), &flag);
        CHECK(flag);
        Unbox(o->GetMapObject("d"), &flag);
        CHECK(!flag);
        double d = 0;
        CHECK(Unbox(o->GetMapObject("e"), &d) == 0 && d == 1.5);
        MpObject* f = o->GetMapObject("f");
        CHECK(f->IsString() && std::string(nn::nlib::msgpack::GetString(f), nn::nlib::msgpack::GetSize(f)) ==
                                   "h\xc3\xa9\xf0\x9f\x98\x80\n");
        MpObject* g = o->GetMapObject("g");
        CHECK(g->IsArray() && g->m_Size == 3 && Unbox(&(*g->m_Via.array)[2], &v) == 0 && v == 3);
        CHECK(o->GetMapObject("h")->IsMap() && o->GetMapObject("h")->m_Via.map->size() == 0);
        CHECK(o->GetMapObject("i")->GetType() == 0);
        uint64_t u = 0;
        CHECK(Unbox(o->GetMapObject("j"), &u) == 0 && u == UINT64_MAX);
        int64_t s = 0;
        CHECK(nn::nlib::msgpack::UnboxSigned(o->GetMapObject("k"), &s) == 0 && s == INT64_MIN);
        CHECK(o->GetMapObject("l")->GetType() == MpObject::kDouble);
        CHECK(o->GetMapObject("missing") == nullptr);
        CHECK(std::string(nn::nlib::msgpack::GetString(&o->m_Via.map->At(2)->first)) == "c");
    }
    const char* bad[] = {"",          "{",        "[1,]",     "{\"a\":1,}", "{a:1}",  "01",     "1.",
                         "\"ab",      "\"\\x\"",  "\"\\ud800\"", "\"\\udc00\"", "[1 2]", "tru",  "-",
                         "{\"a\" 1}", "\"a\tb\"", "[\"x\",{\"y\":[\"z\",}]]", "1e999", "]", "{\"k\":\"v\","};
    for (const char* text : bad) {
        MpObjectPtr root = Parse(text);
        CHECK(s_Error != 0);
        CHECK(root.get() != nullptr && root.get()->GetType() == 0);
    }
    Parse(std::string(16, '[') + std::string(16, ']'));
    CHECK(s_Error == 0);
    Parse(std::string(17, '[') + std::string(17, ']'));
    CHECK(s_Error != 0);
    Parse(std::string(200000, '['), ~static_cast<size_t>(0));
    CHECK(s_Error != 0);

    // Writing, and reading it back.
    using nn::nlib::msgpack::JsonStreamGenerator;
    char buffer[512] = {};
    nn::nlib::MemoryOutputStream stream(buffer, sizeof(buffer));
    {
        JsonStreamGenerator g;
        nn::nlib::msgpack::JsonStreamGeneratorSettings settings = {0x100};
        g.Init(settings);
        g.Open(&stream);
        g.StartMap(0);
        g.Key("s").String("q\"\\\x01\xc3\xa9");
        g.Key("n").Int64(INT64_MIN);
        g.Key("u").Uint64(UINT64_MAX);
        g.Key("f").Float(2.0f);
        g.Key("g").Float(0.1f);
        g.Key("inf").Float(INFINITY);
        g.Key("a").StartArray(0).Int8(-1).Uint8(255).Boolean(true).StartMap(0).EndMap().EndArray();
        g.EndMap();
        CHECK(g.Flush() && g.GetErrorValue() == 0);
        CHECK(g.Close() == 0);
    }
    std::string text(buffer, stream.Pos());
    printf("written: %s\n", text.c_str());
    MpObjectPtr root = Parse(text);
    CHECK(s_Error == 0);
    MpObject* s = root.get()->GetMapObject("s");
    CHECK(std::string(nn::nlib::msgpack::GetString(s)) == "q\"\\\x01\xc3\xa9");
    float f = 0;
    CHECK(Unbox(root.get()->GetMapObject("f"), &f) == 0 && f == 2.0f);
    CHECK(Unbox(root.get()->GetMapObject("g"), &f) == 0 && f == 0.1f);
    CHECK(root.get()->GetMapObject("a")->m_Size == 4);
    {
        char small[8];
        nn::nlib::MemoryOutputStream out(small, sizeof(small));
        JsonStreamGenerator g;
        g.Init({0});
        g.Open(&out);
        g.StartArray(0).String("much too long").EndArray();
        CHECK(g.GetErrorValue() != 0 && out.Pos() <= sizeof(small));
    }
    {
        nn::nlib::MemoryOutputStream out(buffer, sizeof(buffer));
        JsonStreamGenerator g;
        g.Init({0});
        g.Open(&out);
        g.StartMap(0).Int32(1);  // a value without a key
        CHECK(g.GetErrorValue() != 0);
    }
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    TestJson();
    printf("json done\n");
    TestMovie();
    printf("movie done\n");
    TestOutputs();
    printf("outputs done\n");
    TestSounds();
    printf("%d checks, %d failures\n", s_Checks, s_Failures);
    return s_Failures != 0;
}
