#include "check.h"
#include "data.h"

using namespace pcc::audio;

namespace {

const uint32_t BLOCK_SIZE = 32, BLOCK_SAMPLES = 56, LAST_SAMPLES = 23, LAST_PADDED = 32;

struct Shape {
    int codec = 2, channels = 2;
    uint32_t blocks = 6, loopStart = 100;
    bool loops = true;
};

struct Made {
    Bytes file;
    std::vector<int16_t> sound;  // what must come out
};

int16_t Clamp(int64_t v) {
    return int16_t(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
}

void Set(Bytes* file, size_t at, uint32_t value, int size) {
    for (int i = 0; i < size; i++) {
        (*file)[at + i] = uint8_t(value >> 8 * (size - 1 - i));
    }
}

/** A file of random data, and its decode by the format's formula. */
Made Make(const Shape& shape) {
    Random random;
    const uint32_t samples = shape.codec == 2 ? BLOCK_SAMPLES : shape.codec == 1 ? BLOCK_SIZE / 2 : BLOCK_SIZE;
    const uint32_t lastSamples = std::min(LAST_SAMPLES, samples - 1);
    const uint32_t length = (shape.blocks - 1) * samples + lastSamples;
    const uint32_t headAt = 0x40, headSize = 0x200, dataAt = headAt + headSize + 0x20;
    Made made;
    Bytes& file = made.file;
    file.resize(dataAt + size_t(shape.channels) * ((shape.blocks - 1) * BLOCK_SIZE + LAST_PADDED));
    for (size_t i = dataAt; i < file.size(); i++) {
        file[i] = uint8_t(random.Get(256));
    }
    memcpy(file.data(), "RSTM", 4);
    Set(&file, 4, 0xFEFF, 2);
    Set(&file, 0x10, headAt, 4);
    Set(&file, 0x14, headSize, 4);
    memcpy(&file[headAt], "HEAD", 4);
    const uint32_t body = headAt + 8, stream = 0x18, channels = 0x60;
    Set(&file, body + 4, stream, 4);
    Set(&file, body + 20, channels, 4);
    const uint32_t s = body + stream;
    file[s] = uint8_t(shape.codec);
    file[s + 1] = shape.loops;
    file[s + 2] = uint8_t(shape.channels);
    Set(&file, s + 4, 32000, 2);
    const uint32_t values[] = {shape.loopStart, length, dataAt, shape.blocks, BLOCK_SIZE, samples,
                               LAST_PADDED,     lastSamples, LAST_PADDED};
    for (int i = 0; i < 9; i++) {
        Set(&file, s + 8 + i * 4, values[i], 4);
    }
    file[body + channels] = uint8_t(shape.channels);
    made.sound.resize(length * 2);
    for (int c = 0; c < std::min(shape.channels, 2); c++) {
        const uint32_t info = 0x80 + c * 0x40;
        Set(&file, body + channels + 4 + c * 8 + 4, info, 4);
        Set(&file, body + info + 4, info + 8, 4);
        const uint32_t adpcm = body + info + 8;
        int coefficients[16];
        for (int i = 0; i < 16; i++) {
            coefficients[i] = i % 2 == 0 ? 2000 + 100 * i : -900 - 10 * i;
            Set(&file, adpcm + i * 2, uint32_t(coefficients[i]), 2);
        }
        int64_t last = 300, before = -200;
        Set(&file, adpcm + 0x24, uint32_t(last), 2);
        Set(&file, adpcm + 0x26, uint32_t(before), 2);
        for (uint32_t i = 0; i < length; i++) {
            const uint32_t block = i / samples, in = i % samples;
            const uint32_t size = block + 1 == shape.blocks ? LAST_PADDED : BLOCK_SIZE;
            uint8_t* bytes = &file[dataAt + block * BLOCK_SIZE * shape.channels + c * size];
            int16_t value;
            if (shape.codec == 0) {
                value = int16_t(int8_t(bytes[in]) * 256);
            } else if (shape.codec == 1) {
                value = int16_t(bytes[in * 2] << 8 | bytes[in * 2 + 1]);
            } else {
                uint8_t* frame = bytes + in / 14 * 8;
                if (in % 14 == 0) {
                    frame[0] = uint8_t((frame[0] & 0x70) | random.Get(11));
                }
                const int byte = frame[1 + in % 14 / 2], raw = in % 14 % 2 == 0 ? byte >> 4 : byte & 15;
                const int64_t nibble = raw < 8 ? raw : raw - 16;
                const int* pair = coefficients + (frame[0] >> 4) * 2;
                if (i == shape.loopStart) {
                    Set(&file, adpcm + 0x2A, uint32_t(last), 2);
                    Set(&file, adpcm + 0x2C, uint32_t(before), 2);
                }
                value = Clamp((nibble * (2048 << (frame[0] & 15)) + 1024 + pair[0] * last + pair[1] * before) >> 11);
                before = last;
                last = value;
            }
            made.sound[i * 2 + c] = value;
            if (shape.channels == 1) {
                made.sound[i * 2 + 1] = value;
            }
        }
    }
    return made;
}

ReadFunction From(const Bytes& file) {
    return [&file](uint64_t offset, void* out, size_t size) {
        const size_t count = offset < file.size() ? std::min<uint64_t>(size, file.size() - offset) : 0;
        if (count != 0) {
            memcpy(out, &file[offset], count);
        }
        return count;
    };
}

/** Whether the stream goes on from here as `sound` does from `frame`. */
bool PlaysFrom(Stream* stream, const std::vector<int16_t>& sound, uint32_t frame) {
    return ReadRest(stream, 13) == std::vector<int16_t>(sound.begin() + frame * 2, sound.end());
}

void TestAdpcm() {
    // no prediction: each sample is its nibble times the scale (4)
    const uint8_t frame[8] = {0x02, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE};
    const int16_t none[16] = {};
    int16_t last = 0, before = 0, out[14];
    DecodeAdpcm(frame, none, &last, &before, out, 14);
    CHECK(out[0] == 4 && out[1] == 8 && out[7] == -32 && out[8] == -28 && out[13] == -8);
    CHECK(last == -8 && before == -12);
    // the largest numbers a damaged file can have
    int16_t large[16];
    std::fill_n(large, 16, int16_t(-32768));
    last = before = -32768;
    const uint8_t loud[8] = {0x0F, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77};
    DecodeAdpcm(loud, large, &last, &before, out, 14);
    CHECK(out[0] == 32767);
}

void TestPlaying() {
    for (int codec = 0; codec <= 2; codec++) {
        for (int channels = 1; channels <= 3; channels++) {
            Shape shape;
            shape.codec = codec;
            shape.channels = channels;
            shape.loopStart = 60;
            const Made made = Make(shape);
            std::string error;
            const auto stream = OpenBrstm(From(made.file), &error);
            CHECK(stream != nullptr);
            if (stream == nullptr) {
                fprintf(stderr, "%s\n", error.c_str());
                continue;
            }
            const StreamInfo& info = stream->GetInfo();
            const uint32_t length = uint32_t(made.sound.size() / 2);
            CHECK(info.channels == channels && info.rate == 32000 && info.length == length);
            CHECK(info.loops && info.loopStart == 60 && info.loopEnd == length);
            // seeks before anything is decoded, to every kind of place, then after
            Random random;
            for (int i = 0; i < 300; i++) {
                const uint32_t frame = i == 0 ? length - 1 : i == 1 ? 60 : i == 2 ? 3 : random.Get(length);
                int16_t two[2];
                CHECK(stream->Seek(frame) && stream->Read(two, 1) == 1);
                CHECK(two[0] == made.sound[frame * 2] && two[1] == made.sound[frame * 2 + 1]);
            }
            CHECK(stream->Seek(0) && PlaysFrom(stream.get(), made.sound, 0));
            CHECK(stream->Seek(60) && PlaysFrom(stream.get(), made.sound, 60));
            int16_t two[2];
            CHECK(stream->Read(two, 1) == 0);
            CHECK(stream->Seek(5) && !stream->Seek(length) && PlaysFrom(stream.get(), made.sound, 5));
        }
    }
    Shape once;
    once.loops = false;
    const Made made = Make(once);
    const auto stream = OpenBrstm(From(made.file));
    CHECK(stream != nullptr && !stream->GetInfo().loops && stream->GetInfo().loopEnd == 0);
    CHECK(stream != nullptr && PlaysFrom(stream.get(), made.sound, 0));
}

void TestDamage() {
    const Made made = Make(Shape());
    std::string error;
    Bytes bad = made.file;
    bad[3] = 'X';
    CHECK(OpenBrstm(From(bad), &error) == nullptr && error == "not a BRSTM");
    CHECK(OpenBrstm(From(Bytes()), &error) == nullptr && error == "too short");
    CHECK(OpenBrstm(nullptr) == nullptr);

    // cut off: what is there, up to the last whole block
    bad = made.file;
    bad.resize(bad.size() - 2 * LAST_PADDED - 1);
    auto stream = OpenBrstm(From(bad));
    CHECK(stream != nullptr);
    if (stream != nullptr) {
        const std::vector<int16_t> sound = ReadRest(stream.get());
        CHECK(sound.size() == 4 * BLOCK_SAMPLES * 2);
        CHECK(std::equal(sound.begin(), sound.end(), made.sound.begin()));
        CHECK(!stream->Seek(5 * BLOCK_SAMPLES));
        // the failed read has spoilt no block that is still to be heard
        CHECK(stream->Seek(3 * BLOCK_SAMPLES + 1));
        const std::vector<int16_t> again = ReadRest(stream.get());
        CHECK(again.size() == (BLOCK_SAMPLES - 1) * 2 &&
              std::equal(again.begin(), again.end(), made.sound.begin() + (3 * BLOCK_SAMPLES + 1) * 2));
    }

    // a last block with fewer bytes than samples ends in silence
    Shape pcm;
    pcm.codec = 1;
    pcm.loopStart = 0;
    Made plain = Make(pcm);
    Set(&plain.file, 0x40 + 8 + 0x18 + 32, 8, 4);
    stream = OpenBrstm(From(plain.file));
    CHECK(stream != nullptr);
    if (stream != nullptr) {
        const std::vector<int16_t> sound = ReadRest(stream.get());
        const size_t cut = (5 * 16 + 4) * 2;
        CHECK(sound.size() == plain.sound.size());
        CHECK(std::equal(sound.begin(), sound.begin() + cut, plain.sound.begin()));
        CHECK(std::count(sound.begin() + cut, sound.end(), 0) == std::ptrdiff_t(sound.size() - cut));
    }

    Random random;
    int opened = 0;
    for (int i = 0; i < 40000; i++) {
        const Bytes damaged = Damage(made.file, 0x240, &random);
        stream = OpenBrstm(From(damaged));
        if (stream != nullptr) {
            opened++;
            Exercise(stream.get());
        }
    }
    CHECK(opened > 1000 && opened < 40000);
}

}  // namespace

int main() {
    TestAdpcm();
    TestPlaying();
    TestDamage();
    return Finish();
}
