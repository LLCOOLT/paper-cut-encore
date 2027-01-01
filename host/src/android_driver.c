/* A graphics driver of the player's own at the start (extern/paper_cut/include/port/gpu_driver.h): Android on arm64, Adreno.
 * Made after Paper Cut's port/android/native/gpu_driver_android.c; its settings, packages and state file are the shared ones.
 *
 * SDL and host/src/launch.cpp open the system's Vulkan loader with dlopen("libvulkan.so"). libmain.so is linked with --wrap=dlopen
 * and --wrap=dlclose (CMakeLists.txt), so every dlopen in it comes here first. The first one for that name decides about this start:
 * with a driver picked, it gets libadrenotools' handle, a second copy of the system's loader whose driver is the package's.
 * Everything else goes to the real dlopen.
 *
 * This game has nothing but Vulkan, so a driver that makes no device ends the start. The "starting=" line in the state file is on
 * storage by then, and the next start uses the device's own driver and says so. An app that was put away or closed while it started
 * says nothing about the driver: the line is off storage for as long as it is out of sight.
 *
 * Unproven: neither built nor run yet. The PC this was written on has no Android tools and no Adreno. */
#include "port/gpu_driver.h"

#if PORT_GPU_DRIVERS

#include "port/labs.h"
#include "port/settings.h"
#include "port/tr.h"

#include <SDL3/SDL.h>
#include <adrenotools/driver.h>
#include <android/api-level.h>
#include <dlfcn.h>
#include <errno.h>
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

void* __real_dlopen(const char* name, int flags);
int __real_dlclose(void* handle);

static char sDir[512]; /* <internal storage>/gpu_drivers/ */
static PortGpuDriverState sState;
static int sStateRead;
static int sIsDecided;
static void* sHandle; /* libadrenotools' Vulkan loader */
static char sUsing[96];
static char sUsingLabel[160];
static int sWhy = PORT_GPU_DRIVER_WHY_PICKED;
static int sBlamed; /* the last run ended while such a driver started */
static int sFrames;
static int sWatching; /* a driver is starting: its frames count */
static Uint64 sSeenFrom; /* since when it has been starting in front of the player, in SDL's milliseconds */
static char sNotice[1024];
static pthread_mutex_t sStartLock = PTHREAD_MUTEX_INITIALIZER; /* sWatching and what the state says of this start */

const char* portGpuDriverDir(void) {
    if (sDir[0] == '\0') {
        const char* base = SDL_GetAndroidInternalStoragePath(); /* (the app's private files: dlopen works there) */
        if (base != NULL && base[0] != '\0') {
            snprintf(sDir, sizeof(sDir), "%s%sgpu_drivers/", base, base[strlen(base) - 1] == '/' ? "" : "/");
            mkdir(sDir, 0700);
        }
    }
    return sDir;
}

static void statePath(char* out, size_t size) {
    snprintf(out, size, "%sstate.txt", portGpuDriverDir());
}

static void readState(void) {
    char path[600];
    char text[8192];
    FILE* f;
    size_t n = 0;
    sStateRead = 1;
    portGpuDriverStateInit(&sState);
    if (portGpuDriverDir()[0] == '\0') {
        return;
    }
    statePath(path, sizeof(path));
    f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }
    n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';
    portGpuDriverStateParse(text, &sState);
}

/* written through to storage before the driver is called: a crash inside it leaves the "starting" line */
static void writeState(void) {
    char path[600], part[620];
    char text[8192];
    const size_t n = portGpuDriverStateWrite(&sState, text, sizeof(text));
    FILE* f;
    if (n == 0 || portGpuDriverDir()[0] == '\0') {
        return;
    }
    statePath(path, sizeof(path));
    snprintf(part, sizeof(part), "%s.part", path);
    f = fopen(part, "wb");
    if (f == NULL) {
        fprintf(stderr, "[gpu driver] can't write %s: %s\n", part, strerror(errno));
        return;
    }
    {
        /* (each step is checked: on a full disk an empty file would take the pick's place) */
        int ok = fwrite(text, 1, n, f) == n;
        ok = fflush(f) == 0 && ok;
        fsync(fileno(f));
        ok = fclose(f) == 0 && ok;
        if (!ok) {
            fprintf(stderr, "[gpu driver] can't write %s (the disk full?): the pick stays as it was\n", part);
            remove(part);
            return;
        }
    }
    rename(part, path);
}

