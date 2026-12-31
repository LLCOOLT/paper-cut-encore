// The launcher's own pictures out of the player's files: Mario and his partners on its stage, the menus' hand, their window and
// a button's shape. As with Paper Cut's (its recipes launcher_cast and launcher_ui), they lie in the user's folder. They are
// made as soon as the launcher knows a copy of the game, before the game has ever run: the launcher draws shapes of its own
// without them, and nobody stands on its stage.
#include "launcher_art.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "game_pictures.h"
#include "hd/remake_tex.h"
#include "wardrobe/png.h"

namespace {

namespace stdfs = std::filesystem;
using namespace pce;

/** The part of a picture; what lies outside of it is empty. */
hd::Image Crop(const hd::Image& from, int left, int top, int width, int height) {
    hd::Image part;
    part.resize(width, height);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const int fromX = x + left, fromY = y + top;
            if (fromX >= 0 && fromY >= 0 && fromX < from.w && fromY < from.h) {
                memcpy(&part.px[(static_cast<size_t>(y) * width + x) * 4], &from.px[(static_cast<size_t>(fromY) * from.w + fromX) * 4], 4);
            }
        }
    }
    return part;
}

/** Smaller or as large, each pixel the mean of those it stands for. */
hd::Image Shrink(const hd::Image& from, int width, int height) {
    hd::Image small;
    small.resize(width, height);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const int left = x * from.w / width, right = std::max(left + 1, (x + 1) * from.w / width);
            const int top = y * from.h / height, bottom = std::max(top + 1, (y + 1) * from.h / height);
            float sum[4] = {};
            for (int fromY = top; fromY < bottom; fromY++) {
                for (int fromX = left; fromX < right; fromX++) {
                    const auto* const pixel = &from.px[(static_cast<size_t>(fromY) * from.w + fromX) * 4];
                    for (int i = 0; i < 3; i++) {
                        sum[i] += static_cast<float>(pixel[i]) * pixel[3];
                    }
                    sum[3] += pixel[3];
                }
            }
            auto* const pixel = &small.px[(static_cast<size_t>(y) * width + x) * 4];
            for (int i = 0; i < 3; i++) {
                pixel[i] = static_cast<uint8_t>(sum[3] > 0.0f ? sum[i] / sum[3] + 0.5f : 0.0f);
            }
            pixel[3] = static_cast<uint8_t>(sum[3] / static_cast<float>((right - left) * (bottom - top)) + 0.5f);
        }
    }
    return small;
}

/** Without the empty rows and columns round it: `least` is the alpha that counts as something. */
hd::Image Trim(const hd::Image& from, int least) {
    int left = from.w, top = from.h, right = 0, bottom = 0;
    for (int y = 0; y < from.h; y++) {
        for (int x = 0; x < from.w; x++) {
            if (from.px[(static_cast<size_t>(y) * from.w + x) * 4 + 3] >= least) {
                left = std::min(left, x);
                right = std::max(right, x + 1);
                top = std::min(top, y);
                bottom = std::max(bottom, y + 1);
            }
        }
    }
    return right > left ? Crop(from, left, top, right - left, bottom - top) : from;
}

/** The game's grey paper as white as the launcher takes it, which gives it its colour. */
hd::Image MakeWhite(hd::Image paper) {
    const size_t middle = (static_cast<size_t>(paper.h / 2) * paper.w + paper.w / 2) * 4;
    const int brightest = std::max<int>({paper.px[middle], paper.px[middle + 1], paper.px[middle + 2], 128});
    for (size_t i = 0; i < paper.px.size(); i++) {
        if (i % 4 != 3) {
            paper.px[i] = static_cast<uint8_t>(std::min(255, paper.px[i] * 252 / brightest));
        }
    }
    return paper;
}

/** The hand in the middle of a square, as the launcher takes it. */
hd::Image MakeHand(const hd::Image& whole) {
    const hd::Image hand = Trim(whole, 128);
    const int size = std::max(hand.w, hand.h);
    return Crop(hand, (hand.w - size) / 2, (hand.h - size) / 2, size, size);
}

/** The window's corners and edges, 24 pixels each, round a middle as large. */
hd::Image MakePanel(const hd::Image& whole) {
    const hd::Image window = Trim(whole, 200);  // (its shadow is the launcher's to draw)
    const int PART = 24, SIZE = PART * 3;
    const int part = paper_cut::WINDOW_CORNER;
    hd::Image panel;
    panel.resize(SIZE, SIZE);
    for (int row = 0; row < 3; row++) {
        for (int column = 0; column < 3; column++) {
            const int x = column == 0 ? 0 : column == 1 ? (window.w - part) / 2 : window.w - part;
            const int y = row == 0 ? 0 : row == 1 ? (window.h - part) / 2 : window.h - part;
            const hd::Image piece = Shrink(Crop(window, x, y, part, part), PART, PART);
            for (int line = 0; line < PART; line++) {
                memcpy(&panel.px[(static_cast<size_t>(row * PART + line) * SIZE + column * PART) * 4], &piece.px[static_cast<size_t>(line) * PART * 4], PART * 4);
            }
        }
    }
    return MakeWhite(std::move(panel));
}

