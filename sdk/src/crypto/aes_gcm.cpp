// AES-256 (FIPS 197) in Galois/Counter Mode (SP 800-38D). Nothing branches on the key or the data; only the S-box is
// read at secret places (see Box).

#include <stdint.h>
#include <string.h>

#include "nn/crypto/crypto_Aes256Gcm.h"

namespace nn {
namespace crypto {
namespace {

const size_t BLOCK = 16;
const size_t KEY_SIZE = 32;
const int ROUNDS = 14;

/** Multiplication in AES's field, GF(2^8). */
uint8_t Multiply(uint8_t a, uint8_t b) {
    unsigned product = 0;
    unsigned x = a;
    for (int bit = 0; bit < 8; bit++) {
        product ^= x & (0u - ((b >> bit) & 1u));
        x = (x << 1) ^ (0x11bu & (0u - (x >> 7)));
    }
    return static_cast<uint8_t>(product);
}

/** The S-box of FIPS 197 5.1.1: the inverse (the 254th power), then the affine map. */
uint8_t SubByte(uint8_t value) {
    uint8_t power = value;
    uint8_t inverse = 1;
    for (int bit = 1; bit < 8; bit++) {
        power = Multiply(power, power);
        inverse = Multiply(inverse, power);
    }
    const unsigned twice = inverse | inverse << 8;
    return static_cast<uint8_t>(inverse ^ (twice >> 4) ^ (twice >> 5) ^ (twice >> 6) ^ (twice >> 7) ^ 0x63);
}

struct Sbox {
    uint8_t value[256];
};

// A table is indexed by secret bytes, which the cache can give away; the saves' key is in the game anyway, and the
// computed form is too slow for whole files. So the table is filled once from the definition.
const Sbox& Box() {
    static const Sbox box = [] {
        Sbox made;
        for (int i = 0; i < 256; i++) {
            made.value[i] = SubByte(static_cast<uint8_t>(i));
        }
        return made;
    }();
    return box;
}

class Aes256 {
public:
    explicit Aes256(const uint8_t* key) : m_Box(Box().value) {
        memcpy(m_Keys, key, KEY_SIZE);
        uint8_t constant = 1;
        for (size_t i = KEY_SIZE; i < sizeof(m_Keys); i += 4) {
            uint8_t word[4];
            memcpy(word, &m_Keys[i - 4], 4);
            if (i % KEY_SIZE == 0) {
                const uint8_t first = word[0];
                word[0] = m_Box[word[1]] ^ constant;
                word[1] = m_Box[word[2]];
                word[2] = m_Box[word[3]];
                word[3] = m_Box[first];
                constant = Double(constant);
            } else if (i % KEY_SIZE == 16) {
                for (uint8_t& byte : word) {
                    byte = m_Box[byte];
                }
            }
            for (int j = 0; j < 4; j++) {
                m_Keys[i + j] = m_Keys[i - KEY_SIZE + j] ^ word[j];
            }
        }
    }

    void Encrypt(const uint8_t* in, uint8_t* out) const {
        uint8_t state[BLOCK];
        for (size_t i = 0; i < BLOCK; i++) {
            state[i] = in[i] ^ m_Keys[i];
        }
        for (int round = 1; round <= ROUNDS; round++) {
            // SubBytes and ShiftRows in one: the state is stored column by column.
            uint8_t next[BLOCK];
            for (size_t i = 0; i < BLOCK; i++) {
                next[i] = m_Box[state[(i + (i % 4) * 4) % BLOCK]];
            }
            if (round != ROUNDS) {
                for (size_t column = 0; column < BLOCK; column += 4) {
                    uint8_t* c = &next[column];
                    const uint8_t all = c[0] ^ c[1] ^ c[2] ^ c[3];
                    const uint8_t first = c[0];
                    for (int row = 0; row < 4; row++) {
                        const uint8_t following = row == 3 ? first : c[row + 1];
                        c[row] ^= all ^ Double(c[row] ^ following);
                    }
                }
            }
            for (size_t i = 0; i < BLOCK; i++) {
                state[i] = next[i] ^ m_Keys[round * BLOCK + i];
            }
        }
        memcpy(out, state, BLOCK);
    }

private:
    static uint8_t Double(uint8_t value) { return static_cast<uint8_t>(value << 1 ^ (0x1b & (0 - (value >> 7)))); }

    const uint8_t* m_Box;
    uint8_t m_Keys[(ROUNDS + 1) * BLOCK];
};

/** A block of GHASH as two big-endian halves. */
struct Field {
    uint64_t high;
    uint64_t low;
};

uint64_t Load64(const uint8_t* bytes) {
    uint64_t value = 0;
    for (int i = 0; i < 8; i++) {
        value = value << 8 | bytes[i];
    }
    return value;
}

void Store64(uint8_t* bytes, uint64_t value) {
    for (int i = 7; i >= 0; i--) {
        bytes[i] = static_cast<uint8_t>(value);
        value >>= 8;
    }
}

class Ghash {
public:
    explicit Ghash(const uint8_t* key) : m_Key{Load64(key), Load64(key + 8)}, m_Value{0, 0} {}

