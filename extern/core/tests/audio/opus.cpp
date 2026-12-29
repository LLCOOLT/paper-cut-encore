#include "check.h"
#include "pcc/audio.h"

#ifdef PCC_AUDIO_NO_OPUS

int main() {
    printf("left out: no libopus\n");
    return 77;  // ctest: skipped
}

#else

#include "data.h"

using namespace pcc::audio;

// libopus itself, to compare with; core's tests don't have its header in their path
extern "C" {
struct OpusDecoder;
OpusDecoder* opus_decoder_create(int rate, int channels, int* error);
int opus_decode_float(OpusDecoder* decoder, const unsigned char* data, int size, float* out, int frames, int fec);
void opus_decoder_destroy(OpusDecoder* decoder);
}

namespace {

/** An Opus packet in parts, so that it can be written with and without the length that says where it ends. */
struct Packet {
    uint8_t toc = 0;  // with the code: 0 one frame, 1 two of a size, 2 two, 3 any number
    std::vector<Bytes> frames;
    bool hasLengths = false;  // code 3
    int padding = -1;         // code 3; -1: none

    Bytes Write(bool isDelimited) const {
        Bytes out = {toc};
        const int code = toc & 3;
        if (code == 3) {
            out.push_back(uint8_t(frames.size() | (padding >= 0 ? 0x40 : 0) | (hasLengths ? 0x80 : 0)));
            int left = padding;
            for (; left > 254; left -= 254) {
                out.push_back(255);
            }
            if (padding >= 0) {
                out.push_back(uint8_t(left));
            }
        }
        if (code == 2 || (code == 3 && hasLengths)) {
            for (size_t i = 0; i + 1 < frames.size(); i++) {
                PutLength(&out, frames[i].size());
            }
        }
        if (isDelimited) {
            PutLength(&out, frames.back().size());
        }
        for (const Bytes& frame : frames) {
            out.insert(out.end(), frame.begin(), frame.end());
        }
        out.resize(out.size() + size_t(std::max(padding, 0)));
        return out;
    }

    static void PutLength(Bytes* out, size_t length) {
        if (length < 252) {
            out->push_back(uint8_t(length));
        } else {
            const size_t low = 252 + (length & 3);
            out->push_back(uint8_t(low));
            out->push_back(uint8_t((length - low) / 4));
        }
    }
};

/** 20 ms of made-up sound: Opus decodes any bytes to something. `kind` goes through the ways to pack frames. */
Packet MakePacket(Random* random, bool isStereo, int kind) {
    // 20 ms, 10 ms or 5 ms frames of CELT, or 10 ms ones of SILK
    static const uint8_t configs[] = {31, 30, 30, 29, 29, 8};
    static const int counts[] = {1, 2, 2, 4, 4, 2};
    static const uint8_t codes[] = {0, 1, 2, 3, 3, 1};
    Packet packet;
    packet.toc = uint8_t(configs[kind] << 3 | (isStereo ? 4 : 0) | codes[kind]);
    const size_t size = 30 + random->Get(300);
    for (int i = 0; i < counts[kind]; i++) {
        packet.hasLengths = kind == 4;
        const bool isOwn = kind == 2 || kind == 4;
        Bytes frame(isOwn ? 20 + random->Get(300) : size);
        for (uint8_t& byte : frame) {
            byte = uint8_t(random->Get(256));
        }
        packet.frames.push_back(frame);
    }
    if (kind == 3) {
        packet.padding = int(random->Get(600));
    }
    return packet;
}

const int PACKET_SAMPLES = 960;

/** Each packet holds one part for each stream; all but the last are delimited. */
struct Music {
    int channels = 2, streams = 1, coupled = 1;
    Bytes mapping;
    std::vector<std::vector<Packet>> packets;  // by packet, then stream

