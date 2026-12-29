// AES-256-GCM against the test cases of the GCM specification (McGrew and Viega, appendix B; cases 13 to 18), which
// NIST's validation uses.

#include <string.h>

#include <string>
#include <vector>

#include "check.h"
#include "nn/crypto/crypto_Aes256Gcm.h"

typedef std::vector<uint8_t> Bytes;

static Bytes Hex(const std::string& text) {
    Bytes bytes;
    for (size_t i = 0; i + 1 < text.size(); i += 2) {
        bytes.push_back(static_cast<uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
    }
    return bytes;
}

static void Case(const std::string& keyHex, const std::string& ivHex, const std::string& aadHex,
                 const std::string& plainHex, const std::string& cipherHex, const std::string& tagHex) {
    const Bytes key = Hex(keyHex), iv = Hex(ivHex), aad = Hex(aadHex), plain = Hex(plainHex), cipher = Hex(cipherHex),
                tag = Hex(tagHex);
    Bytes out(plain.size() + 1, 0xee);
    uint8_t mac[16] = {};
    CHECK(nn::crypto::EncryptAes256Gcm(out.data(), plain.size(), mac, 16, key.data(), key.size(), iv.data(), iv.size(),
                                       plain.data(), plain.size(), aad.data(), aad.size()) == plain.size());
    CHECK(Bytes(out.begin(), out.end() - 1) == cipher && out.back() == 0xee);
    CHECK(Bytes(mac, mac + 16) == tag);
    memset(mac, 0, sizeof(mac));
    // In place.
    CHECK(nn::crypto::DecryptAes256Gcm(out.data(), plain.size(), mac, 16, key.data(), key.size(), iv.data(), iv.size(),
                                       out.data(), plain.size(), aad.data(), aad.size()) == plain.size());
    CHECK(Bytes(out.begin(), out.end() - 1) == plain);
    CHECK(Bytes(mac, mac + 16) == tag);
}

int main() {
    const std::string zeroKey(64, '0');
    Case(zeroKey, std::string(24, '0'), "", "", "", "530f8afbc74536b9a963b4f1c4cb738b");
    Case(zeroKey, std::string(24, '0'), "", std::string(32, '0'), "cea7403d4d606b6e074ec5d3baf39d18",
         "d0d1c8a799996bf0265b98b5d48ab919");

    const std::string key = "feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308";
    const std::string plain =
        "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
        "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255";
    const std::string cipher =
        "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
        "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad";
    Case(key, "cafebabefacedbaddecaf888", "", plain, cipher, "b094dac5d93471bdec1a502270e3cc6c");

    const std::string aad = "feedfacedeadbeeffeedfacedeadbeefabaddad2";
    const std::string shortPlain = plain.substr(0, 120);
    Case(key, "cafebabefacedbaddecaf888", aad, shortPlain, cipher.substr(0, 120), "76fc6ece0f4e1768cddf8853bb2d551b");
    Case(key, "cafebabefacedbad", aad, shortPlain,
         "c3762df1ca787d32ae47c13bf19844cbaf1ae14d0b976afac52ff7d79bba9de0"
         "feb582d33934a4f0954cc2363bc73f7862ac430e64abe499f47c9b1f",
         "3a337dbf46a792c45e454913fe2ea8f2");
    Case(key,
         "9313225df88406e555909c5aff5269aa6a7a9538534f7da1e4c303d2a318a728"
         "c3c0c95156809539fcf0e2429a6b525416aedbf5a0de6a57a637b39b",
         aad, shortPlain,
         "5a8def2f0c9e53f1f75d7853659e2a20eeb2b22aafde6419a058ab4f6f746bf4"
         "0fc0c3b780f244452da3ebf1c5d82cdea2418997200ef82e44ae7e3f",
         "a44a8266ee1c8eb0c8b5d4cf5ae9f19a");

    // As the game calls it: a 32-byte IV, and a size that wrapped around for a file cut short.
    const Bytes k = Hex(key);
    uint8_t iv[32] = {1, 2, 3};
    uint8_t data[64] = {4, 5, 6};
    uint8_t mac[16] = {};
    CHECK(nn::crypto::DecryptAes256Gcm(data, 64, mac, 16, k.data(), 32, iv, 32, data, static_cast<size_t>(-8), nullptr,
                                       0) == 0);
    CHECK(data[0] == 4);
    CHECK(nn::crypto::EncryptAes256Gcm(data, 64, mac, 16, k.data(), 16, iv, 32, data, 8, nullptr, 0) == 0);
    CHECK(nn::crypto::EncryptAes256Gcm(data, 7, mac, 16, k.data(), 32, iv, 32, data, 8, nullptr, 0) == 0);
    uint8_t full[16], truncated[16] = {};
    uint8_t copy[64];
    nn::crypto::EncryptAes256Gcm(copy, 64, full, 16, k.data(), 32, iv, 32, data, 64, nullptr, 0);
    nn::crypto::EncryptAes256Gcm(copy, 64, truncated, 12, k.data(), 32, iv, 32, data, 64, nullptr, 0);
    CHECK(memcmp(full, truncated, 12) == 0 && truncated[12] == 0);

    uint8_t a[32] = {}, b[32] = {};
    nn::crypto::GenerateCryptographicallyRandomBytes(a, 32);
    nn::crypto::GenerateCryptographicallyRandomBytes(b, 32);
    nn::crypto::GenerateCryptographicallyRandomBytes(nullptr, 0);
    CHECK(memcmp(a, b, 32) != 0);
    return Report("test_crypto");
}