static void ensureState(void) {
    if (!sStateRead) {
        readState();
    }
}

/* a package's label from its meta.json ("Turnip (Vulkan 1.3.284)"), else its id */
static void packageLabel(const char* id, char* out, size_t size, PortGpuDriverMeta* metaOut) {
    char path[700];
    char text[16384];
    FILE* f;
    PortGpuDriverMeta meta;
    snprintf(out, size, "%s", id);
    if (metaOut != NULL) {
        memset(metaOut, 0, sizeof(*metaOut));
    }
    snprintf(path, sizeof(path), "%s%s/meta.json", portGpuDriverDir(), id);
    f = fopen(path, "rb");
    if (f != NULL) {
        const size_t n = fread(text, 1, sizeof(text), f);
        fclose(f);
        if (portGpuDriverParseMeta(text, n, &meta, NULL, 0)) {
            portGpuDriverLabel(&meta, out, size);
            if (metaOut != NULL) {
                *metaOut = meta;
            }
        }
    }
}

int portGpuDriverAdreno(void) {
    /* Qualcomm's kernel driver: every Adreno has it, no other graphics chip does. */
    const char* test = getenv("TTYD_GPU_DRIVER_ADRENO");
    return (test != NULL && test[0] == '1') || access("/dev/kgsl-3d0", F_OK) == 0;
}

/* Where libadrenotools' own libraries are: the app has its libraries unpacked (build.gradle: useLegacyPackaging). */
static int hookDir(char* out, size_t size) {
    JNIEnv* env = (JNIEnv*)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    jobject info = NULL;
    jstring dir = NULL;
    jmethodID method;
    jfieldID field;
    out[0] = '\0';
    if (env == NULL || activity == NULL) {
        return 0;
    }
    if ((*env)->PushLocalFrame(env, 8) != 0) {
        (*env)->ExceptionClear(env);
        (*env)->DeleteLocalRef(env, activity);
        return 0;
    }
    method = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, activity), "getApplicationInfo",
                                 "()Landroid/content/pm/ApplicationInfo;");
    if (method != NULL) {
        info = (*env)->CallObjectMethod(env, activity, method);
    }
    if (info != NULL && !(*env)->ExceptionCheck(env)) {
        field = (*env)->GetFieldID(env, (*env)->GetObjectClass(env, info), "nativeLibraryDir", "Ljava/lang/String;");
        if (field != NULL) {
            dir = (jstring)(*env)->GetObjectField(env, info, field);
        }
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    } else if (dir != NULL) {
        const char* text = (*env)->GetStringUTFChars(env, dir, NULL);
        if (text != NULL) {
            snprintf(out, size, "%s/", text);
            (*env)->ReleaseStringUTFChars(env, dir, text);
        }
    }
    (*env)->PopLocalFrame(env, NULL);
    (*env)->DeleteLocalRef(env, activity);
    return out[0] != '\0';
}

