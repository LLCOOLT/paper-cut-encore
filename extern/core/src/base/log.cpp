#include "pcc/log.h"

#include <stdarg.h>
#include <stdio.h>

#include <atomic>
#include <string>

namespace pcc {
namespace {

std::atomic<LogFunction> sFunction{nullptr};

}  // namespace

void SetLog(LogFunction function) { sFunction = function; }

void Log(const char* format, ...) {
    va_list args, again;
    va_start(args, format);
    va_copy(again, args);
    const int size = vsnprintf(nullptr, 0, format, args);
    va_end(args);
    std::string line(size > 0 ? size_t(size) + 1 : 1, '\0');
    if (size > 0) {
        vsnprintf(&line[0], line.size(), format, again);
    }
    va_end(again);
    const LogFunction function = sFunction;
    if (function != nullptr) {
        function(line.c_str());
        return;
    }
    // (flushed: a test run that reads the output sees each line at once)
    printf("%s\n", line.c_str());
    fflush(stdout);
}

}  // namespace pcc
