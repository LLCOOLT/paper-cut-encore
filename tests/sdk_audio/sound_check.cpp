// Works on the player's own files (never copied into the repository): renders sounds by name to WAV files and checks what
// a program can check. usage: sound_check ROM COMMAND ...
//   render NAME SECONDS OUT.wav [key=value ...]   mixes a sound without the threads or a device; prints measurements
//       keys: pitch pan span volume lpf hpf fade stop pause resume offset
//   play NAME SECONDS             the real way: threads and the sound device; prints timing
//   waves                         reads every wave sound; compares each ADPCM loop with the history the file stores
//   streams [COUNT]               decodes streams; compares the decoder's state with the check value of each packet
//   loops [COUNT]                 plays streams through their loop and measures the join
//   effects                       sends an impulse or a tone through the effects; places; groups
//   damage FOLDER COUNT           reads damaged streams and waves
//   threads [SECONDS]             starts and stops sounds at random with all threads running
//   offsets                       where the loops of the streams join best
//   clock NAME SECONDS            how long a sound lasts by the game's clock, without an output
//   cost NAME COUNT               how long a block takes with COUNT such sounds
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <vector>

#include "audio/atk_internal.h"
#include "audio/mixer.h"
#include "nn/atk/atk_EffectDelay.h"
#include "nn/atk/atk_EffectI3dl2Reverb.h"
#include "nn/atk/atk_EffectLightLimiter.h"
#include "nn/atk/atk_SoundArchivePlayer.h"
#include "nn/audio/audio_Effect.h"
#include "nn/fs/fs_File.h"
#include "nn/fs/fs_Mount.h"
#include "nn/os/os_Thread.h"
#include "opus.h"
#include "os/internal.h"
#include "pce/audio.h"
#include "pce/files.h"
#include "snd/gogo_s.h"
#include "snd/proxy_mem_snd.h"
#include "snd/target/audio_system.h"

extern "C" [[noreturn]] void pce_missing(const char* what) {
    printf("pce_missing: %s\n", what);
    abort();
}

#ifdef STEP_CLOCK
namespace pce {
void UseStepClock();
void StepClock(int64_t nanoseconds);
}  // namespace pce
#endif

using pce::snd::BLOCK;
using pce::snd::CHANNELS;

static nn::atk::FsSoundArchive s_Archive;
static nn::atk::SoundDataManager s_Data;
static nn::atk::SoundArchivePlayer s_Player;
static nn::atk::SubMix* s_Mix;
static std::string s_Rom;

static double Seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static bool Open() {
    pce::files::SetRomDirectory(s_Rom);
    static char cache[0x1000];
    if (nn::fs::MountRom("contents", cache, sizeof(cache)).IsFailure() || !s_Archive.Open("contents:/sound/sound.bfsar")) {
        printf("cannot open the archive\n");
        return false;
    }
    void* header = malloc(s_Archive.GetHeaderSize());
    void* labels = malloc(s_Archive.GetLabelStringDataSize());
    if (!s_Archive.LoadHeader(header, s_Archive.GetHeaderSize()) ||
        !s_Archive.LoadLabelStringData(labels, s_Archive.GetLabelStringDataSize())) {
        printf("cannot read the archive\n");
        return false;
    }
    s_Data.Initialize(&s_Archive, nullptr, 0);
    nn::atk::SoundArchivePlayer::InitializeParam param;
    param.soundArchive = &s_Archive;
    param.soundDataManager = &s_Data;
    s_Player.Initialize(param);
    // As ProxySnd::SetupSubMix does it.
    s_Mix = static_cast<nn::atk::SubMix*>(calloc(1, sizeof(nn::atk::SubMix)));
    new (s_Mix) nn::atk::SubMix();
    nn::atk::OutputReceiver* final = snd::target::AudioSystem::GetInstance()->GetFinalMix();
    s_Mix->Initialize(6, 4, 1, 6, nullptr, 0);
    s_Mix->SetDestination(final);
    s_Mix->SetBusVolume(0, 1.0f);
    for (int bus = 0; bus < 6; bus++) {
        s_Mix->SetSend(bus, 0, 1.0f);
    }
    snd::target::AudioSystem::GetInstance()->SetOutputMode(2, 0);
    return true;
}

// The game's 3D engine works with this object of the game's.
namespace snd {
GogoS* g_GogoS;
}

// The game's way of loading a group (snd::Group::Update).
static void LoadGroup(const char* name) {
    std::string path = std::string("contents:/sound/userManagementFiles/") + name + ".bfgrp.bin";
    nn::fs::FileHandle file;
    int64_t size;
    if (nn::fs::OpenFile(&file, path.c_str(), 1).IsFailure()) {
        printf("no group %s\n", name);
        return;
    }
    nn::fs::GetFileSize(&size, file);
    uint8_t* data = static_cast<uint8_t*>(malloc(size));
    nn::fs::ReadFile(file, 0, data, size);
    nn::fs::CloseFile(file);
    uint32_t count;
    memcpy(&count, data, 4);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t item[2];
        memcpy(item, data + 4 + i * 8, 8);
        s_Data.SetFileAddressInGroupFile(data + item[0], item[1]);
    }
}

static const char* const GROUPS[] = {"GROUP_SE_Common", "GROUP_SE_EFF", "GROUP_SE_ENV", "GROUP_SE_ENV_aaa", "GROUP_SE_ENV_aji",
    "GROUP_SE_ENV_bom", "GROUP_SE_ENV_dou", "GROUP_SE_ENV_eki", "GROUP_SE_ENV_gon", "GROUP_SE_ENV_gor", "GROUP_SE_ENV_gra",
    "GROUP_SE_ENV_hei", "GROUP_SE_ENV_hom", "GROUP_SE_ENV_jin", "GROUP_SE_ENV_jon", "GROUP_SE_ENV_kpa", "GROUP_SE_ENV_las",
    "GROUP_SE_ENV_moo", "GROUP_SE_ENV_mri", "GROUP_SE_ENV_muj", "GROUP_SE_ENV_nok", "GROUP_SE_ENV_pik", "GROUP_SE_ENV_rsh",
    "GROUP_SE_ENV_tik", "GROUP_SE_ENV_tou", "GROUP_SE_ENV_usu", "GROUP_SE_ENV_win"};

