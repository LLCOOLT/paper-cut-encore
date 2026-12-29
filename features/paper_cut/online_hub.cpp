// Hub lobbies (port/hub.h): walking Rogueport or Glitzville with up to 15 others, each in his own game. Paper Cut's own code
// keeps the hub; this says where the player walks here and shows the others, their names and what they say.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "framework/package.h"
#include "hud/hud.h"
#include "online_rows.h"
#include "online/online.h"
#include "port/hub_game.h"
#include "port/notes.h"
#include "port/tr.h"
#include "tool_kit/tools.h"

using namespace pce;

namespace {

// Walkers of the GameCube version's streets have other places and other models: hubs of their own for this game.
/** The hub's third place is Paper Cut's trophy room. Here the trophies stand in Mario's house (features/trophy_shelf). */
std::string GetHubMap() {
    const std::string map = online::GetMapName();
    return map == "aaa_00" ? "tik_t0" : map;
}

const int HUB_PROTOCOL = 200 + PORT_HUB_PROTOCOL;
const u8 FLAG_FLIPPED = 2;       // of HubPose::flags, beside its own 1
const f32 NAME_HEIGHT = 4.6f, BALLOON_HEIGHT = 6.0f;
const int FADE_FRAMES = 20;

std::u16string GetBalloon(const PortHubShown& walker) {
    if (walker.emote >= 0) {
        return features::ToWide(portTr(portHubEmoteName(walker.emote)));
    }
    if (walker.phrase < 0) {
        return u"";
    }
    char text[160];
    portNoteText(walker.phrase, walker.word, 0, text, sizeof(text));
    return features::ToWide(text);
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (pce::paper_cut::IsPageOpen()) {
        return;
    }
    if (!portHubOnStreets() || tools::IsInBattle() || tools::IsLoadingMap()) {
        return;
    }
    for (int i = 0; i < portHubShownCount(); i++) {
        PortHubShown walker;
        hud::Point point;
        if (!portHubShownGet(i, &walker)) {
            continue;
        }
        if (walker.name[0] != '\0' && hud::Project(math::Vec3(walker.x, walker.y + NAME_HEIGHT, walker.z), &point)) {
            hud::TextStyle style;
            style.size = 26.0f;
            style.align = hud::ALIGN_CENTER;
            style.outline = hud::INK;
            canvas.text(point.x, point.y - style.size, features::ToWide(walker.name), style);
        }
        if (walker.balloonFrames > 0 && hud::Project(math::Vec3(walker.x, walker.y + BALLOON_HEIGHT, walker.z), &point)) {
            const std::u16string text = GetBalloon(walker);
            if (!text.empty()) {
                const f32 fade = fminf(static_cast<f32>(walker.balloonFrames) / FADE_FRAMES, 1.0f);
                const u32 alpha = static_cast<u32>(fade * 255.0f);
                hud::TextStyle style;
                style.size = 28.0f;
                style.align = hud::ALIGN_CENTER;
                style.color = (hud::INK & ~0xffu) | alpha;
                canvas.plate(point.x, point.y - 60.0f, text, style, (hud::PAPER & ~0xffu) | alpha);
            }
        }
    }
});

}  // namespace

extern "C" {

int portHubGameState(void) {
    if (!tools::IsInGame()) {
        return PORT_HUB_GAME_NONE;
    }
    return tools::GetMario() != nullptr && !tools::IsInBattle() && !tools::IsLoadingMap() ? PORT_HUB_GAME_WALKING : PORT_HUB_GAME_ON;
}

const char* portHubGameMap(void) {
    static std::string s_Map;
    s_Map = tools::IsInGame() && !tools::IsLoadingMap() ? GetHubMap() : "";
    return s_Map.empty() ? nullptr : s_Map.c_str();
}

int portHubGameProtocol(void) { return HUB_PROTOCOL; }

int portHubGameSelf(float* x, float* y, float* z) {
    online::Walk walk;
    if (!online::ReadOwnWalk(&walk)) {
        return 0;
    }
    *x = walk.place.get_x();
    *y = walk.place.get_y();
    *z = walk.place.get_z();
    return 1;
}

int portHubGamePose(HubPose* pose) {
    online::Walk walk;
    const std::string map = GetHubMap();
    if (map.empty() || map.size() >= sizeof(pose->map) || !online::ReadOwnWalk(&walk) || walk.model.size() >= sizeof(pose->model)) {
        return 0;
    }
    snprintf(pose->map, sizeof(pose->map), "%s", map.c_str());
    snprintf(pose->model, sizeof(pose->model), "%s", walk.model.c_str());
    // The motion's name behind the model's, where there is room; the animation's only whole.
    const size_t used = walk.model.size() + 1;
    if (used + walk.motion.size() < sizeof(pose->model)) {
        memcpy(pose->model + used, walk.motion.c_str(), walk.motion.size() + 1);
    }
    if (walk.anime.size() < sizeof(pose->anim)) {
        snprintf(pose->anim, sizeof(pose->anim), "%s", walk.anime.c_str());
    }
    pose->x = walk.place.get_x();
    pose->y = walk.place.get_y();
    pose->z = walk.place.get_z();
    pose->dir = walk.turn;
    pose->costume = walk.style;
    pose->chr = walk.hero;
    pose->flags = walk.isFlipped ? FLAG_FLIPPED : 0;
    return 1;
}

int portHubGameDraw(int i, const HubPose* pose, float x, float y, float z) {
    // Another game's word: only who can be played is shown.
    if (strcmp(pose->model, "P_MAR") != 0 && strcmp(pose->model, "P_PCH") != 0 && strcmp(pose->model, "P_KPA") != 0) {
        return 0;
    }
    online::Walk walk;
    walk.model = pose->model;
    const char* const motion = pose->model + walk.model.size() + 1;
    walk.motion.assign(motion, strnlen(motion, pose->model + sizeof(pose->model) - motion));
    walk.anime = pose->anim;
    walk.style = pose->costume;
    walk.hero = pose->chr;
    walk.isFlipped = (pose->flags & FLAG_FLIPPED) != 0;
    walk.turn = pose->dir;
    walk.place = math::Vec3(x, y, z);
    return online::ShowWalker(i, walk) ? 1 : 0;
}

void portHubGameLetGo(int i) { online::HideWalker(i); }

void portHubBalloonsFrame(void) {}  // (they are painted with the rest, s_Painter)

}  // extern "C"
