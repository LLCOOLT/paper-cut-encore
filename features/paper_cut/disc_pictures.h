#pragma once
// Pictures of the player's own GameCube disc in the place of this game's textures.
#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "hd/hd_core.h"

namespace nn {
namespace gfx {
class ResTexture;
}
}  // namespace nn
namespace pce {
namespace mods {
struct Picture;
}
}  // namespace pce

namespace linked {

/** The disc's picture with this name (hd::keyName) among its files of pictures. Any thread. */
bool GetDiscPicture(const std::string& key, hd::Image* image);
/** Picture `index` of a file of pictures. */
bool GetDiscPicture(const std::string& path, int index, hd::Image* image);

/**
 * Makes a picture for a texture. `own` reads the game's own picture of it, false when it can't be read. False: the game's own
 * stays. Any thread.
 */
typedef bool (*DiscMaker)(const std::string& file, const std::string& texture, const std::function<bool(hd::Image*)>& own, hd::Image* made);
/** `isOn` says whether this part is wanted now; when any part's answer changes, the loaded textures follow. A global object. */
struct DiscPart {
    DiscPart(bool (*isOn)(), DiscMaker make);
};

/** "HD textures" (own_hd.cpp), for a texture that has no picture of the disc's. */
int GetHdScale();  // 0: off, else 2 or 4
int GetHdWay();    // the choice itself: another one makes other pictures
bool MakeLarger(const std::string& file, const nn::gfx::ResTexture& texture, pce::mods::Picture* picture);

/** `picture` set into the frame of `own`: the same middle and size of what is seen. */
hd::Image FitInto(const hd::Image& own, const hd::Image& picture, bool isStretched);

}  // namespace linked
