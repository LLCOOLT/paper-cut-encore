// "GameCube sounds": the short sounds of the linked disc in the place of this game's. Which is whose says Paper Cut's table of the
// two games' pairs (port/remake_sfx.h), read the other way round.
//
// The disc keeps a sound as a small list of commands for its sound chip: play this sample at that key, wait, fade. Each is played
// here once into plain samples, on the first time that it is asked for. When, from where and how long it is heard stays this
// game's. Those that the disc plays as pieces of music (a few of the audience's) stay this game's.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "disc_files.h"
#include "framework/kit.h"
#include "linked_members.h"
#include "pce/music.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "port/settings.h"

namespace linked {
namespace {

using pce::audio::SoundReplacement;

const int RATE = 32000;             // as the console's own output
const int STEP = RATE / 1000;       // a millisecond: how often volume and pitch follow their course
const int LONGEST = RATE * 12;      // of a sound that ends by itself
const int VARIANTS = 4;             // of a sound whose key is thrown by dice

uint32_t Get16(const std::vector<uint8_t>& data, size_t at) { return at + 2 <= data.size() ? data[at] << 8 | data[at + 1] : 0; }
uint32_t Get32(const std::vector<uint8_t>& data, size_t at) { return Get16(data, at) << 16 | Get16(data, at + 2); }

struct Command {
    uint8_t byte[8];  // the first is what to do
};
/** One entry of the disc's lists of sounds. */
struct Entry {
    int macro = 0, key = 60, volume = 127;
};
struct Sample {
    uint32_t offset = 0, count = 0, loopStart = 0, loopLength = 0, extra = 0;
    int key = 60;
    int rate = RATE;
};
/** A sound by its name in the GameCube game. */
struct Named {
    int entry = 0;
    int volume = 0;  // 0 to 127
};

struct Bank {
    std::vector<uint8_t> pool, sdir, samples;
    std::vector<Entry> entries;
    std::unordered_map<int, std::vector<Command>> macros;
    std::unordered_map<int, size_t> curves, layers;  // where they are in the pool
    std::unordered_map<int, Sample> sounds;
    std::unordered_map<std::string, Named> names;
    std::unordered_map<uint64_t, std::vector<Named>> ofThisGame;  // by the hash of this game's name
    std::mutex lock;
    std::map<uint64_t, std::vector<std::shared_ptr<const SoundReplacement>>> made;

