// The release list, versions, names and sums; no network.
#include "check.h"
#include "package.h"

using namespace pcc;
using namespace pcc::update;

namespace {

const std::string SUM = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
const std::string DOWNLOADS = "https://example.invalid/releases/download/";

Program MakeProgram() {
    Program program;
    program.title = "Test Game";
    program.name = "testgame";
    program.version = "1.2.3";
    program.platform = "windows-x64";
    program.downloads = DOWNLOADS;
    return program;
}

std::string MakeAsset(const std::string& name, const std::string& url) {
    return "{\"name\":\"" + name + "\",\"browser_download_url\":\"" + url + "\"}";
}

std::string MakeRelease(const std::string& tag, const std::string& assets = "") {
    return "{\"tag_name\":\"" + tag + "\",\"html_url\":\"https://example.invalid/page\",\"body\":\"Notes\",\"assets\":[" +
           assets + "]}";
}

void TestVersions() {
    int n[3];
    CHECK(ParseVersion("v1.22.3", n) && n[0] == 1 && n[1] == 22 && n[2] == 3);
    CHECK(ParseVersion("2.5", n) && n[0] == 2 && n[1] == 5 && n[2] == 0);
    CHECK(ParseVersion("1.2.3-beta", n) && n[2] == 3);
    CHECK(!ParseVersion("dev", n) && !ParseVersion("", n) && !ParseVersion("v", n) && !ParseVersion("1.2x", n));
    CHECK(IsNewer("1.2.4", "1.2.3") && IsNewer("v1.10.0", "1.9.9") && IsNewer("2", "1.99.99"));
    CHECK(!IsNewer("1.2.3", "1.2.3") && !IsNewer("1.2.2", "1.2.3") && !IsNewer("0.9.9", "1.0.0"));
    CHECK(!IsNewer("dev", "1.0.0") && !IsNewer("9.0.0", "dev"));
}

void TestNames() {
    Program program = MakeProgram();
    CHECK(GetPackageName(program, "2.0.0") == "testgame-2.0.0-windows-x64.zip");
    CHECK(GetManifestName(program, "2.0.0") == "testgame-2.0.0-windows-x64.manifest.json");
    CHECK(GetDeltaName(program, "2.0.0", "1.2.3") == "testgame-2.0.0-windows-x64-from-1.2.3.zip");
    program.platform = "macos-universal";
    CHECK(GetPackageName(program, "2.0.0") == "testgame-2.0.0-macos-universal.zip");
    program.platform = "android-arm64";
    CHECK(GetPackageName(program, "2.0.0") == "testgame-2.0.0-android-arm64.apk");
    program.platform = "ios";
    CHECK(GetPackageName(program, "2.0.0") == "testgame-2.0.0-ios-unsigned.ipa");
    CHECK(!GetPlatform().empty() && Program().platform == GetPlatform());
}

void TestRelease() {
    const Program program = MakeProgram();
    Release release;
    std::string why;
    const std::string stem = "testgame-1.3.0-windows-x64", at = DOWNLOADS + "v1.3.0/";
    std::string assets = MakeAsset("testgame-1.3.0-linux-x64.zip", at + "linux.zip");
    for (const std::string& name : {stem + ".zip", stem + ".manifest.json", stem + "-from-1.2.3.zip",
                                    stem + "-from-1.2.2.zip", std::string("SHA256SUMS.txt"), std::string("SHA256SUMS-b.txt")}) {
        assets += "," + MakeAsset(name, at + name);
    }
    CHECK(ReadRelease(program, MakeRelease("v1.3.0", assets), &release, &why) == FOUND_NEWER);
    CHECK(release.version == "1.3.0" && release.page == "https://example.invalid/page" && release.notes == "Notes");
    CHECK(release.packageUrl == at + stem + ".zip" && release.manifestUrl == at + stem + ".manifest.json");
    CHECK(release.deltaUrl == at + stem + "-from-1.2.3.zip" && release.sumUrls.size() == 2);

    // only from the program's own releases
    for (const char* url : {"https://example.invalid/other/a.zip", "http://127.0.0.1:1/a.zip", ""}) {
        CHECK(ReadRelease(program, MakeRelease("v1.3.0", MakeAsset(stem + ".zip", url)), &release, &why) == FOUND_NEWER);
        CHECK(release.packageUrl.empty());
    }
    CHECK(ReadRelease(program, MakeRelease("v1.2.3"), &release, &why) == FOUND_NONE && why == "the newest is v1.2.3; this is 1.2.3");
    CHECK(ReadRelease(program, MakeRelease("1.3.0-/../../x"), &release, &why) == FOUND_NONE);  // part of file names
    CHECK(ReadRelease(program, "{\"tag_name\":\"v2.0.0\",\"html_url\":\"file:x\"}", &release, &why) == FOUND_NONE);
    CHECK(ReadRelease(program, "{\"message\":\"Not Found\"}", &release, &why) == FOUND_NONE);
    CHECK(ReadRelease(program, "<html>", &release, &why) == FOUND_ERROR);
    CHECK(ReadRelease(program, "[]", &release, &why) == FOUND_ERROR && release.version.empty());

    // a build without a version sees no release, but in a test
    Program dev = program;
    dev.version = "dev";
    CHECK(ReadRelease(dev, MakeRelease("v1.3.0"), &release, &why) == FOUND_NONE);
    dev.isTest = true;
    CHECK(ReadRelease(dev, MakeRelease("v1.3.0", MakeAsset(stem + ".zip", "http://127.0.0.1:1/a.zip")), &release, &why) ==
          FOUND_NEWER);
    CHECK(release.packageUrl == "http://127.0.0.1:1/a.zip");
    dev.feed = "https://example.invalid/feed";  // a test never asks the real one
    CHECK(Check(dev, &release, &why) == FOUND_ERROR);
}

void TestSums() {
    const std::string text = "Downloads\n\nABCDEF" + SUM.substr(6) + "  other.zip\r\n" + SUM + " *a b.zip \r\n" + SUM + "  a.zip";
    CHECK(FindSum(text, "a.zip") == SUM && FindSum(text, "a b.zip") == SUM);
    CHECK(FindSum(text, "other.zip") == "abcdef" + SUM.substr(6));
    CHECK(FindSum(text, "b.zip").empty() && FindSum(text, "").empty() && FindSum("", "a.zip").empty());
    CHECK(FindSum(SUM + "0  a.zip", "a.zip").empty());

    CHECK(GetSum("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(GetSum("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(GetSum(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    CHECK(GetFileSum("nowhere").empty());
}

}  // namespace

int main() {
    TestVersions();
    TestNames();
    TestRelease();
    TestSums();
    return Finish();
}