static void* openDriver(const char* id, char* why, size_t whySize) {
    typedef void* (*OpenFn)(int, int, const char*, const char*, const char*, const char*, const char*, void**);
    char hooks[600], tmp[600], driverDir[700], redirect[720], label[160];
    PortGpuDriverMeta meta;
    void *lib, *handle;
    OpenFn open;
    if (!hookDir(hooks, sizeof(hooks))) {
        snprintf(why, whySize, "the app's folder of libraries isn't known");
        return NULL;
    }
    packageLabel(id, label, sizeof(label), &meta);
    if (meta.library[0] == '\0') {
        snprintf(why, whySize, "its meta.json can't be read");
        return NULL;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp/", portGpuDriverDir()); /* (Android 9 keeps the patched libraries here) */
    mkdir(tmp, 0700);
    snprintf(driverDir, sizeof(driverDir), "%s%s/", portGpuDriverDir(), id);
    snprintf(redirect, sizeof(redirect), "%sredirect/", driverDir); /* (what the driver writes) */
    mkdir(redirect, 0700);
    /* Only loaded now: a start without such a driver never has it. */
    lib = __real_dlopen("libadrenotools.so", RTLD_NOW | RTLD_LOCAL);
    open = lib != NULL ? (OpenFn)dlsym(lib, "adrenotools_open_libvulkan") : NULL;
    if (open == NULL) {
        const char* error = dlerror();
        snprintf(why, whySize, "libadrenotools.so can't be loaded (%s)", error != NULL ? error : "?");
        return NULL;
    }
    handle = open(RTLD_NOW | RTLD_LOCAL, ADRENOTOOLS_DRIVER_CUSTOM | ADRENOTOOLS_DRIVER_FILE_REDIRECT,
                  android_get_device_api_level() < 29 ? tmp : NULL, hooks, driverDir, meta.library, redirect, NULL);
    if (handle == NULL) {
        snprintf(why, whySize, "libadrenotools couldn't load it");
        return NULL;
    }
    if (dlsym(handle, "vkGetInstanceProcAddr") == NULL) {
        snprintf(why, whySize, "it has no vkGetInstanceProcAddr");
        __real_dlclose(handle);
        return NULL;
    }
    return handle;
}

static int packagePresent(const char* id) {
    char path[800];
    PortGpuDriverMeta meta;
    char label[160];
    struct stat st;
    packageLabel(id, label, sizeof(label), &meta);
    if (meta.library[0] == '\0') {
        return 0;
    }
    snprintf(path, sizeof(path), "%s%s/%s", portGpuDriverDir(), id, meta.library);
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* Whether the device's own driver can run the game, which needs Vulkan 1.3. Many older phones have less, and play with a driver of
 * the player's own or not at all. */
static int isSystemDriverEnough(void) {
    static int sIsEnough = -1;
    const char* const test = getenv("PCE_VULKAN_NEEDED"); /* ("1.9": as in host/src/vulkan/device.cpp) */
    const uint32_t needed = test != NULL && strncmp(test, "1.", 2) == 0 ? VK_MAKE_API_VERSION(0, 1, atoi(test + 2), 0) : VK_API_VERSION_1_3;
    PFN_vkGetInstanceProcAddr get;
    PFN_vkCreateInstance create;
    VkInstance instance = VK_NULL_HANDLE;
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    void* lib;
    if (sIsEnough >= 0) {
        return sIsEnough;
    }
    sIsEnough = 0;
    lib = __real_dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL); /* (kept: drivers don't like to be unloaded) */
    get = lib != NULL ? (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr") : NULL;
    create = get != NULL ? (PFN_vkCreateInstance)get(NULL, "vkCreateInstance") : NULL;
    app.apiVersion = VK_API_VERSION_1_1;
    info.pApplicationInfo = &app;
    if (create != NULL && create(&info, NULL, &instance) == VK_SUCCESS) {
        PFN_vkEnumeratePhysicalDevices list = (PFN_vkEnumeratePhysicalDevices)get(instance, "vkEnumeratePhysicalDevices");
        PFN_vkGetPhysicalDeviceProperties look = (PFN_vkGetPhysicalDeviceProperties)get(instance, "vkGetPhysicalDeviceProperties");
        PFN_vkDestroyInstance destroy = (PFN_vkDestroyInstance)get(instance, "vkDestroyInstance");
        VkPhysicalDevice cards[4];
        uint32_t i, count = 4;
        if (list != NULL && look != NULL && list(instance, &count, cards) >= 0) {
            for (i = 0; i < count; i++) {
                VkPhysicalDeviceProperties card;
                look(cards[i], &card);
                sIsEnough = sIsEnough || card.apiVersion >= needed;
            }
        }
        if (destroy != NULL) {
            destroy(instance, NULL);
        }
    }
    return sIsEnough;
}

/* While the app is out of sight, its end isn't the driver's doing: the player closes it, or the system does. But a driver that has
 * shown nothing for SECONDS_STUCK hangs, and closing the app is then all that a player can do: it stays to blame. */
static void setAway(int isAway) {
    enum { SECONDS_STUCK = 60 };
    pthread_mutex_lock(&sStartLock);
    if (sWatching && (sState.starting[0] != '\0') == (isAway != 0)) {
        if (isAway && sFrames == 0 && SDL_GetTicks() - sSeenFrom >= SECONDS_STUCK * 1000) {
            fprintf(stderr, "[gpu driver] %s has shown nothing for %d seconds: it stays to blame\n", sUsingLabel, SECONDS_STUCK);
        } else {
            snprintf(sState.starting, sizeof(sState.starting), "%s", isAway ? "" : sUsing);
            writeState();
        }
    }
    if (!isAway) {
        sSeenFrom = SDL_GetTicks();
    }
    pthread_mutex_unlock(&sStartLock);
}

static bool SDLCALL onAppEvent(void* user, SDL_Event* event) {
    (void)user;
    if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND || event->type == SDL_EVENT_TERMINATING) {
        setAway(1);
    } else if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        setAway(0);
    }
    return true;
}

