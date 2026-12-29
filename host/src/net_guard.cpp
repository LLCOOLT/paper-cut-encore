// Keeps a test run on this computer. Every function of Windows by which this program can reach another one stands in its
// import table, whoever calls it: the shared core, a library, the host or a feature. In a test run the entries are changed
// before anything of the program runs, so that each connection, each datagram and each question for a name passes through
// here, and only 127.0.0.1 and ::1 get through. Nothing in the program can take that back.
//
// A test run is one with any variable that begins with PCE_, but for the few that say where a player's files are.
#include "net_guard.h"

#include "pce/testing.h"

#ifdef _WIN32
#include <winsock2.h>
// (winsock2.h first)
#include <windows.h>
#include <winhttp.h>
#include <ws2tcpip.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <string>

namespace pce {
namespace host {
namespace {

bool s_IsOn = false;
std::atomic<int> s_Refused{0}, s_Allowed{0};

/** The functions of Windows, as the table had them. */
struct {
    decltype(&::connect) connect = nullptr;
    decltype(&::sendto) sendto = nullptr;
    decltype(&::bind) bind = nullptr;
    decltype(&::WSAIoctl) WSAIoctl = nullptr;
    decltype(&::getaddrinfo) getaddrinfo = nullptr;
    decltype(&::getnameinfo) getnameinfo = nullptr;
    decltype(&::WinHttpOpen) WinHttpOpen = nullptr;
    decltype(&::WinHttpConnect) WinHttpConnect = nullptr;
    decltype(&::WinHttpOpenRequest) WinHttpOpenRequest = nullptr;
    decltype(&::WinHttpSetOption) WinHttpSetOption = nullptr;
    decltype(&::CreateFileA) CreateFileA = nullptr;
    decltype(&::CreateFileW) CreateFileW = nullptr;
    decltype(&::GetProcAddress) GetProcAddress = nullptr;
} s_Real;

void Refuse(const char* how, const std::string& host) {
    s_Refused++;
    fprintf(stderr, "[net] refused %s (%s)\n", host.c_str(), how);
    fflush(stderr);
}

void Allow(const char* how, const std::string& host) {
    s_Allowed++;
    fprintf(stderr, "[net] this computer: %s (%s)\n", host.c_str(), how);
}

std::string Narrow(const wchar_t* text) {
    std::string narrow;
    for (; text != nullptr && *text != 0; text++) {
        narrow += *text < 0x80 ? static_cast<char>(*text) : '?';
    }
    return narrow;
}

bool IsHere(const std::string& name) {
    return name == "127.0.0.1" || name == "::1" || name == "[::1]" || _stricmp(name.c_str(), "localhost") == 0;
}

/** Whether the address is this computer's own; `text` is it in words. */
bool IsHere(const sockaddr* address, int size, std::string* text) {
    char word[80] = "an unknown kind of address";
    bool isHere = false;
    if (address != nullptr && address->sa_family == AF_INET && size >= static_cast<int>(sizeof(sockaddr_in))) {
        const u_long host = ntohl(reinterpret_cast<const sockaddr_in*>(address)->sin_addr.s_addr);
        isHere = host == INADDR_LOOPBACK;
        snprintf(word, sizeof(word), "%lu.%lu.%lu.%lu", host >> 24, host >> 16 & 255, host >> 8 & 255, host & 255);
    } else if (address != nullptr && address->sa_family == AF_INET6 && size >= static_cast<int>(sizeof(sockaddr_in6))) {
        const u_char* b = reinterpret_cast<const sockaddr_in6*>(address)->sin6_addr.s6_addr;
        static const u_char HERE[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        isHere = memcmp(b, HERE, sizeof(HERE)) == 0;
        size_t at = 0;
        for (int i = 0; i < 16; i += 2) {
            at += static_cast<size_t>(snprintf(word + at, sizeof(word) - at, i == 0 ? "%x" : ":%x", b[i] << 8 | b[i + 1]));
        }
    }
    *text = word;
    return isHere;
}

int WSAAPI Connect(SOCKET socket, const sockaddr* address, int size) {
    std::string text;
    if (!IsHere(address, size, &text)) {
        Refuse("connect", text);
        WSASetLastError(WSAENETUNREACH);
        return SOCKET_ERROR;
    }
    Allow("connect", text);
    return s_Real.connect(socket, address, size);
}

int WSAAPI SendTo(SOCKET socket, const char* data, int length, int flags, const sockaddr* address, int size) {
    std::string text;
    if (address != nullptr && !IsHere(address, size, &text)) {
        Refuse("sendto", text);
        WSASetLastError(WSAENETUNREACH);
        return SOCKET_ERROR;
    }
    return s_Real.sendto(socket, data, length, flags, address, size);
}

/** A test listens to this computer alone, whatever it asked for. */
int WSAAPI Bind(SOCKET socket, const sockaddr* address, int size) {
    if (address != nullptr && address->sa_family == AF_INET && size >= static_cast<int>(sizeof(sockaddr_in))) {
        sockaddr_in own = *reinterpret_cast<const sockaddr_in*>(address);
        own.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        return s_Real.bind(socket, reinterpret_cast<const sockaddr*>(&own), sizeof(own));
    }
    if (address != nullptr && address->sa_family == AF_INET6 && size >= static_cast<int>(sizeof(sockaddr_in6))) {
        sockaddr_in6 own = *reinterpret_cast<const sockaddr_in6*>(address);
        own.sin6_addr = in6addr_loopback;
        return s_Real.bind(socket, reinterpret_cast<const sockaddr*>(&own), sizeof(own));
    }
    Refuse("bind", "an unknown kind of address");
    WSASetLastError(WSAEADDRNOTAVAIL);
    return SOCKET_ERROR;
}

/** Only the question for this computer's own addresses, which asks nobody. Others hand out functions that go past the table. */
int WSAAPI Control(SOCKET socket, DWORD what, void* in, DWORD inSize, void* out, DWORD outSize, DWORD* returned, WSAOVERLAPPED* overlapped,
                   LPWSAOVERLAPPED_COMPLETION_ROUTINE done) {
    if (what != SIO_ADDRESS_LIST_QUERY) {
        Refuse("WSAIoctl", "another question than for its own addresses");
        WSASetLastError(WSAEOPNOTSUPP);
        return SOCKET_ERROR;
    }
    return s_Real.WSAIoctl(socket, what, in, inSize, out, outSize, returned, overlapped, done);
}

INT WSAAPI FindName(const char* name, const char* service, const ADDRINFOA* hints, ADDRINFOA** found) {
    if (name != nullptr && !IsHere(std::string(name))) {
        Refuse("name lookup", name);
        *found = nullptr;
        return WSAHOST_NOT_FOUND;
    }
    return s_Real.getaddrinfo(name, service, hints, found);
}

/** Only an address as its numbers, which asks nobody. */
INT WSAAPI SayAddress(const SOCKADDR* address, socklen_t size, char* host, DWORD hostSize, char* service, DWORD serviceSize, INT flags) {
    return s_Real.getnameinfo(address, size, host, hostSize, service, serviceSize, flags | NI_NUMERICHOST | NI_NUMERICSERV);
}

/** Without the search for a proxy, which asks the network too. */
HINTERNET WINAPI HttpOpen(const wchar_t* agent, DWORD, const wchar_t*, const wchar_t*, DWORD flags) {
    return s_Real.WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, flags);
}

HINTERNET WINAPI HttpConnect(HINTERNET session, const wchar_t* host, INTERNET_PORT port, DWORD reserved) {
    const std::string name = Narrow(host);
    if (!IsHere(name)) {
        Refuse("WinHTTP", name);
        SetLastError(ERROR_WINHTTP_CANNOT_CONNECT);
        return nullptr;
    }
    Allow("WinHTTP", name);
    return s_Real.WinHttpConnect(session, host, port, reserved);
}

/** An answer from this computer may not send the request on to another one. */
HINTERNET WINAPI HttpOpenRequest(HINTERNET connection, const wchar_t* verb, const wchar_t* object, const wchar_t* version,
                                 const wchar_t* referrer, const wchar_t** accepted, DWORD flags) {
    const HINTERNET request = s_Real.WinHttpOpenRequest(connection, verb, object, version, referrer, accepted, flags);
    DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (request != nullptr && !s_Real.WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof(never))) {
        Refuse("WinHTTP", "a request that could be sent on");
        WinHttpCloseHandle(request);
        return nullptr;
    }
    return request;
}

BOOL WINAPI HttpSetOption(HINTERNET handle, DWORD option, void* value, DWORD size) {
    if (option == WINHTTP_OPTION_REDIRECT_POLICY || option == WINHTTP_OPTION_PROXY) {
        return TRUE;  // stays as set above
    }
    return s_Real.WinHttpSetOption(handle, option, value, size);
}

/** Pipes lead to other programs, such as a launcher that hands on what it is told, and "\\NAME\" to other computers. */
bool IsFileHere(const std::string& path) {
    const bool isDevice = path.compare(0, 4, "\\\\.\\") == 0 || path.compare(0, 4, "\\\\?\\") == 0;
    if (path.compare(0, 2, "\\\\") != 0 || (isDevice && _strnicmp(path.c_str() + 4, "pipe\\", 5) != 0 &&
                                             _strnicmp(path.c_str() + 4, "unc\\", 4) != 0)) {
        return true;
    }
    Refuse("file", path);
    SetLastError(ERROR_BAD_NETPATH);
    return false;
}

HANDLE WINAPI OpenFileA(const char* path, DWORD access, DWORD share, SECURITY_ATTRIBUTES* security, DWORD how, DWORD flags, HANDLE like) {
    return path != nullptr && !IsFileHere(path) ? INVALID_HANDLE_VALUE : s_Real.CreateFileA(path, access, share, security, how, flags, like);
}

HANDLE WINAPI OpenFileW(const wchar_t* path, DWORD access, DWORD share, SECURITY_ATTRIBUTES* security, DWORD how, DWORD flags, HANDLE like) {
    return path != nullptr && !IsFileHere(Narrow(path)) ? INVALID_HANDLE_VALUE
                                                        : s_Real.CreateFileW(path, access, share, security, how, flags, like);
}

/** A browser or a folder window. */
HINSTANCE WINAPI Execute(HWND, const wchar_t*, const wchar_t* file, const wchar_t* arguments, const wchar_t*, INT) {
    Refuse("ShellExecute", Narrow(file) + " " + Narrow(arguments));
    return reinterpret_cast<HINSTANCE>(static_cast<INT_PTR>(SE_ERR_ACCESSDENIED));
}

bool IsNetwork(const char* library) {
    static const char* const LIBRARIES[] = {"ws2_32", "wsock32", "mswsock", "winhttp", "wininet", "urlmon", "dnsapi", "iphlpapi", "websocket",
                                            "webio", "rasapi32", "netapi32", "httpapi", "winnsi"};
    for (const char* one : LIBRARIES) {
        if (_strnicmp(library, one, strlen(one)) == 0) {
            return true;
        }
    }
    return false;
}

/** What is asked for by its name while the program runs would go past the table. */
FARPROC WINAPI FindFunction(HMODULE library, const char* name) {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(library, path, sizeof(path) - 1);
    const char* const slash = strrchr(path, '\\');
    if (IsNetwork(slash != nullptr ? slash + 1 : path)) {
        Refuse("GetProcAddress", path);
        SetLastError(ERROR_PROC_NOT_FOUND);
        return nullptr;
    }
    return s_Real.GetProcAddress(library, name);
}

template <class T>
void* ToPlain(T* function) {
    return reinterpret_cast<void*>(function);
}

/** The functions of the network libraries that reach nobody by themselves. Any other that comes into the program some day
 *  ends a test run at its start, until it has its place here or above. */
const char* const HARMLESS[] = {
    "WSACleanup", "WSAGetLastError", "WSASetLastError", "WSAStartup", "WSAPoll", "__WSAFDIsSet", "accept", "closesocket",
    "freeaddrinfo", "gethostname", "getpeername", "getsockname", "getsockopt", "htonl", "htons", "inet_ntop", "inet_pton", "ioctlsocket", "listen", "ntohl",
    "ntohs", "recv", "recvfrom", "select", "send", "setsockopt", "shutdown", "socket", "WinHttpCloseHandle", "WinHttpCrackUrl",
    "WinHttpQueryHeaders", "WinHttpReadData", "WinHttpReceiveResponse", "WinHttpSendRequest", "WinHttpSetTimeouts",
    "WinHttpWebSocketClose", "WinHttpWebSocketCompleteUpgrade", "WinHttpWebSocketQueryCloseStatus", "WinHttpWebSocketReceive",
    "WinHttpWebSocketSend", "WinHttpWebSocketShutdown", "WinHttpWriteData", "WinHttpSetStatusCallback",
};

[[noreturn]] void Stop(const char* why, const char* a = nullptr, const char* b = nullptr) {
    fprintf(stderr, "[net] this test run can't be kept on this computer: %s%s%s\n", why, a != nullptr ? a : "", b != nullptr ? b : "");
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 97);
    abort();
}

bool IsTestRun() {
    static const char* const PLAYERS[] = {"PCE_ROM", "PCE_SAVE", "PCE_SHADERS", "PCE_LOG", "PCE_DUMP", "PCE_MINGW", "PCE_VULKAN", "PCE_CMAKE", "PCE_NINJA"};
    char* const all = GetEnvironmentStringsA();
    bool isTest = false;
    for (const char* one = all; one != nullptr && *one != 0; one += strlen(one) + 1) {
        const char* const end = strchr(one, '=');
        if (end == nullptr || _strnicmp(one, "PCE_", 4) != 0) {
            continue;
        }
        bool isPlayers = false;
        for (const char* name : PLAYERS) {
            isPlayers = isPlayers || (strlen(name) == static_cast<size_t>(end - one) && _strnicmp(one, name, strlen(name)) == 0);
        }
        isTest = isTest || !isPlayers;
    }
    FreeEnvironmentStringsA(all);
    return isTest;
}

void Change() {
    const struct {
        const char* name;
        void* function;
        void* real;  // its place in s_Real
    } CHANGED[] = {
        {"connect", ToPlain(Connect), &s_Real.connect},
        {"sendto", ToPlain(SendTo), &s_Real.sendto},
        {"bind", ToPlain(Bind), &s_Real.bind},
        {"WSAIoctl", ToPlain(Control), &s_Real.WSAIoctl},
        {"getaddrinfo", ToPlain(FindName), &s_Real.getaddrinfo},
        {"getnameinfo", ToPlain(SayAddress), &s_Real.getnameinfo},
        {"WinHttpOpen", ToPlain(HttpOpen), &s_Real.WinHttpOpen},
        {"WinHttpConnect", ToPlain(HttpConnect), &s_Real.WinHttpConnect},
        {"WinHttpOpenRequest", ToPlain(HttpOpenRequest), &s_Real.WinHttpOpenRequest},
        {"WinHttpSetOption", ToPlain(HttpSetOption), &s_Real.WinHttpSetOption},
        {"CreateFileA", ToPlain(OpenFileA), &s_Real.CreateFileA},
        {"CreateFileW", ToPlain(OpenFileW), &s_Real.CreateFileW},
        {"ShellExecuteW", ToPlain(Execute), nullptr},
        {"GetProcAddress", ToPlain(FindFunction), &s_Real.GetProcAddress},
    };
    BYTE* const program = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    const auto* const dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(program);
    const auto* const header = reinterpret_cast<const IMAGE_NT_HEADERS*>(program + dos->e_lfanew);
    if (header->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT].Size != 0) {
        Stop("it has libraries that load late");
    }
    const auto* library = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(
        program + header->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; library->Name != 0; library++) {
        const char* const libraryName = reinterpret_cast<const char*>(program + library->Name);
        const bool isNetwork = IsNetwork(libraryName);
        if (library->OriginalFirstThunk == 0) {
            Stop("no names for ", libraryName);
        }
        const auto* name = reinterpret_cast<const IMAGE_THUNK_DATA*>(program + library->OriginalFirstThunk);
        auto* place = reinterpret_cast<IMAGE_THUNK_DATA*>(program + library->FirstThunk);
        for (; name->u1.AddressOfData != 0; name++, place++) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)) {
                if (isNetwork) {
                    Stop("a function without a name from ", libraryName);
                }
                continue;
            }
            const char* const function = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(program + name->u1.AddressOfData)->Name;
            void* instead = nullptr;
            for (const auto& changed : CHANGED) {
                if (strcmp(function, changed.name) == 0) {
                    instead = changed.function;
                    if (changed.real != nullptr && place->u1.Function != reinterpret_cast<ULONGLONG>(instead)) {
                        memcpy(changed.real, &place->u1.Function, sizeof(void*));
                    }
                }
            }
            bool isKnown = !isNetwork || instead != nullptr;
            for (const char* harmless : HARMLESS) {
                isKnown = isKnown || strcmp(function, harmless) == 0;
            }
            if (!isKnown) {
                char msg[256];
                snprintf(msg, sizeof(msg), "%s of %s isn't known to host/src/net_guard.cpp", function, libraryName);
                Stop(msg);
            }
            if (instead == nullptr) {
                continue;
            }
            DWORD old = 0;
            if (!VirtualProtect(place, sizeof(*place), PAGE_READWRITE, &old)) {
                Stop(function, " can't be changed");
            }
            place->u1.Function = reinterpret_cast<ULONGLONG>(instead);
            VirtualProtect(place, sizeof(*place), old, &old);
        }
    }
}

