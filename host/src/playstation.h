// The PlayStation controllers that Windows itself knows only as a nameless one: a DualSense on a cable or by Bluetooth
// and a DualShock 4 on a cable. Read and driven by their reports: buttons, sticks, touchpad, light, motors, the push of
// the right trigger and the way of the sound to the speaker.
//
// Written from the layout of the reports as it is publicly known, and not tried with a controller yet.
#pragma once
#include "input.h"

#include <windows.h>

#include <hidsdi.h>

#include <stdio.h>
#include <string.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "pce/controls.h"
#include "pce/input.h"
#include "pce/pads.h"

namespace pce {
namespace host {
namespace playstation {

using namespace pce::input;

const DWORD SONY = 0x054c;
const DWORD DUALSENSE = 0x0ce6, DUALSENSE_EDGE = 0x0df2, DUALSHOCK_4 = 0x05c4, DUALSHOCK_4_NEW = 0x09cc;

/** hid.dll, whose import library the program isn't linked with. */
struct HidLibrary {
    decltype(&HidD_GetPreparsedData) getPreparsedData = nullptr;
    decltype(&HidD_FreePreparsedData) freePreparsedData = nullptr;
    decltype(&HidP_GetCaps) getCaps = nullptr;
    decltype(&HidD_GetFeature) getFeature = nullptr;

    HidLibrary() {
        if (HMODULE library = LoadLibraryW(L"hid.dll")) {
            Find(library, "HidD_GetPreparsedData", &getPreparsedData);
            Find(library, "HidD_FreePreparsedData", &freePreparsedData);
            Find(library, "HidP_GetCaps", &getCaps);
            Find(library, "HidD_GetFeature", &getFeature);
        }
    }
    bool IsWhole() const { return getPreparsedData && freePreparsedData && getCaps && getFeature; }

private:
    template <typename T>
    static void Find(HMODULE library, const char* name, T* function) {
        *function = reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(library, name)));
    }
};

struct Shared {
    std::mutex mutex;
    bool isThere = false;
    Pad pad = {};
    int swipeX = 0, swipeY = 0;
};
Shared& Get() {
    static Shared* shared = new Shared;
    return *shared;
}
std::atomic<bool> s_IsWanted{false};

std::atomic<bool> s_ShakesForOther{false};
/** The checksum at the end of a report by Bluetooth: CRC-32 over the byte 0xa2 and the report. */
uint32_t GetChecksum(const uint8_t* data, size_t size) {
    uint32_t crc = 0xffffffff;
    const auto add = [&crc](uint8_t byte) {
        crc ^= byte;
        for (int i = 0; i < 8; i++) {
            crc = crc >> 1 ^ (crc & 1 ? 0xedb88320 : 0);
        }
    };
    add(0xa2);
    for (size_t i = 0; i < size; i++) {
        add(data[i]);
    }
    return ~crc;
}

/** What the controller was told last. */
struct Output {
    int light = -1;
    uint8_t low = 0, high = 0;
    bool wall = false, speaker = false;

    bool operator==(const Output& o) const {
        return light == o.light && low == o.low && high == o.high && wall == o.wall && speaker == o.speaker;
    }
};

class Device {
public:
    ~Device() { Close(); }

    bool IsOpen() const { return m_File != INVALID_HANDLE_VALUE; }