    /** Takes `size` bytes, the last block filled up with zeros. */
    void Update(const uint8_t* data, size_t size) {
        while (size != 0) {
            uint8_t block[BLOCK] = {};
            const size_t count = size < BLOCK ? size : BLOCK;
            memcpy(block, data, count);
            data += count;
            size -= count;
            m_Value.high ^= Load64(block);
            m_Value.low ^= Load64(block + 8);
            MultiplyByKey();
        }
    }

    /** The block of the two lengths ends the hash. */
    void Finish(uint64_t firstSize, uint64_t secondSize, uint8_t* out) {
        uint8_t block[BLOCK];
        Store64(block, firstSize * 8);
        Store64(block + 8, secondSize * 8);
        Update(block, BLOCK);
        Store64(out, m_Value.high);
        Store64(out + 8, m_Value.low);
    }

private:
    // SP 800-38D algorithm 1, with masks in place of its branches.
    void MultiplyByKey() {
        Field product = {0, 0};
        Field v = m_Key;
        for (int i = 0; i < 128; i++) {
            const uint64_t word = i < 64 ? m_Value.high : m_Value.low;
            const uint64_t take = 0 - ((word >> (63 - i % 64)) & 1);
            product.high ^= v.high & take;
            product.low ^= v.low & take;
            const uint64_t reduce = 0 - (v.low & 1);
            v.low = v.low >> 1 | v.high << 63;
            v.high = v.high >> 1 ^ (0xe100000000000000ULL & reduce);
        }
        m_Value = product;
    }

    Field m_Key;
    Field m_Value;
};

void Increment(uint8_t* counter) {
    for (int i = 15; i >= 12 && ++counter[i] == 0; i--) {
    }
}

size_t Crypt(bool decrypt, void* dst, size_t dstSize, void* mac, size_t macSize, const void* key, size_t keySize,
             const void* iv, size_t ivSize, const void* src, size_t srcSize, const void* aad, size_t aadSize) {
    // The last test catches the game's size for a file shorter than its header, which wraps around.
    if (keySize != KEY_SIZE || key == nullptr || iv == nullptr || ivSize == 0 || mac == nullptr || macSize < 4 ||
        macSize > BLOCK || srcSize > dstSize || static_cast<uint64_t>(srcSize) > 0xfffffffe0ULL ||
        (srcSize != 0 && (src == nullptr || dst == nullptr)) || (aadSize != 0 && aad == nullptr)) {
        return 0;
    }
    const Aes256 aes(static_cast<const uint8_t*>(key));
    uint8_t hashKey[BLOCK] = {};
    aes.Encrypt(hashKey, hashKey);

    uint8_t counter[BLOCK] = {};
    if (ivSize == 12) {
        memcpy(counter, iv, 12);
        counter[15] = 1;
    } else {
        Ghash hash(hashKey);
        hash.Update(static_cast<const uint8_t*>(iv), ivSize);
        hash.Finish(0, ivSize, counter);
    }
    uint8_t tagMask[BLOCK];
    aes.Encrypt(counter, tagMask);

    Ghash hash(hashKey);
    hash.Update(static_cast<const uint8_t*>(aad), aadSize);
    const uint8_t* in = static_cast<const uint8_t*>(src);
    uint8_t* out = static_cast<uint8_t*>(dst);
    for (size_t done = 0; done < srcSize; done += BLOCK) {
        const size_t count = srcSize - done < BLOCK ? srcSize - done : BLOCK;
        uint8_t stream[BLOCK];
        Increment(counter);
        aes.Encrypt(counter, stream);
        // The hash is over the ciphertext: taken before decrypting, which may be in place.
        if (decrypt) {
            hash.Update(in + done, count);
        }
        for (size_t i = 0; i < count; i++) {
            out[done + i] = in[done + i] ^ stream[i];
        }
        if (!decrypt) {
            hash.Update(out + done, count);
        }
    }
    uint8_t tag[BLOCK];
    hash.Finish(aadSize, srcSize, tag);
    for (size_t i = 0; i < macSize; i++) {
        static_cast<uint8_t*>(mac)[i] = tag[i] ^ tagMask[i];
    }
    return srcSize;
}

}  // namespace

size_t EncryptAes256Gcm(void* dst, size_t dstSize, void* mac, size_t macSize, const void* key, size_t keySize,
                        const void* iv, size_t ivSize, const void* src, size_t srcSize, const void* aad,
                        size_t aadSize) {
    return Crypt(false, dst, dstSize, mac, macSize, key, keySize, iv, ivSize, src, srcSize, aad, aadSize);
}

// The SDK's functions give the tag back and leave comparing it to the caller.
size_t DecryptAes256Gcm(void* dst, size_t dstSize, void* mac, size_t macSize, const void* key, size_t keySize,
                        const void* iv, size_t ivSize, const void* src, size_t srcSize, const void* aad,
                        size_t aadSize) {
    return Crypt(true, dst, dstSize, mac, macSize, key, keySize, iv, ivSize, src, srcSize, aad, aadSize);
}

}  // namespace crypto
}  // namespace nn
