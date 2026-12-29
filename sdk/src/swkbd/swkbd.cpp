// The software keyboard: the host asks for the text (pce/input.h); without it the player has cancelled.

#include <stddef.h>
#include <string.h>

#include <mutex>
#include <vector>

#include "types.h"  // the swkbd header uses u8 and s32 without including it

#include "nn/swkbd/swkbd_Api.h"
#include "nn/util/util_CharacterEncoding.h"
#include "pce/input.h"

namespace {

// Where this library keeps, in parts of the config the game doesn't touch, what it is given by function.
const size_t HEADER_OFFSET = 0x3c0;
const int HEADER_LENGTH = 65;  // code units with the terminator
const size_t CALLBACK_OFFSET = 0x4c8;

const size_t STRING_BUFFER_SIZE = 0x1000;

struct Host {
    std::mutex mutex;
    std::function<bool(const pce::input::TextRequest&, std::string*)> entry;
    std::function<bool(const std::string&)> confirm;
};

Host& Get() {
    static Host* host = new Host;
    return *host;
}

nn::Result MakeResult(unsigned value) {
    nn::Result result;
    memcpy(&result, &value, sizeof(value));
    return result;
}

/** Cuts UTF-8 to at most `characters` characters and `bytes` bytes; returns how many characters are left. */
int Cut(std::string* text, int characters, size_t bytes) {
    text->resize(strlen(text->c_str()));
    int count = 0;
    size_t end = 0;
    while (end < text->size() && count < characters) {
        size_t next = end + 1;
        while (next < text->size() && (static_cast<unsigned char>((*text)[next]) & 0xc0) == 0x80) {
            next++;
        }
        if (next > bytes) {
            break;
        }
        end = next;
        count++;
    }
    text->resize(end);
    return count;
}

}  // namespace

namespace pce {
namespace input {

void SetTextEntryCallback(std::function<bool(const TextRequest&, std::string*)> callback) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().entry = std::move(callback);
}

void SetTextConfirmCallback(std::function<bool(const std::string&)> callback) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().confirm = std::move(callback);
}

}  // namespace input
}  // namespace pce

namespace nn {
namespace swkbd {

void InitializeKeyboardConfig(KeyboardConfig* config) {
    memset(config, 0, sizeof(*config));
    config->textMaxLength = 32;
}

void MakePreset(KeyboardConfig* config, Preset) { config->keyboardMode = KeyboardMode_Full; }

void SetHeaderText(KeyboardConfig* config, const char16_t* text) {
    char16_t header[HEADER_LENGTH] = {};
    for (int i = 0; text != nullptr && i < HEADER_LENGTH - 1 && text[i] != 0; i++) {
        header[i] = text[i];
    }
    memcpy(reinterpret_cast<char*>(config) + HEADER_OFFSET, header, sizeof(header));
}

void SetTextCheckCallback(ShowKeyboardArg* arg, TextCheckCallback callback) {
    memcpy(reinterpret_cast<char*>(&arg->keyboardConfig) + CALLBACK_OFFSET, &callback, sizeof(callback));
    arg->keyboardConfig.isUseTextCheck = callback != nullptr;
}

// The work buffers are not used, but the game allocates what is asked for.
size_t GetRequiredWorkBufferSize(bool) { return 0x1000; }
size_t GetRequiredTextCheckWorkBufferSize() { return 0x1000; }
size_t GetRequiredStringBufferSize() { return STRING_BUFFER_SIZE; }

Result ShowKeyboard(String* outText, const ShowKeyboardArg& arg) {
    const KeyboardConfig& config = arg.keyboardConfig;
    const Result canceled = MakeResult(0x29f);
    std::function<bool(const pce::input::TextRequest&, std::string*)> entry;
    std::function<bool(const std::string&)> confirm;
    {
        std::lock_guard<std::mutex> lock(Get().mutex);
        entry = Get().entry;
        confirm = Get().confirm;
    }
    // The text goes out as UTF-8 or UTF-16, as the config says.
    const size_t room = outText->bufSize / (config.isUseUtf8 ? 1 : sizeof(u16));
    if (!entry || outText->ptr == nullptr || room == 0) {
        return canceled;
    }
    TextCheckCallback check = nullptr;
    if (config.isUseTextCheck) {
        memcpy(&check, reinterpret_cast<const char*>(&config) + CALLBACK_OFFSET, sizeof(check));
    }

    char16_t header[HEADER_LENGTH];
    memcpy(header, reinterpret_cast<const char*>(&config) + HEADER_OFFSET, sizeof(header));
    header[HEADER_LENGTH - 1] = 0;
    char header8[HEADER_LENGTH * 3];
    nn::util::ConvertStringUtf16NativeToUtf8(header8, sizeof(header8), reinterpret_cast<const u16*>(header));
    const pce::input::TextRequest request = {header8, config.textMinLength,
                                             config.textMaxLength > 0 ? config.textMaxLength : 32};

    std::string text;
    // Asks again while the text is refused. The limit only guards against a host that answers by itself.
    for (int attempt = 0; attempt < 32; attempt++) {
        if (!entry(request, &text)) {
            break;
        }
        if (Cut(&text, request.maxLength, STRING_BUFFER_SIZE - 1) < request.minLength) {
            continue;
        }
        if (check != nullptr) {
            std::vector<char> typed(STRING_BUFFER_SIZE);
            memcpy(typed.data(), text.c_str(), text.size() + 1);
            String checked = {typed.data(), typed.size()};
            std::vector<char> dialog(0x1000);
            size_t dialogLength = dialog.size();
            const int answer = check(dialog.data(), &dialogLength, &checked);
            if (answer != 0) {
                dialog.back() = '\0';
                const bool yes = !confirm || confirm(dialog.data());
                // Only the question can be answered with yes; any other answer is a refusal with a message.
                if (answer != TextCheckResult_ShowConfirmDialog || !yes) {
                    continue;
                }
            }
        }
        if (config.isUseUtf8) {
            Cut(&text, request.maxLength, room - 1);
            memcpy(outText->ptr, text.c_str(), text.size() + 1);
        } else {
            nn::util::ConvertStringUtf8ToUtf16Native(reinterpret_cast<u16*>(outText->ptr), static_cast<int>(room),
                                                     text.c_str());
        }
        return MakeResult(0);
    }
    if (config.isUseUtf8) {
        outText->ptr[0] = '\0';
    } else {
        reinterpret_cast<u16*>(outText->ptr)[0] = 0;
    }
    return canceled;
}

}  // namespace swkbd
}  // namespace nn