static void WriteWav(const char* path, const std::vector<float>& frames) {
    FILE* f = fopen(path, "wb");
    if (f == nullptr) {
        printf("cannot write %s\n", path);
        return;
    }
    uint32_t bytes = static_cast<uint32_t>(frames.size() * 4);
    uint32_t head[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 3 | CHANNELS << 16, 48000,
                         48000 * CHANNELS * 4, CHANNELS * 4 | 32 << 16, 0x61746164, bytes};
    fwrite(head, 1, sizeof(head), f);
    fwrite(frames.data(), 4, frames.size(), f);
    fclose(f);
}

// Loudness, peaks, the largest step from sample to sample.
static void Measure(const std::vector<float>& x) {
    double square[CHANNELS] = {}, peak[CHANNELS] = {}, step = 0;
    size_t bad = 0, over = 0, stepAt = 0, count = x.size() / CHANNELS;
    for (size_t i = 0; i < count; i++) {
        for (int c = 0; c < CHANNELS; c++) {
            double v = x[i * CHANNELS + c];
            bad += v != v;
            over += fabs(v) > 1.0;
            square[c] += v * v;
            peak[c] = std::max(peak[c], fabs(v));
            if (i > 0 && fabs(v - x[(i - 1) * CHANNELS + c]) > step) {
                step = fabs(v - x[(i - 1) * CHANNELS + c]);
                stepAt = i;
            }
        }
    }
    printf("  %.3f s, NaN %zu, over full scale %zu, largest step %.3f at %.3f s\n  rms dB / peak:", count / 48000.0, bad,
           over, step, stepAt / 48000.0);
    for (int c = 0; c < CHANNELS; c++) {
        printf(" %.1f/%.3f", 10 * log10(square[c] / (count ? count : 1) + 1e-20), peak[c]);
    }
    printf("\n");
}

static double Value(int argc, char** argv, const char* key, double otherwise) {
    for (int i = 0; i < argc; i++) {
        const char* at = strchr(argv[i], '=');
        if (at != nullptr && strlen(key) == static_cast<size_t>(at - argv[i]) && strncmp(argv[i], key, at - argv[i]) == 0) {
            return atof(at + 1);
        }
    }
    return otherwise;
}

// The start info of the game as far as we read it.
struct StartInfo {
    uint32_t flags;
    int32_t offsetType, offset, player;
    uint8_t rest[0x170];
};

static std::vector<float> Render(uint32_t id, double seconds, int argc, char** argv, double* length) {
    nn::atk::SoundHandle handle;
    StartInfo start = {};
    double offset = Value(argc, argv, "offset", 0);
    if (offset > 0) {
        start.flags = 1;
        start.offset = static_cast<int32_t>(offset);
    }
    int32_t result = s_Player.PrepareSound(&handle, id, nullptr, reinterpret_cast<nn::atk::SoundStartable::StartInfo*>(&start));
    std::vector<float> out;
    if (result != 0 || handle.m_pSound == nullptr) {
        printf("  start failed: %d\n", result);
        return out;
    }
    pce::snd::PumpReaders();
    if (!handle.m_pSound->IsPrepared()) {
        printf("  not prepared\n");
    }
    handle.SetPitch(static_cast<float>(Value(argc, argv, "pitch", 1)));
    handle.SetPan(static_cast<float>(Value(argc, argv, "pan", 0)));
    handle.SetSurroundPan(static_cast<float>(Value(argc, argv, "span", 0)));
    handle.SetVolume(static_cast<float>(Value(argc, argv, "volume", 1)));
    handle.SetLpfFreq(static_cast<float>(-Value(argc, argv, "lpf", 0)));
    double hpf = Value(argc, argv, "hpf", 0);
    if (hpf > 0) {
        handle.SetBiquadFilter(2, static_cast<float>(hpf));
    }
    handle.m_pSound->StartPrepared();
    double fade = Value(argc, argv, "fade", 0) * 200;
    int stop = static_cast<int>(Value(argc, argv, "stop", -1) * 200);
    int pause = static_cast<int>(Value(argc, argv, "pause", -1) * 200);
    int resume = static_cast<int>(Value(argc, argv, "resume", -1) * 200);
    int blocks = static_cast<int>(seconds * 200);
    out.resize(static_cast<size_t>(blocks) * BLOCK * CHANNELS);
    *length = seconds;
    for (int b = 0; b < blocks; b++) {
        pce::snd::PumpReaders();
        if (handle.m_pSound != nullptr) {
            if (b == stop) handle.m_pSound->Stop(static_cast<int>(fade));
            if (b == pause) handle.m_pSound->Pause(true, static_cast<int>(fade));
            if (b == resume) handle.m_pSound->Pause(false, static_cast<int>(fade));
        }
        bool was = handle.m_pSound != nullptr;
        pce::snd::RenderBlock(&out[static_cast<size_t>(b) * BLOCK * CHANNELS]);
        if (was && handle.m_pSound == nullptr) {
            *length = (b + 1) * 0.005;
        }
    }
    if (handle.m_pSound != nullptr) {
        handle.m_pSound->Stop(0);
        std::vector<float> rest(BLOCK * CHANNELS);
        pce::snd::RenderBlock(rest.data());
        pce::snd::PumpReaders();
    }
    return out;
}

