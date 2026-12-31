// Looks for a newer version, at the start or when asked, and downloads it. Nothing is asked of the network unless the
// player has turned one of the options on or pressed the button.
#include "updates.h"

#include <stdio.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../framework/settings.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "encore/version.h"
#include "paper_cut/comfort_setting.h"
#include "pce/launcher.h"

namespace pce {
namespace updates {

namespace update = pcc::update;

update::Program GetProgram() {
    update::Program program;
    program.title = "Paper Cut Encore";
    program.name = "paper-cut-encore";
    program.version = PCE_VERSION;
    program.feed = "https://api.github.com/repos/LLCOOLT/paper-cut-encore/releases/latest";
    program.downloads = "https://github.com/LLCOOLT/paper-cut-encore/releases/download/";
    program.agent = "paper-cut-encore/" PCE_VERSION;
    return program;
}

update::Install GetInstall() {
    update::Install install = update::GetInstall("paper-cut-encore");
    install.version = PCE_VERSION;
    if (install.isApp) {
        // Where the start looks for what waits (stageDir in extern/paper_cut/settings/features/update_install.cpp).
        install.stage = install.root.substr(0, install.root.rfind('/')) + "/.papercut-update";
    }
    // Beside the program when nobody says otherwise (host/src/launch.cpp, mods/mods.cpp).
    for (const char* folder : {"data", "save", "mods"}) {
        install.keeps.push_back(install.root + "/" + folder);
    }
    return install;
}

namespace {

using features::GetSetting;
using shared::GetText;

enum State {
    STATE_IDLE,
    STATE_LOOKING,
    STATE_LOOKED,  // the thread has an answer in s_Found
    STATE_DOWNLOADING,
    STATE_DOWNLOADED,
};
// A thread owns the other variables until it sets the next state.
std::atomic<int> s_State(STATE_IDLE);
update::Found s_Found = update::FOUND_NONE;
update::Release s_Release;
bool s_CanInstall = false;
bool s_IsGood = false;   // of the download
bool s_IsAsked = false;  // the player pressed the button, and wants an answer in any case

std::u16string GetVersion() { return features::ToWide(s_Release.version); }

void Look(bool isAsked) {
    if (s_State != STATE_IDLE) {
        return;
    }
    s_State = STATE_LOOKING;
    s_IsAsked = isAsked;
    std::thread([] {
        std::string why;
        s_Release = update::Release();
        s_Found = update::Check(GetProgram(), &s_Release, &why);
        std::string whyNot;
        s_CanInstall = s_Found == update::FOUND_NEWER && !s_Release.packageUrl.empty() &&
                       update::GetWay(GetInstall(), "Paper Cut Encore", &whyNot) == update::WAY_INSTALL;
        fprintf(stderr, "[updates] %s %s%s\n", s_Found == update::FOUND_NEWER ? "found" : s_Found == update::FOUND_NONE ? "none newer" : "no answer:",
                s_Found == update::FOUND_NEWER ? s_Release.version.c_str() : why.c_str(), whyNot.empty() ? "" : (", not installed from here: " + whyNot).c_str());
        s_State = STATE_LOOKED;
    }).detach();
}

void Download() {
    if (s_State != STATE_IDLE) {
        return;
    }
    s_State = STATE_DOWNLOADING;
    shared::ShowNotice(GetText("UPDATES_DOWNLOADING", {GetVersion()}));
    std::thread([] {
        update::Job job;
        const update::Result result = update::Download(GetProgram(), s_Release, GetInstall(), &job);
        s_IsGood = result.outcome == update::OUTCOME_READY;
        fprintf(stderr, "[updates] %s: %s\n", s_Release.version.c_str(), s_IsGood ? "ready for the next start" : ("not downloaded: " + result.why).c_str());
        s_State = STATE_DOWNLOADED;
    }).detach();
}

void OpenFound() {
    features::Page page;
    page.text = [] { return GetText("UPDATES_FOUND", {GetVersion(), features::ToWide(PCE_VERSION)}); };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        if (s_CanInstall) {
            rows.push_back({GetText("UPDATES_DOWNLOAD"), [] {
                features::ClosePage();
                Download();
            }});
        }
        rows.push_back({GetText("UPDATES_PAGE"), [] { shared::OpenAddress(s_Release.page); }});
        return rows;
    };
    features::OpenPage(page);
}

void LookNow() {
    if (IsStartedByLauncher()) {
        shared::OpenMessage(GetText("UPDATES_LAUNCHER"));
    } else if (s_State == STATE_DOWNLOADING || s_State == STATE_DOWNLOADED) {
        shared::ShowNotice(GetText("UPDATES_DOWNLOADING", {GetVersion()}));
    } else if (s_State == STATE_IDLE && s_IsGood) {
        shared::OpenMessage(GetText("UPDATES_READY", {GetVersion()}));
    } else if (s_State == STATE_IDLE && s_Found == update::FOUND_NEWER) {
        OpenFound();  // found at the start
    } else {
        shared::ShowNotice(GetText("UPDATES_LOOKING"));
        s_IsAsked = true;  // also when it is looking already since the start
        Look(true);
    }
}

void Update() {
    static bool s_IsStarted = false;
    if (!s_IsStarted) {
        s_IsStarted = true;
        if (GetSetting("updates.check") != 0 && !IsStartedByLauncher()) {
            Look(false);
        }
    }
    // What there is to say waits until somebody can read it.
    if (!features::IsFieldFree() || features::IsPageOpen() || shared::IsPageOpen()) {
        return;
    }
    if (s_State == STATE_LOOKED) {
        s_State = STATE_IDLE;
        if (s_Found == update::FOUND_NEWER) {
            if (s_CanInstall && GetSetting("updates.install") != 0) {
                Download();
            } else if (s_IsAsked) {
                OpenFound();
            } else {
                shared::ShowNotice(GetText("UPDATES_FOUND_NOTICE", {GetVersion()}));
            }
        } else if (s_IsAsked) {
            shared::OpenMessage(s_Found == update::FOUND_NONE ? GetText("UPDATES_NEWEST", {features::ToWide(PCE_VERSION)}) : GetText("UPDATES_ERROR"));
        }
    } else if (s_State == STATE_DOWNLOADED) {
        s_State = STATE_IDLE;
        shared::OpenMessage(GetText(s_IsGood ? "UPDATES_READY" : "UPDATES_FAILED", {GetVersion()}));
    }
}

features::EachFrame s_EachFrame(Update);
features::OnButton s_Now("updates.now", LookNow);

}  // namespace
}  // namespace updates
}  // namespace pce
