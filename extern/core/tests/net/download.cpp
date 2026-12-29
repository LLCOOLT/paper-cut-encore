// The whole way: a release asked for, downloaded, checked and put in place, from a server in the test.
#include "check.h"
#include "package.h"
#include "server.h"

using namespace pcc;
using namespace pcc::update;

namespace {

const Files OLD = {{"game", "old"}, {"same", "same"}};
const std::vector<Item> NEW = {{"game", "new"}, {"same", "same"}};

/** A made-up release on the server: version 2.0.0, for a game that is 1.0.0. */
struct Shop {
    Server server;
    Program program;
    std::string package = MakeZip({{"g/game", "new"}, {"g/same", "same"}});
    std::string manifest = MakeManifest("2.0.0", NEW), delta = MakeZip({{"g/game", "new"}});
    std::string notes, sums;
    Install install;

    Shop() {
        program.title = "Test Game";
        program.name = "testgame";
        program.version = "1.0.0";
        program.agent = "TestGame/1.0";
        program.platform = "linux-x64";
        program.feed = server.GetBase() + "/latest";
        program.downloads = "https://example.invalid/";
        program.isTest = true;
        install.root = "install";
        install.stage = "install/update";
    }

    std::string ListSum(const std::string& body, const std::string& name) { return GetSum(body) + "  " + name + "\\n"; }