static int CheckWaves() {
    int count = 0, missing = 0, loops = 0, exact = 0, headerSame = 0, aligned = 0;
    double seconds = 0;
    std::map<std::string, int> kinds;
    int worst = 0;
    pce::snd::SoundEntry entry;
    for (uint32_t i = 0; pce::snd::ReadSound(&s_Archive, 0x01000000 + i, &entry); i++) {
        if (entry.kind != pce::snd::Kind_Wave) {
            continue;
        }
        count++;
        pce::snd::WaveData wave;
        pce::snd::LoadedWave* loaded = nullptr;
        if (!pce::snd::FindLoadedWave(&s_Archive, &s_Data, entry, &wave)) {
            loaded = pce::snd::LoadWave(&s_Archive, entry, [](uint64_t) -> pce::snd::LoadedWave* { return nullptr; });
            if (loaded == nullptr) {
                missing++;
                if (missing <= 10) printf("  no wave: %s\n", s_Archive.GetItemLabel(0x01000000 + i));
                continue;
            }
            wave = loaded->wave;
        }
        seconds += static_cast<double>(wave.info.frames) / wave.info.sampleRate;
        char kind[64];
        snprintf(kind, sizeof(kind), "codec %d, %d Hz, %d channels, %s", wave.codec, wave.info.sampleRate, wave.channels,
                 loaded != nullptr ? "archive" : "group");
        kinds[kind]++;
        if (wave.info.loop) {
            loops++;
            aligned += wave.info.loopStart % 14 == 0;
            pce::snd::WaveReader reader;
            reader.Start(wave);
            wave.info.loop = false;
            reader.wave.info.loop = false;
            reader.Skip(wave.info.loopStart);
            bool same = true, header = true;
            for (int c = 0; c < wave.channels; c++) {
                const auto& a = wave.channel[c].adpcm;
                int d = std::max(abs(reader.history[c].last - a.loopHistory[0]), abs(reader.history[c].before - a.loopHistory[1]));
                worst = std::max(worst, d);
                same &= d == 0;
                // The header that is in force at the loop's start.
                header &= wave.channel[c].samples[wave.info.loopStart / 14 * 8] == (a.loopHeader & 0xff);
            }
            exact += same;
            headerSame += header;
        }
        if (loaded != nullptr) {
            free(loaded->data);
            free(loaded);
        }
    }
    printf("%d wave sounds, %d without a wave, %.0f s of sound\n", count, missing, seconds);
    for (auto& k : kinds) printf("  %5d  %s\n", k.second, k.first.c_str());
    printf("%d loops (%d begin on a frame of 14): decoded history equals the stored one in %d, header in %d; largest difference %d\n",
           loops, aligned, exact, headerSame, worst);
    return missing;
}

static std::vector<uint8_t> ReadWhole(const std::string& path) {
    std::vector<uint8_t> data;
    nn::fs::FileHandle file;
    int64_t size = 0;
    if (nn::fs::OpenFile(&file, path.c_str(), 1).IsSuccess()) {
        nn::fs::GetFileSize(&size, file);
        data.resize(size);
        nn::fs::ReadFile(file, 0, data.data(), size);
        nn::fs::CloseFile(file);
    }
    return data;
}

// The path of a stream, as the game makes it for those that lie in folders named after the parts of their name.
static std::string StreamPath(const pce::snd::SoundEntry& entry) {
    std::string path;
    pce::snd::GetStreamPath(&s_Archive, entry, &path);
    if (entry.userParam != 0) {
        size_t at = path.find("stream/") + 7;
        std::string name = path.substr(at), folders;
        size_t from = 0;
        for (uint32_t i = 0; i < (entry.userParam & 7); i++) {
            size_t to = name.find('_', from);
            folders += name.substr(from, to - from) + "/";
            from = to + 1;
        }
        path = path.substr(0, at) + folders + name;
    }
    return path;
}

static int CheckStreams(int limit) {
    int count = 0, bad = 0, shortLoops = 0;
    uint64_t packets = 0, wrong = 0;
    pce::snd::SoundEntry entry;
    double began = Seconds(), decoded = 0;
    for (uint32_t i = 0; count < limit && pce::snd::ReadSound(&s_Archive, 0x01000000 + i, &entry); i++) {
        if (entry.kind != pce::snd::Kind_Stream) {
            continue;
        }
        count++;
        std::vector<uint8_t> file = ReadWhole(StreamPath(entry));
        pce::snd::OpusFile opus;
        if (!pce::snd::ReadOpusFile(pce::snd::Source::Memory(file.data(), file.size()), &opus)) {
            printf("  cannot read %s\n", StreamPath(entry).c_str());
            bad++;
            continue;
        }
        int error;
        OpusDecoder* decoder = opus_decoder_create(48000, opus.channels, &error);
        static float pcm[5760 * 2];
        int64_t frames = 0;
        for (uint64_t at = opus.packets; at + 8 <= opus.end;) {
            const uint8_t* b = &file[at];
            uint32_t size = b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
            uint32_t range = b[4] << 24 | b[5] << 16 | b[6] << 8 | b[7], got = 0;
            int n = opus_decode_float(decoder, b + 8, size, pcm, 5760, 0);
            opus_decoder_ctl(decoder, OPUS_GET_FINAL_RANGE(&got));
            wrong += n != 960 || got != range;
            packets++;
            frames += n > 0 ? n : 0;
            at += 8 + size;
        }
        opus_decoder_destroy(decoder);
        decoded += frames / 48000.0;
        if (entry.streamLoop && frames - opus.preSkip < entry.streamLoopEnd) {
            shortLoops++;
            printf("  %s: loop end %u, but %lld frames\n", s_Archive.GetItemLabel(0x01000000 + i), entry.streamLoopEnd,
                   static_cast<long long>(frames - opus.preSkip));
        }
    }
    printf("%d streams, %d unreadable, %llu packets, %llu whose check value differs, %d with a loop past the end; "
           "%.0f s of sound in %.1f s\n", count, bad, static_cast<unsigned long long>(packets),
           static_cast<unsigned long long>(wrong), shortLoops, decoded, Seconds() - began);
    return bad + static_cast<int>(wrong) + shortLoops;
}