/** Before every other object of the program. */
struct Guard {
    Guard() {
        s_IsOn = IsTestRun();
        if (s_IsOn) {
            Change();
        }
    }
};
__attribute__((init_priority(101))) Guard s_Guard;

}  // namespace

bool IsKeptHere() { return s_IsOn; }
int CountRefused() { return s_Refused; }
int CountAllowed() { return s_Allowed; }

}  // namespace host

/** Each way out once, to addresses that are kept free for examples (RFC 5737, RFC 2606). */
void testing::TryNetwork() {
    if (!host::IsKeptHere()) {
        fprintf(stderr, "[net] no test run: nothing is tried\n");
        return;
    }
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
    const auto say = [](const char* way, bool isRefused) { fprintf(stderr, "[net] tried %s: %s\n", way, isRefused ? "refused" : "NOT REFUSED"); };
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(443);
    to.sin_addr.s_addr = htonl(0xc0000201);
    const SOCKET stream = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP), packets = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    say("connect", connect(stream, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) != 0 && WSAGetLastError() == WSAENETUNREACH);
    say("connect of a datagram socket", connect(packets, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) != 0);
    say("sendto", sendto(packets, "", 0, 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) < 0);
    to.sin_addr.s_addr = INADDR_BROADCAST;
    say("sendto everybody", sendto(packets, "", 0, 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) < 0);
    sockaddr_in6 six = {};
    six.sin6_family = AF_INET6;
    six.sin6_port = htons(443);
    six.sin6_addr.s6_addr[0] = 0x20;
    six.sin6_addr.s6_addr[1] = 0x01;
    six.sin6_addr.s6_addr[2] = 0x0d;
    six.sin6_addr.s6_addr[3] = 0xb8;
    const SOCKET stream6 = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP);
    say("connect by IPv6", connect(stream6, reinterpret_cast<const sockaddr*>(&six), sizeof(six)) != 0 && WSAGetLastError() == WSAENETUNREACH);
    sockaddr_in own = {};
    int size = sizeof(own);
    own.sin_family = AF_INET;
    const SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    bind(server, reinterpret_cast<const sockaddr*>(&own), sizeof(own));
    getsockname(server, reinterpret_cast<sockaddr*>(&own), &size);
    say("bind for other computers", own.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
    void* function = nullptr;
    GUID connectEx = {0x25a207b9, 0xddf3, 0x4660, {0x8e, 0xe9, 0x76, 0xe5, 0x8c, 0x74, 0x06, 0x3e}};
    DWORD got = 0;
    say("WSAIoctl for another way to connect", WSAIoctl(stream, SIO_GET_EXTENSION_FUNCTION_POINTER, &connectEx, sizeof(connectEx), &function,
                                                         sizeof(function), &got, nullptr, nullptr) != 0);
    for (const SOCKET one : {stream, packets, stream6, server}) {
        closesocket(one);
    }
    ADDRINFOA* found = nullptr;
    say("getaddrinfo", getaddrinfo("example.invalid", "443", nullptr, &found) != 0);
    const HINTERNET session = WinHttpOpen(L"test", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    say("WinHttpConnect", WinHttpConnect(session, L"example.invalid", 443, 0) == nullptr);
    WinHttpCloseHandle(session);
    say("a pipe", CreateFileA("\\\\.\\pipe\\paper-cut-test", GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr) == INVALID_HANDLE_VALUE);
    say("a file of another computer", CreateFileW(L"\\\\example.invalid\\a\\b", GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr) == INVALID_HANDLE_VALUE);
    say("GetProcAddress", GetProcAddress(GetModuleHandleW(L"ws2_32.dll"), "connect") == nullptr);
    WSACleanup();
}
}  // namespace pce
#else
namespace pce {
namespace host {
bool IsKeptHere() { return false; }
int CountRefused() { return 0; }
int CountAllowed() { return 0; }
}  // namespace host
void testing::TryNetwork() {}
}  // namespace pce
#endif
