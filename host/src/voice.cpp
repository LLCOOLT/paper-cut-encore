// The system's voice (pce/voice.h): on Windows its speech interface, SAPI. A thread of its own talks to it, which begins with
// the first text; making the voice takes a while.
#include "pce/voice.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <objbase.h>
#include <sapi.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

// sapi.h only declares these.
static const GUID CLASS_VOICE = {0x96749377, 0x3391, 0x11d2, {0x9e, 0xe3, 0x00, 0xc0, 0x4f, 0x79, 0x73, 0x96}};
static const GUID INTERFACE_VOICE = {0x6c44df74, 0x72b9, 0x4992, {0xa1, 0xec, 0xef, 0x99, 0x6e, 0x04, 0x22, 0xd4}};
static const GUID CLASS_CATEGORY = {0xa910187f, 0x0c7a, 0x45ac, {0x92, 0xcc, 0x59, 0xed, 0xaf, 0xb7, 0x7b, 0x53}};
static const GUID INTERFACE_CATEGORY = {0x2d3d3845, 0x39af, 0x4850, {0xbb, 0xf9, 0x40, 0xb4, 0x97, 0x80, 0x01, 0x1d}};
static const wchar_t* const VOICES = L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices";

namespace pce {
namespace voice {
namespace {

struct Request {
    std::u16string text;  // empty: only stop
    std::string language;
    int rate = 0;
};

struct Worker {
    std::mutex mutex;
    std::condition_variable wake;
    bool isPending = false;
    Request request;  // the newest replaces one that still waits
    std::atomic<bool> isSpeaking{false}, isMissing{false};
};

/** Takes the first voice that speaks the language; without one, the player's usual voice stays. */
void ChooseVoice(ISpVoice* voice, const std::string& language) {
    static const struct {
        const char* language;
        const wchar_t* attribute;  // the number Windows has for it in one country
    } LANGUAGES[] = {
        {"en", L"Language=409"}, {"en", L"Language=809"}, {"de", L"Language=407"}, {"fr", L"Language=40C"}, {"fr", L"Language=C0C"},
        {"es", L"Language=C0A"}, {"es", L"Language=40A"}, {"es", L"Language=80A"}, {"it", L"Language=410"}, {"nl", L"Language=413"},
        {"ja", L"Language=411"}, {"ko", L"Language=412"}, {"zh", L"Language=804"}, {"zh", L"Language=404"},
    };
    voice->SetVoice(nullptr);
    ISpObjectTokenCategory* category = nullptr;
    if (FAILED(CoCreateInstance(CLASS_CATEGORY, nullptr, CLSCTX_ALL, INTERFACE_CATEGORY, reinterpret_cast<void**>(&category)))) {
        return;
    }
    bool isFound = FAILED(category->SetId(VOICES, FALSE));  // then there is nothing to look through
    for (const auto& entry : LANGUAGES) {
        IEnumSpObjectTokens* tokens = nullptr;
        ISpObjectToken* token = nullptr;
        if (!isFound && language == entry.language && SUCCEEDED(category->EnumTokens(entry.attribute, nullptr, &tokens)) &&
            tokens->Next(1, &token, nullptr) == S_OK) {
            voice->SetVoice(token);
            token->Release();
            isFound = true;
        }
        if (tokens != nullptr) {
            tokens->Release();
        }
    }
    category->Release();
}

void Run(Worker* worker) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ISpVoice* voice = nullptr;
    if (FAILED(CoCreateInstance(CLASS_VOICE, nullptr, CLSCTX_ALL, INTERFACE_VOICE, reinterpret_cast<void**>(&voice)))) {
        voice = nullptr;
        worker->isMissing = true;
    }
    std::string language;
    while (true) {
        Request request;
        {
            std::unique_lock<std::mutex> lock(worker->mutex);
            const auto isPending = [worker] { return worker->isPending; };
            if (worker->isSpeaking) {
                worker->wake.wait_for(lock, std::chrono::milliseconds(50), isPending);
            } else {
                worker->wake.wait(lock, isPending);
            }
            if (!worker->isPending) {
                SPVOICESTATUS status = {};
                worker->isSpeaking = voice != nullptr && SUCCEEDED(voice->GetStatus(&status, nullptr)) && status.dwRunningState != SPRS_DONE;
                continue;
            }
            worker->isPending = false;
            request = worker->request;
            worker->isSpeaking = voice != nullptr && !request.text.empty();
        }
        if (voice == nullptr) {
            continue;
        }
        if (!request.text.empty()) {
            if (language != request.language) {
                language = request.language;
                ChooseVoice(voice, language);
            }
            voice->SetRate(request.rate);
        }
        const HRESULT result = voice->Speak(reinterpret_cast<const wchar_t*>(request.text.c_str()),
                                            SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, nullptr);
        if (FAILED(result) && !request.text.empty()) {
            worker->isMissing = true;
            worker->isSpeaking = false;
        }
    }
}

std::mutex s_StartMutex;
Worker* s_Worker;  // lives as long as the program, once there is something to say

/** Null: nothing was said yet, and nobody `starts` it now. */
Worker* GetWorker(bool starts) {
    std::lock_guard<std::mutex> lock(s_StartMutex);
    if (s_Worker == nullptr && starts) {
        s_Worker = new Worker();
        std::thread(Run, s_Worker).detach();
    }
    return s_Worker;
}

void Ask(const Request& request) {
    Worker* worker = GetWorker(!request.text.empty());
    if (worker == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(worker->mutex);
        worker->isSpeaking = !request.text.empty() && !worker->isMissing;
        worker->request = request;
        worker->isPending = true;
    }
    worker->wake.notify_one();
}

}  // namespace

void Say(const std::u16string& text, const std::string& language, int rate) {
    Request request;
    request.text = text;
    request.language = language;
    request.rate = rate;
    Ask(request);
}

void Stop() { Ask(Request()); }

bool IsSpeaking() {
    const Worker* worker = GetWorker(false);
    return worker != nullptr && worker->isSpeaking;
}

bool IsMissing() {
    const Worker* worker = GetWorker(false);
    return worker != nullptr && worker->isMissing;
}

}  // namespace voice
}  // namespace pce