    /** Puts the files on the server and asks for the release. */
    Release Open(bool hasDelta) {
        const std::string packageName = GetPackageName(program, "2.0.0");
        std::string assets;
        const auto add = [&](const std::string& name, const std::string& body) {
            server.Set("/" + name, body);
            assets += std::string(assets.empty() ? "" : ",") + "{\"name\":\"" + name + "\",\"browser_download_url\":\"" +
                      server.GetBase() + "/" + name + "\"}";
        };
        add(packageName, package);
        if (hasDelta) {
            add(GetManifestName(program, "2.0.0"), manifest);
            add(GetDeltaName(program, "2.0.0", "1.0.0"), delta);
        }
        add("SHA256SUMS.txt", sums);
        server.Set("/latest", "{\"tag_name\":\"v2.0.0\",\"html_url\":\"https://example.invalid/page\",\"body\":\"" + notes +
                                  "\",\"assets\":[" + assets + "]}");
        Release release;
        std::string why;
        CHECK(Check(program, &release, &why) == FOUND_NEWER && release.version == "2.0.0");
        CHECK(!release.packageUrl.empty() && release.deltaUrl.empty() == !hasDelta);
        MakeFiles("install", OLD);
        return release;
    }
    /** Nothing is left behind and nothing waits. */
    bool IsUntouched() { return ReadFolder("install") == OLD; }
};

void TestWhole() {
    Shop shop;
    std::string version;
    shop.notes = "New things.\\n" + shop.ListSum(shop.package, GetPackageName(shop.program, "2.0.0"));
    const Release release = shop.Open(false);
    Job job;
    const Result result = Download(shop.program, release, shop.install, &job);
    CHECK(result.outcome == OUTCOME_READY && result.sum == GetSum(shop.package));
    CHECK(job.isChecking && job.progress.done == shop.package.size() && job.progress.total == shop.package.size());
    CHECK(shop.server.GetRequests()[0].find("User-Agent: TestGame/1.0") != std::string::npos);
    CHECK(!shop.server.WasAsked("/SHA256SUMS.txt"));  // the notes had the sum
    CHECK(GetFileKind("install/update/download.zip") == KIND_NONE && GetStaged(shop.install) == "2.0.0");
    CHECK(ApplyStaged(shop.install, &version) == APPLIED_DONE && ApplyStaged(shop.install, &version) == APPLIED_NONE);
    CHECK((ReadFolder("install") == Files{{"game", "new"}, {"same", "same"}}));
}

void TestRefused() {
    Shop shop;
    const std::string name = GetPackageName(shop.program, "2.0.0");
    Release release = shop.Open(false);
    Result result;
    {
        Job job;
        result = Download(shop.program, release, shop.install, &job);
        CHECK(result.outcome == OUTCOME_NO_SUM && !result.sum.empty() && shop.IsUntouched());
    }
    shop.sums = GetSum("another file") + "  " + name + "\n";
    release = shop.Open(false);
    {
        Job job;
        CHECK(Download(shop.program, release, shop.install, &job).outcome == OUTCOME_WRONG_SUM && shop.IsUntouched());
    }
    shop.program.maxBytes = 10;
    {
        Job job;
        result = Download(shop.program, release, shop.install, &job);
        CHECK(result.outcome == OUTCOME_BROKE_OFF && result.why == "larger than expected" && shop.IsUntouched());
    }
    shop.program.maxBytes = 1000000;
    Answer cut;
    cut.body = shop.package;
    cut.sent = 20;
    shop.server.Set("/" + name, cut);
    {
        Job job;
        result = Download(shop.program, release, shop.install, &job);
        CHECK(result.outcome == OUTCOME_BROKE_OFF && result.why == "the transfer broke off" && shop.IsUntouched());
    }
    // the right sum, but no zip
    shop.package = "not a zip";
    shop.sums = GetSum(shop.package) + "  " + name + "\n";
    release = shop.Open(false);
    {
        Job job;
        result = Download(shop.program, release, shop.install, &job);
        CHECK(result.outcome == OUTCOME_NOT_PLACED && !result.why.empty() && shop.IsUntouched());
    }
    {
        Job job;
        CHECK(Download(shop.program, release, Install(), &job).outcome == OUTCOME_NO_FOLDER);
    }
    // a feed that isn't there
    std::string why;
    shop.server.Clear();
    CHECK(Check(shop.program, &release, &why) == FOUND_ERROR && !why.empty());
}

void TestStopped() {
    Shop shop;
    const Release release = shop.Open(false);
    Answer endless;
    endless.body = std::string(100000, 'x');
    endless.isEndless = true;
    shop.server.Set("/" + GetPackageName(shop.program, "2.0.0"), endless);
    shop.program.maxBytes = UINT64_MAX;
    Job job;
    std::thread stopper([&job] {
        while (job.progress.done == 0) {
            std::this_thread::yield();
        }
        job.progress.cancel = true;
    });
    CHECK(Download(shop.program, release, shop.install, &job).outcome == OUTCOME_STOPPED);
    stopper.join();
    CHECK(shop.IsUntouched());
}

void TestDelta() {
    Shop shop;
    const std::string packageName = GetPackageName(shop.program, "2.0.0");
    const std::string manifestName = GetManifestName(shop.program, "2.0.0");
    const std::string deltaName = GetDeltaName(shop.program, "2.0.0", "1.0.0");
    shop.sums = GetSum(shop.package) + "  " + packageName + "\n" + GetSum(shop.manifest) + "  " + manifestName + "\n" +
                GetSum(shop.delta) + "  " + deltaName + "\n";
    const Files expected = {{"ready", "2.0.0"}, {"new/game", "new"}, {"new/same", "same"}};
    Release release = shop.Open(true);
    {
        Job job;
        const Result result = Download(shop.program, release, shop.install, &job);
        CHECK(result.outcome == OUTCOME_READY && result.sum == GetSum(shop.delta));
        CHECK(!shop.server.WasAsked("/" + packageName) && ReadFolder("install/update") == expected);
    }
    // a file changed on this computer: the whole package instead
    shop.server.Clear();
    release = shop.Open(true);
    WriteFile("install/same", "changed here");
    {
        Job job;
        const Result result = Download(shop.program, release, shop.install, &job);
        CHECK(result.outcome == OUTCOME_READY && result.sum == GetSum(shop.package));
        CHECK(shop.server.WasAsked("/" + packageName) && ReadFolder("install/update") == expected);
    }
    // a list that isn't the one the release has the sum of: not even the delta is asked for
    shop.server.Clear();
    shop.manifest += " ";
    release = shop.Open(true);
    {
        Job job;
        const Result result = Download(shop.program, release, shop.install, &job);
        CHECK(result.outcome == OUTCOME_READY && result.sum == GetSum(shop.package));
        CHECK(!shop.server.WasAsked("/" + deltaName) && ReadFolder("install/update") == expected);
    }
}

void TestPackage() {
    Shop shop;
    shop.program.platform = "android-arm64";
    shop.package = "a made-up app";
    const std::string name = GetPackageName(shop.program, "2.0.0");
    shop.sums = GetSum(shop.package) + "  " + name + "\n";
    Release release = shop.Open(false);
    MakeFiles("cache", {{"testgame-1.5.0-android-arm64.apk", "an earlier one"}});
    Job job;
    Result result = DownloadPackage(shop.program, release, "cache", &job);
    CHECK(result.outcome == OUTCOME_READY && result.file == "cache/" + name);
    CHECK((ReadFolder("cache") == Files{{name, "a made-up app"}}));
    shop.sums = GetSum("another") + "  " + name + "\n";
    release = shop.Open(false);
    Job again;
    result = DownloadPackage(shop.program, release, "cache", &again);
    CHECK(result.outcome == OUTCOME_WRONG_SUM && result.file.empty() && ReadFolder("cache").empty());
}

}  // namespace

int main() {
    TestWhole();
    TestRefused();
    TestStopped();
    TestDelta();
    TestPackage();
    return Finish();
}
