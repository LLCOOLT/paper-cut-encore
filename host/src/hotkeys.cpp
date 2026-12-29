// The keys of pce/hotkeys.h.
#include "pce/hotkeys.h"

#include <stdio.h>
#include <stdlib.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <vector>

#include "pce/testing.h"

#if defined(_WIN32)
// Only these four are needed; windows.h doesn't go together with the headers that every file of the game gets.
extern "C" {
__declspec(dllimport) void* __stdcall GetForegroundWindow();
__declspec(dllimport) unsigned long __stdcall GetWindowThreadProcessId(void* window, unsigned long* process);
__declspec(dllimport) unsigned long __stdcall GetCurrentProcessId();
__declspec(dllimport) short __stdcall GetAsyncKeyState(int key);
__declspec(dllimport) unsigned __stdcall MapVirtualKeyW(unsigned code, unsigned kind);
}
#elif defined(PCE_USE_SDL3)
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_scancode.h>

#include "pce/window.h"
#endif

#if defined(_WIN32)
/**
 * The keys are kept by their place, named after an American keyboard: 'W' is the one above 'S' wherever it is. This gives Windows'
 * number of what the player's keyboard has there (Z on a French one). Keys that type nothing are the same everywhere.
 */
int pce_GetKeyAtPlace(int key) {
    static const char LETTERS[] = "\x1e\x30\x2e\x20\x12\x21\x22\x23\x17\x24\x25\x26\x32\x31\x18\x19\x10\x13\x1f\x14\x16\x2f\x11\x2d\x15\x2c";
    static const struct {
        int key, place;
    } SIGNS[] = {{0xbd, 0x0c}, {0xbb, 0x0d}, {0xdb, 0x1a}, {0xdd, 0x1b}, {0xdc, 0x2b}, {0xba, 0x27}, {0xde, 0x28}, {0xc0, 0x29}, {0xbc, 0x33}, {0xbe, 0x34}, {0xbf, 0x35}};
    int place = 0;
    if (key >= 'A' && key <= 'Z') {
        place = LETTERS[key - 'A'];
    } else if (key >= '0' && key <= '9') {
        place = key == '0' ? 0x0b : 0x02 + key - '1';
    }
    for (const auto& sign : SIGNS) {
        place = sign.key == key ? sign.place : place;
    }
    const int there = place != 0 ? static_cast<int>(MapVirtualKeyW(static_cast<unsigned>(place), 1)) : 0;  // (1: from a place to a key)
    return there != 0 ? there : key;
}

/** For the key names of extern/paper_cut (settings/key_layout.cpp): SDL knows the layout only while a window of its own is open. */
extern "C" unsigned pce_GetLetterAtPlace(int scancode, unsigned short, bool) {
    static const unsigned char SIGNS[] = {0xbd, 0xbb, 0xdb, 0xdd, 0xdc, 0, 0xba, 0xde, 0xc0, 0xbc, 0xbe, 0xbf};  // from SDL's 45 on
    int key = 0;
    if (scancode >= 4 && scancode < 30) {
        key = 'A' + scancode - 4;
    } else if (scancode >= 30 && scancode < 40) {
        key = scancode == 39 ? '0' : '1' + scancode - 30;
    } else if (scancode >= 45 && scancode < 57) {
        key = SIGNS[scancode - 45];
    }
    const unsigned letter = key != 0 ? MapVirtualKeyW(static_cast<unsigned>(pce_GetKeyAtPlace(key)), 2) & 0xffff : 0;  // (2: what it types)
    return letter >= 'A' && letter <= 'Z' ? letter + 0x20 : letter;
}
#endif

