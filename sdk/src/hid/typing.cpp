// The typed text (pce/typing.h), kept between the window's thread and the game.

#include "pce/typing.h"

#include <mutex>

namespace pce {
namespace input {
namespace {

struct State {
    std::mutex mutex;
    std::string text;
    bool isWanted = false;
    float top = 0.0f, height = 0.0f;
};
State& Get() {
    static State* state = new State;
    return *state;
}

const size_t LENGTH_MAX = 4096;  // nobody may be taking it

}  // namespace

void TypeText(const char* text) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    std::string& all = Get().text;
    all = all.size() > LENGTH_MAX ? text : all + text;
}

std::string TakeTypedText() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    std::string text;
    text.swap(Get().text);
    return text;
}

void WantTyping(bool isWanted, float top, float height) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().isWanted = isWanted;
    Get().top = top;
    Get().height = height;
}

bool IsTypingWanted(float* top, float* height) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    *top = Get().top;
    *height = Get().height;
    return Get().isWanted;
}

}  // namespace input
}  // namespace pce
