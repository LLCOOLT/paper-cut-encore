// The folder for the saves on Android: chosen with the system's picker, and used by its path (the app asks for the right to all
// files when a folder is picked). A folder that exists only inside another app, like Google Drive's, has no path: the page says so.
#if defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <jni.h>

#include <filesystem>
#include <vector>

#include "../framework/kit.h"
#include "place.h"
#include "port/tr.h"

namespace {

const char FILE_NAME[] = "sync_folder.txt";

std::string s_Folder, s_Status;
bool s_IsRead = false, s_IsAsking = false, s_IsRefused = false;

/** A method of the activity: its number, or its text for "Path". */
int Call(const char* name, std::string* text = nullptr) {
    auto* const env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto const activity = env != nullptr ? static_cast<jobject>(SDL_GetAndroidActivity()) : nullptr;
    if (activity == nullptr) {
        return 0;
    }
    const jclass type = env->GetObjectClass(activity);
    const jmethodID method = env->GetMethodID(type, name, text != nullptr ? "()Ljava/lang/String;" : "()I");
    int answer = 0;
    if (method != nullptr && text == nullptr) {
        answer = env->CallIntMethod(activity, method);
    } else if (method != nullptr) {
        auto const given = static_cast<jstring>(env->CallObjectMethod(activity, method));
        if (!env->ExceptionCheck() && given != nullptr) {
            if (const char* const letters = env->GetStringUTFChars(given, nullptr)) {
                *text = letters;
                env->ReleaseStringUTFChars(given, letters);
            }
            env->DeleteLocalRef(given);
        }
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        answer = 0;
    }
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return answer;
}

/** The folder of the last time, and an answer of the picker that has come since. */
void Look() {
    if (!s_IsRead) {
        s_IsRead = true;
        const std::vector<std::string> lines = pce::features::ReadLines(FILE_NAME);
        s_Folder = lines.empty() ? "" : lines[0];
    }
    if (!s_IsAsking) {
        return;
    }
    const int state = Call("pcePickFolderPoll");
    if (state < 0) {
        return;
    }
    s_IsAsking = false;
    std::string path;
    if (state == 1) {
        Call("pcePickFolderPath", &path);
        std::error_code error;
        if (path.empty() || !std::filesystem::is_directory(path, error)) {
            s_Status = portTr("The sync folder can't be reached: choose it again (Settings, Saves).");
            s_IsRefused = true;
            return;
        }
        s_Folder = path;
        s_IsRefused = false;
        pce::features::WriteLines(FILE_NAME, {path});
        s_Status = portTr("The sync folder is set: saves go there as you play.");
    }
}

}  // namespace

std::string pce::save_sync::GetPlace() {
    Look();
    return s_Folder;
}

void pce::save_sync::FetchPlace() {}

extern "C" int portCloudAvailable(void) {
    Look();
    std::error_code error;
    return !s_Folder.empty() && std::filesystem::is_directory(s_Folder, error) ? 1 : 0;
}

extern "C" const char* portCloudFolderName(void) {
    Look();
    return s_Folder.c_str();
}

extern "C" const char* portCloudStatus(void) {
    Look();
    return s_Status.c_str();
}

/** The folder chosen last couldn't be used: the settings say why, also while syncing is off. */
extern "C" int portCloudPickRefused(void) {
    Look();
    return s_IsRefused ? 1 : 0;
}

extern "C" int portCloudPickFolder(void) {
    s_IsAsking = Call("pcePickFolderBegin") != 0;
    return s_IsAsking ? 1 : 0;
}

extern "C" void portCloudForget(void) {
    s_Folder.clear();
    s_Status.clear();
    s_IsRefused = false;
    pce::features::WriteLines(FILE_NAME, {});
}
#endif
