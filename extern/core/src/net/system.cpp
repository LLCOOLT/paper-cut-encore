// The one file of this module with system headers: the https clients, random bytes, the program's own path.
#include "system.h"

#include <stdio.h>
#include <stdlib.h>

#include "pcc/lan_http.h"
#include "pcc/update.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
#define IS_APP_ONLY 1  // a phone's app or a page: no curl to run, and no files of its own to replace
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// (after windows.h)
#include <bcrypt.h>
#include <winhttp.h>
#elif !defined(IS_APP_ONLY)
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

namespace pcc {

// --- https ---

#ifdef _WIN32

namespace {

std::wstring Widen(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring wide(size_t(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), &wide[0], size);
    return wide;
}

std::string GetNetworkError(const char* what) {
    return std::string(what) + " (network error " + std::to_string(GetLastError()) + ")";
}

/** A WinHTTP handle that closes itself. */
struct Handle {
    HINTERNET handle;

    explicit Handle(HINTERNET opened) : handle(opened) {}
    ~Handle() {
        if (handle != nullptr) {
            WinHttpCloseHandle(handle);
        }
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

/** A header of the answer that is a number. */
bool GetNumber(HINTERNET request, DWORD header, DWORD* value) {
    DWORD size = sizeof(*value);
    return WinHttpQueryHeaders(request, header | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, value, &size,
                               WINHTTP_NO_HEADER_INDEX) != FALSE;
}

}  // namespace

bool SystemTransport(const http::Request& ask, http::Receiver* receiver, std::string* error) {
    const bool isPost = ask.body != nullptr;
    const std::wstring url = Widen(ask.url);
    // null buffers with nonzero lengths: the parts point into url
    URL_COMPONENTS parts = {};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = DWORD(-1);
    parts.dwUrlPathLength = DWORD(-1);
    parts.dwExtraInfoLength = DWORD(-1);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) ||
        parts.nScheme != (ask.isLocal ? INTERNET_SCHEME_HTTP : INTERNET_SCHEME_HTTPS)) {
        *error = "not an https:// address";
        return false;
    }
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring object(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.lpszExtraInfo != nullptr) {
        object.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);  // ?query
    }
    if (object.empty()) {
        object = L"/";
    }
    // Redirects are followed, but never from https to http (WinHTTP's default policy).
    const Handle session(WinHttpOpen(Widen(ask.agent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    const Handle connection(session.handle != nullptr ? WinHttpConnect(session.handle, host.c_str(), parts.nPort, 0)
                                                      : nullptr);
    const Handle request(connection.handle != nullptr
                             ? WinHttpOpenRequest(connection.handle, isPost ? L"POST" : L"GET", object.c_str(), nullptr,
                                                  WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                  ask.isLocal ? 0 : WINHTTP_FLAG_SECURE)
                             : nullptr);
    if (request.handle == nullptr) {
        *error = GetNetworkError("can't connect");
        return false;
    }
    WinHttpSetTimeouts(request.handle, 15000, 15000, 15000, isPost ? 120000 : 30000);
    std::wstring headers;
    if (!ask.accept.empty()) {
        headers += L"Accept: " + Widen(ask.accept) + L"\r\n";
    }
    if (isPost) {
        headers += L"Content-Type: " + Widen(ask.contentType) + L"\r\n";
    }
    const DWORD size = isPost ? DWORD(ask.body->size()) : 0;
    void* const body = size > 0 ? const_cast<char*>(ask.body->data()) : WINHTTP_NO_REQUEST_DATA;
    DWORD status = 0, length = 0;
    if (!WinHttpSendRequest(request.handle, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(), DWORD(-1),
                            body, size, size, 0) ||
        !WinHttpReceiveResponse(request.handle, nullptr) ||
        !GetNumber(request.handle, WINHTTP_QUERY_STATUS_CODE, &status)) {
        *error = GetNetworkError("no answer");
        return false;
    }
    if (status != 200 && !isPost) {
        *error = "the server answered " + std::to_string(status);
        return false;
    }
    receiver->SetStatus(int(status));
    const bool hasLength = GetNumber(request.handle, WINHTTP_QUERY_CONTENT_LENGTH, &length);
    if (hasLength) {
        receiver->SetTotal(length);
    }
    uint64_t done = 0;
    std::vector<uint8_t> chunk(65536);
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(request.handle, chunk.data(), DWORD(chunk.size()), &got)) {
            *error = GetNetworkError("the transfer broke off");
            return false;
        }
        if (got == 0) {
            // (WinHTTP doesn't tell a connection that ended early from the end of the body)
            if (hasLength && done < length) {
                *error = "the transfer broke off";
                return false;
            }
            return true;
        }
        done += got;
        if (!receiver->Take(chunk.data(), got)) {
            return false;
        }
    }
}

#elif defined(IS_APP_ONLY)

bool SystemTransport(const http::Request&, http::Receiver*, std::string* error) {
    *error = "the game brings no client for this system";  // (http::SetTransport)
    return false;
}

#else

// curl, which macOS has and Linux desktops almost always do; it writes the body to the pipe and its own errors nowhere.
// What stands between quotes on its command line was checked to have none in it (http::IsUrl, IsPlainHeader).

namespace {

std::string GetCurl(const http::Request& ask) {
    const std::string scheme = ask.isLocal ? "http" : "https";
    return "curl -sS --proto =" + scheme + " --proto-redir =https --connect-timeout 15 -A '" + ask.agent + "'";
}

/** The body goes from a file of its own (curl reads it); the answer comes whatever its status, which curl writes after
 *  it on a line of its own (-w). */
bool PostByCurl(const http::Request& ask, http::Receiver* receiver, std::string* error) {
    const char* folder = getenv("TMPDIR");
    std::string path = std::string(folder != nullptr && folder[0] != '\0' ? folder : "/tmp") + "/pcc-post-XXXXXX";
    const int file = path.find('\'') == std::string::npos ? mkstemp(&path[0]) : -1;
    if (file < 0) {
        *error = "can't write the upload";
        return false;
    }
    const bool isWritten = write(file, ask.body->data(), ask.body->size()) == ssize_t(ask.body->size());
    close(file);
    if (!isWritten) {
        unlink(path.c_str());
        *error = "can't write the upload";
        return false;
    }
    const std::string command = GetCurl(ask) + " --max-time 120 -X POST -H 'Content-Type: " + ask.contentType + "'" +
                                (ask.accept.empty() ? "" : " -H 'Accept: " + ask.accept + "'") + " --data-binary @'" +
                                path + "' -w '\\n%{http_code}' '" + ask.url + "' 2>/dev/null";
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) {
        unlink(path.c_str());
        *error = "can't run curl";
        return false;
    }
    std::string answer;
    std::vector<char> chunk(65536);
    size_t got;
    while ((got = fread(chunk.data(), 1, chunk.size(), pipe)) > 0 && answer.size() < (8u << 20)) {
        answer.append(chunk.data(), got);
    }
    const int result = pclose(pipe);
    unlink(path.c_str());
    const size_t end = answer.rfind('\n');
    const int status = end != std::string::npos ? atoi(answer.c_str() + end + 1) : 0;
    if (result != 0 || status <= 0) {
        *error = "no answer";
        return false;
    }
    receiver->SetStatus(status);
    return receiver->Take(reinterpret_cast<const uint8_t*>(answer.data()), end);
}

}  // namespace