    bool Read();
    std::vector<int16_t> Decode(const Sample& sample) const;
    std::shared_ptr<SoundReplacement> Make(const Named& named, unsigned* dice, bool* isDiced) const;
};

/** Where the parts of one table of the pool begin, by their numbers. */
std::unordered_map<int, size_t> ReadTable(const std::vector<uint8_t>& pool, size_t at) {
    std::unordered_map<int, size_t> parts;
    while (at + 8 <= pool.size()) {
        const uint32_t size = Get32(pool, at);
        if (size == 0xffffffff || size < 8 || size > pool.size() - at) {
            break;
        }
        parts.emplace(static_cast<int>(Get16(pool, at + 4)), at + 8);
        at += size;
    }
    return parts;
}

std::string Trim(const std::string& text) {
    const size_t from = text.find_first_not_of(" \t\r"), to = text.find_last_not_of(" \t\r");
    return from == std::string::npos ? "" : text.substr(from, to - from + 1);
}

bool Bank::Read() {
    const std::string folder = "sound/proj/pmario";
    const std::vector<uint8_t> project = ReadDiscFile(folder + ".proj"), list = ReadDiscFile(folder + ".etbl"), text = ReadDiscFile(folder + "_sound_sfx_txt.db");
    pool = ReadDiscFile(folder + ".pool");
    sdir = ReadDiscFile(folder + ".sdir");
    samples = ReadDiscFile(folder + ".samp");
    if (project.empty() || pool.size() < 16 || sdir.empty() || samples.empty() || list.empty() || text.empty()) {
        fprintf(stderr, "[gc sounds] the disc's sounds aren't in the files that are known\n");
        return false;
    }
    for (size_t at = 0; at + 0x20 <= project.size();) {
        const uint32_t next = Get32(project, at);
        if (Get16(project, at + 6) == 1) {
            const size_t table = Get32(project, at + 0x1c);
            for (uint32_t i = 0; i < Get16(project, table); i++) {
                const size_t row = table + 4 + i * 10;
                if (row + 10 > project.size()) {
                    break;
                }
                const size_t number = Get16(project, row);
                entries.resize(std::max(entries.size(), number + 1));
                entries[number].macro = static_cast<int>(Get16(project, row + 2));
                entries[number].volume = project[row + 6];
                entries[number].key = project[row + 8];
            }
        }
        if (next == 0xffffffff || next <= at) {
            break;
        }
        at = next;
    }
    for (const auto& macro : ReadTable(pool, Get32(pool, 0))) {
        const size_t size = Get32(pool, macro.second - 8) - 8;
        std::vector<Command>& commands = macros[macro.first];
        for (size_t at = 0; at + 8 <= size; at += 8) {
            // (kept as two numbers of four bytes, the last byte first)
            const uint8_t* const from = pool.data() + macro.second + at;
            commands.push_back({{from[3], from[2], from[1], from[0], from[7], from[6], from[5], from[4]}});
        }
    }
    curves = ReadTable(pool, Get32(pool, 4));
    layers = ReadTable(pool, Get32(pool, 12));
    for (size_t at = 0; at + 0x20 <= sdir.size() && Get16(sdir, at) != 0xffff; at += 0x20) {
        Sample sample;
        sample.offset = Get32(sdir, at + 4);
        sample.key = sdir[at + 0xc];
        sample.rate = static_cast<int>(Get32(sdir, at + 0xc) & 0xffffff);
        sample.count = Get32(sdir, at + 0x10) & 0xffffff;
        sample.loopStart = Get32(sdir, at + 0x14);
        sample.loopLength = Get32(sdir, at + 0x18);
        sample.extra = Get32(sdir, at + 0x1c);
        if (sdir[at + 0x10] <= 1) {  // (the one form that the game's are in)
            sounds.emplace(static_cast<int>(Get16(sdir, at)), sample);
        }
    }
    std::unordered_map<std::string, int> numbers;
    for (size_t i = 0; i * 32 + 32 <= list.size(); i++) {
        const char* const name = reinterpret_cast<const char*>(list.data()) + i * 32;
        numbers.emplace(std::string(name, strnlen(name, 30)), static_cast<int>(i));
    }
    // The text: a brace, the game's name, "PSND_ID_SFX|SFX" with the list's name, an empty line, the volume.
    std::vector<std::string> lines;
    const std::string all(text.begin(), text.end());
    for (size_t from = 0; from < all.size();) {
        const size_t end = std::min(all.find('\n', from), all.size());
        lines.push_back(Trim(all.substr(from, end - from)));
        from = end + 1;
    }
    const std::string START = "PSND_ID_SFX|SFX";
    for (size_t i = 0; i + 4 < lines.size(); i++) {
        if (lines[i] != "{" || lines[i + 2].compare(0, START.size(), START) != 0) {
            continue;
        }
        const auto number = numbers.find(lines[i + 2].substr(START.size()));
        const int volume = atoi(lines[i + 4].c_str());
        if (number != numbers.end() && static_cast<size_t>(number->second) < entries.size() && volume > 0) {
            names[lines[i + 1]] = {number->second, std::min(volume, 127)};
        }
    }
    for (int i = 0; i < kPortRemakeSfxPairCount; i++) {
        const PortRemakeSfxPairRow& row = kPortRemakeSfxPairs[i];
        const auto found = names.find(row.gc);
        if (found != names.end()) {
            const uint64_t key = strncmp(row.remake, "#h", 2) == 0 ? strtoull(row.remake + 2, nullptr, 16) : rtNameHash(row.remake, strlen(row.remake));
            ofThisGame[key].push_back(found->second);
        }
    }
    fprintf(stderr, "[gc sounds] %d sounds, %d of this game's have one\n", static_cast<int>(names.size()), static_cast<int>(ofThisGame.size()));
    return !ofThisGame.empty();
}

/** The sound chip's own packing: 14 samples in 8 bytes, each guessed from the two before it. */
std::vector<int16_t> Bank::Decode(const Sample& sample) const {
    std::vector<int16_t> out;
    if (sample.extra + 40 > sdir.size() || sample.offset >= samples.size()) {
        return out;
    }
    int factors[8][2];
    for (int i = 0; i < 8; i++) {
        for (int k = 0; k < 2; k++) {
            factors[i][k] = static_cast<int16_t>(Get16(sdir, sample.extra + 8 + static_cast<size_t>(i * 4 + k * 2)));
        }
    }
    out.reserve(sample.count);
    int last = 0, before = 0;
    for (size_t at = sample.offset; out.size() < sample.count && at + 8 <= samples.size(); at += 8) {
        const int head = samples[at];
        const int scale = 1 << (head & 15);
        const int* const factor = factors[head >> 4 & 7];
        for (int i = 0; i < 14 && out.size() < sample.count; i++) {
            const int byte = samples[at + 1 + static_cast<size_t>(i / 2)];
            int nibble = i % 2 == 0 ? byte >> 4 : byte & 15;
            nibble = nibble >= 8 ? nibble - 16 : nibble;
            const int value = std::max(-32768, std::min(32767, (nibble * scale * 2048 + 1024 + factor[0] * last + factor[1] * before) >> 11));
            before = last;
            last = value;
            out.push_back(static_cast<int16_t>(value));
        }
    }
    return out;
}

/** An envelope of the pool: up, down to a level that it holds, and out when the key is let go. Times in milliseconds. */
struct Envelope {
    bool isOn = false;
    float up = 0, down = 0, hold = 1, out = 0;
    float GetLevel(float ms, float sinceOff) const {
        float level = ms < up ? ms / up : ms < up + down ? 1.0f - (1.0f - hold) * (ms - up) / down : hold;
        return sinceOff < 0 ? level : out <= 0 ? 0.0f : level * std::max(0.0f, 1.0f - sinceOff / out);
    }
};

struct Player {
    const Bank& bank;
    unsigned* dice;
    bool* isDiced;
    std::vector<float> mix;
    size_t loopStart = 0, loopEnd = 0;  // of the sound, when a voice goes on for ever
    int voices = 0;

