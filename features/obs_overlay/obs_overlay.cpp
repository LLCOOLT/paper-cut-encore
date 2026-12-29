// OBS overlay server bridge: feeds run/timer/splits/input JSON into extern/core's shared HTTP server.
#include <stdio.h>

#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hid/manager.h"
#include "pcc/obs_overlay.h"
#include "pouch/pouch.h"
#include "server.h"
#include "speedrun_timer/timer.h"
#include "tool_kit/codes.h"
#include "tool_kit/tools.h"

namespace pce {
namespace overlay {
namespace {

const int FRAMES_BETWEEN = 3;

std::string Quote(const std::string& text) {
    std::string result = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') {
            result += '\\';
        }
        result += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
    }
    return result + "\"";
}

std::string Print(const char* format, double value) {
    char text[32];
    snprintf(text, sizeof(text), format, value);
    return text;
}

std::string GetInput() {
    const hid::Manager* manager = hid::g_Manager;
    if (manager == nullptr) {
        return "null";
    }
    static const struct {
        const char* name;
        u32 bits;
    } BUTTONS[] = {
        {"a", hid::PAD_A}, {"b", hid::PAD_B}, {"x", hid::PAD_X}, {"y", hid::PAD_Y}, {"l", hid::PAD_L}, {"r", hid::PAD_R},
        {"zl", hid::PAD_ZL}, {"zr", hid::PAD_ZR}, {"plus", hid::PAD_PLUS | hid::PAD_START},
        {"minus", hid::PAD_MINUS | hid::PAD_SELECT}, {"up", hid::PAD_UP}, {"down", hid::PAD_DOWN},
        {"left", hid::PAD_LEFT}, {"right", hid::PAD_RIGHT},
    };
    std::string json = "{\"buttons\":{";
    for (const auto& button : BUTTONS) {
        json += std::string(&button != BUTTONS ? "," : "") + "\"" + button.name + "\":" +
                ((manager->m_PadHold & button.bits) != 0 ? "1" : "0");
    }
    json += "},\"left\":[" + Print("%.3f", manager->m_Sticks[0]) + "," + Print("%.3f", manager->m_Sticks[1]);
    json += "],\"right\":[" + Print("%.3f", manager->m_Sticks[2]) + "," + Print("%.3f", manager->m_Sticks[3]) + "]}";
    return json;
}

std::string GetTimer() {
    const char* const STATES[] = {"idle", "running", "done"};
    return std::string("{\"state\":\"") + STATES[timer::GetState()] + "\",\"game\":" + Print("%.3f", timer::GetGameTime()) +
           ",\"real\":" + Print("%.3f", timer::GetRealTime()) + ",\"text\":" + Quote(timer::FormatTime(timer::GetGameTime())) +
           ",\"realText\":" + Quote(timer::FormatTime(timer::GetRealTime())) +
           ",\"loading\":" + (timer::IsLoading() ? "true" : "false") + "}";
}

std::string GetSplits() {
    std::string json = "{\"next\":" + std::to_string(timer::GetNextSplit()) + ",\"list\":[";
    bool isFirst = true;
    for (const timer::Split& split : timer::GetSplits()) {
        const bool isTaken = split.game >= 0.0;
        json += std::string(isFirst ? "" : ",") + "{\"name\":" + Quote(tools::ToUtf8(split.name)) +
                ",\"time\":" + (isTaken ? Print("%.3f", split.game) : std::string("null")) +
                ",\"text\":" + Quote(isTaken ? timer::FormatTime(split.game) : "") + "}";
        isFirst = false;
    }
    return json + "]}";
}

std::string GetRun() {
    if (!tools::IsInGame()) {
        return "null";
    }
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    return std::string("{\"map\":") + Quote(pouch.mapName) + ",\"battle\":" + (tools::IsInBattle() ? "true" : "false") +
           ",\"story\":" + Quote(pouch.gswEvent) + ",\"coins\":" + std::to_string(pouch.coin) +
           ",\"hp\":" + std::to_string(pouch.hp) + ",\"maxHp\":" + std::to_string(pouch.maxHp) +
           ",\"fp\":" + std::to_string(pouch.fp) + ",\"maxFp\":" + std::to_string(pouch.maxFp) +
           ",\"level\":" + std::to_string(pouch.level) + ",\"starPoints\":" + std::to_string(pouch.starPoint) + "}";
}

bool WriteAddress(int port) {
    if (features::FindText("OBS_OVERLAY_ON_AT") == nullptr) {
        return false;
    }
    features::SetText("OBS_OVERLAY_ON_ABOUT", tools::Format(tools::GetText("OBS_OVERLAY_ON_AT"), {features::ToWide(std::to_string(port))}));
    return true;
}

void OpenAddressPage() {
    features::Page page;
    page.text = [] {
        const int port = pce_GetOption("obs_overlay.port");
        return tools::Format(tools::GetText("OBS_OVERLAY_ON_AT"), {features::ToWide(std::to_string(port))});
    };
    page.rows = [] {
        const int port = pce_GetOption("obs_overlay.port");
        const std::string localUrl = pcc::obs::GetLocalUrl(port);
        std::vector<features::Page::Row> rows = {
            {features::GetText("OBS_OVERLAY_COPY_LOCAL", {features::ToWide(localUrl)}), [localUrl] {
                tools::Notify(tools::GetText(tools::CopyText(localUrl) ? "OBS_OVERLAY_COPIED" : "OBS_OVERLAY_COPY_FAILED"));
            }},
        };
        if (pce_GetOption("obs_overlay.other_devices") != 0) {
            const std::string lanUrl = pcc::obs::GetNetworkUrl(port);
            if (!lanUrl.empty()) {
                rows.push_back({features::GetText("OBS_OVERLAY_COPY_LAN", {features::ToWide(lanUrl)}), [lanUrl] {
                    tools::Notify(tools::GetText(tools::CopyText(lanUrl) ? "OBS_OVERLAY_COPIED" : "OBS_OVERLAY_COPY_FAILED"));
                }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
}
features::OnButton s_Address("obs_overlay.address", OpenAddressPage);

void Update() {
    static int s_Port = 0;
    static bool s_ForNetwork = false;
    static bool s_IsRunning = false;
    const int port = pce_GetOption("obs_overlay.on") != 0 ? pce_GetOption("obs_overlay.port") : 0;
    static int s_WrittenPort = 0;
    static bool s_IsNews = false;
    const int address = pce_GetOption("obs_overlay.port");
    if (address != s_WrittenPort && WriteAddress(address)) {
        s_WrittenPort = address;
    }
    const bool forNetwork = pce_GetOption("obs_overlay.other_devices") != 0;
    if (port != s_Port || (port != 0 && forNetwork != s_ForNetwork)) {
        s_Port = port;
        s_ForNetwork = forNetwork;
        s_IsRunning = false;
        if (port == 0) {
            StopServer();
        } else {
            s_IsRunning = StartServer(port, forNetwork);
        }
        s_IsNews = port != 0;
    }
    if (s_IsNews && features::FindText("OBS_OVERLAY_RUNS") != nullptr) {
        s_IsNews = false;
        tools::Notify(s_IsRunning ? tools::Format(tools::GetText("OBS_OVERLAY_RUNS"), {features::ToWide(std::to_string(port))})
                                  : tools::GetText("OBS_OVERLAY_TAKEN"));
    }
    static int s_Frame = 0;
    if (s_IsRunning && ++s_Frame % FRAMES_BETWEEN == 0) {
        SetState(("{\"input\":" + GetInput() + ",\"timer\":" + GetTimer() + ",\"splits\":" + GetSplits() + ",\"run\":" + GetRun() + "}").c_str());
    }
}
tools::Task s_Task(Update);

}  // namespace
}  // namespace overlay
}  // namespace pce