bool SystemTransport(const http::Request& ask, http::Receiver* receiver, std::string* error) {
    if (ask.body != nullptr) {
        return PostByCurl(ask, receiver, error);
    }
    const std::string command = GetCurl(ask) + " -i -f -L --speed-limit 1 --speed-time 30" +
                                (ask.accept.empty() ? "" : " -H 'Accept: " + ask.accept + "'") + " '" + ask.url +
                                "' 2>/dev/null";
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) {
        *error = "can't run curl";
        return false;
    }
    std::vector<uint8_t> chunk(65536);
    size_t got;
    bool isStopped = false;
    bool inHeaders = true;
    std::string headerLine;
    int httpStatus = 0;
    uint64_t contentLength = 0;
    auto handleHeaderLine = [&](const std::string& line) {
        if (line.compare(0, 5, "HTTP/") == 0) {
            const size_t sp = line.find(' ');
            httpStatus = sp != std::string::npos ? atoi(line.c_str() + sp + 1) : 0;
            contentLength = 0;
            return;
        }
        std::string lower;
        lower.reserve(line.size());
        for (char c : line) {
            lower.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
        }
        static const char prefix[] = "content-length:";
        if (lower.compare(0, sizeof(prefix) - 1, prefix) == 0) {
            const char* p = line.c_str() + sizeof(prefix) - 1;
            while (*p == ' ' || *p == '\t') {
                p++;
            }
            char* end = nullptr;
            const unsigned long long n = strtoull(p, &end, 10);
            if (end != p) {
                contentLength = static_cast<uint64_t>(n);
            }
        }
    };
    while (!isStopped && (got = fread(chunk.data(), 1, chunk.size(), pipe)) > 0) {
        size_t pos = 0;
        while (inHeaders && pos < got) {
            const char c = static_cast<char>(chunk[pos++]);
            if (c == '\n') {
                if (!headerLine.empty() && headerLine.back() == '\r') {
                    headerLine.pop_back();
                }
                if (headerLine.empty()) {
                    // End of this header block: if it was a redirect (3xx) or interim (1xx), another header block follows.
                    if ((httpStatus >= 300 && httpStatus < 400) || (httpStatus >= 100 && httpStatus < 200)) {
                        httpStatus = 0;
                        contentLength = 0;
                    } else {
                        if (httpStatus > 0) {
                            receiver->SetStatus(httpStatus);
                        }
                        if (contentLength > 0) {
                            receiver->SetTotal(contentLength);
                        }
                        inHeaders = false;
                    }
                } else {
                    handleHeaderLine(headerLine);
                    headerLine.clear();
                }
            } else {
                headerLine.push_back(c);
            }
        }
        if (!inHeaders && pos < got) {
            isStopped = !receiver->Take(chunk.data() + pos, got - pos);
        }
    }
    const int status = pclose(pipe);
    if (isStopped) {
        return false;
    }
    if (status == 0) {
        return true;
    }
    const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    switch (code) {
        case 6: *error = "the server's name can't be found (offline?)"; break;
        case 7: *error = "can't connect to the server"; break;
        case 22: *error = "the server answered with an error (not found?)"; break;
        case 28: *error = "the server took too long"; break;
        case 127: *error = "curl is not installed"; break;
        default: *error = "curl failed (" + std::to_string(code) + ")"; break;
    }
    return false;
}