    int Throw(int below) {
        *isDiced = true;
        *dice = *dice * 1103515245u + 12345u;
        return below > 0 ? static_cast<int>(*dice >> 16) % below : 0;
    }

    void PlayAny(int number, int key, float volume, size_t from);
    void PlayMacro(int number, int key, float volume, size_t from);
};

void Player::PlayAny(int number, int key, float volume, size_t from) {
    if ((number & 0xc000) == 0) {
        PlayMacro(number, key, volume, from);
        return;
    }
    const auto layer = bank.layers.find(number);
    if ((number & 0xc000) != 0x8000 || layer == bank.layers.end()) {
        return;
    }
    const uint32_t count = std::min(Get32(bank.pool, layer->second), 16u);
    for (uint32_t i = 0; i < count; i++) {
        const size_t row = layer->second + 4 + i * 12;
        const int macro = static_cast<int>(Get16(bank.pool, row));
        if (row + 12 <= bank.pool.size() && macro != 0xffff && bank.pool[row + 2] <= key && key <= bank.pool[row + 3] && (macro & 0xc000) == 0) {
            const int to = std::max(0, std::min(127, key + static_cast<int8_t>(bank.pool[row + 4])));
            PlayMacro(macro, to, volume * static_cast<float>(bank.pool[row + 5]) / 127.0f, from);
        }
    }
}

void Player::PlayMacro(int number, int firstKey, float firstVolume, size_t from) {
    const auto found = bank.macros.find(number);
    if (found == bank.macros.end() || ++voices > 24) {
        return;
    }
    const std::vector<Command>& commands = found->second;
    size_t next = 0, now = from;
    double waitUntil = 0;  // in milliseconds after the start
    bool isWaitingForEnd = false, isEnded = false;
    int loops = -1;
    float key = static_cast<float>(firstKey), volume = firstVolume;
    float fadeStep = 0, fadeTo = 0;
    float sweep = 0, sweepStep = 0, vibratoRange = 0, vibratoTime = 0, vibratoStart = 0;
    int sweepLength = 0, sweepLeft = 0;
    double hertz = 0;
    Envelope envelope, pitch;
    float pitchRange = 0, pitchStart = 0, noteStart = 0, offAt = -1;
    const Sample* sample = nullptr;
    std::vector<int16_t> data;
    double position = 0;
    std::vector<size_t> passes;  // when the sample began again from its loop

    for (int ms = 0; now < LONGEST; ms++) {
        // ---- The commands that are due ----
        for (int guard = 0; !isEnded && guard < 200; guard++) {
            if (isWaitingForEnd && sample == nullptr) {
                isWaitingForEnd = false;
                waitUntil = ms;
            }
            if (ms < waitUntil) {
                break;
            }
            if (next >= commands.size()) {
                isEnded = true;
                break;
            }
            const uint8_t* const b = commands[next++].byte;
            const int time = b[7] << 8 | b[6];
            const auto readCurve = [&](Envelope* to, bool isFine) {
                const auto curve = bank.curves.find(b[1] | b[2] << 8);
                if (curve == bank.curves.end()) {
                    return;
                }
                const auto little = [&](size_t at) { return static_cast<int>(__builtin_bswap16(static_cast<uint16_t>(Get16(bank.pool, curve->second + at)))); };
                to->isOn = true;
                if (!isFine) {
                    to->up = static_cast<float>(little(0));
                    to->down = static_cast<float>(little(2));
                    to->hold = std::min(1.0f, static_cast<float>(little(4)) / 4096.0f);
                    to->out = static_cast<float>(little(6));
                    return;
                }
                // (times as powers of two, in cents of a second)
                const auto cents = [&](size_t at) {
                    const int32_t value = static_cast<int32_t>(__builtin_bswap32(Get32(bank.pool, curve->second + at)));
                    return value == INT32_MIN ? 0.0f : std::min(60000.0f, 1000.0f * powf(2.0f, static_cast<float>(value) / 65536.0f / 1200.0f));
                };
                to->up = cents(0);
                to->down = cents(4);
                to->hold = std::min(1.0f, static_cast<float>(little(8)) / 4096.0f);
                to->out = static_cast<float>(little(10));
            };
            switch (b[0] & 0x7f) {
                case 0x00:  // the end
                case 0x01:
                    isEnded = true;
                    break;
                case 0x04:  // wait: in the music's time, or in milliseconds
                case 0x07: {
                    if (time == 0) {
                        break;
                    }
                    const bool isMs = (b[0] & 0x7f) == 0x07 || (b[5] & 1) != 0;
                    const int length = (b[2] & 1) != 0 && time != 0xffff ? Throw(time) : time;
                    isWaitingForEnd = (b[3] & 1) != 0;
                    waitUntil = length == 0xffff ? 1e12 : ((b[4] & 1) != 0 ? 0.0 : ms) + length * (isMs ? 1.0 : 1000.0 / 768.0);
                    if (length == 0xffff && !isWaitingForEnd && sample == nullptr) {
                        isEnded = true;  // (it waits for the game to end it, unheard)
                    }
                    break;
                }
                case 0x05:  // again from a command, so many times
                    if (loops < 0) {
                        loops = (b[2] & 1) != 0 ? Throw(time) : time;
                    }
                    if (loops == 0xffff || loops-- > 0) {
                        next = static_cast<size_t>(b[5] << 8 | b[4]);
                    } else {
                        loops = -1;
                    }
                    break;
                case 0x06:
                    if ((b[2] | b[3] << 8) == number) {
                        next = static_cast<size_t>(b[5] << 8 | b[4]);
                    } else {
                        isEnded = true;
                    }
                    break;
                case 0x08:  // another list of commands beside this one
                    PlayMacro(b[2] | b[3] << 8, std::max(0, std::min(127, firstKey + static_cast<int8_t>(b[1]))), volume, now);
                    break;
                case 0x0c:
                    readCurve(&envelope, b[3] != 0);
                    break;
                case 0x0d:
                    volume = std::min(127.0f, (b[5] != 0 ? firstVolume : volume) * b[1] / 127.0f + b[2]);
                    break;
                case 0x0f:  // to another volume, or up from none
                case 0x14: {
                    fadeTo = std::min(127.0f, volume * b[1] / 128.0f + b[2]);
                    volume = (b[0] & 0x7f) == 0x14 ? 0.0f : volume;
                    const float length = std::max(1.0f, static_cast<float>(time) * ((b[5] & 1) != 0 ? 1.0f : 1000.0f / 768.0f));
                    fadeStep = (fadeTo - volume) / length;
                    break;
                }
                case 0x10: {
                    const auto it = bank.sounds.find(b[1] | b[2] << 8);
                    sample = it != bank.sounds.end() ? &it->second : nullptr;
                    data = sample != nullptr ? bank.Decode(*sample) : std::vector<int16_t>();
                    sample = data.empty() ? nullptr : sample;
                    position = b[3] == 0 ? b[4] | b[5] << 8 | b[6] << 16 : 0;
                    noteStart = static_cast<float>(ms);
                    passes.clear();
                    break;
                }
                case 0x11:
                    sample = nullptr;
                    break;
                case 0x12:
                    offAt = static_cast<float>(ms);
                    break;
                case 0x17: {
                    int low = b[1], high = b[3];
                    if (b[5] != 0) {
                        low = static_cast<int>(key) - b[1];
                        high = static_cast<int>(key) + b[3];
                    }
                    if (low > high) {
                        std::swap(low, high);
                    }
                    const int cents = b[4] != 0 ? Throw(201) - 100 : static_cast<int8_t>(b[2]);
                    key = static_cast<float>(low + Throw(high - low + 1)) + static_cast<float>(cents) / 100.0f;
                    break;
                }
                case 0x18:
                case 0x19: {
                    const float to = (b[0] & 0x7f) == 0x19 ? static_cast<float>(b[1] & 0x7f)
                                                          : (b[3] == 0 ? floorf(key) : static_cast<float>(firstKey)) + static_cast<float>(static_cast<int8_t>(b[1]));
                    key = std::max(0.0f, std::min(127.0f, to)) + static_cast<float>(static_cast<int8_t>(b[2])) / 100.0f;
                    if (time != 0) {
                        waitUntil = time == 0xffff ? 1e12 : ((b[4] & 1) != 0 ? 0.0 : ms) + time * ((b[5] & 1) != 0 ? 1.0 : 1000.0 / 768.0);
                    }
                    break;
                }
                case 0x1c:
                    vibratoTime = static_cast<float>(time) * ((b[5] & 1) != 0 ? 1.0f : 1000.0f / 768.0f);
                    vibratoRange = static_cast<float>(static_cast<int8_t>(b[1])) + static_cast<float>(static_cast<int8_t>(b[2])) / 100.0f;
                    vibratoStart = static_cast<float>(ms);
                    break;
                case 0x1d:
                case 0x1e:
                    sweepLength = sweepLeft = b[1];
                    sweepStep = static_cast<float>(static_cast<int16_t>(b[2] | b[3] << 8));
                    sweep = 0;
                    if (time != 0) {
                        waitUntil = time == 0xffff ? 1e12 : ms + time * ((b[5] & 1) != 0 ? 1.0 : 1000.0 / 768.0);
                    }
                    break;
                case 0x1f:
                    hertz = b[1] | b[2] << 8 | b[3] << 16;
                    break;
                case 0x20:
                    readCurve(&pitch, true);
                    pitchRange = static_cast<float>(static_cast<int8_t>(b[4])) + static_cast<float>(static_cast<int8_t>(b[5])) / 100.0f;
                    pitchStart = static_cast<float>(ms);
                    break;
                default:  // (which voice goes first when there are too many, the pedal, the bend: nothing that is heard here)
                    break;
            }
        }
        if (isEnded) {
            return;
        }
        // ---- A millisecond of it ----
        if (sample != nullptr) {
            const float level = envelope.isOn ? envelope.GetLevel(static_cast<float>(ms) - noteStart, offAt < 0 ? -1.0f : static_cast<float>(ms) - offAt) : offAt < 0 ? 1.0f : 0.0f;
            float bend = pitch.isOn ? pitchRange * pitch.GetLevel(static_cast<float>(ms) - pitchStart, -1.0f) : 0.0f;
            if (vibratoTime > 0) {
                bend += vibratoRange * sinf((static_cast<float>(ms) - vibratoStart) / vibratoTime * 6.2831853f);
            }
            double rate = hertz > 0 ? hertz : sample->rate * pow(2.0, (key + bend - static_cast<float>(sample->key)) / 12.0);
            if (sweepLength > 0) {
                rate = std::max(100.0, rate + sweep);
                sweep = --sweepLeft <= 0 ? 0.0f : sweep + sweepStep;
                sweepLeft = sweepLeft <= 0 ? sweepLength : sweepLeft;
            }
            const float gain = (volume / 127.0f) * (volume / 127.0f) * level;
            if (offAt >= 0 && level <= 0) {
                sample = nullptr;
            } else {
                mix.resize(std::max(mix.size(), now + STEP));
            }
            const bool isLooped = sample != nullptr && sample->loopLength > 0 && sample->loopStart + sample->loopLength <= data.size();
            const size_t end = sample == nullptr ? 0 : isLooped ? sample->loopStart + sample->loopLength : data.size();
            for (size_t i = 0; sample != nullptr && i < STEP; i++) {
                while (isLooped && position >= static_cast<double>(end)) {
                    position -= sample->loopLength;
                    passes.push_back(now + i);
                }
                const size_t at = static_cast<size_t>(position);
                if (at >= end) {
                    sample = nullptr;
                    break;
                }
                const float a = data[at];
                const float b = at + 1 < end ? data[at + 1] : isLooped ? data[sample->loopStart] : 0.0f;
                mix[now + i] += (a + (b - a) * static_cast<float>(position - static_cast<double>(at))) * gain;
                position += rate / RATE;
            }
        }
        // A voice that only the game ends: the sound goes round from one pass of its loop to a later one, half a second at least.
        if (waitUntil > 1e11 && fadeStep == 0 && passes.size() > 1 && passes.back() - passes.front() >= static_cast<size_t>(RATE / 2)) {
            loopStart = passes.front();
            loopEnd = passes.back();
            return;
        }
        if (fadeStep != 0) {
            volume += fadeStep;
            if ((fadeStep > 0) == (volume >= fadeTo)) {
                volume = fadeTo;
                fadeStep = 0;
            }
        }
        now += STEP;
    }
}

std::shared_ptr<SoundReplacement> Bank::Make(const Named& named, unsigned* dice, bool* isDiced) const {
    const Entry& entry = entries[static_cast<size_t>(named.entry)];
    Player player = {*this, dice, isDiced, {}, 0, 0, 0};
    player.PlayAny(entry.macro, entry.key, static_cast<float>(entry.volume), 0);
    if (player.mix.empty()) {
        return nullptr;
    }
    auto sound = std::make_shared<SoundReplacement>();
    sound->sampleRate = RATE;
    const float level = static_cast<float>(named.volume) / 127.0f;
    if (player.loopEnd > player.loopStart) {
        player.mix.resize(player.loopEnd);
        sound->loopStart = static_cast<int64_t>(player.loopStart);
        sound->loopEnd = static_cast<int64_t>(player.loopEnd);
    }
    sound->samples[0].reserve(player.mix.size());
    for (const float value : player.mix) {
        sound->samples[0].push_back(static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, value * level * level))));
    }
    return sound;
}

