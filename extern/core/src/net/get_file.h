#pragma once
// A release's files, from its address or from a test's server on this computer.

#include <string>

#include "pcc/update.h"

namespace pcc {
namespace update {

bool GetFile(const Program& program, const std::string& url, const http::Sink& sink, uint64_t maxBytes,
             http::Progress* progress, std::string* why);
/** A small text: at most 1 MB. */
bool FetchText(const Program& program, const std::string& url, std::string* text, std::string* why);

}  // namespace update
}  // namespace pcc
