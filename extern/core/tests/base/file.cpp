#include "pcc/file.h"

#include "check.h"

using namespace pcc;

namespace {

std::string ReadText(const std::string& path) {
    std::vector<uint8_t> bytes;
    return ReadFile(path, &bytes) ? std::string(bytes.begin(), bytes.end()) : "(none)";
}

void TestWriting() {
    const std::string folder = "Jos\xC3\xA9 \xE3\x81\x82/in";  // a name outside every ANSI code page
    const std::string path = folder + "/file.txt";
    RemoveFile(path);
    std::string error;
    CHECK(MakeFolder(folder) && MakeFolder(folder));
    CHECK(GetFileKind(folder) == KIND_FOLDER && GetFileKind(path) == KIND_NONE);
    CHECK(WriteFile(path, "first", SYNC, &error) && ReadText(path) == "first");
    CHECK(WriteFile(path, "second\r\n", NO_SYNC, &error) && ReadText(path) == "second\r\n");
    uint64_t size = 0;
    CHECK(GetFileKind(path, &size) == KIND_FILE && size == 8);
    CHECK(GetFileKind(path + ".tmp") == KIND_NONE);
    CHECK(WriteFile(path, "") && ReadText(path).empty());

    // a write that fails leaves what was there, and no .tmp: here a folder is in the place
    CHECK(!WriteFile(folder, "x", SYNC, &error) && !error.empty());
    CHECK(GetFileKind(folder) == KIND_FOLDER && GetFileKind(folder + ".tmp") == KIND_NONE);
    error.clear();
    CHECK(!WriteFile("nowhere/file.txt", "x", SYNC, &error) && !error.empty());
    CHECK(!WriteFile("", "x", SYNC, &error));

    const std::string other = folder + "/other.txt";
    CHECK(WriteFile(other, "other") && RenameFile(other, path));
    CHECK(ReadText(path) == "other" && GetFileKind(other) == KIND_NONE);
    CHECK(!RenameFile(other, path) && ReadText(path) == "other");
    CHECK(!RemoveFile(folder));  // not empty
    CHECK(RemoveFile(path) && GetFileKind(path) == KIND_NONE && RemoveFile(path));
    CHECK(RemoveFile(folder));
}

void TestReading() {
    std::vector<uint8_t> data(200000), read;
    for (size_t i = 0; i < data.size(); i++) {
        data[i] = uint8_t(i * 7 + i / 256);
    }
    CHECK(WriteFile("large.bin", data.data(), data.size()));
    CHECK(ReadFile("large.bin", &read) && read == data);
    CHECK(ReadFile("large.bin", &read, data.size()) && read == data);
    CHECK(!ReadFile("large.bin", &read, data.size() - 1) && read.empty());
    CHECK(RemoveFile("large.bin"));
    CHECK(!ReadFile("large.bin", &read));
    CHECK(!ReadFile(".", &read));
    CHECK(!ReadFile("", &read));
    CHECK(!ReadFile("bad \xFF name", &read));
}

}  // namespace

int main() {
    TestWriting();
    TestReading();
    return Finish();
}
