#include <string.h>

#include <string>

#include "check.h"
#include "types.h"  // the swkbd header uses u8 and s32 without including it

#include "nn/swkbd/swkbd_Api.h"
#include "pce/input.h"

namespace swkbd = nn::swkbd;

static std::string s_Checked;

static swkbd::TextCheckResult Check(void* dialog, size_t* length, swkbd::String* text) {
    s_Checked = text->ptr;
    CHECK(*length >= 0x100);
    strcpy(static_cast<char*>(dialog), "is this right?");
    return swkbd::TextCheckResult_ShowConfirmDialog;
}

int main() {
    swkbd::ShowKeyboardArg arg;
    swkbd::InitializeKeyboardConfig(&arg.keyboardConfig);
    swkbd::MakePreset(&arg.keyboardConfig, swkbd::Preset_Default);
    arg.keyboardConfig.textMinLength = 2;
    arg.keyboardConfig.textMaxLength = 4;
    arg.keyboardConfig.isUseUtf8 = true;
    swkbd::SetHeaderText(&arg.keyboardConfig, u"Name?");
    CHECK(swkbd::GetRequiredWorkBufferSize(false) != 0);
    CHECK(swkbd::GetRequiredTextCheckWorkBufferSize() != 0);
    CHECK(swkbd::GetRequiredStringBufferSize() != 0);

    char buffer[64] = "old";
    swkbd::String out = {buffer, sizeof(buffer)};
    nn::Result result = swkbd::ShowKeyboard(&out, arg);
    CHECK(result.IsFailure() && swkbd::IsResultCanceled(result));

    int calls = 0;
    pce::input::SetTextEntryCallback([&calls](const pce::input::TextRequest& request, std::string* text) {
        CHECK(request.header == "Name?" && request.minLength == 2 && request.maxLength == 4);
        // Too short first; then too long, which is cut.
        *text = ++calls == 1 ? "a" : "\xc3\xa9" "bcdef";
        return true;
    });
    CHECK(swkbd::ShowKeyboard(&out, arg).IsSuccess() && calls == 2);
    CHECK(strcmp(buffer, "\xc3\xa9" "bcd") == 0);

    swkbd::SetTextCheckCallback(&arg, Check);
    CHECK(swkbd::ShowKeyboard(&out, arg).IsSuccess() && s_Checked == "\xc3\xa9" "bcd");

    int asked = 0;
    pce::input::SetTextConfirmCallback([&asked](const std::string& message) {
        CHECK(message == "is this right?");
        return ++asked == 2;
    });
    calls = 1;
    CHECK(swkbd::ShowKeyboard(&out, arg).IsSuccess() && asked == 2 && calls == 3);

    pce::input::SetTextEntryCallback([](const pce::input::TextRequest&, std::string*) { return false; });
    CHECK(swkbd::IsResultCanceled(swkbd::ShowKeyboard(&out, arg)));
    return Report("test_swkbd");
}
