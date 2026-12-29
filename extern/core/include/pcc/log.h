#pragma once
// Core's log lines. The game says where they go.

namespace pcc {

/** Gets one line, UTF-8 and without a line end. Any thread may call it, also two at once. */
using LogFunction = void (*)(const char* line);

/** Where the lines go from now on; nullptr, as at the start: the standard output. */
void SetLog(LogFunction function);

#if defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
void Log(const char* format, ...);

}  // namespace pcc
