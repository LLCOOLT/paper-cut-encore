// Before an install on an iPhone or iPad runs out (Settings > General > Tips, "Install expiry"): one that a computer has signed
// with a free Apple ID stops opening after seven days. From three days before, once a day and at a quiet moment, a line says
// so, and that the saves stay (Paper Cut: port/src/aurora/ios_expiry_aurora.c). PCE_INSTALL_EXPIRES_IN=SECONDS stands for the
// time that is left, in tests on any system.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <fstream>
#include <iterator>
#include <string>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#include <CoreFoundation/CoreFoundation.h>
#endif
#endif

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../shared/shared.h"
#include "port/settings.h"
#include "port/tr.h"
#include "scene/manager.h"

namespace pce {
namespace {

const long long DAY = 86400;
const int WARN_DAYS = 3, QUIET_FRAMES = 150;

#if defined(__APPLE__) && TARGET_OS_IPHONE
/** From the date in the profile that the app was signed with; -1: it has none, as one from the store. */
long long ReadSecondsLeft() {
    CFURLRef url = CFBundleCopyResourceURL(CFBundleGetMainBundle(), CFSTR("embedded"), CFSTR("mobileprovision"), nullptr);
    if (url == nullptr) {
        return -1;
    }
    char path[1024];
    const bool isPath = CFURLGetFileSystemRepresentation(url, true, reinterpret_cast<UInt8*>(path), sizeof(path));
    CFRelease(url);
    if (!isPath) {
        return -1;
    }
    std::ifstream file(path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    size_t at = text.find("<key>ExpirationDate</key>");
    at = at == std::string::npos ? at : text.find("<date>", at);
    tm when = {};
    if (at == std::string::npos || sscanf(text.c_str() + at, "<date>%d-%d-%dT%d:%d:%dZ", &when.tm_year, &when.tm_mon, &when.tm_mday,
                                          &when.tm_hour, &when.tm_min, &when.tm_sec) != 6) {
        return -1;
    }
    when.tm_year -= 1900;
    when.tm_mon -= 1;
    return static_cast<long long>(timegm(&when) - time(nullptr));
}
#else
long long ReadSecondsLeft() { return -1; }
#endif

std::string GetWarning(long long left) {
    const int days = static_cast<int>(left / DAY);
    if (left <= 0) {
        return portTr("This install has run out: refresh it in AltStore or SideStore. Your saves stay; don't delete the app.");
    }
    if (days < 1) {
        return portTr("This install runs out today: refresh it in AltStore or SideStore. Your saves stay; don't delete the app.");
    }
    return portTrf(days == 1 ? "This install runs out in %d day: refresh it in AltStore or SideStore. "
                               "Your saves stay; don't delete the app."
                             : "This install runs out in %d days: refresh it in AltStore or SideStore. "
                               "Your saves stay; don't delete the app.", days);
}

/** On the title, or in the field with nothing going on. */
bool IsQuietNow() {
    const scene::Manager* const scenes = scene::g_Manager;
    const bool isTitle = scenes != nullptr && scenes->m_CurrentEntry != nullptr && strcmp(*reinterpret_cast<const char* const*>(scenes->m_CurrentEntry), "B_Title") == 0;
    return isTitle || (features::IsFieldFree() && !features::IsPageOpen());
}

features::EachFrame s_Frame([] {
    static int s_Quiet = 0;
    static bool s_IsDone = false;
    static long long s_Left = -1;
    if (s_IsDone) {
        return;
    }
    if (s_Quiet == 0) {
        const char* const test = getenv("PCE_INSTALL_EXPIRES_IN");
        s_Left = test != nullptr && *test != '\0' ? atoll(test) : ReadSecondsLeft();
        if (s_Left < 0 || s_Left > WARN_DAYS * DAY) {
            s_IsDone = true;
            return;
        }
    }
    static int* const s_IsOn = portSettingsDeclare("install_expiry_warn", 1, 0, 1);
    static int* const s_Told = portSettingsDeclare("install_expiry_told", 0, 0, 0x7fffffff);
    const int today = static_cast<int>(time(nullptr) / DAY);
    s_Quiet = IsQuietNow() ? s_Quiet + 1 : 1;
    if (s_Quiet < QUIET_FRAMES || *s_IsOn == 0 || *s_Told == today) {
        return;
    }
    s_IsDone = true;
    *s_Told = today;
    portSettingsSave();
    shared::ShowNotice(features::ToWide(GetWarning(s_Left)));
    fprintf(stderr, "[expiry] %lld days left: told\n", s_Left / DAY);
});

}  // namespace
}  // namespace pce
