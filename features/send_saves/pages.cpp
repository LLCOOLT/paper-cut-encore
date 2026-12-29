// "Send saves" and "Receive saves" in the game's own Settings, and the address as a QR code, which another device's camera
// reads instead of its player typing it (Paper Cut: port/settings/features/save_transfer.cpp).
#include "pages.h"

#include <imgui.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "../../extern/libs/qrcodegen/qrcodegen.h"
#include "../framework/package.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "port/pause_forms.h"
#include "port/tr.h"

namespace pce {
namespace send_saves {
namespace {

/** The code of the address that is sent now; made once for each. */
const uint8_t* GetCode(int* size) {
    static std::string s_Address;
    static uint8_t s_Code[qrcodegen_BUFFER_LEN_MAX];
    static int s_Size = 0;
    const std::string address = GetAddress();
    if (address != s_Address) {
        s_Address = address;
        uint8_t work[qrcodegen_BUFFER_LEN_MAX];
        s_Size = !address.empty() && qrcodegen_encodeText(address.c_str(), work, s_Code, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN,
                                                          qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)
                     ? qrcodegen_getSize(s_Code)
                     : 0;
    }
    *size = s_Size;
    return s_Code;
}

int GetCodeSize() {
    int size;
    GetCode(&size);
    return size;
}

int GetCodeModule(int x, int y) {
    int size;
    return qrcodegen_getModule(GetCode(&size), x, y) ? 1 : 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Sending: a page of its own while it runs
// ---------------------------------------------------------------------------------------------------------------------

int GetSendLines(char (*out)[PORT_PAUSE_LINE], int max) {
    const std::string address = GetAddress();
    int count = 0;
    const auto add = [&](const char* text) {
        char wrapped[1024];
        portPauseWrapCols(text, wrapped, sizeof(wrapped), 40);
        for (const char* line = wrapped; line != nullptr && *line != '\0' && count < max;) {
            const char* const end = strchr(line, '\n');
            snprintf(out[count++], PORT_PAUSE_LINE, "%.*s", static_cast<int>(end != nullptr ? end - line : strlen(line)), line);
            line = end != nullptr ? end + 1 : nullptr;
        }
    };
    if (address.empty()) {
        add(portTr("Stopped."));
        return count;
    }
    add(portTr("On the other device: Settings, Saves, Receive saves, and type this address."));
    for (size_t at = 0; at < address.size() && count < max; at += 28) {  // (it can be longer than a line)
        snprintf(out[count++], PORT_PAUSE_LINE, "%s", address.substr(at, 28).c_str());
    }
    return count;
}

int PressOnSend(int button) {
    if (GetAddress().empty()) {
        return 0;
    }
    if (button == 'A') {
        CopyAddress();
    } else if (button == 'X') {
        StopSending();
    }
    return 0;
}

const char* GetSendHelp() {
    return GetAddress().empty() ? "{B}: back." : "{A}: copy the address. {X}: stop sending. {B}: back (it goes on sending).";
}

const PortPauseInfo s_SendPage = {"Send saves to another device", GetSendLines, PressOnSend, GetSendHelp, GetCodeSize, GetCodeModule, 0};

PortPauseRow MakeRow(const char* english, const char* note, int id, bool isDim = false) {
    PortPauseRow row = {};
    row.label = english;
    row.note = note;
    row.id = id;
    row.flags = isDim ? PORT_PAUSE_ROW_DIM : 0;
    return row;
}

int GetSendRows(PortPauseRow* out, int max) {
    if (max < 1) {
        return 0;
    }
    out[0] = MakeRow("Send saves to another device",
                     "For five minutes, another device on your network can fetch your saves: this game there with Receive saves, or any browser.", 0);
    return 1;
}

const char* ChooseSend(int, int dir) {
    if (dir == 0) {
        if (GetAddress().empty()) {
            StartSending();
        }
        portPauseInfoOpen(&s_SendPage);
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Receiving
// ---------------------------------------------------------------------------------------------------------------------

int GetReceiveRows(PortPauseRow* out, int max) {
    if (max < 2) {
        return 0;
    }
    const char* const note = "Fetches the saves that another device sends. Back in the game, you choose which of your files they replace.";
    out[0] = MakeRow("Receive", note, 0, IsFetching());
    out[1] = MakeRow("Paste", "Fetches from the address that was copied.", 1, IsFetching());
    return 2;
}

const char* ChooseReceive(int id, int dir) {
    if (dir != 0 || IsFetching()) {
        return nullptr;
    }
    std::string address = "http://";
    if (id == 1) {
        address = shared::GetClipboard();
    } else if (!shared::AskText(features::ToWide(portTr("Address")), 200, &address)) {
        return nullptr;
    }
    if (!address.empty()) {
        Fetch(address);
    }
    return nullptr;
}

const bool s_IsAdded = [] {
    static const PortPauseForm s_Send = {"Saves", "Send saves to another device", GetSendRows, ChooseSend, PORT_PAUSE_FORM_OWN};
    static const PortPauseForm s_Receive = {"Saves", "Receive saves", GetReceiveRows, ChooseReceive, PORT_PAUSE_FORM_OWN};
    portPauseSetForm(s_Send.section, &s_Send);
    portPauseSetForm(s_Receive.section, &s_Receive);
    return true;
}();

}  // namespace

void DrawCode() {
    int size;
    const uint8_t* const code = GetCode(&size);
    if (size <= 0) {
        return;
    }
    // (four modules of white around it, which a camera needs)
    const float room = std::min(ImGui::GetContentRegionAvail().x, 16.0f * ImGui::GetFontSize());
    const float module = std::max(1.0f, floorf(room / static_cast<float>(size + 8))), full = module * static_cast<float>(size + 8);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* const draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, ImVec2(at.x + full, at.y + full), IM_COL32(255, 255, 255, 255));
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            if (qrcodegen_getModule(code, x, y)) {
                const ImVec2 from(at.x + static_cast<float>(x + 4) * module, at.y + static_cast<float>(y + 4) * module);
                draw->AddRectFilled(from, ImVec2(from.x + module, from.y + module), IM_COL32(0, 0, 0, 255));
            }
        }
    }
    ImGui::Dummy(ImVec2(full, full));
}

}  // namespace send_saves
}  // namespace pce