namespace pce {
namespace testing {
namespace {

std::atomic<bool> s_IsOn{false};
std::atomic<bool> s_Keys[256];
std::atomic<bool> s_HasPad{false};
std::atomic<uint32_t> s_PadButtons{0};
std::atomic<int> s_PadSticks[4];
std::atomic<float> s_ShakeLow{0.0f}, s_ShakeHigh{0.0f};

}  // namespace

void Begin() { s_IsOn = true; }
bool IsOn() { return s_IsOn; }
void HoldKey(int key, bool isHeld) { s_Keys[key & 0xff] = isHeld; }
bool IsKeyHeld(int key) { return s_IsOn && s_Keys[key & 0xff]; }
void HoldPad(uint32_t buttons, int leftX, int leftY, int rightX, int rightY) {
    s_PadButtons = buttons;
    const int sticks[4] = {leftX, leftY, rightX, rightY};
    for (int i = 0; i < 4; i++) {
        s_PadSticks[i] = sticks[i];
    }
    s_HasPad = true;
}
void DropPad() { s_HasPad = false; }
bool GetPad(uint32_t* buttons, int (*sticks)[4]) {
    *buttons = s_PadButtons;
    for (int i = 0; i < 4; i++) {
        (*sticks)[i] = s_PadSticks[i];
    }
    return s_IsOn && s_HasPad;
}
void NoteShake(float low, float high) {
    s_ShakeLow = low > s_ShakeLow ? low : s_ShakeLow.load();
    s_ShakeHigh = high > s_ShakeHigh ? high : s_ShakeHigh.load();
}
void TakeShake(float* low, float* high) {
    *low = s_ShakeLow.exchange(0.0f);
    *high = s_ShakeHigh.exchange(0.0f);
}
void NoteTakenShakes(uint32_t pads, float low, float high) {
    static float s_Before[32][2] = {};
    for (int pad = 0; s_IsOn && pad < 32; pad++) {
        const float now[2] = {(pads & 1u << pad) != 0 ? low : 0.0f, (pads & 1u << pad) != 0 ? high : 0.0f};
        if (now[0] != s_Before[pad][0] || now[1] != s_Before[pad][1]) {
            fprintf(stderr, "[rumble] controller %d: low %.2f, high %.2f\n", pad + 1, static_cast<double>(now[0]), static_cast<double>(now[1]));
            s_Before[pad][0] = now[0];
            s_Before[pad][1] = now[1];
        }
    }
}
std::string* GetClipboard() {
    static std::string s_Text;
    return s_IsOn ? &s_Text : nullptr;
}

namespace {
std::mutex s_DialogLock;
std::string s_DialogAnswer;
}  // namespace

void ChooseInDialog(const std::string& path) {
    std::lock_guard<std::mutex> lock(s_DialogLock);
    s_DialogAnswer = path;
}

bool AnswerDialog(std::string* path) {
    // (the launcher asks before the test player begins)
    const char* const script = getenv("PCE_SCRIPT");
    if (!s_IsOn && (script == nullptr || script[0] == '\0')) {
        return false;
    }
    std::lock_guard<std::mutex> lock(s_DialogLock);
    path->swap(s_DialogAnswer);
    s_DialogAnswer.clear();
    fprintf(stderr, "[test] a window for a file or folder isn't shown: %s\n", path->empty() ? "closed" : path->c_str());
    return true;
}

void Say(const char* where, const std::u16string& text) {
    if (!s_IsOn) {
        return;
    }
    std::string line;
    for (const char16_t c : text) {  // surrogates don't occur in what the features write
        if (c < 0x20) {
            line += ' ';
        } else if (c < 0x80) {
            line += static_cast<char>(c);
        } else if (c < 0x800) {
            line += {static_cast<char>(0xc0 | c >> 6), static_cast<char>(0x80 | (c & 0x3f))};
        } else {
            line += {static_cast<char>(0xe0 | c >> 12), static_cast<char>(0x80 | (c >> 6 & 0x3f)), static_cast<char>(0x80 | (c & 0x3f))};
        }
    }
    fprintf(stderr, "[seen] %s: %s\n", where, line.c_str());
}

}  // namespace testing

namespace input {
namespace {

/** A stretch of time in which a test holds a key, in seconds after the first question. */
struct Press {
    double start, end;
    int key;
};

std::vector<Press> ReadPresses(const char* text) {
    std::vector<Press> presses;
    while (text != nullptr && *text != '\0') {
        char* end;
        Press press = {strtod(text, &end), 0.0, 0};
        if (end == text) {
            break;
        }
        press.end = *end == '-' ? strtod(end + 1, &end) : press.start + 0.1;
        if (*end != ':') {
            break;
        }
        press.key = static_cast<int>(strtol(end + 1, &end, 0));
        presses.push_back(press);
        while (*end == ' ') {
            end++;
        }
        text = end;
    }
    return presses;
}

bool IsPlayed(int key) {
    static const std::vector<Press> s_Presses = ReadPresses(getenv("PCE_KEYS"));
    static const auto s_Start = std::chrono::steady_clock::now();
    if (s_Presses.empty()) {
        return false;
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - s_Start).count();
    for (const Press& press : s_Presses) {
        if (press.key == key && seconds >= press.start && seconds < press.end) {
            return true;
        }
    }
    return false;
}

#if defined(PCE_USE_SDL3)
SDL_Scancode VkToScancode(int vk) {
    if (vk >= 'A' && vk <= 'Z') return static_cast<SDL_Scancode>(SDL_SCANCODE_A + (vk - 'A'));
    if (vk == '0') return SDL_SCANCODE_0;
    if (vk >= '1' && vk <= '9') return static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (vk - '1'));
    if (vk >= 0x70 && vk <= 0x7B) return static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + (vk - 0x70));
    if (vk >= 0x7C && vk <= 0x87) return static_cast<SDL_Scancode>(SDL_SCANCODE_F13 + (vk - 0x7C));
    if (vk == 0x60) return SDL_SCANCODE_KP_0;
    if (vk >= 0x61 && vk <= 0x69) return static_cast<SDL_Scancode>(SDL_SCANCODE_KP_1 + (vk - 0x61));
    switch (vk) {
    case 0x08: return SDL_SCANCODE_BACKSPACE;
    case 0x09: return SDL_SCANCODE_TAB;
    case 0x0D: return SDL_SCANCODE_RETURN;
    case 0x1B: return SDL_SCANCODE_ESCAPE;
    case 0x20: return SDL_SCANCODE_SPACE;
    case 0x21: return SDL_SCANCODE_PAGEUP;
    case 0x22: return SDL_SCANCODE_PAGEDOWN;
    case 0x23: return SDL_SCANCODE_END;
    case 0x24: return SDL_SCANCODE_HOME;
    case 0x25: return SDL_SCANCODE_LEFT;
    case 0x26: return SDL_SCANCODE_UP;
    case 0x27: return SDL_SCANCODE_RIGHT;
    case 0x28: return SDL_SCANCODE_DOWN;
    case 0x2D: return SDL_SCANCODE_INSERT;
    case 0x2E: return SDL_SCANCODE_DELETE;
    case 0x6A: return SDL_SCANCODE_KP_MULTIPLY;
    case 0x6B: return SDL_SCANCODE_KP_PLUS;
    case 0x6C: return SDL_SCANCODE_KP_COMMA;
    case 0x6D: return SDL_SCANCODE_KP_MINUS;
    case 0x6E: return SDL_SCANCODE_KP_PERIOD;
    case 0x6F: return SDL_SCANCODE_KP_DIVIDE;
    case 0xA0: return SDL_SCANCODE_LSHIFT;
    case 0xA1: return SDL_SCANCODE_RSHIFT;
    case 0xA2: return SDL_SCANCODE_LCTRL;
    case 0xA3: return SDL_SCANCODE_RCTRL;
    case 0xA4: return SDL_SCANCODE_LALT;
    case 0xA5: return SDL_SCANCODE_RALT;
    case 0xBA: return SDL_SCANCODE_SEMICOLON;
    case 0xBB: return SDL_SCANCODE_EQUALS;
    case 0xBC: return SDL_SCANCODE_COMMA;
    case 0xBD: return SDL_SCANCODE_MINUS;
    case 0xBE: return SDL_SCANCODE_PERIOD;
    case 0xBF: return SDL_SCANCODE_SLASH;
    case 0xC0: return SDL_SCANCODE_GRAVE;
    case 0xDB: return SDL_SCANCODE_LEFTBRACKET;
    case 0xDC: return SDL_SCANCODE_BACKSLASH;
    case 0xDD: return SDL_SCANCODE_RIGHTBRACKET;
    case 0xDE: return SDL_SCANCODE_APOSTROPHE;
    default: return SDL_SCANCODE_UNKNOWN;
    }
}

bool IsVkDown(const bool* keys, int numKeys, int vk) {
    auto down = [&](SDL_Scancode sc) { return sc != SDL_SCANCODE_UNKNOWN && static_cast<int>(sc) < numKeys && keys[sc]; };
    switch (vk) {
    case 0x10: return down(SDL_SCANCODE_LSHIFT) || down(SDL_SCANCODE_RSHIFT);
    case 0x11: return down(SDL_SCANCODE_LCTRL) || down(SDL_SCANCODE_RCTRL);
    case 0x12: return down(SDL_SCANCODE_LALT) || down(SDL_SCANCODE_RALT);
    default: return down(VkToScancode(vk));
    }
}
#endif

}  // namespace

bool IsKeyHeld(int key) {
    if (testing::IsOn()) {
        return testing::IsKeyHeld(key);
    }
    if (IsPlayed(key)) {
        return true;
    }
#if defined(_WIN32)
    unsigned long process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId() && (GetAsyncKeyState(pce_GetKeyAtPlace(key)) & 0x8000) != 0;
#elif defined(PCE_USE_SDL3)
    if (!gfx::IsWindowInFront()) {
        return false;
    }
    int numKeys = 0;
    const bool* keys = SDL_GetKeyboardState(&numKeys);
    return keys != nullptr && IsVkDown(keys, numKeys, key);
#else
    return false;
#endif
}

}  // namespace input
}  // namespace pce