/** White in the shape of the picture: the launcher gives it its colour. */
hd::Image MakeLabel(const hd::Image& whole) {
    hd::Image button = Trim(whole, 128);
    for (size_t i = 0; i + 3 < button.px.size(); i += 4) {
        memset(&button.px[i], 255, 3);
        button.px[i + 3] = button.px[i + 3] >= 128 ? 255 : static_cast<uint8_t>(button.px[i + 3] * 2);
    }
    return button;
}

struct Job {
    std::string name;
    hd::Image image;
};

/** The pictures of the player's files by their names: one file, read once and asked for several. */
class PictureFile {
public:
    PictureFile(files::RomFiles& game, const char* path) {
        if (!paper_cut::ReadUnpacked(game, path, &m_Bytes)) {
            return;
        }
        for (const size_t at : rtex::findBntx(m_Bytes.data(), m_Bytes.size())) {
            rtex::Bntx set;
            std::string error;
            if (rtex::parseBntx(m_Bytes.data() + at, m_Bytes.size() - at, set, error)) {
                m_Sets.push_back(std::move(set));
            }
        }
    }

    bool Read(const char* name, hd::Image* image) const {
        for (const rtex::Bntx& set : m_Sets) {
            for (const rtex::Texture& texture : set.textures) {
                if (texture.name == name) {
                    std::string error;
                    return rtex::decodeTexture(set, texture, *image, error);
                }
            }
        }
        return false;
    }

private:
    std::vector<uint8_t> m_Bytes;
    std::vector<rtex::Bntx> m_Sets;
};

}  // namespace

namespace pce {
namespace paper_cut {

bool ReadUnpacked(files::RomFiles& game, const std::string& path, std::vector<uint8_t>* bytes) {
    std::vector<uint8_t> packed;
    if (!game.Read(path, &packed) || !rtex::unzstd(packed.data(), packed.size(), *bytes)) {
        return false;
    }
    rtex::namesSeen(bytes->data(), bytes->size());
    return true;
}

bool MakeLauncherPictures(const std::string& user, files::RomFiles& game) {
    static std::mutex s_Mutex;  // (a copy can be read on a thread while the launcher reads another one)
    const std::lock_guard<std::mutex> lock(s_Mutex);
    const stdfs::path folder = stdfs::u8path(user) / "art_cache" / PORT_GAME_ID / "art" / "launcher";
    std::error_code error;
    if (stdfs::exists(folder / "ui" / "label.png", error)) {
        return true;
    }
    const auto start = std::chrono::steady_clock::now();
    // The game's own icons of the eight (its table of icons, s_UIIconData, has these for the battle's menu).
    static const std::pair<const char*, const char*> CAST[] = {
        {"mario", "Fullbody_MAR"},    {"goombella", "Fullbody_KURS"}, {"koops", "Fullbody_NOKT"},  {"bobbery", "Fullbody_BOMB"},
        {"yoshi", "Fullbody_YOSB01"}, {"flurrie", "Fullbody_CLDA"},   {"vivian", "Fullbody_VVA"}, {"mowz", "Fullbody_TYUR"}};
    std::vector<Job> jobs;
    {
        const PictureFile icons(game, "ui/icon/icon.bntx.zst");
        for (const auto& [name, texture] : CAST) {
            Job job = {name, {}};
            if (icons.Read(texture, &job.image)) {
                jobs.push_back(std::move(job));
            }
        }
    }
    hd::Image picture;
    if (PictureFile(game, "ui/cmn/Cursor_Finger1.bfres.zst").Read("Cursor_Finger1", &picture)) {
        jobs.push_back({"ui/cursor", MakeHand(picture)});
    }
    if (PictureFile(game, "ui/cmn/Wdw_Explain.bfres.zst").Read("Wdw_Base", &picture)) {
        jobs.push_back({"ui/panel", MakePanel(picture)});
        jobs.push_back({"ui/strip", MakeWhite(Crop(picture, picture.w / 2 - 64, picture.h / 2 - 20, 128, 40))});
    }
    // The last one is written last, so that a set which was broken off is made again.
    if (PictureFile(game, "ui/cmn/Btn_Select_Talk.bfres.zst").Read("Btn_Select_L_Default.0", &picture)) {
        jobs.push_back({"ui/label", MakeLabel(picture)});
    }
    stdfs::create_directories(folder / "ui", error);
    size_t count = 0;
    for (const Job& job : jobs) {
        const png::Picture written = {job.image.w, job.image.h, std::vector<uint8_t>(job.image.px.begin(), job.image.px.end())};
        count += png::Write(folder / (job.name + ".png"), written) ? 1 : 0;
    }
    const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    fprintf(stderr, "[launcher art] %d of 12 pictures written in %d ms\n", static_cast<int>(count), static_cast<int>(time.count()));
    return count > 0;
}

}  // namespace paper_cut
}  // namespace pce
