// Whether another program has a file open so that nobody else can read it.

#include <filesystem>

#ifdef _WIN32
#include <windows.h>

bool pce_IsHeldByAnother(const std::filesystem::path& file) {
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return GetLastError() == ERROR_SHARING_VIOLATION;
    }
    CloseHandle(handle);
    return false;
}

#else

// No program can keep a file from the others there.
bool pce_IsHeldByAnother(const std::filesystem::path&) { return false; }

#endif