// Plays each looped stream over its join and compares it there with what comes right after the loop's start the first
// time, and the step at the join with the steps around it.
static int CheckLoops(int limit) {
    int count = 0, rough = 0;
    pce::snd::SoundEntry entry;
    std::vector<float> l(1 << 16), r(1 << 16);
    float* out[2] = {l.data(), r.data()};
    for (uint32_t i = 0; count < limit && pce::snd::ReadSound(&s_Archive, 0x01000000 + i, &entry); i++) {
        if (entry.kind != pce::snd::Kind_Stream || !entry.streamLoop) {
            continue;
        }
        count++;
        std::string path = StreamPath(entry);
        const int AROUND = 4800;
        auto read = [&](int64_t from, int frames, std::vector<float>* to) {
            int s = pce::snd::OpenStream({path.c_str(), true, entry.streamLoopStart, entry.streamLoopEnd, from});
            bool ended = false;
            to->clear();
            while (static_cast<int>(to->size()) < frames && !ended) {
                pce::snd::PumpReaders();
                int n = pce::snd::ReadStream(s, out, std::min<int>(frames - to->size(), 4096), &ended);
                to->insert(to->end(), l.begin(), l.begin() + n);
            }
            pce::snd::CloseStream(s);
            pce::snd::PumpReaders();
        };
        std::vector<float> join, start;
        read(entry.streamLoopEnd - AROUND, 2 * AROUND, &join);
        read(entry.streamLoopStart, AROUND, &start);
        if (join.size() < 2 * AROUND || start.size() < AROUND) {
            printf("  %s: too short\n", s_Archive.GetItemLabel(0x01000000 + i));
            rough++;
            continue;
        }
        double error = 0, power = 1e-12, steps = 1e-9;
        for (int k = 0; k < AROUND; k++) {
            double d = join[AROUND + k] - start[k];
            error += d * d;
            power += start[k] * start[k];
        }
        for (int k = -480; k < 480; k++) {
            if (k != 0) steps = std::max(steps, fabs(static_cast<double>(join[AROUND + k] - join[AROUND + k - 1])));
        }
        double step = fabs(join[AROUND] - join[AROUND - 1]);
        bool isRough = step > steps && step > 0.01;
        rough += isRough;
        if (isRough || count <= 5) {
            printf("  %-40s step at the join %.4f, largest within 10 ms %.4f, difference from the first pass %.1f dB\n",
                   s_Archive.GetItemLabel(0x01000000 + i), step, steps, 10 * log10(error / power + 1e-20));
        }
    }
    printf("%d loops, %d with a step at the join larger than any near it\n", count, rough);
    return rough;
}

// Where the loops join best: the mean step at the join, over the steps near it, if every loop is moved by some frames.
// Without the frames the encoder put in front the best place is 0.
static int CheckOffsets() {
    const int RANGE = 400;
    std::vector<double> sum(2 * RANGE + 1);
    std::map<long long, int> rest, lags;
    int count = 0;
    pce::snd::SoundEntry entry;
    std::vector<float> l(1 << 16), r(1 << 16);
    float* out[2] = {l.data(), r.data()};
    for (uint32_t i = 0; pce::snd::ReadSound(&s_Archive, 0x01000000 + i, &entry); i++) {
        if (entry.kind != pce::snd::Kind_Stream || !entry.streamLoop) {
            continue;
        }
        std::string path = StreamPath(entry);
        auto read = [&](int64_t from, int frames) {
            std::vector<float> to;
            int s = pce::snd::OpenStream({path.c_str(), false, 0, 0, from});
            bool ended = false;
            while (static_cast<int>(to.size()) < frames && !ended) {
                pce::snd::PumpReaders();
                int n = pce::snd::ReadStream(s, out, std::min<int>(frames - to.size(), 4096), &ended);
                to.insert(to.end(), l.begin(), l.begin() + n);
            }
            pce::snd::CloseStream(s);
            pce::snd::PumpReaders();
            return to;
        };
        if (entry.streamLoopStart < 2 * RANGE) {
            continue;
        }
        std::vector<float> end = read(entry.streamLoopEnd - 2 * RANGE, 8 * RANGE + 4000);
        std::vector<float> start = read(entry.streamLoopStart - 2 * RANGE, 8 * RANGE);
        rest[static_cast<long long>(end.size()) - 2 * RANGE]++;
        // The file goes on after the loop's end with what follows its start: how well, and moved by how much?
        double best = -1;
        int bestAt = 0;
        for (int d = -RANGE; d <= RANGE; d++) {
            double ab = 0, aa = 1e-9, bb = 1e-9;
            for (int k = 0; k < RANGE; k++) {
                double a = end[2 * RANGE + k + 100], b = start[2 * RANGE + k + 100 + d];
                ab += a * b, aa += a * a, bb += b * b;
            }
            if (ab / sqrt(aa * bb) > best) best = ab / sqrt(aa * bb), bestAt = d;
        }
        if (best > 0.9) lags[bestAt]++; else lags[9999]++;
        end.resize(4 * RANGE);
        double mean = 1e-6;
        for (int k = 1; k < 2 * RANGE; k++) mean += fabs(start[k] - start[k - 1]) / (2 * RANGE);
        if (mean < 1e-4) {
            continue;
        }
        count++;
        for (int d = -RANGE; d <= RANGE; d++) {
            // The line through the last two samples, against the first one.
            double expected = 2 * end[2 * RANGE + d - 1] - end[2 * RANGE + d - 2];
            sum[d + RANGE] += std::min(10.0, fabs(start[2 * RANGE + d] - expected) / mean);
        }
    }
    std::vector<int> order;
    for (int d = -RANGE; d <= RANGE; d++) order.push_back(d);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return sum[a + RANGE] < sum[b + RANGE]; });
    printf("%d loops; best places:", count);
    for (int k = 0; k < 12; k++) printf(" %d (%.3f)", order[k], sum[order[k] + RANGE] / count);
    printf("; at 0 %.3f, at -120 %.3f, at 120 %.3f\nframes after the loop:", sum[RANGE] / count, sum[RANGE - 120] / count, sum[RANGE + 120] / count);
    printf("\nshift of what follows the end against what follows the start (9999: unlike):");
    for (auto& k : lags) if (k.second > 1) printf(" %lld:%d", k.first, k.second);
    printf("\n");
    for (int d = -12; d <= 24; d++) printf(" %d:%.2f", d, sum[d + RANGE] / count);
    int shown = 0;
    for (auto& k : rest) if (shown++ < 12) printf(" %lld:%d", k.first, k.second);
    printf("\n");
    return 0;
}