    bool Open() {
        UINT count = 0;
        GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST));
        std::vector<RAWINPUTDEVICELIST> list(count + 8);
        count = static_cast<UINT>(list.size());
        const UINT found = GetRawInputDeviceList(list.data(), &count, sizeof(RAWINPUTDEVICELIST));
        for (UINT i = 0; found != static_cast<UINT>(-1) && i < found; i++) {
            RID_DEVICE_INFO info = {};
            info.cbSize = sizeof(info);
            UINT size = sizeof(info);
            if (list[i].dwType != RIM_TYPEHID || GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &size) == static_cast<UINT>(-1) ||
                info.hid.dwVendorId != SONY || info.hid.usUsagePage != 1 || info.hid.usUsage != 5) {
                continue;
            }
            const DWORD product = info.hid.dwProductId;
            const bool isDualSense = product == DUALSENSE || product == DUALSENSE_EDGE;
            wchar_t name[512] = {};
            size = 511;
            if ((!isDualSense && product != DUALSHOCK_4 && product != DUALSHOCK_4_NEW) ||
                GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, name, &size) == static_cast<UINT>(-1)) {
                continue;
            }
            // The number of Bluetooth's service for such devices is a part of the name.
            const bool isBluetooth = wcsstr(name, L"00001124-0000-1000-8000-00805f9b34fb") != nullptr ||
                                     wcsstr(name, L"00001124-0000-1000-8000-00805F9B34FB") != nullptr;
            if ((isDualSense || !isBluetooth) && OpenFile(name, isDualSense, isBluetooth)) {
                std::string file;
                for (const wchar_t* c = name; *c != 0; c++) {
                    file += *c < 128 ? static_cast<char>(*c) : '?';
                }
                SetHostPadFile(file);
                fprintf(stderr, "[input] %s%s\n", isDualSense ? "DualSense" : "DualShock 4", isBluetooth ? " by Bluetooth" : "");
                return true;
            }
        }
        return false;
    }

    void Close() {
        if (!IsOpen()) {
            return;
        }
        Write(Output());
        CancelIo(m_File);
        if (m_IsReading) {
            DWORD size;
            GetOverlappedResult(m_File, &m_Read, &size, TRUE);
            m_IsReading = false;
        }
        CloseHandle(m_File);
        CloseHandle(m_Read.hEvent);
        CloseHandle(m_Written.hEvent);
        m_File = INVALID_HANDLE_VALUE;
        SetHostPadFile("");
        m_HasFinger = false;
    }

    /** Waits a moment for a report. False: the controller is gone. */
    bool Update() {
        DWORD size = 0;
        if (!m_IsReading) {
            ResetEvent(m_Read.hEvent);
            if (!ReadFile(m_File, m_Input.data(), static_cast<DWORD>(m_Input.size()), nullptr, &m_Read) && GetLastError() != ERROR_IO_PENDING) {
                return false;
            }
            m_IsReading = true;
        }
        if (WaitForSingleObject(m_Read.hEvent, 8) == WAIT_OBJECT_0) {
            m_IsReading = false;
            if (!GetOverlappedResult(m_File, &m_Read, &size, FALSE)) {
                return false;
            }
            Take(size);
        }
        return true;
    }

    bool Send(const Output& output) {
        if (output == m_Sent) {
            return true;
        }
        m_Sent = output;
        return Write(output);
    }