/* The same from the activity itself: SDL's events need the program's own loop, which waits while the driver is loaded. */
JNIEXPORT void JNICALL Java_io_github_papercutencore_PaperCutEncoreActivity_nativeSetAway(JNIEnv* env, jclass type, jboolean isAway) {
    (void)env;
    (void)type;
    setAway(isAway ? 1 : 0);
}

/* Once, when Vulkan is asked for the first time. */
static void decide(void) {
    PortGpuDriverGates g;
    char crashed[96], why[160];
    int use;
    sIsDecided = 1;
    ensureState();
    if (portGpuDriverDir()[0] == '\0') {
        return;
    }
    g.labOn = portLabOnAtStart("gpu_driver", portSettingsUserPath());
    g.adreno = portGpuDriverAdreno();
    g.vulkan = 1;
    g.safe = portSettingsPeek(NULL, "safe_graphics", 0) != 0;
    g.packagePresent = sState.selected[0] != '\0' && packagePresent(sState.selected);
    if (g.safe && g.packagePresent && !isSystemDriverEnough()) {
        g.safe = 0; /* (the least that is asked of the card is no use without a driver that can draw the game) */
        fprintf(stderr, "[gpu driver] safe graphics is on, but the device's own driver has no Vulkan 1.3: the picked one stays\n");
    }
    use = portGpuDriverDecide(&sState, &g, crashed, sizeof(crashed), &sWhy);
    if (crashed[0] != '\0') {
        char label[160];
        sBlamed = 1;
        packageLabel(crashed, label, sizeof(label), NULL);
        fprintf(stderr, "[gpu driver] the last start ended while %s was starting: not used until it is picked again\n", label);
        snprintf(sNotice, sizeof(sNotice), "%s",
                 portTrf("Last time, Paper Cut stopped while the GPU driver \"%s\" was starting. This time it uses "
                         "your device's own driver, and will from now on.\n\nTo try that driver again, pick it in "
                         "Settings > Graphics > GPU driver.",
                         label));
    }
    writeState(); /* the "starting" line on storage before the driver is touched */
    if (use != PORT_GPU_DRIVER_USE_CUSTOM) {
        return;
    }
    snprintf(sUsing, sizeof(sUsing), "%s", sState.selected);
    packageLabel(sUsing, sUsingLabel, sizeof(sUsingLabel), NULL);
    fprintf(stderr, "[gpu driver] starting %s\n", sUsingLabel);
    pthread_mutex_lock(&sStartLock);
    sSeenFrom = SDL_GetTicks();
    sWatching = 1; /* (from here on: loading it can take a while, and the player may leave meanwhile) */
    pthread_mutex_unlock(&sStartLock);
    sHandle = openDriver(sUsing, why, sizeof(why));
    if (sHandle != NULL) {
        SDL_AddEventWatch(onAppEvent, NULL);
    }
    if (sHandle == NULL) {
        fprintf(stderr, "[gpu driver] %s can't be used: %s\n", sUsingLabel, why);
        snprintf(sNotice, sizeof(sNotice), "%s",
                 portTrf("The GPU driver \"%s\" couldn't be loaded, so Paper Cut uses your device's own driver. Pick "
                         "another one, or the system driver, in Settings > Graphics > GPU driver.",
                         sUsingLabel));
        pthread_mutex_lock(&sStartLock);
        sWatching = 0;
        portGpuDriverStartFailed(&sState);
        writeState();
        pthread_mutex_unlock(&sStartLock);
    }
}

