// The dialogs of the host's window: a thread of the test answers them as a player would.
#include <windows.h>

#include <stdio.h>

#include <string>
#include <thread>

#include "../../host/src/window.h"
#include "pce/gfx.h"

namespace pce {
void RequestExit() {}
bool WaitForExitRequestHandled(int) { return true; }
namespace gfx {
void SetWindow(void*) {}
void WindowResized() {}
}  // namespace gfx
}  // namespace pce

static HWND WaitFor(const wchar_t* title) {
    for (int i = 0; i < 100; i++) {
        if (HWND dialog = FindWindowW(L"#32770", title)) {
            return dialog;
        }
        Sleep(50);
    }
    return nullptr;
}

static int s_Failures = 0;
static void Check(const char* what, bool holds) {
    printf("%s %s\n", holds ? "ok  " : "FAIL", what);
    s_Failures += !holds;
}

static bool Ask(const wchar_t* title, const std::string& question, int maxLength, std::string* text, const wchar_t* typed, int button) {
    std::thread player([=] {
        HWND dialog = WaitFor(title);
        HWND edit = GetDlgItem(dialog, 100);
        SendMessageW(edit, EM_SETSEL, 0, -1);
        for (const wchar_t* c = typed; *c != 0; c++) {
            SendMessageW(edit, WM_CHAR, *c, 0);  // as typed, so that the limit counts
        }
        SendMessageW(dialog, WM_COMMAND, button, 0);
    });
    const bool result = pce::host::AskText(question, maxLength, text);
    player.join();
    return result;
}

int main() {
    Check("without a window: cancelled", [] { std::string t; return !pce::host::AskText("x", 8, &t); }());
    Check("the window opens", pce::gfx::OpenWindow("Test", 320, 180));
    std::string text;
    Check("a name", Ask(L"Name the Yoshi", "Name the Yoshi", 8, &text, L"Ren\u00e9", IDOK) && text == "Ren\xc3\xa9");
    Check("no longer than allowed", Ask(L"Name the Yoshi", "Name the Yoshi", 8, &text, L"Abcdefghijk", IDOK) && text == "Abcdefgh");
    text = "Old";
    Check("cancelled: unchanged", !Ask(L"Name the Yoshi", "Name the Yoshi", 8, &text, L"New", IDCANCEL) && text == "Old");
    for (int button : {IDOK, IDCANCEL}) {
        std::thread player([=] { SendMessageW(WaitFor(L"Paper Cut Encore"), WM_COMMAND, button, 0); });
        Check("the question", pce::host::Confirm("Is this all right?") == (button == IDOK));
        player.join();
    }
    pce::gfx::CloseWindow();
    return s_Failures != 0;
}