private:
    bool OpenFile(const wchar_t* name, bool isDualSense, bool isBluetooth) {
        static const HidLibrary s_Hid;
        if (!s_Hid.IsWhole()) {
            return false;
        }
        m_File = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (m_File == INVALID_HANDLE_VALUE) {
            return false;
        }
        HIDP_CAPS caps = {};
        PHIDP_PREPARSED_DATA data = nullptr;
        if (s_Hid.getPreparsedData(m_File, &data)) {
            s_Hid.getCaps(data, &caps);
            s_Hid.freePreparsedData(data);
        }
        if (caps.InputReportByteLength < 40 || caps.OutputReportByteLength < 32) {
            CloseHandle(m_File);
            m_File = INVALID_HANDLE_VALUE;
            return false;
        }
        m_IsDualSense = isDualSense;
        m_IsBluetooth = isBluetooth;
        m_Input.assign(caps.InputReportByteLength, 0);
        m_OutputSize = caps.OutputReportByteLength;
        m_Read = {};
        m_Written = {};
        m_Read.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_Written.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_Sent = Output();
        if (isBluetooth) {
            // Being asked for its calibration makes it send its whole reports, with the touchpad.
            uint8_t feature[64] = {0x05};
            s_Hid.getFeature(m_File, feature, 41);
        }
        return true;
    }

    void Take(DWORD size) {
        const uint8_t* r = m_Input.data();
        size_t start;  // of the sticks
        if (m_IsBluetooth) {
            if (r[0] != 0x31) {
                return;
            }
            start = 2;
        } else if (r[0] == 0x01) {
            start = 1;
        } else {
            return;
        }
        if (size < start + 40) {
            return;
        }
        r += start;
        const uint8_t* buttons = r + (m_IsDualSense ? 7 : 4);
        const uint8_t l2 = r[m_IsDualSense ? 4 : 7], r2 = r[m_IsDualSense ? 5 : 8];
        const uint8_t* finger = r + (m_IsDualSense ? 32 : 34);

        Pad pad = {};
        // The direction pad is a number: 0 up, then on clockwise, 8 none.
        static const uint32_t WAYS[] = {Button_Up, Button_Up | Button_Right, Button_Right, Button_Right | Button_Down,
                                        Button_Down, Button_Down | Button_Left, Button_Left, Button_Left | Button_Up};
        const int way = buttons[0] & 15;
        pad.buttons |= way < 8 ? WAYS[way] : 0;
        // Square, cross, circle, triangle: by their place, like an Xbox controller's X, A, B, Y.
        static const uint32_t FACE[] = {Button_X, Button_A, Button_B, Button_Y};
        static const uint32_t MORE[] = {Button_L, Button_R, 0, 0, Button_Minus, Button_Plus, Button_StickL, Button_StickR};
        for (int i = 0; i < 4; i++) {
            pad.buttons |= (buttons[0] >> (4 + i) & 1) != 0 ? FACE[i] : 0;
        }
        for (int i = 0; i < 8; i++) {
            pad.buttons |= (buttons[1] >> i & 1) != 0 ? MORE[i] : 0;
        }
        pad.buttons |= (l2 > 30 ? Button_ZL : 0) | (r2 > 30 ? Button_ZR : 0);
        for (int i = 0; i < 4; i++) {
            const int wide = (r[i] - 128) * 256;
            pad.raw[i] = i % 2 != 0 ? -wide : wide;  // down is the larger number
        }
        pad.triggers[0] = l2 * STICK_MAX / 255;
        pad.triggers[1] = r2 * STICK_MAX / 255;
        pad.leftX = FromStick(pad.raw[0], 5000);
        pad.leftY = FromStick(pad.raw[1], 5000);
        pad.rightX = FromStick(pad.raw[2], 5000);
        pad.rightY = FromStick(pad.raw[3], 5000);

        const bool hasFinger = (finger[0] & 0x80) == 0;
        const int x = finger[1] | (finger[2] & 15) << 8, y = finger[2] >> 4 | finger[3] << 4;
        std::lock_guard<std::mutex> lock(Get().mutex);
        Get().pad = pad;
        if (hasFinger && m_HasFinger) {
            Get().swipeX += x - m_FingerX;
            Get().swipeY += y - m_FingerY;
        }
        m_HasFinger = hasFinger;
        m_FingerX = x;
        m_FingerY = y;
    }

    bool Write(const Output& output) {
        std::vector<uint8_t> report(m_OutputSize < 78 && m_IsBluetooth ? 78 : m_OutputSize, 0);
        const uint32_t light = static_cast<uint32_t>(output.light >= 0 ? output.light : 0x000040);  // about what it shows by itself
        const uint8_t colour[] = {static_cast<uint8_t>(light >> 16), static_cast<uint8_t>(light >> 8), static_cast<uint8_t>(light)};
        if (!m_IsDualSense) {
            report[0] = 0x05;
            report[1] = 0x01 | 0x02;  // the motors and the light
            report[4] = output.high;
            report[5] = output.low;
            memcpy(&report[6], colour, 3);
            return WriteReport(report);
        }
        uint8_t* p;
        if (m_IsBluetooth) {
            report[0] = 0x31;
            report[1] = static_cast<uint8_t>(m_Sequence++ << 4);
            report[2] = 0x10;
            p = &report[3];
        } else {
            if (report.size() < 48) {
                return false;
            }
            report[0] = 0x02;
            p = &report[1];
        }
        p[0] = 0x01 | 0x02 | 0x04 | 0x20 | 0x80;  // the motors, the right trigger, the speaker's volume, the way of the sound
        p[1] = 0x04;                              // the light
        p[2] = output.high;
        p[3] = output.low;
        p[5] = output.speaker ? 0x64 : 0;
        p[7] = output.speaker ? 0x30 : 0;
        if (output.wall) {
            // A wall from a third to two thirds of the way.
            p[10] = 0x02;
            p[11] = 0x50;
            p[12] = 0xa0;
            p[13] = 0x60;
        } else {
            p[10] = 0x05;
        }
        p[38] = 0x02;  // ends the light's own start-up show
        p[41] = 0x02;
        memcpy(&p[44], colour, 3);
        if (m_IsBluetooth) {
            const uint32_t crc = GetChecksum(report.data(), 74);
            memcpy(&report[74], &crc, 4);
        }
        return WriteReport(report);
    }

    bool WriteReport(const std::vector<uint8_t>& report) {
        ResetEvent(m_Written.hEvent);
        DWORD size = 0;
        if (!WriteFile(m_File, report.data(), static_cast<DWORD>(report.size()), nullptr, &m_Written) && GetLastError() != ERROR_IO_PENDING) {
            return false;
        }
        if (WaitForSingleObject(m_Written.hEvent, 200) != WAIT_OBJECT_0) {
            CancelIoEx(m_File, &m_Written);
        }
        return GetOverlappedResult(m_File, &m_Written, &size, TRUE) != 0;
    }

    HANDLE m_File = INVALID_HANDLE_VALUE;
    OVERLAPPED m_Read = {}, m_Written = {};
    std::vector<uint8_t> m_Input;
    size_t m_OutputSize = 0;
    bool m_IsReading = false, m_IsDualSense = false, m_IsBluetooth = false, m_HasFinger = false;
    int m_FingerX = 0, m_FingerY = 0;
    uint8_t m_Sequence = 0;
    Output m_Sent;
};