/* --- every dlopen and dlclose of libmain.so --- */

static int isVulkanLoader(const char* name) {
    const char* base = name != NULL ? strrchr(name, '/') : NULL;
    base = base != NULL ? base + 1 : name;
    return base != NULL && (strcmp(base, "libvulkan.so") == 0 || strcmp(base, "libvulkan.so.1") == 0);
}

void* __wrap_dlopen(const char* name, int flags) {
    if (isVulkanLoader(name)) {
        if (!sIsDecided) {
            decide();
        }
        if (sHandle != NULL) {
            return sHandle;
        }
    }
    return __real_dlopen(name, flags);
}

int __wrap_dlclose(void* handle) {
    return handle != NULL && handle == sHandle ? 0 : __real_dlclose(handle); /* (kept for the run) */
}

/* --- while it runs (android_driver_frame.cpp) --- */

void portGpuDriverFrame(void) {
    if (sNotice[0] != '\0') {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Paper Cut Encore", sNotice, NULL);
        sNotice[0] = '\0';
    }
    if (sWatching && ++sFrames == PORT_GPU_DRIVER_OK_FRAMES) {
        portGpuDriverQuit();
        fprintf(stderr, "[gpu driver] %s drew %d frames: a good start\n", sUsingLabel, sFrames);
    }
}

/* Also when the game is left on purpose: the driver isn't to blame then. */
void portGpuDriverQuit(void) {
    pthread_mutex_lock(&sStartLock);
    if (sWatching) {
        sWatching = 0;
        portGpuDriverStartDone(&sState);
        writeState();
    }
    pthread_mutex_unlock(&sStartLock);
}

/* No driver here can draw the game (host/src/graphics_problem.cpp): what the player can do about it, "" when there is nothing. */
void pce_GetDriverAdvice(char* out, size_t size) {
    char label[160];
    out[0] = '\0';
    ensureState();
    if (sHandle != NULL) {
        snprintf(out, size, "%s", portTrf("The GPU driver \"%s\" can't run this game. Pick another one in Settings > Graphics > GPU driver.", sUsingLabel));
        return;
    }
    if (!portGpuDriverAdreno()) {
        return;
    }
    packageLabel(sState.selected, label, sizeof(label), NULL);
    if (sState.selected[0] != '\0' && portGpuDriverStateFailed(&sState, sState.selected)) {
        /* (a crash and a driver that couldn't be loaded alike) */
        snprintf(out, size, "%s",
                 portTrf("The GPU driver \"%s\" isn't used any more, because it didn't start properly. To try it again, pick it in "
                         "Settings > Graphics > GPU driver.",
                         label));
    } else {
        snprintf(out, size, "%s",
                 portTr("An Adreno graphics chip may get Vulkan 1.3 from a GPU driver of your own, such as Turnip. Turn on \"Custom GPU "
                        "driver\" in the settings, then pick one in Settings > Graphics > GPU driver. That is at your own risk."));
    }
}

int portGpuDriverTookBlame(void) { return sBlamed; }
const char* portGpuDriverInUse(void) { return sHandle != NULL ? sUsing : ""; }
const char* portGpuDriverInUseLabel(void) { return sHandle != NULL ? sUsingLabel : ""; }
int portGpuDriverWhy(void) { return sWhy; }

/* --- the settings page's (extern/paper_cut/settings/features/gpu_driver.cpp) --- */

void portGpuDriverSelect(const char* id) {
    ensureState();
    portGpuDriverStateSelect(&sState, id != NULL ? id : "");
    writeState();
    fprintf(stderr, "[gpu driver] picked: %s (from the next start)\n", id != NULL && id[0] != '\0' ? id : "the system driver");
}

const char* portGpuDriverSelected(void) {
    ensureState();
    return sState.selected;
}

int portGpuDriverHasFailed(const char* id) {
    ensureState();
    return portGpuDriverStateFailed(&sState, id);
}

void portGpuDriverForget(const char* id) {
    ensureState();
    portGpuDriverStateForget(&sState, id);
    writeState();
}

#endif
