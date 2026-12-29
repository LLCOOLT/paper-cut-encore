#include "pcc/scrub.h"

#include <stdlib.h>

#include <algorithm>
#include <string>

#include "check.h"

namespace {

std::string GetEnv(const char* name) {
    const char* value = getenv(name);
    return value != nullptr ? value : "";
}

}  // namespace

int main() {
    // IPv4 addresses are scrubbed; out-of-range octets and version-like prefixed strings stay intact.
    CHECK(pcc::ScrubReportText("host 192.168.1.42 failed") == "host (address) failed");
    CHECK(pcc::ScrubReportText("at 10.0.0.255.") == "at (address).");
    CHECK(pcc::ScrubReportText("bad 999.1.2.3 ok") == "bad 999.1.2.3 ok");
    CHECK(pcc::ScrubReportText("version v1.2.3.4 ok") == "version v1.2.3.4 ok");
    CHECK(pcc::ScrubReportText("plain report text") == "plain report text");

    // Environment-derived home path (with alternate slashes and escaped backslashes).
    std::string home = GetEnv("USERPROFILE");
    if (home.empty()) {
        home = GetEnv("HOME");
    }
    if (home.size() >= 2) {
        std::string flipped = home;
        std::replace(flipped.begin(), flipped.end(), '\\', '/');
        CHECK(pcc::ScrubReportText("path " + home + "/save.bin").find("(home)") != std::string::npos);
        CHECK(pcc::ScrubReportText("path " + flipped + "/save.bin").find("(home)") != std::string::npos);
    }

    // Username and computer name, when set and at least 2 chars.
    std::string user = GetEnv("USERNAME");
    if (user.empty()) {
        user = GetEnv("USER");
    }
    if (user.size() >= 2) {
        CHECK(pcc::ScrubReportText("by " + user + " done") == "by (name) done");
    }
    const std::string host = GetEnv("COMPUTERNAME");
    if (host.size() >= 2) {
        CHECK(pcc::ScrubReportText("on " + host + " now") == "on (computer) now");
    }

    return Finish();
}