// An impulse through each effect, on the way it takes in the game: an effect of nn::atk on a bus of the sub mix.
static double Impulse(nn::atk::EffectBase* effect, double seconds, std::vector<float>* out) {
    std::vector<uint8_t> memory(effect->GetRequiredMemSize() + 16);
    if (!s_Mix->AppendEffect(effect, 1, memory.data(), memory.size())) {
        printf("  not appended\n");
        return 0;
    }
    int blocks = static_cast<int>(seconds * 200);
    out->assign(blocks * BLOCK, 0.0f);
    double energy = 0;
    float samples[CHANNELS][BLOCK];
    for (int b = 0; b < blocks; b++) {
        memset(samples, 0, sizeof(samples));
        if (b == 0) {
            samples[0][0] = 1.0f;
        }
        pce::snd::RunEffects(s_Mix, 1, samples, 4);
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i < BLOCK; i++) {
                energy += samples[c][i] * samples[c][i];
                (*out)[b * BLOCK + i] += samples[c][i] * samples[c][i];
            }
        }
    }
    s_Mix->RemoveEffect(effect, 1);
    return energy;
}

// The time the power that is still to come takes to fall by 60 dB, from the slope between -5 and -35 dB.
static double DecayTime(const std::vector<float>& power) {
    double rest = 0;
    for (float p : power) rest += p;
    double whole = rest, first = 0, last = 0;
    for (size_t i = 0; i < power.size(); i++) {
        rest -= power[i];
        double level = 10 * log10(rest / whole + 1e-20);
        if (first == 0 && level < -5) first = i;
        if (last == 0 && level < -35) last = i;
    }
    return (last - first) / 48000 * 2;
}

static int CheckEffects() {
    int bad = 0;
    std::vector<float> power;
    for (int ms : {500, 1500, 4000}) {
        nn::atk::EffectI3dl2Reverb reverb;
        reverb.SetChannelMode(nn::atk::EffectBase::ChannelMode_4Ch);
        reverb.SetRoomGain(-1800);
        reverb.SetRoomHfGain(0);
        reverb.SetReflectionsGain(-4000);
        reverb.SetReflectionDelayTime(nn::TimeSpan::FromMilliSeconds(50));
        reverb.SetReverbGain(400);
        reverb.SetLateReverbDelayTime(nn::TimeSpan::FromMilliSeconds(0));
        reverb.SetLateReverbDecayTime(nn::TimeSpan::FromMilliSeconds(ms));
        reverb.SetLateReverbHfDecayRatio(1);
        reverb.SetLateReverbDensity(40);
        double energy = 10 * log10(Impulse(&reverb, ms / 1000.0 * 1.5 + 0.5, &power));
        size_t first = 0;
        while (first < power.size() && power[first] < 1e-9) first++;
        double time = DecayTime(power);
        bool ok = fabs(energy + 14) < 1.5 && fabs(time * 1000 / ms - 1) < 0.15;
        bad += !ok;
        printf("%s I3DL2 reverb, %d ms, -14 dB: decays in %.0f ms, %.1f dB, begins after %.1f ms\n", ok ? "ok  " : "FAIL",
               ms, time * 1000, energy, first / 48.0);
    }
    {
        nn::atk::EffectDelay delay;
        delay.SetChannelMode(nn::atk::EffectBase::ChannelMode_4Ch);
        delay.SetDelayTimeMax(nn::TimeSpan::FromMilliSeconds(250));
        delay.SetDelayTime(nn::TimeSpan::FromMilliSeconds(100));
        delay.SetFeedbackGain(0.5f);
        Impulse(&delay, 0.45, &power);
        double a = sqrt(power[4800]), b = sqrt(power[9600]), c = sqrt(power[14400]);
        bool ok = fabs(a - 1) < 0.001 && fabs(b - 0.5) < 0.001 && fabs(c - 0.25) < 0.001;
        bad += !ok;
        printf("%s delay of 100 ms, half back: echoes %.3f %.3f %.3f\n", ok ? "ok  " : "FAIL", a, b, c);
    }
    {
        nn::atk::EffectLightLimiter limiter;
        limiter.SetChannelMode(nn::atk::EffectBase::ChannelMode_4Ch);
        limiter.SetThreshold(0.5f);
        limiter.SetAttackTime(nn::TimeSpan::FromMilliSeconds(5));
        limiter.SetLookAheadTime(nn::TimeSpan::FromMilliSeconds(5));
        limiter.SetReleaseTime(nn::TimeSpan::FromMilliSeconds(100));
        std::vector<uint8_t> memory(limiter.GetRequiredMemSize());
        s_Mix->AppendEffect(&limiter, 1, memory.data(), memory.size());
        float quiet = 0, loud = 0, samples[CHANNELS][BLOCK];
        for (int b = 0; b < 200; b++) {
            for (int i = 0; i < BLOCK; i++) {
                float x = sinf((b * BLOCK + i) * 0.05f) * (b < 100 ? 0.3f : 2.0f);
                for (int c = 0; c < 4; c++) samples[c][i] = x;
            }
            pce::snd::RunEffects(s_Mix, 1, samples, 4);
            for (int i = 0; i < BLOCK; i++) {
                float& peak = b < 100 ? quiet : loud;
                peak = std::max(peak, fabsf(samples[0][i]));
            }
        }
        s_Mix->RemoveEffect(&limiter, 1);
        bool ok = fabsf(quiet - 0.3f) < 0.001f && loud <= 0.5001f && loud > 0.45f;
        bad += !ok;
        printf("%s limiter at 0.5: a tone of 0.3 comes out at %.3f, one of 2.0 at %.3f\n", ok ? "ok  " : "FAIL", quiet, loud);
    }
    {
        // One of the game's kind: it works on whole numbers and calls nn::audio.
        struct Aux : nn::atk::EffectAux {
            void UpdateSamples(int32_t* samples, const UpdateSamplesArg& arg) override {
                nn::audio::ProcessAuxDelay(&delay, samples, samples, arg.sampleCountPerAudioFrame);
            }
            nn::audio::AuxDelayType delay;
        } aux;
        nn::TimeSpan time = nn::TimeSpan::FromMilliSeconds(100);
        std::vector<uint8_t> memory(nn::audio::GetRequiredBufferSizeForAuxDelay(time, 48000, 6)), work(0x4000);
        nn::audio::InitializeAuxDelay(&aux.delay, memory.data(), memory.size(), time, 48000, 6);
        nn::audio::DelayParameterSet settings = {time, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f};
        nn::audio::SetAuxDelayParameters(&aux.delay, &settings);
        aux.SetAudioFrameCount(6);
        aux.SetChannelCount(6);
        s_Mix->AppendEffect(&aux, 1, work.data(), work.size());
        float echo[2][2] = {}, samples[CHANNELS][BLOCK];
        for (int b = 0; b <= 40; b++) {
            memset(samples, 0, sizeof(samples));
            samples[0][0] = b == 0 ? 0.5f : 0.0f;
            pce::snd::RunEffects(s_Mix, 1, samples, 4);
            if (b == 20 || b == 40) {
                echo[b / 20 - 1][0] = samples[0][0];
                echo[b / 20 - 1][1] = samples[1][0];
            }
        }
        s_Mix->RemoveEffect(&aux, 1);
        bool ok = fabsf(echo[0][0] - 0.5f) < 1e-3f && fabsf(echo[1][1] - 0.25f) < 1e-3f && echo[0][1] == 0 && echo[1][0] == 0;
        bad += !ok;
        printf("%s the game's delay, all to the other side: left %.3f, then right %.3f\n", ok ? "ok  " : "FAIL", echo[0][0], echo[1][1]);
    }
    return bad;
}

