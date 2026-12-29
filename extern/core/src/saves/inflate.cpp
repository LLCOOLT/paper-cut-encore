#include "inflate.h"

#include <algorithm>
#include <vector>

namespace pcc {
namespace saves {
namespace {

const int MAX_BITS = 15;
const size_t WINDOW = 32768;  // how far back a repeat can reach

/** A Huffman code by the lengths of its symbols' codes. */
struct Code {
    int counts[MAX_BITS + 1] = {};  // of the codes of each length
    std::vector<int> symbols;       // by length, then by value

    /** False: more codes than the lengths have room for. */
    bool Set(const uint8_t* lengths, int size) {
        int starts[MAX_BITS + 2] = {};
        for (int& count : counts) {
            count = 0;
        }
        for (int i = 0; i < size; i++) {
            counts[lengths[i]]++;
        }
        counts[0] = 0;
        int room = 1;
        for (int length = 1; length <= MAX_BITS; length++) {
            room = room * 2 - counts[length];
            if (room < 0) {
                return false;
            }
            starts[length + 1] = starts[length] + counts[length];
        }
        symbols.assign(size_t(size), 0);
        for (int i = 0; i < size; i++) {
            if (lengths[i] != 0) {
                symbols[size_t(starts[lengths[i]]++)] = i;
            }
        }
        return true;
    }
};

class Inflater {
public:
    Inflater(const Input& input, const Sink& sink) : input_(input), sink_(sink), in_(1 << 16), out_(WINDOW * 2) {}

    InflateResult Run() {
        bool isLast = false;
        while (result_ == INFLATE_GOOD && !isLast) {
            isLast = GetBits(1) != 0;
            const int kind = GetBits(2);
            if (result_ != INFLATE_GOOD) {
                break;
            }
            if (kind == 0) {
                CopyStored();
            } else if (kind == 1) {
                SetFixedCodes();
                ReadBlock();
            } else if (kind == 2 && ReadCodes()) {
                ReadBlock();
            } else {
                Fail(INFLATE_DAMAGED);
            }
        }
        if (result_ == INFLATE_GOOD) {
            Flush();
        }
        return result_;
    }

private:
    void Fail(InflateResult result) {
        if (result_ == INFLATE_GOOD) {
            result_ = result;
        }
    }

    int GetByte() {
        if (at_ == size_) {
            size_ = input_(in_.data(), in_.size());
            at_ = 0;
            if (size_ == 0) {
                Fail(INFLATE_CUT_SHORT);
                return 0;
            }
        }
        return in_[at_++];
    }

    int GetBits(int count) {
        while (bitCount_ < count) {
            bits_ |= uint32_t(GetByte()) << bitCount_;
            bitCount_ += 8;
        }
        const int value = int(bits_ & ((1u << count) - 1));
        bits_ >>= count;
        bitCount_ -= count;
        return value;
    }

    /** The codes of a length are numbers in a row, those of the next begin at twice the one after the last. */
    int GetSymbol(const Code& code) {
        int value = 0, first = 0, index = 0;
        for (int length = 1; length <= MAX_BITS && result_ == INFLATE_GOOD; length++) {
            value = value * 2 + GetBits(1);
            const int count = code.counts[length];
            if (value - first < count) {
                return code.symbols[size_t(index + value - first)];
            }
            index += count;
            first = (first + count) * 2;
        }
        Fail(INFLATE_DAMAGED);
        return -1;
    }

    void Flush() {
        if (outSize_ > sent_ && !sink_(out_.data() + sent_, outSize_ - sent_)) {
            Fail(INFLATE_STOPPED);
        }
        sent_ = outSize_;
    }

    void Put(uint8_t byte) {
        if (outSize_ == out_.size()) {
            Flush();
            // (the last WINDOW bytes stay in reach)
            std::copy(out_.end() - std::ptrdiff_t(WINDOW), out_.end(), out_.begin());
            outSize_ = sent_ = WINDOW;
        }
        out_[outSize_++] = byte;
    }

