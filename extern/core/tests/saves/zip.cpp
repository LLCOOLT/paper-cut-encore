#include "../../src/saves/zip.h"

#include <algorithm>

#include "../../src/saves/hash.h"
#include "helper.h"
#include "packed.h"
#include "pcc/file.h"

namespace {

/** 300 odd bytes, then many of the same, five times: the odd ones repeat from nearly as far back as can be. */
std::string MakeFar() {
    std::string odd, all;
    uint32_t x = 12345;
    for (int i = 0; i < 300; i++) {
        x = (x * 1103515245u + 12345u) & 0x7fffffff;
        odd += char((x >> 16) & 0xff);
    }
    for (int k = 0; k < 5; k++) {
        all += odd + std::string(29700, char(k));
    }
    return all;
}

std::string MakeText() {
    std::string text;
    for (int i = 0; i < 60; i++) {
        text += std::to_string(i) + " Punies, " + std::to_string(i * 7) + " coins\n";
    }
    return text;
}

InflateResult Unpack(const std::string& packed, size_t step, std::string* out) {
    size_t at = 0;
    out->clear();
    return Inflate(
        [&](uint8_t* bytes, size_t size) {
            const size_t part = std::min(std::min(size, step), packed.size() - at);
            std::copy(packed.begin() + std::ptrdiff_t(at), packed.begin() + std::ptrdiff_t(at + part), bytes);
            at += part;
            return part;
        },
        [&](const uint8_t* bytes, size_t size) {
            out->append(reinterpret_cast<const char*>(bytes), size);
            return out->size() < 10000000;
        });
}

template <size_t N>
std::string ToText(const uint8_t (&bytes)[N]) {
    return std::string(bytes, bytes + N);
}

void TestInflate() {
    const struct {
        std::string packed, plain;
    } CASES[] = {
        {ToText(PACKED_FAR), MakeFar()},
        {ToText(PACKED_TEXT), MakeText()},
        {ToText(PACKED_FIXED), MakeText().substr(0, 200)},
        {ToText(PACKED_STORED), MakeText().substr(0, 200)},
    };
    std::string out;
    for (const auto& test : CASES) {
        CHECK(Unpack(test.packed, 1 << 20, &out) == INFLATE_GOOD && out == test.plain);
        CHECK(Unpack(test.packed, 1, &out) == INFLATE_GOOD && out == test.plain);
        for (size_t size = 0; size < test.packed.size(); size++) {
            CHECK(Unpack(test.packed.substr(0, size), 1 << 20, &out) != INFLATE_GOOD);
        }
        // damaged at any place: an end, whatever it is, and nothing read or written where it shouldn't be
        for (size_t i = 0; i < test.packed.size() * 8; i++) {
            std::string bad = test.packed;
            bad[i / 8] = char(bad[i / 8] ^ (1 << (i % 8)));
            Unpack(bad, 1 << 20, &out);
        }
    }
    CHECK(Unpack("\x07", 1, &out) == INFLATE_DAMAGED);  // a kind of block that there isn't
}

void Append(std::string* text, uint64_t value, int size) {
    for (int i = 0; i < size; i++) {
        *text += char(i < 8 ? value >> (8 * i) : 0);
    }
}

/** A zip with one packed entry, as Android's are: sizes and CRC in the directory alone, and a comment at the end. */
std::string MakePackedZip(const std::string& name, const std::string& packed, const std::string& plain, uint32_t size) {
    std::string zip, directory;
    Append(&zip, 0x04034b50, 4);
    Append(&zip, 20, 2), Append(&zip, 0x0808, 2), Append(&zip, 8, 2), Append(&zip, 0, 16);
    Append(&zip, uint32_t(name.size()), 2), Append(&zip, 0, 2);
    zip += name + packed;
    Append(&directory, 0x02014b50, 4);
    Append(&directory, 20, 2), Append(&directory, 20, 2), Append(&directory, 0x0808, 2), Append(&directory, 8, 2), Append(&directory, 0, 4);
    Append(&directory, AddCrc32(0, plain.data(), plain.size()), 4), Append(&directory, uint32_t(packed.size()), 4);
    Append(&directory, size, 4), Append(&directory, uint32_t(name.size()), 2), Append(&directory, 0, 16);
    directory += name;
    const uint32_t at = uint32_t(zip.size());
    zip += directory;
    Append(&zip, 0x06054b50, 4), Append(&zip, 0, 4), Append(&zip, 1, 2), Append(&zip, 1, 2);
    Append(&zip, uint32_t(directory.size()), 4), Append(&zip, at, 4), Append(&zip, 7, 2);
    return zip + "comment";
}

/** Without waiting for the disk: these are many. */
bool WriteQuick(const std::string& path, const std::string& text) { return pcc::WriteFile(path, text, pcc::NO_SYNC); }

void TestPackedZip() {
    const std::string packed = ToText(PACKED_TEXT), plain = MakeText();
    std::string text, error;
    Put("packed.zip", MakePackedZip("a.txt", packed, plain, uint32_t(plain.size())));
    CHECK(CheckZip("packed.zip", 1, &error) && ReadZipText("packed.zip", "a.txt", &text, &error) && text == plain);
    Put("packed.zip", MakePackedZip("a.txt", packed, plain, uint32_t(plain.size()) - 1));  // unpacks to more than it says
    CHECK(!CheckZip("packed.zip", 1, &error) && !error.empty());
}

void TestZip() {
    std::string error, text;
    Put("in/1", MakeFar());
    Put("in/2", "");
    const std::vector<ZipText> texts = {{"note.txt", "a note"}};
    const std::vector<ZipFile> files = {{"Saves/caf\xC3\xA9/1", "in/1"}, {"Saves/2", "in/2"}};
    int last = -1;
    CHECK(WriteZip("a.zip", texts, files, [&](int percent) { last = percent; }, &error) && last == 90);
    CHECK(CheckZip("a.zip", 3, &error) && !CheckZip("a.zip", 2, &error));
    std::vector<ZipEntry> entries;
    CHECK(ListZip("a.zip", &entries, &error) && entries.size() == 3 && entries[1].name == files[0].name);
    CHECK(ExtractZipEntry("a.zip", entries[1], "out/deep/1", &error) && ReadAll("out/deep/1") == MakeFar());
    CHECK(ReadZipText("a.zip", "note.txt", &text, &error) && text == "a note");
    CHECK(!ReadZipText("a.zip", "other.txt", &text, &error));

    // a file that is missing, and a folder that is: no zip, nothing left, the zip there stays
    CHECK(!WriteZip("a.zip", texts, {{"x", "in/none"}}, nullptr, &error) && CheckZip("a.zip", 3, &error));
    CHECK(Look("a.zip.part") == THERE_NOTHING && !WriteZip("nowhere/a.zip", texts, files, nullptr, &error));

    // cut short anywhere, or one byte changed: refused, or (in a header's unused field) the right bytes
    CHECK(WriteZip("small.zip", texts, {{"Saves/2", "in/2"}}, nullptr, &error));
    const std::string whole = ReadAll("small.zip");
    for (size_t size = 0; size < whole.size(); size++) {
        CHECK(WriteQuick("cut.zip", whole.substr(0, size)) && !CheckZip("cut.zip", 2, &error) && !error.empty());
    }
    for (size_t i = 0; i < whole.size(); i++) {
        std::string bad = whole;
        bad[i] = char(bad[i] ^ 0x5a);
        CHECK(WriteQuick("bad.zip", bad));
        if (CheckZip("bad.zip", 2, &error) && ReadZipText("bad.zip", "note.txt", &text, &error)) {
            CHECK(text == "a note");
        }
    }
}

/** A small packed file can hold a text of gigabytes: it is refused by its size, not read into memory. */
void TestLargeText() {
    std::string text, error;
    CHECK(WriteZip("large.zip", {{"list.txt", std::string((64 << 20) + 1, 'x')}}, {}, nullptr, &error));
    CHECK(!ReadZipText("large.zip", "list.txt", &text, &error) && text.empty() && !error.empty());
    CHECK(Remove("large.zip"));
}

void TestFailingDisk() {
    std::string error;
    Put("in/3", std::string(3000, 'x'));
    for (const Ending ending : ENDINGS) {
        for (int n = 0;; n++) {
            Remove("f.zip.part");
            Put("f.zip", "the one before");
            bool ok, hasFailed;
            {
                FailingDisk disk(ending, n);
                ok = WriteZip("f.zip", {{"t", "text"}}, {{"3", "in/3"}}, nullptr, &error);
                hasFailed = disk.hasFailed;
            }
            CHECK(ok == !hasFailed && (ok ? CheckZip("f.zip", 2, &error) : ReadAll("f.zip") == "the one before"));
            CHECK(ending != ENDING_DISK || Look("f.zip.part") == THERE_NOTHING);
            if (!hasFailed) {
                break;
            }
        }
    }
}

void TestHashes() {
    Sha256 empty, abc, two;
    CHECK(empty.GetHex() == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    abc.Add("abc", 3);
    CHECK(abc.GetHex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    two.Add("abcdbcdecdefdefgefghfghighij", 28);
    two.Add("hijkijkljklmklmnlmnomnopnopq", 28);
    CHECK(two.GetHex() == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(AddCrc32(AddCrc32(0, "1234", 4), "56789", 5) == 0xcbf43926);
    CHECK(HashFile("none").empty());
}

}  // namespace

int main() {
    TestHashes();
    TestInflate();
    TestPackedZip();
    TestZip();
    TestLargeText();
    TestFailingDisk();
    return Finish();
}