// Sounds started, changed and stopped at random with all threads running, against an output without a device.
static int CheckThreads(double seconds) {
    struct Paced : pce::audio::Output {
        bool WaitForRoom(int) override {
            nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(1));
            return true;
        }
        void Write(const float* samples) override {
            blocks++;
            for (int i = 0; i < BLOCK * CHANNELS; i++) bad += !(fabsf(samples[i]) < 1000);
        }
        int blocks = 0, bad = 0;
    };
    static Paced output;
    pce::audio::SetOutput(&output);
    nn::atk::SoundSystem::SoundSystemParam param;
    nn::atk::SoundSystem::Initialize(param, {});
    static nn::atk::SoundHandle handles[60];
    double end = Seconds() + seconds;
    int started = 0;
    srand(2);
    while (Seconds() < end) {
        nn::atk::SoundHandle& handle = handles[rand() % 60];
        {
            nn::atk::SoundThreadLock lock;
            if (handle.m_pSound == nullptr) {
                s_Player.PrepareSound(&handle, 0x01000000 + rand() % 10256, nullptr, nullptr);
                started += handle.m_pSound != nullptr;
            } else if (handle.m_pSound->IsPrepared()) {
                handle.m_pSound->StartPrepared();
                handle.SetPitch(0.5f + rand() % 100 * 0.02f);
                handle.SetPan(rand() % 100 * 0.02f - 1);
                switch (rand() % 8) {
                case 0: handle.m_pSound->Stop(rand() % 20); break;
                case 1: handle.m_pSound->Pause(rand() % 2 == 0, rand() % 20); break;
                case 2: handle.DetachSound(); break;
                case 3: handle.m_pSound->SetSend(1 + rand() % 4, 0.5f); break;
                }
            }
        }
        if (rand() % 4 == 0) nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(1));
    }
    nn::atk::SoundSystem::Finalize();
    printf("%s %d sounds started at random in %.0f s, %d blocks, %d bad samples, %u late streams\n",
           output.bad == 0 ? "ok  " : "FAIL", started, seconds, output.blocks, output.bad, pce::snd::GetStreamUnderruns());
    return output.bad != 0;
}

// A sound at places around the listener, through the game's own 3D engine.
static int CheckPlaces(uint32_t id) {
    snd::g_GogoS = static_cast<snd::GogoS*>(calloc(1, sizeof(snd::GogoS)));
    static nn::atk::Sound3DManager manager;
    static nn::atk::Sound3DListener listener;
    static snd::Sound3DEngineGogoS engine;
    manager.SetEngine(&engine);
    manager.AddListener(&listener);
    listener.m_OutputTypeFlags = 1;
    listener.SetInteriorSize(50);
    listener.SetMaxVolumeDistance(100);
    listener.SetUnitDistance(200);
    // At (1000, 0, 0), looking along -z.
    float matrix[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {-1000, 0, 0, 1}};
    listener.SetMatrix(matrix);
    struct Place {
        const char* name;
        float x, z;
        double left, right, rearLeft, rearRight;  // decibels against the sound in the middle; -99: silent
    };
    const Place places[] = {
        {"in the middle", 0, 0, 0, 0, -99, -99},        {"100 in front", 0, -100, 0, 0, -99, -99},
        {"300 in front", 0, -300, -6, -6, -99, -99},    {"500 in front", 0, -500, -12, -12, -99, -99},
        {"100 to the right", 100, 0, -99, 3, -99, -99}, {"100 to the left", -100, 0, 3, -99, -99, -99},
        {"100 behind", 0, 100, -99, -99, 0, 0},
    };
    int bad = 0;
    double middle = 0;
    for (const Place& place : places) {
        nn::atk::Sound3DActor actor(&s_Player, &manager);
        float position[3] = {1000 + place.x, 0, place.z};
        memcpy(&actor.m_Position, position, sizeof(position));
        nn::atk::SoundHandle handle;
        actor.StartSound(&handle, id, nullptr, nullptr);
        std::vector<float> block(BLOCK * CHANNELS);
        double power[4] = {};
        for (int b = 0; b < 60; b++) {
            pce::snd::PumpReaders();
            s_Player.Update();
            pce::snd::RenderBlock(block.data());
            for (int i = 0; i < BLOCK * CHANNELS; i++) {
                if (i % CHANNELS < 4) power[i % CHANNELS] += block[i] * block[i];
            }
        }
        if (middle == 0) middle = power[0];
        double level[4], wanted[4] = {place.left, place.right, place.rearLeft, place.rearRight};
        bool ok = true;
        for (int c = 0; c < 4; c++) {
            level[c] = std::max(-99.0, 10 * log10(power[c] / middle + 1e-20));
            ok &= wanted[c] == -99 ? level[c] < -60 : fabs(level[c] - wanted[c]) < 0.2;
        }
        bad += !ok;
        printf("%s %-17s front %6.1f %6.1f  rear %6.1f %6.1f dB\n", ok ? "ok  " : "FAIL", place.name, level[0], level[1],
               level[2], level[3]);
        if (handle.m_pSound != nullptr) handle.m_pSound->Stop(0);
        handle.DetachSound();
        pce::snd::RenderBlock(block.data());
    }
    return bad;
}