    void CopyStored() {
        bits_ = 0;  // the rest of the byte
        bitCount_ = 0;
        const int size = GetBits(16);
        if ((GetBits(16) ^ size) != 0xffff) {
            Fail(INFLATE_DAMAGED);
        }
        for (int i = 0; i < size && result_ == INFLATE_GOOD; i++) {
            Put(uint8_t(GetByte()));
        }
    }

    void SetFixedCodes() {
        uint8_t lengths[288 + 30];
        for (int i = 0; i < 288; i++) {
            lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        }
        for (int i = 0; i < 30; i++) {
            lengths[288 + i] = 5;
        }
        values_.Set(lengths, 288);
        distances_.Set(lengths + 288, 30);
    }

    bool ReadCodes() {
        static const uint8_t ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        const int valueCount = GetBits(5) + 257, distanceCount = GetBits(5) + 1, lengthCount = GetBits(4) + 4;
        uint8_t lengths[288 + 32] = {};
        if (valueCount > 286 || distanceCount > 30) {
            return false;
        }
        for (int i = 0; i < lengthCount; i++) {
            lengths[ORDER[i]] = uint8_t(GetBits(3));
        }
        Code code;
        if (!code.Set(lengths, 19)) {
            return false;
        }
        std::fill(lengths, lengths + 19, uint8_t(0));
        const int count = valueCount + distanceCount;
        for (int i = 0; i < count;) {
            const int symbol = GetSymbol(code);
            if (symbol < 0) {
                return false;
            }
            if (symbol < 16) {
                lengths[i++] = uint8_t(symbol);
                continue;
            }
            if (symbol == 16 && i == 0) {
                return false;
            }
            const uint8_t repeated = symbol == 16 ? lengths[i - 1] : uint8_t(0);
            const int times = symbol == 16 ? 3 + GetBits(2) : symbol == 17 ? 3 + GetBits(3) : 11 + GetBits(7);
            if (i + times > count) {
                return false;
            }
            for (int n = 0; n < times; n++) {
                lengths[i++] = repeated;
            }
        }
        // (256, the end of the block, must have a code)
        return result_ == INFLATE_GOOD && lengths[256] != 0 && values_.Set(lengths, valueCount) &&
               distances_.Set(lengths + valueCount, distanceCount);
    }

    void ReadBlock() {
        while (result_ == INFLATE_GOOD) {
            const int symbol = GetSymbol(values_);
            if (symbol < 0 || symbol == 256) {
                return;
            }
            if (symbol < 256) {
                Put(uint8_t(symbol));
                continue;
            }
            // lengths: 3 to 10 one by one, then four to each number of extra bits; 258 has a symbol of its own
            const int l = symbol - 257;
            if (l > 28) {
                Fail(INFLATE_DAMAGED);
                return;
            }
            int length = 258;
            if (l < 8) {
                length = 3 + l;
            } else if (l < 28) {
                const int extra = l / 4 - 1;
                length = 3 + ((4 + l % 4) << extra) + GetBits(extra);
            }
            // distances: 1 to 4 one by one, then two to each number of extra bits
            const int d = GetSymbol(distances_);
            if (d < 0 || d > 29) {
                Fail(INFLATE_DAMAGED);
                return;
            }
            size_t distance = size_t(d) + 1;
            if (d >= 4) {
                const int extra = d / 2 - 1;
                distance = 1 + (size_t(2 + d % 2) << extra) + size_t(GetBits(extra));
            }
            if (distance > outSize_) {
                Fail(INFLATE_DAMAGED);
                return;
            }
            for (int i = 0; i < length && result_ == INFLATE_GOOD; i++) {
                Put(uint8_t(out_[outSize_ - distance]));
            }
        }
    }

    const Input& input_;
    const Sink& sink_;
    InflateResult result_ = INFLATE_GOOD;
    std::vector<uint8_t> in_;
    size_t at_ = 0, size_ = 0;
    uint32_t bits_ = 0;
    int bitCount_ = 0;
    std::vector<uint8_t> out_;  // what was unpacked last, and of it, sent_ bytes went to the sink
    size_t outSize_ = 0, sent_ = 0;
    Code values_, distances_;
};

}  // namespace

InflateResult Inflate(const Input& input, const Sink& sink) { return Inflater(input, sink).Run(); }

}  // namespace saves
}  // namespace pcc
