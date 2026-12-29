// "Original Tattle pictures": the Tattle Log and the Tattle card show each enemy as the GameCube game does, its own figure standing
// still. The disc has no pictures of them: the figures are posed and drawn once, a few in every second after the start, and then
// take the places of this game's pictures. Which picture is whose: hd/remake_tattle_table.inc.
#include <stdlib.h>

#include <map>
#include <mutex>

#include "disc_files.h"
#include "disc_pictures.h"
#include "framework/kit.h"
#include "hd/remake_icons.h"
#include "linked_figure.h"
#include "port/settings.h"

namespace linked {
namespace {

const struct {
    int number;
    const char* label;
    const char* file;
    const char* stand;
} ENEMIES[] = {
#include "disc_enemies.inc"
};

std::mutex& s_Lock = *new std::mutex;
std::map<int, hd::Image>& s_Images = *new std::map<int, hd::Image>;  // by this game's number of the picture
int s_Next = 0;  // the row of the table that is drawn next
unsigned s_Disc = 0;
bool s_IsDone = false;

/** Draws the figure of one row; false: it is still being read. */
bool DrawNext(const rtex::TattleRow& row) {
    for (const auto& enemy : ENEMIES) {
        if (enemy.number != row.kind || s_Images.count(row.picture) != 0) {
            continue;
        }
        Figure& figure = Figure::GetDisc(enemy.file);
        static int s_Waits = 0;
        if (!figure.IsReady() && ++s_Waits < 60) {
            return false;
        }
        s_Waits = 0;
        const int motion = figure.FindAnim(enemy.stand);
        float pixel = 0.0f;
        const std::shared_ptr<const SpriteImage> drawn = figure.GetImage(motion, 0.0f, View(), &pixel);
        if (drawn != nullptr) {
            hd::Image image;
            image.w = drawn->width;
            image.h = drawn->height;
            image.px = drawn->rgba;
            const std::lock_guard<std::mutex> lock(s_Lock);
            s_Images[row.picture] = std::move(image);
        } else {
            fprintf(stderr, "[gc tattle] no figure for picture %d (%s, %s)\n", row.picture, enemy.file, enemy.stand);
        }
        figure.Release();  // (all of them at once would be some hundred megabytes)
    }
    return true;
}

pce::features::EachFrame s_Frame([] {
    if (!IsOriginal("disc_tattle")) {
        return;
    }
    if (s_Disc != GetDiscGeneration()) {
        s_Disc = GetDiscGeneration();
        s_Next = 0;
        s_IsDone = false;
        const std::lock_guard<std::mutex> lock(s_Lock);
        s_Images.clear();
    }
    int count = 0;
    const rtex::TattleRow* const rows = rtex::tattleTable(count);
    if (s_Next < count && DrawNext(rows[s_Next]) && ++s_Next == count) {
        fprintf(stderr, "[gc tattle] %d pictures drawn\n", static_cast<int>(s_Images.size()));
        s_IsDone = true;
    }
});

bool Make(const std::string& file, const std::string& texture, const std::function<bool(hd::Image*)>& own, hd::Image* made) {
    if (file != "monosiri") {
        return false;
    }
    hd::Image picture, frame;
    {
        const std::lock_guard<std::mutex> lock(s_Lock);
        const auto found = s_Images.find(atoi(texture.c_str()));
        if (found == s_Images.end()) {
            return false;
        }
        picture = found->second;
    }
    if (!own(&frame)) {
        return false;
    }
    *made = rtex::fitIcon(frame, picture, 1, false);
    return true;
}

DiscPart s_Part([] { return s_IsDone && IsOriginal("disc_tattle"); }, Make);

const bool s_IsAdded = [] {
    portSettingsDeclare("disc_tattle", 1, 0, 1);
    portSettingsAddToggle("Graphics", "Original Tattle pictures", "The Tattle Log and the Tattle card show the enemies as the GameCube game does.", 0,
                          "disc_tattle", "gamecube original tattle log pictures enemies");
    portSettingsSetShown("disc_tattle", [] { return HasDisc() ? 1 : 0; });
    portSettingsSetInsideOnly("Original Tattle pictures", "Original look");
    return true;
}();

}  // namespace
}  // namespace linked
