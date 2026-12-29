#pragma once
// Removes personal paths, usernames, computer names, and IPv4 addresses from crash/problem reports.

#include <string>

namespace pcc {

std::string ScrubReportText(std::string text);

}  // namespace pcc