#elif defined(__APPLE__)
// Implemented in host/src/voice_apple.mm using AVSpeechSynthesizer.

#elif defined(__ANDROID__) && defined(PCE_USE_SDL3)

#include <SDL3/SDL_system.h>
#include <jni.h>

namespace pce {
namespace voice {
namespace {

bool ClearException(JNIEnv* env) {
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return true;
    }
    return false;
}

struct ActivityContext {
    JNIEnv* env = nullptr;
    jobject activity = nullptr;
    jclass cls = nullptr;

    ~ActivityContext() {
        if (env != nullptr) {
            if (cls != nullptr) {
                env->DeleteLocalRef(cls);
            }
            if (activity != nullptr) {
                env->DeleteLocalRef(activity);
            }
        }
    }

    bool Open() {
        env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        if (env == nullptr) {
            return false;
        }
        activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (activity == nullptr) {
            return false;
        }
        cls = env->GetObjectClass(activity);
        if (cls == nullptr || ClearException(env)) {
            cls = nullptr;
            return false;
        }
        return true;
    }
};

}  // namespace

void Say(const std::u16string& text, const std::string& language, int rate) {
    if (text.empty()) {
        Stop();
        return;
    }
    ActivityContext ctx;
    if (!ctx.Open()) {
        return;
    }
    const jmethodID method = ctx.env->GetMethodID(ctx.cls, "pceTtsSay", "(Ljava/lang/String;Ljava/lang/String;I)V");
    if (method == nullptr || ClearException(ctx.env)) {
        return;
    }
    jstring jtext = ctx.env->NewString(reinterpret_cast<const jchar*>(text.data()), static_cast<jsize>(text.size()));
    if (jtext == nullptr || ClearException(ctx.env)) {
        if (jtext != nullptr) {
            ctx.env->DeleteLocalRef(jtext);
        }
        return;
    }
    jstring jlang = ctx.env->NewStringUTF(language.c_str());
    if (jlang == nullptr || ClearException(ctx.env)) {
        if (jlang != nullptr) {
            ctx.env->DeleteLocalRef(jlang);
        }
        ctx.env->DeleteLocalRef(jtext);
        return;
    }
    ctx.env->CallVoidMethod(ctx.activity, method, jtext, jlang, static_cast<jint>(rate));
    ClearException(ctx.env);
    ctx.env->DeleteLocalRef(jlang);
    ctx.env->DeleteLocalRef(jtext);
}

void Stop() {
    ActivityContext ctx;
    if (!ctx.Open()) {
        return;
    }
    const jmethodID method = ctx.env->GetMethodID(ctx.cls, "pceTtsStop", "()V");
    if (method == nullptr || ClearException(ctx.env)) {
        return;
    }
    ctx.env->CallVoidMethod(ctx.activity, method);
    ClearException(ctx.env);
}

bool IsSpeaking() {
    ActivityContext ctx;
    if (!ctx.Open()) {
        return false;
    }
    const jmethodID method = ctx.env->GetMethodID(ctx.cls, "pceTtsIsSpeaking", "()Z");
    if (method == nullptr || ClearException(ctx.env)) {
        return false;
    }
    const jboolean speaking = ctx.env->CallBooleanMethod(ctx.activity, method);
    if (ClearException(ctx.env)) {
        return false;
    }
    return speaking != JNI_FALSE;
}

bool IsMissing() {
    ActivityContext ctx;
    if (!ctx.Open()) {
        return true;
    }
    const jmethodID method = ctx.env->GetMethodID(ctx.cls, "pceTtsIsMissing", "()Z");
    if (method == nullptr || ClearException(ctx.env)) {
        return true;
    }
    const jboolean missing = ctx.env->CallBooleanMethod(ctx.activity, method);
    if (ClearException(ctx.env)) {
        return true;
    }
    return missing != JNI_FALSE;
}

}  // namespace voice
}  // namespace pce

