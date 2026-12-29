// What Paper Cut's looks ask about Mario and his friends (port/lua_mods.h, pm64_media.h) that no feature of this
// game answers. The costumes' answers are in features/wardrobe_costumes, the gold's in features/gold_look.
#include <stdio.h>
#include <stdlib.h>

#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/ready.h"
#include "framework/settings.h"
#include "port/bg_write.h"
#include "port/costume.h"
#include "port/glitz_career.h"
#include "port/gold_look.h"
#include "port/lua_mods.h"
#include "port/pm64_media.h"
#include "port/superluigi.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"

using namespace pce;

extern "C" {

// The Glitz theme's colours are the belt's, and stay unlocked when the career that won it is over.
int portGlitzCareerBeltEver(void) {
    PortGlitzCareerInfo info = {};
    portGlitzCareerInfo(&info);
    return info.recordBelt || getenv("TTYD_GLITZ_CAREER_BELT") != nullptr;
}

// --- The other games' Mario, and Luigi's friends ---

// Paper Cut asks whether the disc's Luigi files are the ones its friends were made for. Here it is whether what draws them
// takes part (features/play_as/looks.cpp): until then the setting is greyed.
int portLuigiFriendsFit(void) { return features::IsReady("play_as"); }

}  // extern "C"
