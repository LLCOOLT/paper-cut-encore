// What Paper Cut's code asks of its Android app (extern/paper_cut/include/port/android_pc.h): the native side of
// port/android's SystemBridge.java, as in Paper Cut.
#ifdef __ANDROID__
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <functional>
#include <string>
#include <vector>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_system.h>

#include "encore/features.h"
#include "framework/kit.h"
#include "pce/touch.h"
#include "port/android_pc.h"
#include "port/gpu_driver.h"
#include "port/menu_tap.h"
#include "port/mods.h"
#include "port/remake_tree.h"
#include "port/safe_path.h"
#include "port/zip_read.h"
#include "port/settings.h"

extern "C" {

int portSettingsIsOpen(void);  // (port/platform.h, which is for C only)

/* --- What Paper Cut's app does around its change to one app for every release: this game had one from the start (app_move.cpp).
 *     Its backups of everything are features/backups. --- */

char* portAndroidDataBackups(void) { return nullptr; }
char* portAndroidDataNotice(void) { return nullptr; }
int portAndroidRestoreDataBackup(const char*) { return 0; }
char* portAndroidMoveNotice(void) { return nullptr; }
int portAndroidMoveStart(const char*) { return 0; }

/* --- content:// URIs (the file picker's) --- */

int portAndroidContentInfo(const char* uri, char* name, size_t nameSize, unsigned long long* size) {
    JNIEnv* env;
    jobject activity;
    jclass cls;
    jmethodID info;
    jstring juri, result = nullptr;
    int ok = 0;
    if (name != nullptr && nameSize > 0) {
        name[0] = '\0';
    }
    if (size != nullptr) {
        *size = 0;
    }
    if (!PORT_ANDROID_IS_CONTENT_URI(uri)) {
        return 0;
    }
    /* SDL attaches this thread to the VM; the activity's class (not FindClass,
     * which on a native thread sees only the system's classes) */
    env = (JNIEnv*)SDL_GetAndroidJNIEnv();
    activity = (jobject)SDL_GetAndroidActivity();
    if (env == nullptr || activity == nullptr) {
        return 0;
    }
    cls = env->GetObjectClass(activity);
    info = env->GetStaticMethodID(cls, "contentInfo", "(Ljava/lang/String;)Ljava/lang/String;");
    juri = info != nullptr && !env->ExceptionCheck() ? env->NewStringUTF(uri) : nullptr;
    if (juri != nullptr) {
        result = (jstring)env->CallStaticObjectMethod(cls, info, juri);
        env->DeleteLocalRef(juri);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        result = nullptr;
    }
    if (result != nullptr) {
        const char* text = env->GetStringUTFChars(result, nullptr);
        if (text != nullptr) {
            const char* nl = strchr(text, '\n');
            ok = 1;
            if (size != nullptr) {
                *size = strtoull(text, nullptr, 10);
            }
            if (name != nullptr && nameSize > 0 && nl != nullptr) {
                snprintf(name, nameSize, "%s", nl + 1);
            }
            env->ReleaseStringUTFChars(result, text);
        }
        env->DeleteLocalRef(result);
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return ok;
}

/* --- updates: the APK to Android's installer (SystemBridge.installApk) --- */

int portAndroidInstallApk(const char* path) {
    JNIEnv* env = (JNIEnv*)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    jclass cls;
    jmethodID install;
    jstring jpath;
    int result = -1;
    if (env == nullptr || activity == nullptr || path == nullptr) {
        if (env != nullptr && activity != nullptr) {
            env->DeleteLocalRef(activity);
        }
        return -1;
    }
    cls = env->GetObjectClass(activity);
    install = env->GetStaticMethodID(cls, "installApk", "(Ljava/lang/String;)I");
    jpath = install != nullptr && !env->ExceptionCheck() ? env->NewStringUTF(path) : nullptr;
    if (jpath != nullptr) {
        result = (int)env->CallStaticIntMethod(cls, install, jpath);
        env->DeleteLocalRef(jpath);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        result = -1;
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return result;
}

int portAndroidInstallResult(char* message, size_t messageSize) {
    JNIEnv* env = (JNIEnv*)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    jclass cls;
    jmethodID take;
    jstring text = nullptr;
    int code = 0;
    if (message != nullptr && messageSize > 0) {
        message[0] = '\0';
    }
    if (env == nullptr || activity == nullptr) {
        return 0;
    }
    cls = env->GetObjectClass(activity);
    take = env->GetStaticMethodID(cls, "installResult", "()Ljava/lang/String;");
    if (take != nullptr && !env->ExceptionCheck()) {
        text = (jstring)env->CallStaticObjectMethod(cls, take);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        text = nullptr;
    }
    if (text != nullptr) {
        /* "code\nmessage" */
        const char* utf = env->GetStringUTFChars(text, nullptr);
        if (utf != nullptr) {
            const char* nl = strchr(utf, '\n');
            code = atoi(utf);
            if (message != nullptr && messageSize > 0 && nl != nullptr) {
                snprintf(message, messageSize, "%s", nl + 1);
            }
            env->ReleaseStringUTFChars(text, utf);
        }
        env->DeleteLocalRef(text);
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return code;
}

/* --- the network's changes (online: statesync_net_pc.c connects again at once on one) --- */

/* SystemBridge.sNetChanges: one more each time the system's default network changes (another Wi-Fi,
 * Wi-Fi to cellular, lost, back: its ConnectivityManager callback on the system's thread); read from
 * the game's thread now and then. The class's reference and the field's id are kept (looked up once). */
unsigned portAndroidNetChanges(void) {
    static jclass sCls;
    static jfieldID sField;
    static int sFailed;
    JNIEnv* env;
    jint n;
    if (sFailed) {
        return 0;
    }
    env = (JNIEnv*)SDL_GetAndroidJNIEnv();
    if (env == nullptr) {
        return 0;
    }
    if (sCls == nullptr) {
        jobject activity = (jobject)SDL_GetAndroidActivity();
        jclass cls;
        if (activity == nullptr) {
            return 0;
        }
        cls = env->GetObjectClass(activity);
        sField = cls != nullptr ? env->GetStaticFieldID(cls, "sNetChanges", "I") : nullptr;
        if (env->ExceptionCheck() || sField == nullptr) {
            env->ExceptionClear();
            sFailed = 1; /* (an activity without it: no news, the quiet time covers a change) */
        } else {
            sCls = (jclass)env->NewGlobalRef(cls);
        }
        if (cls != nullptr) {
            env->DeleteLocalRef(cls);
        }
        env->DeleteLocalRef(activity);
        if (sCls == nullptr) {
            return 0;
        }
    }
    n = env->GetStaticIntField(sCls, sField);
    return (unsigned)n;
}

/* --- a folder the player picks (the remake's music: the linked games) --- */

/* SystemBridge's static method name (signature sig) called with arg (or none when arg is nullptr); a String
 * result as a malloc'd copy (nullptr none), an int result in *num */
static char* callTree(const char* name, const char* sig, const char* arg, int* num) {
    JNIEnv* env = (JNIEnv*)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    const char ret = sig[strlen(sig) - 1];
    const int wantsInt = ret == 'I';
    const int wantsBool = ret == 'Z';
    jclass cls;
    jmethodID method;
    jstring jarg = nullptr, result = nullptr;
    char* copy = nullptr;
    if (num != nullptr) {
        *num = -1;
    }
    if (env == nullptr || activity == nullptr) {
        return nullptr;
    }
    cls = env->GetObjectClass(activity);
    method = env->GetStaticMethodID(cls, name, sig);
    if (method != nullptr && !env->ExceptionCheck()) {
        if (arg != nullptr) {
            jarg = env->NewStringUTF(arg);
        }
        if (arg == nullptr || (jarg != nullptr && !env->ExceptionCheck())) {
            if (wantsInt) {
                const jint n = arg != nullptr ? env->CallStaticIntMethod(cls, method, jarg)
                                           : env->CallStaticIntMethod(cls, method);
                if (num != nullptr && !env->ExceptionCheck()) {
                    *num = (int)n;
                }
            } else if (wantsBool) {
                const jboolean b = arg != nullptr ? env->CallStaticBooleanMethod(cls, method, jarg)
                                               : env->CallStaticBooleanMethod(cls, method);
                if (num != nullptr && !env->ExceptionCheck()) {
                    *num = b ? 1 : 0;
                }
            } else {
                result = (jstring)(arg != nullptr ? env->CallStaticObjectMethod(cls, method, jarg)
                                               : env->CallStaticObjectMethod(cls, method));
            }
        }
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        result = nullptr;
    }
    if (result != nullptr) {
        const char* utf = env->GetStringUTFChars(result, nullptr);
        if (utf != nullptr) {
            copy = strdup(utf);
            env->ReleaseStringUTFChars(result, utf);
        }
        env->DeleteLocalRef(result);
    }
    if (jarg != nullptr) {
        env->DeleteLocalRef(jarg);
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return copy;
}

void portAndroidFrameRate(const char* rate) {
    static char sLast[16];
    int ok = 0;
    if (rate == nullptr || strncmp(sLast, rate, sizeof(sLast) - 1) == 0) {
        return; /* (asked once per change: the settings apply runs often) */
    }
    callTree("frameRate", "(Ljava/lang/String;)I", rate, &ok);
    if (ok == 1) {
        snprintf(sLast, sizeof(sLast), "%s", rate);
    }
}

int portAndroidPickTree(void) {
    int ok = 0;
    callTree("pickTree", "()I", nullptr, &ok);
    return ok == 1;
}

int portAndroidPickedTree(char* out, size_t size) {
    char* text = callTree("pickedTree", "()Ljava/lang/String;", nullptr, nullptr);
    int state = 0;
    if (out != nullptr && size > 0) {
        out[0] = '\0';
    }
    if (text != nullptr) {
        state = text[0] != '\0' ? 1 : 2;
        if (state == 1 && out != nullptr && size > 0) {
            snprintf(out, size, "%s", text);
        }
        free(text);
    }
    return state;
}

char* portAndroidListTree(const char* tree) {
    return PORT_ANDROID_IS_CONTENT_URI(tree) ? callTree("listTree", "(Ljava/lang/String;)Ljava/lang/String;", tree, nullptr)
                                             : nullptr;
}

int portAndroidListTreeCount(void) {
    int n = 0;
    callTree("listTreeCount", "()I", nullptr, &n);
    return n > 0 ? n : 0;
}

void portAndroidListTreeNote(PortTreeNote* out) {
    char* text = callTree("listTreeNote", "()Ljava/lang/String;", nullptr, nullptr);
    memset(out, 0, sizeof(*out));
    if (text != nullptr) {
        sscanf(text, "files %d missed %d reason %d empty %d deep %d android %d", &out->files, &out->missed, &out->reason,
               &out->empty, &out->deep, &out->android);
        free(text);
    }
}

void portAndroidListTreeCancel(int on) {
    int ok = 0;
    callTree("listTreeCancel", "(Ljava/lang/String;)I", on ? "1" : "0", &ok);
}

void portAndroidSaveName(const char* name) {
    const char* last = name != nullptr ? strrchr(name, '/') : nullptr;
    int ok = 0;
    callTree("saveName", "(Ljava/lang/String;)I", last != nullptr ? last + 1 : name != nullptr ? name : "", &ok);
}

int portAndroidDeleteDocument(const char* uri) {
    int ok = 0;
    if (PORT_ANDROID_IS_CONTENT_URI(uri)) {
        callTree("deleteDocument", "(Ljava/lang/String;)I", uri, &ok);
    }
    return ok == 1;
}

int portAndroidOpenFd(const char* uri) {
    int fd = -1;
    if (PORT_ANDROID_IS_CONTENT_URI(uri)) {
        callTree("openFd", "(Ljava/lang/String;)I", uri, &fd);
    }
    return fd;
}

int pceAndroidHasPaperCut(void) {
    int isHere = 0;
    callTree("hasPaperCut", "()I", nullptr, &isHere);
    return isHere == 1;
}

int pceAndroidOpenPaperCut(void) {
    int isOpen = 0;
    callTree("openPaperCut", "()I", nullptr, &isOpen);
    return isOpen == 1;
}

}  // extern "C"

/** Starts the app in a new process with these arguments, one a line, and has this one ended (restart.cpp). */
bool pce_StartAppAgain(const std::string& arguments) {
    int isStarted = 0;
    callTree("startAgain", "(Ljava/lang/String;)I", arguments.c_str(), &isStarted);
    return isStarted == 1;
}

/** The row "Show the system bars". */
static pce::features::EachFrame s_Bars([] {
    static int s_Last = 0;
    const int isShown = pce_GetOption("mobile_display.system_bars") != 0;
    if (isShown != s_Last) {
        s_Last = isShown;
        int isDone = 0;
        callTree("systemBars", "(Ljava/lang/String;)I", isShown != 0 ? "1" : "0", &isDone);
    }
});

/** Android's Back goes back from whatever is open. While Mario walks about it does nothing, and it never leaves the game. */
static pce::features::EachFrame s_Back([] {
    pce::input::SetBackKeyOn(portSettingsIsOpen() != 0 || portMenuOpen() != 0 || !pce::features::IsFieldFree());
});

#if PORT_GPU_DRIVERS
/** A graphics driver of the player's own (host/src/android_driver.c) is a good one once it has drawn some pictures. */
static pce::features::EachFrame s_Driver([] { portGpuDriverFrame(); });
#endif

/** A driver's zip unpacked (extern/paper_cut/settings/features/gpu_driver.cpp): its files below `from`, into the folder `to`. */
bool portModsZipExtract(const std::string& zip, const std::string& from, const std::string& to, const std::function<bool(uint64_t)>& progress,
                        std::string& why) {
    const auto source = portzip::Zip::open(zip, why);
    if (source == nullptr) {
        return false;
    }
    uint64_t done = 0;
    for (const auto& entry : source->files()) {
        if (entry.first.compare(0, from.size(), from) != 0 || entry.first.size() == from.size() || entry.first.back() == '/') {
            continue;
        }
        const std::string name = entry.first.substr(from.size());
        if (!portPathPlain(name.c_str())) {
            why = "\"" + entry.first + "\" would be written outside its folder";
            return false;
        }
        std::vector<uint8_t> bytes;
        if (!source->read(entry.first, bytes)) {
            why = "\"" + entry.first + "\" can't be read (a damaged zip?)";
            return false;
        }
        const std::string path = to + "/" + name;
        SDL_CreateDirectory(path.substr(0, path.rfind('/')).c_str());
        if (!SDL_SaveFile(path.c_str(), bytes.data(), bytes.size())) {
            why = "can't write " + path + ": " + SDL_GetError();
            return false;
        }
        done += bytes.size();
        if (progress && !progress(done)) {
            why = "stopped";
            return false;
        }
    }
    return true;
}
#endif
