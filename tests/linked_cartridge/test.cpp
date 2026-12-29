// The reader of linked cartridges, with invented data only: a tiny sprite of two colours made up here.

#include <stdio.h>
#include <string.h>

#include "linked_cartridge/cartridge.h"
#include "linked_cartridge/sprites.h"

using namespace pce::cartridge;

static int s_Failures;
#define CHECK(condition) \
    if (!(condition)) { \
        printf("FAIL line %d: %s\n", __LINE__, #condition); \
        s_Failures++; \
    }

static void Add16(Bytes* out, int value) {
    out->push_back(static_cast<uint8_t>(value >> 8));
    out->push_back(static_cast<uint8_t>(value));
}
static void Add32(Bytes* out, uint32_t value) {
    Add16(out, value >> 16);
    Add16(out, value & 0xffff);
}
static View TextView(const char* text) { return View(reinterpret_cast<const uint8_t*>(text), strlen(text)); }

/** Packs without any repeats. */
static Bytes Pack(const Bytes& data) {
    const uint32_t words = static_cast<uint32_t>((data.size() + 31) / 32);
    Bytes out;
    Add32(&out, 0x59617930);  // "Yay0"
    Add32(&out, static_cast<uint32_t>(data.size()));
    Add32(&out, 16 + words * 4);
    Add32(&out, 16 + words * 4);
    for (uint32_t i = 0; i < words; i++) {
        Add32(&out, 0xffffffff);
    }
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

/** One picture of 2 x 1 pixels, two palettes, one animation of two parts of which the second moves with the first. */
static Bytes MakeSprite() {
    Bytes out;
    const uint32_t pictures = 0x18, palettes = 0x20, animation = 0x2c, first = 0x38, second = 0x44;
    const uint32_t picture = 0x50, pixels = 0x58, palette = 0x5c, other = 0x7c, commands = 0x9c;
    Add32(&out, pictures); Add32(&out, palettes); Add32(&out, 2); Add32(&out, 1);
    Add32(&out, animation); Add32(&out, 0xffffffff);
    Add32(&out, picture); Add32(&out, 0xffffffff);
    Add32(&out, palette); Add32(&out, other); Add32(&out, 0xffffffff);
    Add32(&out, first); Add32(&out, second); Add32(&out, 0xffffffff);
    Add32(&out, commands); Add16(&out, 24); Add16(&out, 1); Add16(&out, 2); Add16(&out, 3);
    Add32(&out, commands + 24); Add16(&out, 6); Add16(&out, 10); Add16(&out, 0); Add16(&out, 0);
    Add32(&out, pixels); out.push_back(2); out.push_back(1); out.push_back(0); out.push_back(0xff);
    out.push_back(0x10); out.push_back(0); out.push_back(0); out.push_back(0);
    for (int i = 0; i < 16; i++) { Add16(&out, i == 1 ? 0xf801 : 0); }  // 1: red
    for (int i = 0; i < 16; i++) { Add16(&out, i == 1 ? 0x003f : 0); }  // 1: blue
    // Shows the picture for 2 frames; moved, turned and twice as wide for 3; nothing for ever.
    const int list[] = {0x1000, 2, 0x3000, 5, -6, 7, 0x4fff, 0, 90, 0x5001, 200, 3};
    for (int value : list) { Add16(&out, value); }
    Add16(&out, 0x8100); Add16(&out, 0x1000); Add16(&out, 0);
    return out;
}

static void TestFile() {
    CHECK(GetSha1(View()) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(GetSha1(TextView("abc")) == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(GetSha1(TextView("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
          "84983e441c3bd26ebaae4aa1f95129e5e54670f1");

    CHECK(IsUtf8("") && IsUtf8("C:/a b") && IsUtf8("\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80"));
    for (const char* text : {"\x80", "\xc3", "\xc3x", "\xc0\x80", "\xe0\x80\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xff"}) {
        CHECK(!IsUtf8(text));
    }
    CHECK(FindReleaseByName("US") != nullptr && FindReleaseByName("") == nullptr);

    Bytes big(0x1000);
    const uint8_t start[] = {0x80, 0x37, 0x12, 0x40, 1, 2, 3, 4};
    memcpy(big.data(), start, sizeof(start));
    Bytes swapped = big, little = big;
    for (size_t i = 0; i < big.size(); i++) {
        swapped[i] = big[i ^ 1];
        little[i] = big[i ^ 3];
    }
    CHECK(MakeBigEndian(&swapped) && swapped == big);
    CHECK(MakeBigEndian(&little) && little == big);
    Bytes nothing(0x1000);
    CHECK(!MakeBigEndian(&nothing));

    Cartridge cartridge;
    CHECK(cartridge.Open(Bytes(nothing)) == LINK_NOT_A_CARTRIDGE);
    CHECK(cartridge.Open(Bytes(big)) == LINK_UNKNOWN_GAME);
    memcpy(&big[0x3b], "NMQE", 4);
    CHECK(cartridge.Open(Bytes(big)) == LINK_CHANGED_COPY);
    CHECK(!cartridge.IsOpen() && cartridge.GetSprites().size() == 0);
}

static void TestUnpack() {
    // "ab", then 5 bytes from 2 back: "ababa".
    Bytes packed;
    Add32(&packed, 0x59617930);
    Add32(&packed, 7);
    Add32(&packed, 20);
    Add32(&packed, 22);
    Add32(&packed, 0xc0000000);
    Add16(&packed, 0x3001);
    packed.push_back('a');
    packed.push_back('b');
    Bytes out;
    CHECK(Unpack(View(packed), &out) && out.size() == 7 && memcmp(out.data(), "abababa", 7) == 0);
    CHECK(!Unpack(View(packed), &out, 6));
    // Cut off anywhere it is refused.
    for (size_t size = 0; size < packed.size(); size++) {
        CHECK(!Unpack(View(packed.data(), size), &out) && out.empty());
    }
    packed[21] = 9;  // from before the beginning
    CHECK(!Unpack(View(packed), &out));
}

static void TestSprites() {
    const Bytes packed = Pack(MakeSprite());
    Bytes section(0x10);
    Add32(&section, 0x10); Add32(&section, 0x10); Add32(&section, 0x10);
    Add32(&section, static_cast<uint32_t>(0x10 + 8 + packed.size()));
    Add32(&section, 8); Add32(&section, static_cast<uint32_t>(8 + packed.size()));
    section.insert(section.end(), packed.begin(), packed.end());
    Sprite sprite;
    CHECK(GetSpriteCount(View(section)) == 1);
    CHECK(!OpenSprite(View(section), 1, &sprite));
    CHECK(OpenSprite(View(section), 0, &sprite));
    CHECK(sprite.GetPictureCount() == 1 && sprite.GetPaletteCount() == 2 && sprite.GetAnimationCount() == 1);

    Picture picture;
    const uint8_t red[] = {255, 0, 0, 255, 0, 0, 0, 0}, blue[] = {0, 0, 255, 255, 0, 0, 0, 0};
    CHECK(sprite.GetPicture(0, -1, &picture) && picture.width == 2 && picture.height == 1);
    CHECK(memcmp(picture.pixels.data(), red, 8) == 0);
    CHECK(sprite.GetPicture(0, 1, &picture) && memcmp(picture.pixels.data(), blue, 8) == 0);
    CHECK(!sprite.GetPicture(1, -1, &picture));

    AnimationPlayer player;
    player.Start(&sprite, 0);
    CHECK(player.GetParts().size() == 2);
    CHECK(player.GetParts()[0].picture == 0 && player.GetParts()[0].x == 1 && player.GetParts()[1].x == 10);
    player.Step(2);
    const AnimationPlayer::Part& moved = player.GetParts()[0];
    CHECK(moved.x == 6 && moved.y == -4 && moved.z == 10);
    CHECK(moved.turnX == -1 && moved.turnZ == 90 && moved.scaleX == 2 && moved.scaleY == 1);
    CHECK(player.GetParts()[1].x == 15 && player.GetParts()[1].y == -6);
    player.Start(&sprite, 7);
    CHECK(player.GetParts().empty());

    // No cut or changed byte may lead outside.
    const Bytes whole = MakeSprite();
    for (size_t size = 0; size < whole.size(); size++) {
        Sprite cut;
        if (cut.Open(Bytes(whole.begin(), whole.begin() + size))) {
            cut.GetPicture(0, -1, &picture);
            player.Start(&cut, 0);
            player.Step(100);
        }
        for (int value : {0x20, 0x7f, 0xff}) {
            Bytes changed = whole;
            changed[size] = static_cast<uint8_t>(value);
            if (cut.Open(std::move(changed))) {
                cut.GetPicture(0, -1, &picture);
                player.Start(&cut, 0);
                player.Step(100);
            }
        }
    }
}

int main() {
    TestFile();
    TestUnpack();
    TestSprites();
    printf(s_Failures == 0 ? "OK\n" : "%d failures\n", s_Failures);
    return s_Failures != 0;
}
