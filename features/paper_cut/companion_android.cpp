// What the Android app's side of the second screen asks for (SecondScreen.java), on the app's own thread: the picture, and where it was touched.
#if defined(__ANDROID__)
#include <jni.h>
#include <stdlib.h>

#include "port/companion.h"
#include "port/companion_menu.h"
#include "port/tr.h"

extern "C" {

JNIEXPORT jboolean JNICALL Java_io_github_papercutencore_SecondScreen_enabled(JNIEnv*, jclass) {
    return portCompanionSetting() != 0;
}

JNIEXPORT void JNICALL Java_io_github_papercutencore_SecondScreen_setActive(JNIEnv*, jclass, jboolean active) {
    portCompanionSetActive(active ? 1 : 0);
}

JNIEXPORT jstring JNICALL Java_io_github_papercutencore_SecondScreen_snapshot(JNIEnv* env, jclass) {
    static char sText[32768]; /* the area map's rooms and ways too */
    portCompanionText(sText, sizeof(sText));
    return env->NewStringUTF(sText);
}

JNIEXPORT void JNICALL Java_io_github_papercutencore_SecondScreen_tap(JNIEnv*, jclass, jint kind, jint arg, jint target) {
    portCompanionTap(kind, arg, target);
}

JNIEXPORT jstring JNICALL Java_io_github_papercutencore_SecondScreen_tr(JNIEnv* env, jclass, jstring english) {
    const char* en;
    jstring out;
    if (english == nullptr) {
        return nullptr;
    }
    en = env->GetStringUTFChars(english, nullptr);
    if (en == nullptr) {
        return english;
    }
    out = env->NewStringUTF(portTr(en)); /* made before en is let go: it may be en itself */
    env->ReleaseStringUTFChars(english, en);
    return out;
}

JNIEXPORT jboolean JNICALL Java_io_github_papercutencore_SecondScreen_menuReady(JNIEnv*, jclass) {
    return portCompanionMenuReady() != 0;
}

// The picture into out (ARGB, menuPictureSize's width x height: the Start menu's 640 x 480, the dashboard its own
// shape, port/companion_dash.h) when newer than seen; returns its serial (0: none yet).
static int sPicW = PORT_COMPANION_MENU_WIDTH, sPicH = PORT_COMPANION_MENU_HEIGHT, sPicDash;

JNIEXPORT jint JNICALL Java_io_github_papercutencore_SecondScreen_menuPicture(JNIEnv* env, jclass, jintArray out, jint seen) {
    static unsigned char sRgba[PORT_COMPANION_PICTURE_MAX_BYTES];
    static jint sArgb[PORT_COMPANION_PICTURE_MAX_BYTES / 4];
    unsigned now = (unsigned)seen;
    unsigned serial;
    int i, w = 0, h = 0, dash = 0;
    serial = portCompanionMenuPictureEx(sRgba, (int)sizeof(sRgba), &w, &h, &dash, &now);
    if (serial != 0 && now != (unsigned)seen && out != nullptr && w > 0 && h > 0 &&
        env->GetArrayLength(out) >= w * h) {
        sPicW = w;
        sPicH = h;
        sPicDash = dash;
        for (i = 0; i < w * h; i++) {
            const unsigned char* p = sRgba + i * 4;
            sArgb[i] = (jint)(0xFF000000u | ((unsigned)p[0] << 16) | ((unsigned)p[1] << 8) | p[2]);
        }
        env->SetIntArrayRegion(out, 0, w * h, sArgb);
    }
    return (jint)serial;
}

// the last picture menuPicture gave: (width << 16) | height, and the dashboard's (no buttons under it: its own)
JNIEXPORT jint JNICALL Java_io_github_papercutencore_SecondScreen_menuPictureSize(JNIEnv*, jclass) {
    return (jint)((sPicW << 16) | sPicH);
}

JNIEXPORT jboolean JNICALL Java_io_github_papercutencore_SecondScreen_menuPictureDash(JNIEnv*, jclass) {
    return sPicDash != 0;
}

JNIEXPORT void JNICALL Java_io_github_papercutencore_SecondScreen_menuTap(JNIEnv*, jclass, jfloat x, jfloat y) {
    portCompanionMenuTap(x, y);
}

JNIEXPORT void JNICALL Java_io_github_papercutencore_SecondScreen_menuButton(JNIEnv*, jclass, jint button) {
    portCompanionMenuButton(button);
}

// The Lab second_screen_controls: a finger down (0), moved (1), lifted (2) on the picture (0-1 across).
JNIEXPORT void JNICALL Java_io_github_papercutencore_SecondScreen_menuTouch(JNIEnv*, jclass, jint phase, jfloat x, jfloat y) {
    portCompanionMenuTouch(phase, x, y);
}

// Touch as presses, moves and lifts (the Lab on); else taps.
JNIEXPORT jboolean JNICALL Java_io_github_papercutencore_SecondScreen_touchMode(JNIEnv*, jclass) {
    return portCompanionTouchMode() != 0;
}

// The buttons under the picture shown (port/companion.h's portCompanionButtonsShown).
JNIEXPORT jboolean JNICALL Java_io_github_papercutencore_SecondScreen_buttonsShown(JNIEnv*, jclass) {
    return portCompanionButtonsShown() != 0;
}

// Tests: $TTYD_COMPANION_ANY_DISPLAY (env.txt) takes any second display that can show a presentation, such as the
// emulator's (a virtual one), as a built-in one (1) or a plugged-in one (2).
JNIEXPORT jint JNICALL Java_io_github_papercutencore_SecondScreen_anyDisplay(JNIEnv*, jclass) {
    const char* v = getenv("TTYD_COMPANION_ANY_DISPLAY");
    return v != nullptr ? atoi(v) : 0;
}

// The second display there is (portCompanionSetDualScreen's kinds): the setting shows.
JNIEXPORT void JNICALL Java_io_github_papercutencore_SecondScreen_setDualScreen(JNIEnv*, jclass, jint kind) {
    portCompanionSetDualScreen(kind);
}

// Second screen background: black (1) or the purple (0) behind the menu.
JNIEXPORT jboolean JNICALL Java_io_github_papercutencore_SecondScreen_blackBackground(JNIEnv*, jclass) {
    return portCompanionBlackBackground() != 0;
}

}  // extern "C"
#endif