void SetThere(bool isThere) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().isThere = isThere;
    if (!isThere) {
        Get().pad = {};
    }
}

void Run() {
    Device device;
    for (;;) {
        if (!s_IsWanted) {
            if (device.IsOpen()) {
                device.Close();
                SetThere(false);
            }
            Sleep(200);
            continue;
        }
        if (!device.IsOpen()) {
            if (!device.Open()) {
                Sleep(1000);
                continue;
            }
            SetThere(true);
        }
        const Controls controls = GetControls();
        Output output;
        output.light = controls.light;
        output.speaker = controls.hasSpeaker;
        output.wall = GetTriggerWall();
        if (controls.controller == Controller_PlayStation || s_ShakesForOther) {
            float low, high;
            GetPulse(&low, &high);
            output.low = static_cast<uint8_t>(low * 255.0f);
            output.high = static_cast<uint8_t>(high * 255.0f);
        }
        if (!device.Update() || !device.Send(output)) {
            fprintf(stderr, "[input] the PlayStation controller is gone\n");
            device.Close();
            SetThere(false);
        }
    }
}

/** Whether one of the players 2 to 4 plays on it, whom the game's shaking is for as well. */
inline void ShakeForOther(bool isOther) { s_ShakesForOther = isOther; }

/** The controller is looked for, by a thread of its own, only while it is wanted. */
inline void Want(bool isWanted) {
    static bool s_IsStarted = false;
    s_IsWanted = isWanted;
    if (isWanted && !s_IsStarted) {
        s_IsStarted = true;
        std::thread(Run).detach();
    }
}

/** False: there is none. */
inline bool Read(Pad* pad) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    *pad = Get().pad;
    return Get().isThere;
}

/** How far a finger went over the touchpad since the last call, in its own units (1920 by about 1080). */
inline void TakeSwipe(int* x, int* y) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    *x = Get().swipeX;
    *y = Get().swipeY;
    Get().swipeX = 0;
    Get().swipeY = 0;
}

}  // namespace playstation
}  // namespace host
}  // namespace pce
