// The rooms' small pictures for fast travel's map (Paper Cut's room_thumbs_aurora.c): one is taken on a quiet frame of the first visit to
// a room and kept in the save folder as thumbs/ROOM.png, for all files.
#include <new>
#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include "framework/kit.h"
#include "framework/mode.h"
#include "pce/gfx.h"
#include "photo_jobs/pictures.h"
#include "port/labs.h"
#include "port/replay.h"
#include "port/ui_kit.h"
#include "room_map.h"
#include "travel.h"
#include "wardrobe/png.h"

namespace pce {
namespace travel {
namespace {

const char FOLDER[] = "thumbs";
const int WIDTH = 384, HEIGHT = 216;
/** So long Mario has walked about before: the room has faded in, and no window, notice or name of the place is left. */
const int QUIET = 240;

/** Makes the screen's picture small, the middle of all the places that fall on each. */
void MakeSmallWhole(const gfx::Picture& large, const std::string& to) {
    png::Picture small;
    std::error_code error;
    if (large.width >= WIDTH && large.height >= HEIGHT) {
        small.width = WIDTH;
        small.height = HEIGHT;
        small.pixels.resize(static_cast<size_t>(WIDTH) * HEIGHT * 4);
        for (int y = 0; y < HEIGHT; y++) {
            for (int x = 0; x < WIDTH; x++) {
                const int left = x * large.width / WIDTH, right = (x + 1) * large.width / WIDTH;
                const int top = y * large.height / HEIGHT, bottom = (y + 1) * large.height / HEIGHT;
                u32 sum[4] = {}, count = 0;
                for (int row = top; row < bottom; row++) {
                    for (int column = left; column < right; column++, count++) {
                        const uint8_t* const place = &large.pixels[(static_cast<size_t>(row) * large.width + column) * 4];
                        for (int c = 0; c < 4; c++) {
                            sum[c] += place[c];
                        }
                    }
                }
                for (int c = 0; c < 4; c++) {
                    small.pixels[(static_cast<size_t>(y) * WIDTH + x) * 4 + c] = static_cast<uint8_t>(c == 3 ? 255 : sum[c] / count);
                }
            }
        }
        // Under another name first: a page may ask for it at any moment.
        const std::filesystem::path unready = std::filesystem::u8path(to + ".new");
        if (png::Write(unready, small)) {
            std::filesystem::rename(unready, std::filesystem::u8path(to), error);
        }
    }
}

/** On a thread of its own, where nobody else would catch it: without memory the room has no picture this time. */
void MakeSmall(const gfx::Picture& large, const std::string& to) {
    try {
        MakeSmallWhole(large, to);
    } catch (const std::bad_alloc&) {
        fprintf(stderr, "[travel] no memory for the picture of a room\n");
    }
}

std::string GetPath(const std::string& room) { return photo_jobs::GetFolder(FOLDER) + "/" + room + ".png"; }

bool IsThere(const std::string& path) {
    std::error_code error;
    return std::filesystem::exists(std::filesystem::u8path(path), error);
}

features::EachFrame s_Frame([] {
    static int s_Quiet = 0;
    static std::set<std::string> s_Done;  // rooms that have one, or whose picture couldn't be taken
    static std::string s_Room;
    if (portLabOn("ftravel_previews") == 0 || !features::IsInGame() || !features::IsFieldFree() || features::IsModeOn() ||
        features::IsPageOpen() || portReplayActive() != 0 || !IsKnownTown(GetRoom()) ||
        portUiNoticeCovers(-10000.0f, -10000.0f, 10000.0f, 10000.0f, nullptr) != 0) {  // (a notice anywhere in the picture)
        s_Quiet = 0;
        return;
    }
    if (GetRoom() != s_Room) {
        s_Room = GetRoom();
        s_Quiet = 0;
    }
    if (++s_Quiet < QUIET || !s_Done.insert(s_Room).second || IsThere(GetPath(s_Room))) {
        return;
    }
    gfx::Picture screen;
    if (gfx::CaptureScreen(&screen)) {
        std::thread(MakeSmall, std::move(screen), GetPath(s_Room)).detach();
    }
});

}  // namespace

std::string GetThumb(const std::string& room) {
    const std::string path = portLabOn("ftravel_previews") != 0 ? GetPath(room) : "";
    return !path.empty() && IsThere(path) ? path : "";
}

}  // namespace travel
}  // namespace pce