#endif

// --- random bytes ---

bool lan::GetRandomBytes(uint8_t* out, size_t size) {
#ifdef _WIN32
    return BCryptGenRandom(nullptr, out, ULONG(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#elif defined(__APPLE__)
    arc4random_buf(out, size);
    return true;
#else
    FILE* file = fopen("/dev/urandom", "rb");
    if (file == nullptr) {
        return false;
    }
    const bool ok = fread(out, 1, size, file) == size;
    fclose(file);
    return ok;
#endif
}

// --- the program and its system ---

bool IsWindows() {
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

bool IsJunction(const std::filesystem::path& folder) {
#ifdef _WIN32
    WIN32_FIND_DATAW found;
    const HANDLE search = FindFirstFileW(folder.c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) {
        return true;
    }
    FindClose(search);
    // (by the tag: a cloud drive's own folders have one too, and are no links)
    return (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && IsReparseTagNameSurrogate(found.dwReserved0);
#else
    (void)folder;
    return false;
#endif
}

FileLock::FileLock(const std::string& path) {
#if defined(IS_APP_ONLY)
    (void)path;
#elif defined(_WIN32)
    for (int i = 0; i < 100 && !m_IsHeld; i++) {
        const HANDLE file = CreateFileW(Widen(path).c_str(), GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        const DWORD error = GetLastError();
        if (file != INVALID_HANDLE_VALUE) {
            m_File = intptr_t(file);
            m_IsHeld = true;
        } else if (error != ERROR_SHARING_VIOLATION && (error != ERROR_ACCESS_DENIED || i >= 20)) {
            return;  // (denied for a moment too, while the file of a lock just let go is on its way out)
        } else {
            Sleep(50);
        }
    }
#else
    for (int i = 0; i < 100 && !m_IsHeld; i++) {
        const int file = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        if (file < 0) {
            return;
        }
        if (flock(file, LOCK_EX | LOCK_NB) == 0 || (errno != EWOULDBLOCK && errno != EINTR)) {  // (or a disk without locks)
            m_File = file;
            m_IsHeld = true;
        } else {
            close(file);
            usleep(50000);
        }
    }
#endif
}

FileLock::~FileLock() {
    if (m_IsHeld) {
#if defined(IS_APP_ONLY)
#elif defined(_WIN32)
        CloseHandle(HANDLE(m_File));
#else
        close(int(m_File));
#endif
    }
}

bool SwapNames(const std::string& a, const std::string& b) {
#if defined(__APPLE__) && !defined(IS_APP_ONLY) && defined(RENAME_SWAP)
    return renamex_np(a.c_str(), b.c_str(), RENAME_SWAP) == 0;
#else
    (void)a, (void)b;
    return false;
#endif
}

std::string update::GetPlatform() {
#if defined(__aarch64__) || defined(_M_ARM64)
    const std::string arch = "arm64";
#else
    const std::string arch = "x64";
#endif
#if defined(__EMSCRIPTEN__)
    return std::string();
#elif defined(__ANDROID__)
    return arch == "x64" ? "android-x86_64" : "android-arm64";  // (Intel and AMD Chromebooks)
#elif defined(IS_APP_ONLY)
    return "ios";
#elif defined(__APPLE__)
    return "macos-universal";  // one app for Apple silicon and Intel Macs
#elif defined(_WIN32)
    return "windows-" + arch;
#else
    return "linux-" + arch;
#endif
}

std::string GetProgramPath() {
#if defined(IS_APP_ONLY)
    return std::string();
#elif defined(_WIN32)
    std::wstring wide(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, &wide[0], DWORD(wide.size()));
    if (size == 0 || size >= wide.size()) {
        return std::string();
    }
    const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), int(size), nullptr, 0, nullptr, nullptr);
    std::string path(size_t(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), int(size), &path[0], length, nullptr, nullptr);
    return path;
#elif defined(__APPLE__)
    char path[4096], real[PATH_MAX];
    uint32_t size = sizeof(path);
    return _NSGetExecutablePath(path, &size) == 0 && realpath(path, real) != nullptr ? std::string(real) : std::string();
#else
    char path[4096];
    const ssize_t size = readlink("/proc/self/exe", path, sizeof(path));
    return size > 0 && size_t(size) < sizeof(path) ? std::string(path, size_t(size)) : std::string();
#endif
}

}  // namespace pcc
