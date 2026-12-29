#include "disc_pictures.h"

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>

#include "disc_files.h"
#include "framework/kit.h"
#include "hd/remake_icons.h"
#include "mods/pictures.h"
#include "wardrobe/png.h"
#include "nn/gfx/gfx_Texture.h"

namespace linked {
namespace {

/** A file of pictures of the disc. */
struct Sheet {
    std::vector<uint8_t> bytes;
    std::vector<hd::TplImage> images;
};
std::mutex& s_Lock = *new std::mutex;
std::map<std::string, std::shared_ptr<const Sheet>>& s_Sheets = *new std::map<std::string, std::shared_ptr<const Sheet>>;
std::map<std::string, std::pair<std::shared_ptr<const Sheet>, int>>& s_Keys = *new std::map<std::string, std::pair<std::shared_ptr<const Sheet>, int>>;
unsigned s_Generation = 0;

/** Under the lock. */
std::shared_ptr<const Sheet> ReadSheet(const std::string& path) {
    std::shared_ptr<const Sheet>& known = s_Sheets[path];
    if (known == nullptr) {
        auto sheet = std::make_shared<Sheet>();
        sheet->bytes = ReadDiscFile(path);
        sheet->images = hd::parseTpl(sheet->bytes.data(), sheet->bytes.size());
        known = std::move(sheet);
    }
    return known;
}

bool Decode(const Sheet& sheet, int index, hd::Image* image) {
    if (index < 0 || static_cast<size_t>(index) >= sheet.images.size()) {
        return false;
    }
    const hd::TplImage& one = sheet.images[static_cast<size_t>(index)];
    const size_t size = hd::gxBaseSize(one.w, one.h, one.format);
    return size != 0 && one.dataOffset + size <= sheet.bytes.size() &&
           hd::decodeGx(sheet.bytes.data() + one.dataOffset, size, one.w, one.h, one.format, *image);
}

/** Under the lock: another disc has other pictures. */
void Check() {
    const unsigned generation = GetDiscGeneration();
    if (generation == s_Generation) {
        return;
    }
    s_Generation = generation;
    s_Sheets.clear();
    s_Keys.clear();
    for (const std::string& path : ListDiscFiles("")) {
        const bool isWanted = path == "icon.tpl" || path == "mariost.tpl" || path.compare(0, 2, "f/") == 0 || path.compare(0, 7, "battle/") == 0 ||
                              path.compare(0, 2, "w/") == 0 || path.compare(0, 2, "e/") == 0;
        if (!isWanted || path.size() < 4 || path.compare(path.size() - 4, 4, ".tpl") != 0) {
            continue;
        }
        const std::shared_ptr<const Sheet> sheet = ReadSheet(path);
        for (size_t i = 0; i < sheet->images.size(); i++) {
            const hd::TplImage& one = sheet->images[i];
            const size_t size = hd::gxBaseSize(one.w, one.h, one.format);
            if (size == 0 || one.dataOffset + size > sheet->bytes.size()) {
                continue;
            }
            hd::Source source;
            source.w = one.w;
            source.h = one.h;
            source.format = one.format;
            source.hash = hd::hashTexels(sheet->bytes.data() + one.dataOffset, size);
            s_Keys.emplace(hd::keyName(source), std::make_pair(sheet, static_cast<int>(i)));
        }
    }
    fprintf(stderr, "[gc pictures] %d pictures on the disc\n", static_cast<int>(s_Keys.size()));
}

struct Part {
    bool (*isOn)();
    DiscMaker make;
    bool wasOn = false;
};
std::vector<Part>& GetParts() {
    static auto& s_Parts = *new std::vector<Part>;
    return s_Parts;
}

/** PCE_DISC_PICTURES=FOLDER, for tests: this game's picture and the one that is shown instead, as NUMBER_own.png and NUMBER_made.png. */
void Dump(const std::string& file, const std::string& texture, const std::function<bool(hd::Image*)>& own, const hd::Image& made) {
    static const char* const s_Folder = getenv("PCE_DISC_PICTURES");
    static std::atomic<int> s_Count{0};
    if (s_Folder == nullptr) {
        return;
    }
    const std::string name = std::string(s_Folder) + "/" + std::to_string(++s_Count);
    hd::Image before;
    pce::png::Picture picture;
    if (own(&before)) {
        picture = {before.w, before.h, std::vector<uint8_t>(before.px.begin(), before.px.end())};
        pce::png::Write(name + "_own.png", picture);
    }
    picture = {made.w, made.h, std::vector<uint8_t>(made.px.begin(), made.px.end())};
    pce::png::Write(name + "_made.png", picture);
    fprintf(stderr, "[gc pictures] %s: %s/%s\n", name.c_str(), file.c_str(), texture.c_str());
}

bool MakePicture(const std::string& file, const nn::gfx::ResTexture& texture, pce::mods::Picture* picture) {
    for (const Part& part : GetParts()) {
        if (!part.isOn()) {
            continue;
        }
        hd::Image made;
        const auto own = [&texture](hd::Image* image) { return pce::mods::ReadTexture(texture, &image->px, &image->w, &image->h); };
        if (part.make(file, texture.GetName(), own, &made) && made.w > 0 && made.h > 0) {
            Dump(file, texture.GetName(), own, made);
            *picture = pce::mods::MakePlainPicture(std::move(made.px), made.w, made.h, texture);
            return true;
        }
    }
    return GetHdScale() != 0 && MakeLarger(file, texture, picture);
}

const bool s_IsAdded = (pce::mods::AddPictureSource(MakePicture), true);

pce::features::EachFrame s_Frame([] {
    static unsigned s_LastDisc = GetDiscGeneration();
    bool isChanged = GetDiscGeneration() != s_LastDisc;
    s_LastDisc = GetDiscGeneration();
    for (Part& part : GetParts()) {
        const bool isOn = part.isOn();
        isChanged = isChanged || isOn != part.wasOn;
        part.wasOn = isOn;
    }
    static int s_WasHd = 0;
    isChanged = isChanged || GetHdWay() != s_WasHd;
    s_WasHd = GetHdWay();
    if (isChanged) {
        pce::mods::AskSourcesAgain();
    }
});

}  // namespace

bool GetDiscPicture(const std::string& key, hd::Image* image) {
    std::pair<std::shared_ptr<const Sheet>, int> found;
    {
        const std::lock_guard<std::mutex> lock(s_Lock);
        Check();
        const auto it = s_Keys.find(key);
        if (it == s_Keys.end()) {
            return false;
        }
        found = it->second;
    }
    return Decode(*found.first, found.second, image);
}

bool GetDiscPicture(const std::string& path, int index, hd::Image* image) {
    std::shared_ptr<const Sheet> sheet;
    {
        const std::lock_guard<std::mutex> lock(s_Lock);
        Check();
        sheet = ReadSheet(path);
    }
    return Decode(*sheet, index, image);
}

DiscPart::DiscPart(bool (*isOn)(), DiscMaker make) { GetParts().push_back({isOn, make}); }

hd::Image FitInto(const hd::Image& own, const hd::Image& picture, bool isStretched) {
    // Its few points made smooth first, as they were on a television: this game shows them several times as large.
    const int most = std::max(picture.w, picture.h);
    const hd::Image fine = most <= 256 ? hd::classicUp(picture, most <= 64 ? 4 : 2, false) : picture;
    return rtex::fitIcon(own, fine, 1, isStretched);
}

}  // namespace linked