    std::vector<Bytes> Write() const {
        std::vector<Bytes> out;
        for (const std::vector<Packet>& packet : packets) {
            Bytes bytes;
            for (size_t i = 0; i < packet.size(); i++) {
                const Bytes part = packet[i].Write(i + 1 < packet.size());
                bytes.insert(bytes.end(), part.begin(), part.end());
            }
            out.push_back(bytes);
        }
        return out;
    }
};

Music MakeMusic(int channels, int streams, int coupled, const Bytes& mapping, int count) {
    Random random;
    Music music{channels, streams, coupled, mapping, {}};
    for (int i = 0; i < count; i++) {
        std::vector<Packet> packet;
        for (int s = 0; s < streams; s++) {
            packet.push_back(MakePacket(&random, s < coupled, (i + s) % 6));
        }
        music.packets.push_back(packet);
    }
    return music;
}

/** One stream decoded by libopus alone, as floats. */
std::vector<float> Decode(const Music& music, int stream) {
    const int width = stream < music.coupled ? 2 : 1;
    int error = 0;
    OpusDecoder* decoder = opus_decoder_create(48000, width, &error);
    std::vector<float> all, pcm(5760 * 2);
    for (const std::vector<Packet>& packet : music.packets) {
        const Bytes bytes = packet[size_t(stream)].Write(false);
        const int got = opus_decode_float(decoder, bytes.data(), int(bytes.size()), pcm.data(), 5760, 0);
        CHECK(got == PACKET_SAMPLES);
        all.insert(all.end(), pcm.begin(), pcm.begin() + std::max(got, 0) * width);
    }
    opus_decoder_destroy(decoder);
    return all;
}

int16_t ToSample(float value) {
    value *= 32768.0f;
    value = std::clamp(value, -32768.0f, 32767.0f);
    return int16_t(int(value < 0 ? value - 0.5f : value + 0.5f));
}

/** What must come out for the whole of the music. */
std::vector<int16_t> Expect(const Music& music, float gain = 1.0f) {
    std::vector<int16_t> sound(music.packets.size() * PACKET_SAMPLES * 2);
    for (int c = 0; c < 2; c++) {
        const int place = music.mapping[size_t(std::min(c, music.channels - 1))];
        const bool isCoupled = place < music.coupled * 2;
        const int stream = isCoupled ? place / 2 : place - music.coupled;
        const int width = isCoupled ? 2 : 1, side = isCoupled ? place % 2 : 0;
        const std::vector<float> pcm = Decode(music, stream);
        for (size_t i = 0; i < sound.size() / 2; i++) {
            sound[i * 2 + size_t(c)] = ToSample(pcm[i * size_t(width) + size_t(side)] * gain);
        }
    }
    return sound;
}

std::vector<int16_t> Part(const std::vector<int16_t>& sound, size_t from, size_t to) {
    return std::vector<int16_t>(sound.begin() + std::ptrdiff_t(from * 2), sound.begin() + std::ptrdiff_t(to * 2));
}

struct Loop {
    uint32_t start = 0, end = 0;
};

Bytes MakeSwitchFile(const Music& music, uint32_t skip, const Loop* loop, bool hasStreams) {
    Bytes data;
    for (const Bytes& packet : music.Write()) {
        Put(&data, packet.size(), 4, true);
        Put(&data, 0x12345678, 4, true);
        data.insert(data.end(), packet.begin(), packet.end());
    }
    data.resize(data.size() + 16);  // padding
    const uint32_t contextAt = 0x40, dataAt = 0x60;
    Bytes file;
    Put(&file, 0x80000001, 4, false);
    Put(&file, 0x18, 4, false);
    file.push_back(0);
    file.push_back(uint8_t(music.channels));
    Put(&file, 0, 2, false);
    Put(&file, 48000, 4, false);
    Put(&file, dataAt, 4, false);
    Put(&file, 0, 4, false);
    Put(&file, loop != nullptr ? contextAt : 0, 4, false);
    Put(&file, skip, 4, false);
    if (hasStreams) {
        Put(&file, 0x80000005, 4, false);
        Put(&file, 2 + music.mapping.size(), 4, false);
        file.push_back(uint8_t(music.streams));
        file.push_back(uint8_t(music.coupled));
        file.insert(file.end(), music.mapping.begin(), music.mapping.end());
    }
    file.resize(contextAt);
    if (loop != nullptr) {
        Put(&file, 0x80000003, 4, false);
        Put(&file, 0x18, 4, false);
        Put(&file, 0x100, 2, false);  // it loops
        file.resize(contextAt + 0x10);
        Put(&file, loop->start, 4, false);
        Put(&file, loop->end, 4, false);
    }
    file.resize(dataAt);
    Put(&file, 0x80000004, 4, false);
    Put(&file, data.size(), 4, false);
    file.insert(file.end(), data.begin(), data.end());
    return file;
}

/** Packs packets into pages of `segments` at most, so that some go on in the next page. */
void PutPages(Bytes* file, const std::vector<Bytes>& packets, uint32_t serial, size_t segments, bool isStart,
              bool isEnd, uint64_t granule) {
    Bytes laces, body;
    bool goesOn = false;
    size_t at = 0;
    const auto flush = [&](bool isLast) {
        file->insert(file->end(), {'O', 'g', 'g', 'S', 0});
        file->push_back(uint8_t((goesOn ? 1 : 0) | (isStart && isLast ? 2 : 0) | (isEnd && isLast ? 4 : 0)));
        Put(file, isLast ? granule : UINT64_MAX, 8, false);
        Put(file, serial, 4, false);
        Put(file, 0, 8, false);  // its number and checksum, which nobody looks at
        file->push_back(uint8_t(laces.size()));
        file->insert(file->end(), laces.begin(), laces.end());
        file->insert(file->end(), body.begin(), body.end());
        goesOn = !laces.empty() && laces.back() == 255;
        laces.clear();
        body.clear();
    };
    for (const Bytes& packet : packets) {
        for (at = 0;; at += 255) {
            if (laces.size() == segments) {
                flush(false);
            }
            const size_t length = std::min<size_t>(packet.size() - at, 255);
            laces.push_back(uint8_t(length));
            body.insert(body.end(), packet.begin() + std::ptrdiff_t(at), packet.begin() + std::ptrdiff_t(at + length));
            if (length < 255) {
                break;
            }
        }
    }
    flush(true);
}

struct OggShape {
    uint16_t skip = 0;
    int16_t gain = 0;
    int family = 0;
    uint64_t granule = 0;
    size_t segments = 255;
    std::vector<std::string> tags;
    bool hasOtherStream = false;
};

Bytes MakeOggFile(const Music& music, const OggShape& shape) {
    Bytes head;
    for (const char c : std::string("OpusHead")) {
        head.push_back(uint8_t(c));
    }
    head.push_back(1);
    head.push_back(uint8_t(music.channels));
    Put(&head, shape.skip, 2, false);
    Put(&head, 48000, 4, false);
    Put(&head, uint16_t(shape.gain), 2, false);
    head.push_back(uint8_t(shape.family));
    if (shape.family != 0) {
        head.push_back(uint8_t(music.streams));
        head.push_back(uint8_t(music.coupled));
        head.insert(head.end(), music.mapping.begin(), music.mapping.end());
    }
    Bytes tags;
    for (const char c : std::string("OpusTags")) {
        tags.push_back(uint8_t(c));
    }
    Put(&tags, 4, 4, false);
    Put(&tags, 0x74736574, 4, false);
    Put(&tags, shape.tags.size(), 4, false);
    for (const std::string& tag : shape.tags) {
        Put(&tags, tag.size(), 4, false);
        tags.insert(tags.end(), tag.begin(), tag.end());
    }
    Bytes file;
    PutPages(&file, {head}, 7, 255, true, false, 0);
    if (shape.hasOtherStream) {
        PutPages(&file, {Bytes(50, 1)}, 8, 255, true, false, 0);
    }
    PutPages(&file, {tags}, 7, shape.segments, false, false, 0);
    PutPages(&file, music.Write(), 7, shape.segments, false, true, shape.granule);
    return file;
}

/** The largest difference between two sounds of a length; or 65536. */
int GetDifference(const std::vector<int16_t>& a, const std::vector<int16_t>& b) {
    int most = a.size() == b.size() ? 0 : 65536;
    for (size_t i = 0; i < std::min(a.size(), b.size()); i++) {
        most = std::max(most, abs(a[i] - b[i]));
    }
    return most;
}

void TestSwitch() {
    const Music music = MakeMusic(2, 1, 1, {0, 1}, 60);
    const std::vector<int16_t> sound = Expect(music);
    const uint32_t total = 60 * PACKET_SAMPLES, skip = 120;
    const Loop loop = {5000, 40000};
    const Bytes file = MakeSwitchFile(music, skip, &loop, false);
    std::string error;
    auto stream = OpenSwitchOpus(file, &error);
    CHECK(stream != nullptr);
    if (stream == nullptr) {
        fprintf(stderr, "%s\n", error.c_str());
        return;
    }
    const StreamInfo info = stream->GetInfo();
    CHECK(info.channels == 2 && info.rate == 48000 && info.length == total - skip);
    CHECK(info.loops && info.loopStart == 5000 && info.loopEnd == 40000);
    CHECK(ReadRest(stream.get(), 777) == Part(sound, skip, total));
    int16_t two[2];
    CHECK(stream->Read(two, 1) == 0);
    CHECK(!stream->Seek(info.length) && !stream->Seek(UINT32_MAX - 3) && stream->Read(two, 1) == 0);

    // near the start a seek decodes all that comes before: exactly the same
    for (const uint32_t frame : {0u, 1u, 839u, 840u, 841u, 5000u}) {
        CHECK(stream->Seek(frame) && ReadRest(stream.get()) == Part(sound, skip + frame, total));
    }
    // later it settles on the way there
    for (const uint32_t frame : {17000u, 40000u, info.length - 1}) {
        CHECK(stream->Seek(frame));
        CHECK(GetDifference(ReadRest(stream.get()), Part(sound, skip + frame, total)) <= 64);
    }

    // loops that go past the end
    const Loop late = {total - skip - 100, total}, past = {total - 50, total}, wrong = {100, total + 1};
    stream = OpenSwitchOpus(MakeSwitchFile(music, skip, &late, false));
    CHECK(stream != nullptr && stream->GetInfo().loops && stream->GetInfo().loopEnd == total - skip);
    stream = OpenSwitchOpus(MakeSwitchFile(music, skip, &past, false));
    CHECK(stream != nullptr && !stream->GetInfo().loops);
    stream = OpenSwitchOpus(MakeSwitchFile(music, skip, &wrong, false));
    CHECK(stream != nullptr && !stream->GetInfo().loops);

    // a quick look
    const auto look = [](const Bytes& bytes) {
        return IsSwitchOpus([&bytes](uint64_t offset, void* out, size_t size) {
            const size_t count = offset < bytes.size() ? std::min<uint64_t>(size, bytes.size() - offset) : 0;
            if (count != 0) {
                memcpy(out, &bytes[offset], count);
            }
            return count;
        });
    };
    CHECK(look(file) && !look(Bytes(file.begin(), file.begin() + 0x68)) && !look(Bytes()) && !IsSwitchOpus(nullptr));
    CHECK(!look(MakeOggFile(music, OggShape())));

    // cut off: the whole packets that are there
    stream = OpenSwitchOpus(Bytes(file.begin(), file.begin() + std::ptrdiff_t(file.size() / 2)));
    CHECK(stream != nullptr);
    if (stream != nullptr) {
        const std::vector<int16_t> part = ReadRest(stream.get());
        CHECK(part.size() > 20000 && part.size() < sound.size());
        CHECK(part == Part(sound, skip, skip + part.size() / 2));
    }
    CHECK(OpenSwitchOpus(Bytes(), &error) == nullptr && !error.empty());
    CHECK(OpenSwitchOpus(Bytes(1000), &error) == nullptr && error == "it isn't in the Switch's Opus format");
}

void TestStreams() {
    // one channel, on both sides
    Music music = MakeMusic(1, 1, 0, {0}, 10);
    auto stream = OpenSwitchOpus(MakeSwitchFile(music, 0, nullptr, false));
    CHECK(stream != nullptr && !stream->GetInfo().loops && ReadRest(stream.get()) == Expect(music));

    // several streams in a packet, through every way to pack frames: the first two channels come from different ones
    music = MakeMusic(4, 3, 1, {2, 1, 0, 3}, 20);
    stream = OpenSwitchOpus(MakeSwitchFile(music, 0, nullptr, true));
    CHECK(stream != nullptr && ReadRest(stream.get()) == Expect(music));
    OggShape shape;
    shape.family = 1;
    stream = OpenOggOpus(MakeOggFile(music, shape));
    CHECK(stream != nullptr && stream->GetInfo().channels == 4 && ReadRest(stream.get()) == Expect(music));

    // a place that is not there: silence in the Switch's files (here the right, which then gets the left)
    Music wrong = music;
    wrong.mapping[1] = 9;
    stream = OpenSwitchOpus(MakeSwitchFile(wrong, 0, nullptr, true));
    wrong.mapping[1] = wrong.mapping[0];
    CHECK(stream != nullptr && ReadRest(stream.get()) == Expect(wrong));
    wrong.mapping[1] = 9;
    std::string error;
    CHECK(OpenOggOpus(MakeOggFile(wrong, shape), nullptr, &error) == nullptr && !error.empty());

    // a stream's part that is damaged: a gap filled in, and all of the length
    Bytes file = MakeSwitchFile(music, 0, nullptr, true);
    std::fill_n(file.begin() + 0x60 + 8 + 8 + 1, 60, uint8_t(0xFF));
    stream = OpenSwitchOpus(file);
    CHECK(stream != nullptr && ReadRest(stream.get()).size() == 20 * PACKET_SAMPLES * 2);
}

void TestOgg() {
    const Music music = MakeMusic(2, 1, 1, {0, 1}, 40);
    const std::vector<int16_t> sound = Expect(music);
    OggShape shape;
    shape.skip = 312;
    shape.granule = 40 * PACKET_SAMPLES - 100;
    shape.hasOtherStream = true;
    // the second is a cover picture, larger than any Opus packet may be
    shape.tags = {"LOOPSTART=100", "PICTURE=" + std::string(200000, 'x'), "LOOPLENGTH=2000", ""};
    for (const size_t segments : {size_t(255), size_t(1), size_t(3)}) {
        shape.segments = segments;
        const Bytes file = MakeOggFile(music, shape);
        std::vector<std::string> tags;
        std::string error;
        auto stream = OpenOggOpus(file, [&tags](std::string_view text) { tags.emplace_back(text); }, &error);
        CHECK(IsOgg(file.data(), 4) && stream != nullptr);
        if (stream == nullptr) {
            fprintf(stderr, "%s\n", error.c_str());
            continue;
        }
        CHECK((tags == std::vector<std::string>{"LOOPSTART=100", "LOOPLENGTH=2000", ""}));
        CHECK(stream->GetInfo().length == shape.granule - shape.skip && !stream->GetInfo().loops);
        CHECK(ReadRest(stream.get()) == Part(sound, shape.skip, shape.granule));
        CHECK(stream->Seek(2000) && ReadRest(stream.get()) == Part(sound, shape.skip + 2000, shape.granule));
        CHECK(!stream->Seek(uint32_t(shape.granule) - shape.skip));
    }

    // an output gain of -6 dB
    OggShape quiet;
    quiet.gain = -6 * 256;
    auto stream = OpenOggOpus(MakeOggFile(music, quiet));
    CHECK(stream != nullptr && ReadRest(stream.get()) == Expect(music, 0.501187234f));

    // cut off, or not Ogg Opus
    const Bytes file = MakeOggFile(music, OggShape());
    std::string error;
    CHECK(OpenOggOpus(Bytes(file.begin(), file.end() - 1), nullptr, &error) == nullptr && error == "it is cut short");
    CHECK(OpenOggOpus(Bytes(1000), nullptr, &error) == nullptr && error == "it isn't an Ogg file");
    CHECK(OpenOggOpus(Bytes(), nullptr, &error) == nullptr && !error.empty());
    CHECK(!IsOgg("Ogg", 3) && !IsOgg(nullptr, 9));
}

void TestDamage() {
    Random random;
    const Music plain = MakeMusic(2, 1, 1, {0, 1}, 12), many = MakeMusic(4, 3, 1, {2, 1, 0, 3}, 6);
    const Loop loop = {500, 5000};
    OggShape shape;
    shape.tags = {"LOOPSTART=1", "TITLE=x"};
    shape.segments = 3;
    OggShape surround = shape;
    surround.family = 1;
    const Bytes files[] = {MakeSwitchFile(plain, 120, &loop, false), MakeSwitchFile(many, 120, &loop, true),
                           MakeOggFile(plain, shape), MakeOggFile(many, surround)};
    for (int kind = 0; kind < 4; kind++) {
        int opened = 0;
        for (int i = 0; i < 600; i++) {
            const Bytes bad = Damage(files[kind], i % 2 == 0 ? 0x80 : 0x400, &random);
            const auto stream =
                kind < 2 ? OpenSwitchOpus(bad)
                         : OpenOggOpus(bad, [](std::string_view text) { CHECK(text.size() < 256); });
            if (stream != nullptr) {
                opened++;
                Exercise(stream.get());
            }
        }
        CHECK(opened > 50 && opened < 600);
    }
}

}  // namespace

int main() {
    TestSwitch();
    TestStreams();
    TestOgg();
    TestDamage();
    return Finish();
}

#endif