#elif !defined(_WIN32) && !defined(__APPLE__) && !defined(__ANDROID__)

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

extern char** environ;

namespace pce {
namespace voice {
namespace {

enum ToolKind {
    Tool_None,
    Tool_SpdSay,
    Tool_Espeak,
};

struct SpeechTool {
    ToolKind kind = Tool_None;
    std::string name;
};

struct Request {
    std::u16string text;  // empty: only stop
    std::string language;
    int rate = 0;
};

struct Worker {
    std::mutex mutex;
    std::condition_variable wake;
    bool isPending = false;
    Request request;  // the newest replaces one that still waits
    pid_t activePid = -1;
    std::atomic<bool> isSpeaking{false}, isMissing{false};
};

bool IsExecutableInPath(const char* name) {
    const char* pathEnv = getenv("PATH");
    if (pathEnv == nullptr || *pathEnv == '\0') {
        return false;
    }
    const std::string path(pathEnv);
    size_t start = 0;
    while (start <= path.size()) {
        const size_t sep = path.find(':', start);
        const std::string dir = sep == std::string::npos ? path.substr(start) : path.substr(start, sep - start);
        std::string candidate = dir.empty() ? "." : dir;
        if (candidate.back() != '/') {
            candidate += '/';
        }
        candidate += name;
        if (access(candidate.c_str(), X_OK) == 0) {
            return true;
        }
        if (sep == std::string::npos) {
            break;
        }
        start = sep + 1;
    }
    return false;
}

SpeechTool FindTool() {
    if (IsExecutableInPath("spd-say")) {
        return {Tool_SpdSay, "spd-say"};
    }
    if (IsExecutableInPath("espeak-ng")) {
        return {Tool_Espeak, "espeak-ng"};
    }
    if (IsExecutableInPath("espeak")) {
        return {Tool_Espeak, "espeak"};
    }
    return {};
}

void AppendUtf8(std::string* out, uint32_t cp) {
    if (cp == 0) {
        out->push_back(' ');
    } else if (cp < 0x80) {
        out->push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string Utf16ToUtf8(const std::u16string& text) {
    std::string out;
    out.reserve(text.size() * 2);
    for (size_t i = 0; i < text.size(); i++) {
        const uint32_t unit = text[i];
        if (unit >= 0xD800 && unit <= 0xDBFF) {
            if (i + 1 < text.size()) {
                const uint32_t low = text[i + 1];
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    const uint32_t cp = 0x10000u + ((unit - 0xD800u) << 10) + (low - 0xDC00u);
                    AppendUtf8(&out, cp);
                    i++;
                    continue;
                }
            }
            AppendUtf8(&out, 0xFFFD);
        } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
            AppendUtf8(&out, 0xFFFD);
        } else {
            AppendUtf8(&out, unit);
        }
    }
    return out;
}

/** Non-blocking reap helper; caller must hold worker->mutex so activePid cannot be reused before kill(). */
bool TryReapLocked(Worker* worker) {
    if (worker->activePid <= 0) {
        return true;
    }
    int status = 0;
    const pid_t res = waitpid(worker->activePid, &status, WNOHANG);
    if (res == worker->activePid || (res == -1 && errno == ECHILD)) {
        worker->activePid = -1;
        return true;
    }
    return false;
}

void StopAndReapActive(Worker* worker) {
    int attempts = 0;
    for (;;) {
        {
            std::lock_guard<std::mutex> lock(worker->mutex);
            if (worker->activePid <= 0) {
                return;
            }
            if (attempts == 0) {
                kill(worker->activePid, SIGTERM);
            } else if (attempts == 40) {
                kill(worker->activePid, SIGKILL);
            }
            if (TryReapLocked(worker)) {
                return;
            }
        }
        attempts++;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

pid_t SpawnSpeech(const SpeechTool& tool, const Request& request) {
    const std::string utf8 = Utf16ToUtf8(request.text);
    const int clampedRate = std::clamp(request.rate, -10, 10);
    std::vector<std::string> args;
    args.push_back(tool.name);
    if (tool.kind == Tool_SpdSay) {
        const int spdRate = clampedRate * 10;
        args.push_back("-w");
        args.push_back("-r");
        args.push_back(std::to_string(spdRate));
        if (!request.language.empty()) {
            args.push_back("-l");
            args.push_back(request.language);
        }
    } else {
        const int wpm = std::clamp(
            clampedRate < 0 ? 175 + clampedRate * (175 - 80) / 10 : 175 + clampedRate * (450 - 175) / 10, 80, 450);
        args.push_back("-s");
        args.push_back(std::to_string(wpm));
        if (!request.language.empty()) {
            args.push_back("-v");
            args.push_back(request.language);
        }
    }
    args.push_back("--");
    args.push_back(utf8);

    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    const bool hasActions = posix_spawn_file_actions_init(&actions) == 0;
    if (hasActions) {
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    }

    pid_t pid = -1;
    const int err = posix_spawnp(&pid, tool.name.c_str(), hasActions ? &actions : nullptr, nullptr, argv.data(), environ);
    if (hasActions) {
        posix_spawn_file_actions_destroy(&actions);
    }
    return err == 0 ? pid : -1;
}

void Run(Worker* worker) {
    const SpeechTool tool = FindTool();
    if (tool.kind == Tool_None) {
        worker->isMissing = true;
        worker->isSpeaking = false;
    }
    while (true) {
        Request request;
        bool hasRequest = false;
        {
            std::unique_lock<std::mutex> lock(worker->mutex);
            const auto isPending = [worker] { return worker->isPending; };
            if (worker->activePid > 0) {
                worker->wake.wait_for(lock, std::chrono::milliseconds(25), isPending);
            } else {
                worker->wake.wait(lock, isPending);
            }
            if (!worker->isPending) {
                if (TryReapLocked(worker)) {
                    worker->isSpeaking = false;
                }
                continue;
            }
            hasRequest = true;
            worker->isPending = false;
            request = worker->request;
            worker->isSpeaking = tool.kind != Tool_None && !request.text.empty();
        }
        if (hasRequest) {
            StopAndReapActive(worker);
        }
        if (tool.kind == Tool_None) {
            worker->isSpeaking = false;
            continue;
        }
        // Re-check in case a newer request arrived while reaping the previous process.
        {
            std::lock_guard<std::mutex> lock(worker->mutex);
            if (worker->isPending) {
                continue;
            }
        }
        if (request.text.empty()) {
            worker->isSpeaking = false;
            continue;
        }
        const pid_t pid = SpawnSpeech(tool, request);
        std::lock_guard<std::mutex> lock(worker->mutex);
        if (pid > 0) {
            worker->activePid = pid;
            if (worker->isPending) {
                kill(pid, SIGTERM);
            }
        } else if (!worker->isPending) {
            worker->isSpeaking = false;
        }
    }
}

std::mutex s_StartMutex;
Worker* s_Worker = nullptr;  // lives as long as the program, once there is something to say

Worker* GetWorker(bool starts) {
    std::lock_guard<std::mutex> lock(s_StartMutex);
    if (s_Worker == nullptr && starts) {
        s_Worker = new Worker();
        std::thread(Run, s_Worker).detach();
    }
    return s_Worker;
}

void Ask(const Request& request) {
    Worker* worker = GetWorker(!request.text.empty());
    if (worker == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(worker->mutex);
        worker->isSpeaking = !request.text.empty() && !worker->isMissing;
        worker->request = request;
        worker->isPending = true;
        if (worker->activePid > 0) {
            kill(worker->activePid, SIGTERM);
        }
    }
    worker->wake.notify_one();
}

}  // namespace

void Say(const std::u16string& text, const std::string& language, int rate) {
    Request request;
    request.text = text;
    request.language = language;
    request.rate = rate;
    Ask(request);
}

void Stop() { Ask(Request()); }

bool IsSpeaking() {
    const Worker* worker = GetWorker(false);
    return worker != nullptr && worker->isSpeaking;
}

bool IsMissing() {
    const Worker* worker = GetWorker(false);
    return worker != nullptr && worker->isMissing;
}

}  // namespace voice
}  // namespace pce

#else

namespace pce {
namespace voice {
void Say(const std::u16string&, const std::string&, int) {}
void Stop() {}
bool IsSpeaking() { return false; }
bool IsMissing() { return true; }
}  // namespace voice
}  // namespace pce

#endif
