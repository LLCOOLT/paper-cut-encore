#include "pcc/log.h"

#include <string>

#include "check.h"

namespace {

std::string sLast;

}  // namespace

int main() {
    pcc::Log("to the standard output: %d", 1);
    pcc::SetLog([](const char* line) { sLast = line; });
    pcc::Log("[net] %s %d%%", "half", 50);
    CHECK(sLast == "[net] half 50%");
    pcc::Log("%s", std::string(5000, 'x').c_str());
    CHECK(sLast == std::string(5000, 'x'));
    pcc::Log("%s", "");
    CHECK(sLast.empty());
    pcc::SetLog(nullptr);
    pcc::Log("and again");
    CHECK(sLast.empty());
    return Finish();
}
