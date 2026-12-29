// Encore's colours in Paper Cut's launcher and icon: a dark blue sky and an orange star. The icon files are drawn from these
// too (tools/icons/make.py).
#pragma once

#include "launcher_brand.h"

inline const LauncherBrandLook& GetEncoreLook() {
    static const ImU32 s_Confetti[] = {
        IM_COL32(255, 150, 46, 255), IM_COL32(255, 206, 110, 255), IM_COL32(250, 244, 226, 255),
        IM_COL32(92, 158, 236, 255), IM_COL32(236, 92, 72, 255),   IM_COL32(150, 198, 250, 255),
    };
    static const LauncherBrandLook s_Look = [] {
        LauncherBrandLook look = {
            "Encore",
            IM_COL32(250, 118, 40, 255),
            IM_COL32(122, 38, 10, 255),
            "for Paper Mario: The Thousand-Year Door",
            // A lighter blue than the sky, so that the curtains stand before it.
            {{0.25f, 8, 20, 58}, {0.55f, 16, 42, 104}, {0.8f, 26, 66, 150}, {1.0f, 42, 92, 188}, {1.12f, 96, 150, 232}},
            IM_COL32(12, 30, 80, 255),
            IM_COL32(26, 62, 142, 255),
            IM_COL32(150, 196, 250, 255),
            s_Confetti,
            static_cast<int>(sizeof(s_Confetti) / sizeof(s_Confetti[0])),
        };
        look.skyTop = IM_COL32(5, 12, 38, 255);
        look.skyMiddle = IM_COL32(12, 32, 82, 255);
        look.skyLow = IM_COL32(28, 70, 138, 255);
        look.skyGlow = IM_COL32(255, 150, 60, 52);
        look.cloudFar = IM_COL32(18, 48, 108, 255);
        look.cloudNear = IM_COL32(34, 78, 150, 255);
        look.starFace = look.iconFace = IM_COL32(242, 104, 30, 255);
        look.starLine = IM_COL32(138, 44, 12, 220);
        look.iconLight = IM_COL32(255, 150, 80, 255);
        look.iconLine = IM_COL32(122, 38, 10, 255);
        return look;
    }();
    return s_Look;
}
