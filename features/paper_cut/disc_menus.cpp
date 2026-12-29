// "Original menus" and "Original titles and signs": the speech balloons, the bars, the cursors, the counters' digits, the letters'
// pictures, the title's logo and the banner with a place's name as the GameCube disc has them. Which piece stands for which picture of this
// game's is Paper Cut's table for the remake's menus (hd/remake_ui_table.inc), read the other way round. Pieces with words painted into them
// (the Start menu's tabs) stay this game's: it writes the words itself, in the language that is chosen.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "disc_files.h"
#include "disc_pictures.h"
#include "hd/remake_icons.h"
#include "hd/remake_ui.h"
#include "port/remake_names.h"
#include "port/settings.h"

namespace linked {
namespace {

/** "ui/cmn/NAME.bfres.zst": NAME. */
std::string GetFileKey(const std::string& path) {
    const size_t from = path.rfind('/') + 1;
    return path.substr(from, path.find('.', from) - from);
}

bool IsTitle(const rtex::UiRow& row) { return strstr(row.what, "title logo") != nullptr || strcmp(row.what, "area name banner") == 0; }

bool IsUsed(const rtex::UiRow& row) {
    if (strncmp(row.tex, "Tab.", 4) == 0 || strstr(row.what, "Nintendo logo") != nullptr || strstr(row.what, "Systems logo") != nullptr) {
        return false;
    }
    switch (row.recipe) {
        case rtex::kUiBalloon:
        case rtex::kUiStretch:
        case rtex::kUiPill:
        case rtex::kUiNine:
        case rtex::kUiContain:
        case rtex::kUiCell:
            return true;
        case rtex::kUiPlate:
            return row.crop[2] > 0;
        default:
            return false;
    }
}

const rtex::UiRow* FindRow(const std::string& file, const std::string& texture, bool isTitle) {
    static const auto& s_Files = *[] {
        auto* const files = new std::map<std::string, std::vector<const rtex::UiRow*>>;
        int count = 0;
        const rtex::UiRow* const rows = rtex::uiTable(count);
        for (int i = 0; i < count; i++) {
            if (IsUsed(rows[i])) {
                (*files)[GetFileKey(rows[i].file)].push_back(&rows[i]);
            }
            if (strcmp(rows[i].what, "coin and Star Points plate") == 0) {
                // The table names only the coins' bar of this game, which has one of its own for the Star Points.
                static rtex::UiRow s_StarPoints = rows[i];
                s_StarPoints.tex = "Status_Base_Sp";
                s_StarPoints.crop[2] = 196;
                (*files)[GetFileKey(rows[i].file)].push_back(&s_StarPoints);
            }
        }
        return files;
    }();
    for (const auto& known : s_Files) {
        if (rtNameEq(known.first.c_str(), file.c_str()) == 0) {
            continue;
        }
        for (const rtex::UiRow* const row : known.second) {
            hd::Image picture;
            // (the first that this disc has: some stand for one of several of its pieces, or for another language's)
            if (IsTitle(*row) == isTitle && rtNameEq(row->tex, texture.c_str()) != 0 && GetDiscPicture(row->keys[0], &picture)) {
                return row;
            }
        }
    }
    return nullptr;
}

void Copy(const hd::Image& from, hd::Image* to, int left, int top, int height) {
    for (int y = 0; y < height; y++) {
        const int row = y * from.h / height;
        for (int x = 0; x < from.w && left + x < to->w; x++) {
            memcpy(&to->px[static_cast<size_t>((top + y) * to->w + left + x) * 4], &from.px[static_cast<size_t>(row * from.w + x) * 4], 4);
        }
    }
}

/**
 * A balloon as the GameCube game puts it together: a left and a right end, a top whose last row is drawn down over the
 * middle, a bottom.
 */
bool PutTogether(const rtex::UiRow& row, hd::Image* whole) {
    hd::Image pieces[4];
    for (int i = 0; i < 4; i++) {
        if (row.keys[i] == nullptr || !GetDiscPicture(row.keys[i], &pieces[i])) {
            return false;
        }
    }
    whole->resize(pieces[0].w + pieces[2].w + pieces[1].w, pieces[0].h);
    Copy(pieces[0], whole, 0, 0, pieces[0].h);
    Copy(pieces[1], whole, pieces[0].w + pieces[2].w, 0, pieces[1].h);
    Copy(pieces[2], whole, pieces[0].w, 0, pieces[2].h);
    hd::Image last;
    last.resize(pieces[2].w, 1);
    memcpy(last.px.data(), &pieces[2].px[static_cast<size_t>((pieces[2].h - 1) * pieces[2].w) * 4], static_cast<size_t>(pieces[2].w) * 4);
    Copy(last, whole, pieces[0].w, pieces[2].h, whole->h - pieces[3].h - pieces[2].h);
    Copy(pieces[3], whole, pieces[0].w, whole->h - pieces[3].h, pieces[3].h);
    return true;
}

/**
 * A balloon's tail: the disc has its face and, a little larger, the dark shape that is drawn behind it as its outline. Where the tail
 * comes out of the balloon there is no line. Its few steps of a slope are made a straight edge.
 */
bool MakeTail(const hd::Image& face, hd::Image* tail) {
    hd::Image outline;
    if (!GetDiscPicture("tex1_48x64_860fbd48e09a869d_14", &outline) || outline.w != face.w || outline.h != face.h) {
        return false;
    }
    int top = 0;
    const auto isEmpty = [&](int y) {
        for (int x = 0; x < face.w; x++) {
            if (face.px[static_cast<size_t>(y * face.w + x) * 4 + 3] > 128) {
                return false;
            }
        }
        return true;
    };
    while (top < face.h && isEmpty(top)) {
        top++;
    }
    const int FINE = 8, REACH = 10;
    // How much of the shape lies round a point says how far it is from the edge.
    const auto cover = [&](const hd::Image& shape, int x, int y) {
        int inside = 0, all = 0;
        for (int dy = -REACH; dy <= REACH; dy += 2) {
            for (int dx = -REACH; dx <= REACH; dx += 2) {
                const int px = (x + dx + FINE * face.w) / FINE - face.w, py = std::max((y + dy + FINE * face.h) / FINE - face.h, top);
                all++;
                inside += px >= 0 && px < face.w && py < face.h && shape.px[static_cast<size_t>(py * face.w + px) * 4 + 3] > 128;
            }
        }
        return std::clamp((static_cast<float>(inside) / static_cast<float>(all) - 0.5f) * 8.0f + 0.5f, 0.0f, 1.0f);
    };
    const auto getColour = [&](const hd::Image& shape) {
        const uint8_t* const point = &shape.px[static_cast<size_t>((top + 2) * face.w + face.w / 2 - 1) * 4];
        return std::vector<float>{static_cast<float>(point[0]), static_cast<float>(point[1]), static_cast<float>(point[2])};
    };
    const std::vector<float> light = getColour(face), dark = getColour(outline);
    tail->resize(face.w * FINE, (face.h - top) * FINE);
    for (int y = 0; y < tail->h; y++) {
        for (int x = 0; x < tail->w; x++) {
            const float isFace = cover(face, x, y + top * FINE), isAny = std::max(cover(outline, x, y + top * FINE), isFace);
            uint8_t* const out = &tail->px[static_cast<size_t>(y * tail->w + x) * 4];
            for (size_t c = 0; c < 3; c++) {
                out[c] = static_cast<uint8_t>(dark[c] + (light[c] - dark[c]) * isFace + 0.5f);
            }
            out[3] = static_cast<uint8_t>(isAny * 255.0f + 0.5f);
        }
    }
    return true;
}

hd::Image Mirror(const hd::Image& picture) {
    hd::Image turned = picture;
    for (int y = 0; y < picture.h; y++) {
        for (int x = 0; x < picture.w; x++) {
            memcpy(&turned.px[static_cast<size_t>(y * picture.w + x) * 4], &picture.px[static_cast<size_t>(y * picture.w + picture.w - 1 - x) * 4], 4);
        }
    }
    return turned;
}

struct Box {
    int left, top, right, bottom;
};
/** What is seen of a picture; with `isFirm` without the soft shadow round it. */
Box FindShape(const hd::Image& image, bool isFirm = false) {
    int least = 8;
    if (isFirm) {
        for (size_t i = 3; i < image.px.size(); i += 4) {
            least = std::max(least, image.px[i] / 2);
        }
    }
    Box box = {image.w, image.h, 0, 0};
    for (int y = 0; y < image.h; y++) {
        for (int x = 0; x < image.w; x++) {
            if (image.px[static_cast<size_t>(y * image.w + x) * 4 + 3] > least) {
                box = {std::min(box.left, x), std::min(box.top, y), std::max(box.right, x + 1), std::max(box.bottom, y + 1)};
            }
        }
    }
    return box;
}

/** A frame whose corners keep their shape while its sides are drawn out, into the shape of `own`. */
hd::Image FitFrame(const hd::Image& own, const hd::Image& picture, bool isFirm = false) {
    const Box from = FindShape(picture), to = FindShape(own, isFirm);
    hd::Image made;
    made.resize(own.w, own.h);
    std::fill(made.px.begin(), made.px.end(), static_cast<uint8_t>(0));
    const float width = static_cast<float>(from.right - from.left), height = static_cast<float>(from.bottom - from.top);
    const float toWidth = static_cast<float>(to.right - to.left), toHeight = static_cast<float>(to.bottom - to.top);
    if (width <= 0 || height <= 0 || toWidth <= 0 || toHeight <= 0) {
        return own;
    }
    const float scale = std::min(toWidth / width, toHeight / height), corner = std::min(width, height) / 2.0f - 1.0f;
    const auto place = [&](float at, float length, float fromLength) {
        const float end = corner * scale;
        return at < end ? at / scale : at > length - end ? fromLength - (length - at) / scale : corner + (at - end) * (fromLength - 2.0f * corner) / std::max(1.0f, length - 2.0f * end);
    };
    for (int y = to.top; y < to.bottom; y++) {
        const float v = static_cast<float>(from.top) + place(static_cast<float>(y - to.top) + 0.5f, toHeight, height) - 0.5f;
        for (int x = to.left; x < to.right; x++) {
            const float u = static_cast<float>(from.left) + place(static_cast<float>(x - to.left) + 0.5f, toWidth, width) - 0.5f;
            const int column = static_cast<int>(floorf(u)), row = static_cast<int>(floorf(v));
            float sum[4] = {}, all = 0;
            for (int k = 0; k < 4; k++) {
                const int cx = std::clamp(column + k % 2, 0, picture.w - 1), cy = std::clamp(row + k / 2, 0, picture.h - 1);
                const float weight = (k % 2 != 0 ? u - static_cast<float>(column) : 1.0f - u + static_cast<float>(column)) *
                                     (k / 2 != 0 ? v - static_cast<float>(row) : 1.0f - v + static_cast<float>(row));
                const uint8_t* const point = &picture.px[static_cast<size_t>(cy * picture.w + cx) * 4];
                const float seen = weight * static_cast<float>(point[3]);
                for (int c = 0; c < 3; c++) {
                    sum[c] += static_cast<float>(point[c]) * seen;
                }
                sum[3] += seen;
                all += weight;
            }
            uint8_t* const out = &made.px[static_cast<size_t>(y * made.w + x) * 4];
            for (int c = 0; c < 3; c++) {
                out[c] = static_cast<uint8_t>(sum[3] > 0 ? std::min(255.0f, sum[c] / sum[3] + 0.5f) : 0.0f);
            }
            out[3] = static_cast<uint8_t>(std::min(255.0f, sum[3] / std::max(all, 0.001f) + 0.5f));
        }
    }
    return made;
}

/** The mean colour of what is seen of a picture, and how far it is from grey (0 to 1). */
float GetColour(const hd::Image& image, float (&mean)[3]) {
    float all = 1.0f;
    std::fill(std::begin(mean), std::end(mean), 0.0f);
    for (size_t i = 0; i + 3 < image.px.size(); i += 4) {
        for (int c = 0; c < 3; c++) {
            mean[c] += static_cast<float>(image.px[i + static_cast<size_t>(c)]) * static_cast<float>(image.px[i + 3]);
        }
        all += static_cast<float>(image.px[i + 3]);
    }
    for (float& part : mean) {
        part /= all;
    }
    const float most = *std::max_element(std::begin(mean), std::end(mean)), least = *std::min_element(std::begin(mean), std::end(mean));
    return most > 1.0f ? (most - least) / most : 0.0f;
}

/**
 * Many pieces are grey shapes in one of the two games, which gives them their colour as it draws them. A grey one of the disc takes the
 * colour of this game's; false: this game's is the grey one, and a coloured one would be coloured twice.
 */
bool MatchColour(const hd::Image& own, hd::Image* picture) {
    const float GREY = 0.08f, COLOURED = 0.3f;
    float ownMean[3], mean[3];
    const float ownDepth = GetColour(own, ownMean), depth = GetColour(*picture, mean);
    if (ownDepth < GREY && depth > COLOURED) {
        return false;
    }
    if (ownDepth > COLOURED && depth < GREY) {
        const float light = std::max(1.0f, (mean[0] + mean[1] + mean[2]) / 3.0f);
        for (size_t i = 0; i + 3 < picture->px.size(); i += 4) {
            for (size_t c = 0; c < 3; c++) {
                picture->px[i + c] = static_cast<uint8_t>(std::min(255.0f, static_cast<float>(picture->px[i + c]) * ownMean[c] / light + 0.5f));
            }
        }
    }
    return true;
}

/**
 * This game paints an icon or a slash into some of its bars. They are laid over the disc's bar, `made`: what stands out in the table's
 * boxes from the bar's own colour at the box's right side, line by line.
 */
void KeepSigns(const rtex::UiRow& row, const hd::Image& own, hd::Image* made) {
    const float SAME = 40.0f, OTHER = 90.0f;  // (how far the three colours are apart in all; the bar's paper has a grain)
    for (const auto& box : row.paint) {
        const int left = std::clamp(box[0], 0, own.w), top = std::clamp(box[1], 0, own.h);
        const int right = std::clamp(box[2], left, own.w), bottom = std::clamp(box[3], top, own.h);
        if (right <= left || right >= own.w) {
            continue;
        }
        for (int y = top; y < bottom; y++) {
            const uint8_t* const bar = &own.px[static_cast<size_t>(y * own.w + right) * 4];
            for (int x = left; x < right; x++) {
                const uint8_t* const from = &own.px[static_cast<size_t>(y * own.w + x) * 4];
                uint8_t* const to = &made->px[static_cast<size_t>(y * own.w + x) * 4];
                const int apart = abs(from[0] - bar[0]) + abs(from[1] - bar[1]) + abs(from[2] - bar[2]);
                const float part = std::clamp((static_cast<float>(apart) - SAME) / (OTHER - SAME), 0.0f, 1.0f) * static_cast<float>(from[3]) / 255.0f;
                for (int c = 0; c < 3; c++) {
                    to[c] = static_cast<uint8_t>(static_cast<float>(from[c]) * part + static_cast<float>(to[c]) * (1.0f - part) + 0.5f);
                }
                to[3] = std::max(to[3], static_cast<uint8_t>(part * 255.0f));
            }
        }
    }
}

bool MakePart(bool isTitle, const std::string& file, const std::string& texture, const std::function<bool(hd::Image*)>& own, hd::Image* made) {
    const rtex::UiRow* const row = FindRow(file, texture, isTitle);
    hd::Image picture, frame;
    if (row == nullptr || !(row->recipe == rtex::kUiBalloon ? PutTogether(*row, &picture) : GetDiscPicture(row->keys[0], &picture)) || !own(&frame)) {
        return false;
    }
    // (the action command's plate: the disc has only a quarter of it, turned round as it is drawn)
    if (texture == "Command_Action" || !MatchColour(frame, &picture)) {
        return false;
    }
    if (row->flat == -1) {
        picture = Mirror(picture);
    }
    if (row->recipe == rtex::kUiPlate) {
        // Only a part of this game's picture: the icon at its end stays.
        const int left = std::clamp(row->crop[0], 0, frame.w - 1), top = std::clamp(row->crop[1], 0, frame.h - 1);
        const int right = std::clamp(row->crop[2], left + 1, frame.w), bottom = std::clamp(row->crop[3], top + 1, frame.h);
        const hd::Image part = FitFrame(hd::crop(frame, left, top, right - left, bottom - top), picture);
        *made = frame;
        for (int y = 0; y < part.h; y++) {
            memcpy(&made->px[static_cast<size_t>((top + y) * frame.w + left) * 4], &part.px[static_cast<size_t>(y * part.w) * 4], static_cast<size_t>(part.w) * 4);
        }
        KeepSigns(*row, frame, made);
        return true;
    }
    if (strcmp(row->what, "balloon tail") == 0) {
        hd::Image tail;
        if (!MakeTail(picture, &tail)) {
            return false;
        }
        *made = rtex::fitIcon(frame, tail, 1, true);
        return true;
    }
    const bool isFrame = row->recipe == rtex::kUiBalloon || row->recipe == rtex::kUiPill || row->recipe == rtex::kUiNine;
    *made = isFrame ? FitFrame(frame, picture, row->recipe != rtex::kUiBalloon) : FitInto(frame, picture, row->recipe != rtex::kUiContain && row->recipe != rtex::kUiCell);
    return true;
}

DiscPart s_Menus([] { return IsOriginal("disc_menus"); },
                 [](const std::string& file, const std::string& texture, const std::function<bool(hd::Image*)>& own, hd::Image* made) {
                     return MakePart(false, file, texture, own, made);
                 });
DiscPart s_Titles([] { return IsOriginal("disc_titles"); },
                  [](const std::string& file, const std::string& texture, const std::function<bool(hd::Image*)>& own, hd::Image* made) {
                      return MakePart(true, file, texture, own, made);
                  });

const bool s_IsAdded = [] {
    portSettingsDeclare("disc_menus", 1, 0, 1);
    portSettingsAddToggle("Graphics", "Original menus", "Speech balloons, windows, bars, cursors, counters and the letters' pictures. What has words painted into it stays this game's.",
                          0, "disc_menus", "gamecube original menus windows balloons hud cursor");
    portSettingsDeclare("disc_titles", 1, 0, 1);
    portSettingsAddToggle("Graphics", "Original titles and signs", "The title's logo and the banner with the name of a place.", 0, "disc_titles",
                          "gamecube original title logo place names banner");
    for (const char* const key : {"disc_menus", "disc_titles"}) {
        portSettingsSetShown(key, [] { return HasDisc() ? 1 : 0; });
    }
    portSettingsSetInsideOnly("Original menus", "Original look");
    portSettingsSetInsideOnly("Original titles and signs", "Original look");
    return true;
}();

}  // namespace
}  // namespace linked