std::mutex& s_Lock = *new std::mutex;
std::shared_ptr<Bank>& s_Bank = *new std::shared_ptr<Bank>;  // null until it is read
unsigned s_Generation = 0;
std::atomic<bool> s_IsOn{false};

/** The disc's sounds are read on a thread of their own as soon as they are wanted: they are some megabytes. */
pce::features::EachFrame s_Frame([] {
    const bool isOn = HasDisc() && GetSetting("disc_sounds", 0, 0, 1) != 0;
    s_IsOn = isOn;
    if (!isOn || s_Generation == GetDiscGeneration()) {
        return;
    }
    s_Generation = GetDiscGeneration();
    std::thread([] {
        auto bank = std::make_shared<Bank>();
        const bool isGood = bank->Read();
        const std::lock_guard<std::mutex> lock(s_Lock);
        s_Bank = isGood ? bank : nullptr;
    }).detach();
});

const bool s_IsAdded = [] {
    portSettingsDeclare("disc_sounds", 0, 0, 1);
    portSettingsAddToggle("Audio", "GameCube sounds", "The short sounds of the GameCube game, from your linked disc of it, in the place of this game's.", 0,
                          "disc_sounds", "gamecube original sounds effects sfx disc");
    portSettingsSetShown("disc_sounds", [] { return HasDisc() ? 1 : 0; });
    return true;
}();

}  // namespace
}  // namespace linked

