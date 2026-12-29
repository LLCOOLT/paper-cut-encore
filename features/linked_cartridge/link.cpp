// The menu's side of the linked cartridge: choosing the file, saying why one is refused, remembering its place,
// loading the live cartridge snapshot asynchronously for PM64 guest features, and scanning an N64 save.
// Only the ROM's release & path are kept in linked_cartridge.txt. For saves, only "found" & badge bitmask are kept.
#include "link.h"

#include <stdio.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "../framework/package.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "active.h"

namespace pce {
namespace linked_cartridge {
namespace {

namespace stdfs = std::filesystem;
using cartridge::LinkError;
using shared::GetText;

struct Link {
    std::string release;
    std::string path;  // empty: none
};

enum State {
    STATE_NONE,
    STATE_CHOOSING_ROM,
    STATE_CHECKING_ROM,
    STATE_CHECKED_ROM,
    STATE_AUTOLOADING,
    STATE_AUTOLOADED,
    STATE_CHOOSING_SAVE,
    STATE_CHECKING_SAVE,
    STATE_CHECKED_SAVE,
};
std::atomic<int> s_State(STATE_NONE);
bool s_AutoLoadTried = false;

// Written by worker threads before STATE_CHECKED_* / STATE_AUTOLOADED, read on main thread after it.
Link s_Checked;
LinkError s_Error = cartridge::LINK_OK;
std::shared_ptr<cartridge::Cartridge> s_CheckedCart;
cartridge::SaveScanResult s_SaveResult;
uint32_t s_SaveBadgeMask = 0;

stdfs::path GetFile() { return shared::GetSaveFolder() / "linked_cartridge.txt"; }

Link& GetLink() {
    static Link s_Link = [] {
        Link link;
        const std::vector<std::string> lines = shared::ReadLines(GetFile());
        // The file can be damaged or edited: the name is shown in a message, and the path is made into one.
        if (lines.size() >= 2 && cartridge::FindReleaseByName(lines[0]) != nullptr && cartridge::IsUtf8(lines[1])) {
            link.release = lines[0];
            link.path = lines[1];
        }
        return link;
    }();
    return s_Link;
}

/** The text of the menu's row tells what is linked. */
void ShowState() {
    static const std::u16string s_None = GetText("LINKED_CARTRIDGE_LINK_ABOUT");
    std::u16string text = s_None;
    if (IsLinked()) {
        text = GetText("LINKED_CARTRIDGE_STATE_LINKED", {features::ToWide(GetLink().release)});
    } else if (!GetLink().path.empty()) {
        text = GetText("LINKED_CARTRIDGE_STATE_GONE");
    }
    features::SetText("LINKED_CARTRIDGE_LINK_ABOUT", text);

    static const std::u16string s_SaveNone = GetText("LINKED_CARTRIDGE_SAVE_LINK_ABOUT");
    if (IsSaveFound()) {
        features::SetText("LINKED_CARTRIDGE_SAVE_LINK_ABOUT",
                          GetText("LINKED_CARTRIDGE_SAVE_STATE_FOUND", {features::ToWide(std::to_string(GetOwnedBadgeCount()))}));
    } else {
        features::SetText("LINKED_CARTRIDGE_SAVE_LINK_ABOUT", s_SaveNone);
    }
}

const char* GetReason(LinkError error) {
    switch (error) {
    case cartridge::LINK_NOT_READABLE: return "LINKED_CARTRIDGE_NOT_READABLE";
    case cartridge::LINK_NOT_A_CARTRIDGE: return "LINKED_CARTRIDGE_NOT_A_CARTRIDGE";
    case cartridge::LINK_CHANGED_COPY: return "LINKED_CARTRIDGE_CHANGED_COPY";
    case cartridge::LINK_DAMAGED: return "LINKED_CARTRIDGE_DAMAGED";
    default: return "LINKED_CARTRIDGE_UNKNOWN_GAME";
    }
}

std::string ToUtf8(const char* label) { return stdfs::path(GetText(label)).u8string(); }

void ChooseRom() {
    if (!shared::CanChooseFolder()) {
        shared::OpenText(GetText("LINKED_CARTRIDGE_WINDOW_NONE"));
    } else if (shared::StartFileChoice(ToUtf8("LINKED_CARTRIDGE_WINDOW"), ToUtf8("LINKED_CARTRIDGE_WINDOW_KIND"), "*.z64;*.v64;*.n64")) {
        s_State = STATE_CHOOSING_ROM;
    } else {
        shared::OpenText(GetText("LINKED_CARTRIDGE_WINDOW_BUSY"));
    }
}

/** Reads the file on a thread of its own: tens of megabytes would stop the game for a moment. */
void CheckRom(const std::string& path) {
    s_Checked = Link();
    s_Checked.path = path;
    s_CheckedCart.reset();
    s_State = STATE_CHECKING_ROM;
    std::thread([] {
        auto file = std::make_shared<cartridge::Cartridge>();
        s_Error = file->Open(s_Checked.path);
        if (s_Error == cartridge::LINK_OK) {
            s_Checked.release = file->GetRelease()->name;
            s_CheckedCart = std::move(file);
        }
        s_State = STATE_CHECKED_ROM;
    }).detach();
}

void StartAutoLoad() {
    s_AutoLoadTried = true;
    const std::string path = GetLink().path;
    if (path.empty()) {
        return;
    }
    s_CheckedCart.reset();
    s_State = STATE_AUTOLOADING;
    std::thread([path] {
        auto file = std::make_shared<cartridge::Cartridge>();
        s_Error = file->Open(path);
        if (s_Error == cartridge::LINK_OK) {
            s_CheckedCart = std::move(file);
        }
        s_State = STATE_AUTOLOADED;
    }).detach();
}

/** Says what came of it. A refused file leaves the one that was linked before. */
void FinishRom() {
    fprintf(stderr, "[link] cartridge file: %s\n", s_Error == cartridge::LINK_OK ? s_Checked.release.c_str() : GetReason(s_Error));
    if (s_Error != cartridge::LINK_OK) {
        s_CheckedCart.reset();
        shared::OpenText(GetText(GetReason(s_Error)));
    } else if (!shared::WriteLines(GetFile(), {s_Checked.release, s_Checked.path})) {
        s_CheckedCart.reset();
        shared::OpenText(GetText("LINKED_CARTRIDGE_NOT_WRITTEN"));
    } else {
        GetLink() = s_Checked;
        s_AutoLoadTried = true;
        SetActiveCartridge(s_CheckedCart);
        s_CheckedCart.reset();
        shared::OpenText(GetText("LINKED_CARTRIDGE_DONE", {features::ToWide(s_Checked.release)}));
    }
    ShowState();
}

void ForgetRom() {
    if (GetLink().path.empty()) {
        shared::OpenText(GetText("LINKED_CARTRIDGE_NONE"));
        return;
    }
    std::error_code error;
    stdfs::remove(GetFile(), error);
    if (error) {
        shared::OpenText(GetText("LINKED_CARTRIDGE_NOT_WRITTEN"));
        return;
    }
    GetLink() = Link();
    s_AutoLoadTried = false;
    SetActiveCartridge(nullptr);
    shared::OpenText(GetText("LINKED_CARTRIDGE_FORGOTTEN"));
    ShowState();
}

void ChooseSave() {
    if (!shared::CanChooseFolder()) {
        shared::OpenText(GetText("LINKED_CARTRIDGE_WINDOW_NONE"));
    } else if (shared::StartFileChoice(ToUtf8("LINKED_CARTRIDGE_SAVE_WINDOW"), ToUtf8("LINKED_CARTRIDGE_SAVE_WINDOW_KIND"),
                                       "*.fla;*.flash;*.srm;*.sra;*.eep;*.sav")) {
        s_State = STATE_CHOOSING_SAVE;
    } else {
        shared::OpenText(GetText("LINKED_CARTRIDGE_WINDOW_BUSY"));
    }
}

void CheckSave(const std::string& path) {
    s_SaveResult = cartridge::SaveScanResult();
    s_SaveBadgeMask = 0;
    s_State = STATE_CHECKING_SAVE;
    const std::shared_ptr<const cartridge::Cartridge> cart = GetActiveShared();
    std::thread([path, cart] {
        s_SaveResult = cartridge::ScanPm64SaveFile(path);
        if (s_SaveResult.found && cart != nullptr && cart->IsOpen()) {
            s_SaveBadgeMask = cartridge::ComputeOwnedBadgeMask(s_SaveResult, cart.get());
        }
        s_State = STATE_CHECKED_SAVE;
    }).detach();
}

void FinishSave() {
    if (!s_SaveResult.found) {
        shared::OpenText(GetText("LINKED_CARTRIDGE_SAVE_NOT_FOUND"));
    } else {
        StoreSaveResult(true, s_SaveBadgeMask);
        const int badgeCount = cartridge::CountBits(s_SaveBadgeMask);
        if (IsActive()) {
            shared::OpenText(GetText("LINKED_CARTRIDGE_SAVE_DONE", {features::ToWide(std::to_string(badgeCount))}));
        } else {
            shared::OpenText(GetText("LINKED_CARTRIDGE_SAVE_DONE_NO_ROM"));
        }
    }
    s_SaveResult = cartridge::SaveScanResult();
    ShowState();
}

void ForgetSaveAction() {
    if (!IsSaveFound()) {
        shared::OpenText(GetText("LINKED_CARTRIDGE_SAVE_NONE"));
        return;
    }
    ForgetSave();
    shared::OpenText(GetText("LINKED_CARTRIDGE_SAVE_FORGOTTEN"));
    ShowState();
}

void Update() {
    // The texts are loaded when the first file is.
    if (!shared::IsInGame()) {
        return;
    }
    static bool s_IsStateShown = false;
    if (!s_IsStateShown) {
        s_IsStateShown = true;
        ShowState();
    }
    std::string path;
    switch (s_State) {
    case STATE_NONE:
        if (!s_AutoLoadTried && !IsActive() && IsLinked()) {
            StartAutoLoad();
        } else if (shared::TakeAction("linked_cartridge.link")) {
            ChooseRom();
        } else if (shared::TakeAction("linked_cartridge.forget")) {
            ForgetRom();
        } else if (shared::TakeAction("linked_cartridge.save_link")) {
            ChooseSave();
        } else if (shared::TakeAction("linked_cartridge.save_forget")) {
            ForgetSaveAction();
        }
        break;
    case STATE_CHOOSING_ROM:
        if (shared::TakeFolderChoice(&path)) {
            s_State = STATE_NONE;
            if (!path.empty()) {
                CheckRom(path);
            }
        }
        break;
    case STATE_CHECKED_ROM:
        s_State = STATE_NONE;
        FinishRom();
        break;
    case STATE_AUTOLOADED:
        s_State = STATE_NONE;
        if (s_Error == cartridge::LINK_OK && s_CheckedCart != nullptr) {
            SetActiveCartridge(s_CheckedCart);
            fprintf(stderr, "[link] autoloaded Paper Mario 64 (%s)\n", GetLink().release.c_str());
        } else {
            fprintf(stderr, "[link] autoload failed: %s\n", GetReason(s_Error));
        }
        s_CheckedCart.reset();
        ShowState();
        break;
    case STATE_CHOOSING_SAVE:
        if (shared::TakeFolderChoice(&path)) {
            s_State = STATE_NONE;
            if (!path.empty()) {
                CheckSave(path);
            }
        }
        break;
    case STATE_CHECKED_SAVE:
        s_State = STATE_NONE;
        FinishSave();
        break;
    default:
        break;
    }
}

shared::EachFrame s_EachFrame(Update);

}  // namespace

bool IsLinked() {
    std::error_code error;
    return !GetLink().path.empty() && stdfs::is_regular_file(stdfs::u8path(GetLink().path), error);
}

std::string GetLinkedPath() { return GetLink().path; }

std::string GetLinkedRelease() { return GetLink().release; }

bool LinkRomPath(const std::string& path, std::string* outError) {
    auto file = std::make_shared<cartridge::Cartridge>();
    const LinkError err = file->Open(path);
    if (err != cartridge::LINK_OK) {
        if (outError != nullptr) {
            switch (err) {
            case cartridge::LINK_NOT_READABLE: *outError = "That file could not be read."; break;
            case cartridge::LINK_NOT_A_CARTRIDGE: *outError = "That file is not a Paper Mario (N64) ROM."; break;
            case cartridge::LINK_CHANGED_COPY: *outError = "That ROM appears to be modified or patched."; break;
            case cartridge::LINK_DAMAGED: *outError = "That ROM file appears damaged or incomplete."; break;
            default: *outError = "That file is not a recognized Paper Mario (N64) release."; break;
            }
        }
        return false;
    }
    const std::string release = file->GetRelease()->name;
    if (!shared::WriteLines(GetFile(), {release, path})) {
        if (outError != nullptr) {
            *outError = "Could not save the linked ROM path.";
        }
        return false;
    }
    GetLink() = {release, path};
    s_AutoLoadTried = true;
    SetActiveCartridge(file);
    return true;
}

void UnlinkRom() {
    std::error_code error;
    stdfs::remove(GetFile(), error);
    GetLink() = Link();
    s_AutoLoadTried = false;
    SetActiveCartridge(nullptr);
}

LinkError OpenLinked(cartridge::Cartridge* cartridge) {
    cartridge->Close();
    return GetLink().path.empty() ? cartridge::LINK_NOT_READABLE : cartridge->Open(GetLink().path);
}

}  // namespace linked_cartridge
}  // namespace pce
