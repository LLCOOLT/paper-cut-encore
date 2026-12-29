// Saves from one device to another on the same network. pcc/saves_transfer.h is the way between them; here are the
// questions, and what may be sent and taken: the four save files, and with them what quick resume has kept ("resume_N.*"
// of the save folder), which only counts with the very save it belongs to.
#include <imgui.h>
#include <stdint.h>
#include <stdio.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../backups/backups.h"
#include "../file_records/records.h"
#include "../framework/kit.h"
#include "../framework/package.h"
#include "../framework/settings.h"
#include "../paper_cut/online_rows.h"
#include "../quick_resume/quick_resume.h"
#include "../shared/desktop.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "../shared/title_pages.h"
#include "address.h"
#include "pages.h"
#include "pcc/saves_transfer.h"
#include "port/settings.h"
#include "port/tr.h"
#include "settings_ui.h"

namespace pce {
namespace send_saves {
namespace {

namespace stdfs = std::filesystem;
using pcc::saves::Received;
using shared::GetText;
typedef std::vector<uint8_t> Bytes;

const int FILES = 4;
const int ADDRESS_LENGTH = 100;

std::u16string ToText(int number) { return features::ToWide(std::to_string(number)); }

Bytes ReadBytes(const stdfs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

bool WriteBytes(const stdfs::path& file, const Bytes& bytes) {
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    stream.flush();
    return static_cast<bool>(stream);
}

std::string GetSaveName(int slot) { return shared::GetSaveFile(slot).filename().u8string(); }
std::string GetResumeName(int slot, const char* kind) { return "resume_" + std::to_string(slot) + kind; }

// ---------------------------------------------------------------------------------------------------------------------
// Sending
// ---------------------------------------------------------------------------------------------------------------------

/** Never destroyed: its thread may still be sending when the program ends. */
pcc::saves::Sender& GetSender() {
    static pcc::saves::Sender* s_Sender = new pcc::saves::Sender;
    return *s_Sender;
}

const paper_cut::Row s_SendResume("send_resume", 1);

std::string GetSettingsName(int slot) { return "settings_" + std::to_string(slot) + ".txt"; }

void Send() {
    if (GetSender().GetState() == pcc::saves::SEND_RUNNING) {
        return;
    }
    pcc::saves::Sender::Options options;
    for (int slot = 0; slot < FILES; slot++) {
        const stdfs::path file = shared::GetSaveFile(slot);
        if (shared::IsSaving() || !backups::IsSaveFile(file)) {
            continue;
        }
        pcc::saves::Shared save;
        save.name = GetSaveName(slot);
        save.label = shared::ToUtf8(GetText("SEND_SAVES_PAGE_FILE", {ToText(slot + 1)}));
        save.bytes = ReadBytes(file);
        options.files.push_back(save);
        // (the options that are the file's own: features/file_settings)
        pcc::saves::Shared settings;
        settings.name = GetSettingsName(slot);
        settings.bytes = ReadBytes(shared::GetSaveFolder() / "file_settings" / (shared::GetSaveMark(slot) + ".txt"));
        if (!settings.bytes.empty()) {
            options.extras.push_back(settings);
        }
        const std::vector<std::string> mark = shared::ReadLines(shared::GetSaveFolder() / GetResumeName(slot, ".mark"));
        if (s_SendResume != 0 && !mark.empty() && mark[0] == shared::GetSaveMark(slot)) {
            for (const char* kind : {".json", ".mark"}) {
                pcc::saves::Shared part;
                part.name = GetResumeName(slot, kind);
                part.bytes = ReadBytes(shared::GetSaveFolder() / part.name);
                options.extras.push_back(part);
            }
        }
    }
    options.host = GetOwnAddress();
    if (options.files.empty() || options.host.empty()) {
        shared::OpenMessage(GetText(options.files.empty() ? "SEND_SAVES_NONE" : "SEND_SAVES_NO_NETWORK"));
        return;
    }
    options.title = shared::ToUtf8(GetText("SEND_SAVES_PAGE"));
    options.intro = shared::ToUtf8(GetText("SEND_SAVES_PAGE_INTRO"));
    options.note = shared::ToUtf8(GetText("SEND_SAVES_PAGE_NOTE"));
    std::string why;
    if (!GetSender().Start(options, &why)) {
        shared::OpenMessage(GetText("SEND_SAVES_FAILED_START", {features::ToWide(why)}));
        return;
    }
    fprintf(stderr, "[send saves] %d files, %d parts of quick resume\n", static_cast<int>(options.files.size()), static_cast<int>(options.extras.size()));
}

// ---------------------------------------------------------------------------------------------------------------------
// Receiving
// ---------------------------------------------------------------------------------------------------------------------

struct Arrival {
    std::vector<Received> files, extras;
    std::string error;
    bool isGood = false;
};
std::mutex s_Mutex;
Arrival s_Arrival;  // written by the fetching thread before s_IsHere
std::atomic<bool> s_IsFetching(false), s_IsHere(false);

/** The file that a name stands for, or -1. */
int GetSlot(const Received& file) {
    for (int slot = 0; slot < FILES; slot++) {
        if (file.name == GetSaveName(slot) && backups::IsWholeSave(file.bytes)) {
            return slot;
        }
    }
    return -1;
}

}  // namespace

void Fetch(const std::string& address) {
    if (s_IsFetching.exchange(true)) {
        return;
    }
    std::thread([address] {
        pcc::saves::ReceiveOptions options;
        options.maxFileBytes = 4 << 20;  // a save of this game has about one megabyte at most
        for (int slot = 0; slot < FILES; slot++) {
            options.extras.push_back(GetResumeName(slot, ".json"));
            options.extras.push_back(GetResumeName(slot, ".mark"));
            options.extras.push_back(GetSettingsName(slot));
        }
        Arrival arrival;
        arrival.isGood = pcc::saves::Receive(address, options, &arrival.files, &arrival.extras, &arrival.error);
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Arrival = std::move(arrival);
        s_IsHere = true;
    }).detach();
    shared::ShowNotice(GetText("SEND_SAVES_FETCHING"));
}

namespace {

void BringIn(const Arrival& arrival, const std::vector<bool>& isChosen) {
    features::CloseAllPages();
    const stdfs::path folder = shared::GetSaveFolder() / "incoming";
    std::error_code error;
    stdfs::remove_all(folder, error);
    stdfs::create_directories(folder, error);
    bool isGood = !error;
    for (const Received& file : arrival.files) {
        const int slot = GetSlot(file);
        if (slot >= 0 && isChosen[slot]) {
            isGood = isGood && WriteBytes(folder / file.name, file.bytes);
        }
    }
    isGood = isGood && !backups::MakeBackup().empty() && backups::ReplaceSaves(folder, true);
    if (isGood) {
        file_records::ComeInFrom(folder);
    }
    stdfs::remove_all(folder, error);
    if (isGood) {
        for (int slot = 0; slot < FILES; slot++) {
            for (const Received& part : arrival.extras) {
                if (isChosen[slot] && part.name == GetSettingsName(slot)) {
                    stdfs::create_directories(shared::GetSaveFolder() / "file_settings", error);
                    WriteBytes(shared::GetSaveFolder() / "file_settings" / (shared::GetSaveMark(slot) + ".txt"), part.bytes);
                }
                // Without both parts, or with another save, quick resume leaves them alone.
                if (isChosen[slot] && (part.name == GetResumeName(slot, ".json") || part.name == GetResumeName(slot, ".mark"))) {
                    WriteBytes(shared::GetSaveFolder() / part.name, part.bytes);
                    if (quick_resume::IsOn()) {
                        quick_resume::UseNextTime(slot);
                    }
                }
            }
        }
        shared::GoToTitle();
    }
    shared::OpenText(GetText(isGood ? "SEND_SAVES_BROUGHT" : "SEND_SAVES_NOT_BROUGHT"));
}

void OpenArrival(const Arrival& arrival) {
    std::vector<bool> isThere(FILES, false);
    for (const Received& file : arrival.files) {
        const int slot = GetSlot(file);
        if (slot >= 0) {
            isThere[slot] = true;
        }
    }
    if (std::vector<bool>(FILES, false) == isThere) {
        const std::u16string why = arrival.isGood ? GetText("SEND_SAVES_NOT_OURS") : features::ToWide(arrival.error);
        shared::OpenMessage(GetText("SEND_SAVES_FAILED", {why}));
        return;
    }
    const auto isChosen = std::make_shared<std::vector<bool>>(isThere);
    features::Page page;
    page.text = [] { return GetText("SEND_SAVES_CHOOSE"); };
    page.rows = [arrival, isThere, isChosen] {
        std::vector<features::Page::Row> rows;
        bool isAny = false;
        for (int slot = 0; slot < FILES; slot++) {
            if (isThere[slot]) {
                const bool isOn = (*isChosen)[slot];
                isAny = isAny || isOn;
                rows.push_back({GetText(isOn ? "SEND_SAVES_REPLACE" : "SEND_SAVES_LEAVE", {ToText(slot + 1)}),
                                [isChosen, slot] { (*isChosen)[slot] = !(*isChosen)[slot]; }});
            }
        }
        if (isAny) {
            rows.push_back({GetText("SEND_SAVES_BRING_IN"), [arrival, isChosen] { BringIn(arrival, *isChosen); }});
        }
        return rows;
    };
    features::OpenPage(page);
}

std::atomic<bool> s_IsSendAsked(false);  // by the page, which is drawn between two frames of the game

void Update() {
    static bool s_WasSending = false;
    const pcc::saves::SendState state = GetSender().GetState();
    if (s_WasSending && state != pcc::saves::SEND_RUNNING && state != pcc::saves::SEND_STOPPED) {
        shared::ShowNotice(GetText(state == pcc::saves::SEND_DONE ? "SEND_SAVES_DONE" : "SEND_SAVES_TIME"));
    }
    s_WasSending = state == pcc::saves::SEND_RUNNING;
    if (s_IsSendAsked.exchange(false)) {
        Send();
    }
    if (s_IsHere && (features::IsFieldFree() || (shared::IsTitleUp() && !shared::IsPageOpen())) && !features::IsPageOpen() && !shared::IsSaving()) {
        Arrival arrival;
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            std::swap(arrival, s_Arrival);
        }
        s_IsHere = s_IsFetching = false;
        fprintf(stderr, "[send saves] %d files came%s%s\n", static_cast<int>(arrival.files.size()), arrival.isGood ? "" : ": ", arrival.error.c_str());
        shared::Run([&arrival] { OpenArrival(arrival); });
    }
}

features::EachFrame s_EachFrame(Update);

}  // namespace

std::string GetAddress() { return GetSender().GetState() == pcc::saves::SEND_RUNNING ? GetSender().GetUrl() : std::string(); }
void StartSending() { s_IsSendAsked = true; }
void StopSending() { GetSender().Stop(); }
bool IsFetching() { return s_IsFetching; }

void CopyAddress() {
    if (shared::SetClipboard(GetAddress())) {
        shared::ShowNotice(GetText("SEND_SAVES_COPIED"));
    }
}

namespace {

// Settings > Saves, the same two sections as in Paper Cut

void DrawSend(int) {
    portui::hint("For five minutes, another device on your network can fetch your saves: this game there with Receive saves, or any browser.");
    if (GetSender().GetState() != pcc::saves::SEND_RUNNING) {
        if (portui::button(portTrLabel("Send saves to another device##send"))) {
            s_IsSendAsked = true;
        }
        return;
    }
    ImGui::TextWrapped("%s", GetAddress().c_str());
    DrawCode();
    if (portui::button(portTrLabel("Copy the address##send"))) {
        CopyAddress();
    }
    portui::sameLineOrButton(portTrLabel("Stop sending##send"));
    if (portui::button(portTrLabel("Stop sending##send"))) {
        GetSender().Stop();
    }
}

void DrawReceive(int) {
    static char s_Address[ADDRESS_LENGTH + 1];
    portui::hint("Fetches the saves that another device sends. Back in the game, you choose which of your files they replace.");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20.0f);
    ImGui::InputTextWithHint(portTrLabel("Address##receive"), "http://", s_Address, sizeof(s_Address));
    if (portui::button(portTrLabel("Paste##receive"))) {
        snprintf(s_Address, sizeof(s_Address), "%s", shared::GetClipboard().c_str());
    }
    portui::sameLineOrButton(portTrLabel("Receive##receive"));
    ImGui::BeginDisabled(s_Address[0] == '\0' || s_IsFetching);
    if (portui::button(portTrLabel("Receive##receive"))) {
        Fetch(s_Address);
    }
    ImGui::EndDisabled();
}

const bool s_IsAdded = [] {
    portSettingsAddSection("Saves", "Send saves to another device", nullptr, 0, DrawSend,
                           "transfer move phone network wifi share send");
    portSettingsAddSection("Saves", "Receive saves", nullptr, 0, DrawReceive, "transfer move phone network wifi receive import");
    return true;
}();

}  // namespace
}  // namespace send_saves
}  // namespace pce