std::shared_ptr<const pce::audio::SoundReplacement> pce_FindDiscSound(const char* name) {
    using namespace linked;
    if (!s_IsOn || name == nullptr) {
        return nullptr;
    }
    std::shared_ptr<Bank> bank;
    {
        const std::lock_guard<std::mutex> lock(s_Lock);
        bank = s_Bank;
    }
    const uint64_t key = rtNameHash(name, strlen(name));
    static const bool s_IsTraced = getenv("PCE_DISC_TRACE") != nullptr;
    std::unordered_map<uint64_t, std::vector<Named>>::const_iterator found;
    if (bank == nullptr || (found = bank->ofThisGame.find(key)) == bank->ofThisGame.end()) {
        if (s_IsTraced) {
            fprintf(stderr, "[gc sounds] %s: none\n", name);
        }
        return nullptr;
    }
    const std::lock_guard<std::mutex> lock(bank->lock);
    static unsigned s_Dice = 1;
    auto it = bank->made.find(key);
    if (it == bank->made.end()) {
        std::vector<std::shared_ptr<const SoundReplacement>> made;
        for (const Named& named : found->second) {
            bool isDiced = false;
            for (int i = 0; i < (isDiced ? VARIANTS : 1); i++) {
                if (const auto sound = bank->Make(named, &s_Dice, &isDiced)) {
                    made.push_back(sound);
                }
            }
            if (!made.empty()) {
                break;  // (several of the disc's can stand for one here: the first in the table is the plainest)
            }
        }
        it = bank->made.emplace(key, std::move(made)).first;
    }
    if (s_IsTraced) {
        fprintf(stderr, "[gc sounds] %s: %d of them, %d samples\n", name, static_cast<int>(it->second.size()), it->second.empty() ? 0 : static_cast<int>(it->second[0]->samples[0].size()));
    }
    s_Dice = s_Dice * 1103515245u + 12345u;
    return it->second.empty() ? nullptr : it->second[(s_Dice >> 16) % it->second.size()];
}