// The game frees a group's memory right after it has told us: sounds from it must be gone by then.
static int CheckGroups() {
    std::vector<uint8_t> file = ReadWhole("contents:/sound/userManagementFiles/GROUP_SE_Common.bfgrp.bin");
    uint8_t* memory = static_cast<uint8_t*>(malloc(file.size()));
    memcpy(memory, file.data(), file.size());
    uint32_t count;
    memcpy(&count, memory, 4);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t item[2];
        memcpy(item, memory + 4 + i * 8, 8);
        s_Data.SetFileAddressInGroupFile(memory + item[0], item[1]);
    }
    nn::atk::SoundHandle handles[8];
    int playing = 0;
    pce::snd::SoundEntry entry;
    for (uint32_t i = 0; playing < 8 && pce::snd::ReadSound(&s_Archive, 0x01000000 + i, &entry); i++) {
        pce::snd::WaveData wave;
        if (entry.kind == pce::snd::Kind_Wave && pce::snd::FindLoadedWave(&s_Archive, &s_Data, entry, &wave)) {
            s_Player.PrepareSound(&handles[playing], 0x01000000 + i, nullptr, nullptr);
            handles[playing].m_pSound->StartPrepared();
            playing++;
        }
    }
    std::vector<float> block(BLOCK * CHANNELS);
    pce::snd::RenderBlock(block.data());
    s_Data.ClearFileAddressInGroupFile(memory, file.size());
    free(memory);
    int left = 0;
    for (auto& handle : handles) left += handle.m_pSound != nullptr;
    for (int b = 0; b < 20; b++) pce::snd::RenderBlock(block.data());
    printf("%s %d sounds from a group's memory, %d left after the group went\n", playing > 0 && left == 0 ? "ok  " : "FAIL",
           playing, left);
    return playing == 0 || left != 0;
}

// Streams and waves with random bytes changed or cut short. It is enough that nothing crashes or hangs and that no NaN
// comes out. The damaged stream is written to FOLDER.
static int CheckDamage(const char* folder, int rounds) {
    std::vector<uint8_t> stream = ReadWhole("contents:/sound/stream/BGM_SYS_Title_Intro_NotJP_opus.opus");
    if (stream.empty()) {
        printf("no stream to damage\n");
        return 1;
    }
    stream.resize(std::min<size_t>(stream.size(), 200000));
    srand(1);
    std::string host = std::string(folder) + "/x.opus";
    pce::files::SetRomRedirect([host](const std::string& path, std::string* to) {
        *to = host;
        return path == "x.opus";
    });
    std::vector<float> l(4096), r(4096);
    float* out[2] = {l.data(), r.data()};
    int bad = 0, nan = 0;
    auto damage = [](std::vector<uint8_t>* data) {
        for (int k = rand() % 20; k >= 0; k--) {
            size_t range = rand() % 3 == 0 ? std::min<size_t>(data->size(), 0x100) : data->size();
            (*data)[(static_cast<size_t>(rand()) << 15 | rand()) % range] = static_cast<uint8_t>(rand());
        }
        if (rand() % 4 == 0) data->resize((static_cast<size_t>(rand()) << 15 | rand()) % data->size() + 1);
    };
    for (int i = 0; i < rounds; i++) {
        std::vector<uint8_t> copy = stream;
        damage(&copy);
        FILE* f = fopen(host.c_str(), "wb");
        if (f == nullptr) {
            printf("cannot write to %s\n", folder);
            return 1;
        }
        fwrite(copy.data(), 1, copy.size(), f);
        fclose(f);
        int64_t start = rand() % 40000;
        int s = pce::snd::OpenStream({"contents:/x.opus", rand() % 2 == 0, start, start + 1 + rand() % 200000, rand() % 3 * 20000});
        bool ended = false;
        for (int k = 0; k < 150 && !ended; k++) {
            pce::snd::PumpReaders();
            int n = pce::snd::ReadStream(s, out, 4096, &ended);
            for (int c = 0; c < n; c++) nan += !(fabsf(l[c]) < 1e6f);
        }
        bad += pce::snd::IsStreamBad(s);
        pce::snd::CloseStream(s);
        pce::snd::PumpReaders();
    }
    printf("%d damaged streams, %d refused, %d samples that are no numbers\n", rounds, bad, nan);
    pce::files::SetRomRedirect({});
    int refused = 0, waves = 0;
    pce::snd::SoundEntry entry;
    for (uint32_t i = 0; waves < rounds && pce::snd::ReadSound(&s_Archive, 0x01000000 + i, &entry); i += 7) {
        pce::snd::LoadedWave* wave = entry.kind != pce::snd::Kind_Wave ? nullptr
            : pce::snd::LoadWave(&s_Archive, entry, [](uint64_t) -> pce::snd::LoadedWave* { return nullptr; });
        if (wave == nullptr) {
            continue;
        }
        waves++;
        std::vector<uint8_t> copy(wave->data, wave->data + wave->size);
        damage(&copy);
        for (int k = rand() % 3; k > 0; k--) copy[rand() % std::min<size_t>(copy.size(), 0x120)] ^= 1 << rand() % 8;
        uint8_t* data = static_cast<uint8_t*>(malloc(copy.size()));  // its end is watched by a checking build
        memcpy(data, copy.data(), copy.size());
        pce::snd::WaveData read;
        if (pce::snd::ReadWaveData(data, copy.size(), &read)) {
            pce::snd::WaveReader reader;
            reader.Start(read);
            for (int k = 0; k < 100; k++) reader.Read(out, 4096);
        } else {
            refused++;
        }
        free(data);
        free(wave->data);
        free(wave);
    }
    printf("%d damaged waves, %d refused\n", waves, refused);
    return nan != 0;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        printf("usage: sound_check ROM render|play|waves|streams|loops|cost ...\n");
        return 2;
    }
    s_Rom = argv[1];
    if (!Open()) {
        return 1;
    }
    std::string command = argv[2];
    if (command == "waves") {
        for (const char* group : GROUPS) LoadGroup(group);
        return CheckWaves() != 0;
    }
    if (command == "streams") {
        return CheckStreams(argc > 3 ? atoi(argv[3]) : 1 << 30) != 0;
    }
    if (command == "loops") {
        return CheckLoops(argc > 3 ? atoi(argv[3]) : 1 << 30) != 0;
    }
    if (command == "effects") {
        return CheckEffects() + CheckGroups() + CheckPlaces(s_Archive.GetItemId("SE_BTL_Audience_HandClap_1_lp"));
    }
    if (command == "threads") {
        return CheckThreads(argc > 3 ? atof(argv[3]) : 10);
    }
    if (command == "offsets") {
        return CheckOffsets();
    }
    if (argc < 5) {
        return 2;
    }
    if (command == "damage") {
        return CheckDamage(argv[3], atoi(argv[4]));
    }
    uint32_t id = s_Archive.GetItemId(argv[3]);
    pce::snd::SoundEntry entry;
    if (!pce::snd::ReadSound(&s_Archive, id, &entry)) {
        printf("no sound %s\n", argv[3]);
        return 1;
    }
    pce::snd::WaveData wave;
    if (entry.kind == pce::snd::Kind_Wave) {
        LoadGroup("GROUP_SE_Common");
    }
    printf("%s: %08x, kind %d, loop %d %u to %u\n", argv[3], id, entry.kind, entry.streamLoop, entry.streamLoopStart,
           entry.streamLoopEnd);
    if (command == "render" && argc >= 6) {
        double length = 0;
        std::vector<float> out = Render(id, atof(argv[4]), argc - 6, argv + 6, &length);
        printf("  ended after %.3f s\n", length);
        Measure(out);
        WriteWav(argv[5], out);
        return 0;
    }
    if (command == "cost") {
        std::vector<nn::atk::SoundHandle> handles(atoi(argv[4]));
        for (auto& h : handles) {
            s_Player.PrepareSound(&h, id, nullptr, nullptr);
            pce::snd::PumpReaders();
            if (h.m_pSound != nullptr) {
                h.SetPitch(1.1f);
                h.m_pSound->StartPrepared();
            }
        }
        std::vector<float> block(BLOCK * CHANNELS);
        double worst = 0, total = 0;
        int blocks = argc > 5 ? atoi(argv[5]) : 100;
        for (int b = 0; b < blocks; b++) {
            pce::snd::PumpReaders();
            double t = Seconds();
            pce::snd::RenderBlock(block.data());
            t = Seconds() - t;
            total += t;
            worst = std::max(worst, t);
        }
        printf("  %zu sounds: %.3f ms a block on average, %.3f ms at worst (a block lasts 5 ms)\n", handles.size(),
               total / blocks * 1e3, worst * 1e3);
        for (auto& h : handles) {
            h.DetachSound();
        }
        return 0;
    }
    if (command == "clock") {
        // Without an output, with the frames of a fast test: how long does a sound last by the game's clock?
#ifdef STEP_CLOCK
        pce::UseStepClock();
#endif
        nn::atk::SoundSystem::SoundSystemParam param;
        nn::atk::SoundSystem::Initialize(param, {});
        for (int run = 0; run < 3; run++) {
            nn::atk::SoundHandle handle;
            s_Player.PrepareSound(&handle, id, nullptr, nullptr);
            int tries = 0;
            while (handle.m_pSound != nullptr && !handle.m_pSound->IsPrepared() && tries < 1000) {
                tries++;
                nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(1));
            }
            if (handle.m_pSound != nullptr) {
                handle.m_pSound->StartPrepared();
            }
            double real = Seconds();
            int64_t start = pce::os::MonotonicNanoseconds();
            int frames = 0;
            while (handle.m_pSound != nullptr && frames < atoi(argv[4]) * 60) {
#ifdef STEP_CLOCK
                pce::StepClock(1000000000 / 60);
#else
                nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(16));
#endif
                nn::os::LockMutex(&nn::atk::detail::driver::SoundThread::GetInstance()->m_Mutex);
                s_Player.Update();
                nn::os::UnlockMutex(&nn::atk::detail::driver::SoundThread::GetInstance()->m_Mutex);
                frames++;
            }
            printf("  asked %d times whether it is prepared; %s after %.3f s by the game's clock, %.3f s really\n", tries + 1,
                   handle.m_pSound == nullptr ? "over" : "cut off",
                   (pce::os::MonotonicNanoseconds() - start) / 1e9, Seconds() - real);
            handle.DetachSound();
        }
        nn::atk::SoundSystem::Finalize();
        return 0;
    }
    if (command == "play") {
        pce::audio::SetOutput(pce::audio::OpenDeviceOutput());
        nn::atk::SoundSystem::SoundSystemParam param;
        nn::atk::SoundSystem::Initialize(param, {});
        nn::atk::SoundHandle handle;
        double t = Seconds();
        s_Player.PrepareSound(&handle, id, nullptr, nullptr);
        while (handle.m_pSound != nullptr && !handle.m_pSound->IsPrepared()) {
            nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(1));
        }
        printf("  prepared after %.1f ms\n", (Seconds() - t) * 1e3);
        if (handle.m_pSound != nullptr) {
            handle.SetVolume(static_cast<float>(Value(argc - 5, argv + 5, "volume", 0.2)));
            handle.m_pSound->StartPrepared();
        }
        uint64_t first = snd::target::AudioSystem::GetInstance()->GetFrameCount();
        t = Seconds();
        double seconds = atof(argv[4]);
        while (Seconds() - t < seconds) {
            nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(100));
        }
        uint64_t blocks = snd::target::AudioSystem::GetInstance()->GetFrameCount() - first;
        printf("  %.2f s by the clock, %.2f s mixed, %u stream underruns\n", Seconds() - t, blocks * 0.005,
               pce::snd::GetStreamUnderruns());
        nn::atk::SoundSystem::Finalize();
        return 0;
    }
    return 2;
}
