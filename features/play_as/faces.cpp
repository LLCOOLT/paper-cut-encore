// The heads are put together from the pieces of paper that the characters are made of, read from the player's own game: where each
// lies is how the character stands in the game. The heart and the coin beside them are the game's own too.
#include "faces.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../paper_cut/game_pictures.h"
#include "../play_as_anims/figure.h"
#include "../wardrobe/wardrobe.h"
#include "fs/manager.h"
#include "plate.h"
#include "port/gold_look.h"
#include "port/luigi.h"
#include "types.h"

namespace pce {
namespace faces {

struct Set {
    int pick = 0;
    wardrobe::Style style;
    png::Picture head;
    std::map<std::string, png::Picture> pictures;  // by "file/texture"
};

namespace {

using png::Picture;
typedef play_as_anims::Figure::Piece Piece;

const int SIZE = 360;  // the pictures are made larger than any of the game's, whose pixels become the average of a few

/** One of the pieces of the head, from the one farthest away to the nearest (figure.h). */
struct Head {
    const char* file;
    std::vector<Piece> pieces;
};
// (Peach's hair behind her is smaller than hers: only its beginning shows.)
const Head& GetPieces(int pick) {
    static const Head s_Heads[] = {
        {"LUG",
         {{"CapShadow", 0, -1.002f, 4.092f, 1.207f, -0.014f, -0.008f, -0.639f},
          {"Face.001", 0, -1.105f, 4.166f, 2.485f, 0.0f, 0.0f, -2.461f},
          {"EyeL.001", 0, -0.185f, 3.729f, 0.402f, 0.0f, 0.0f, -0.592f},
          {"EyeR.001", 0, -0.502f, 3.796f, 0.308f, 0.0f, 0.0f, -0.592f},
          {"Cap.001", 0, -1.042f, 4.682f, 2.366f, -0.028f, -0.019f, -1.585f},
          {"Ear", 0, 0.521f, 3.366f, 0.757f, 0.0f, 0.0f, -0.852f}}},
        {"PCH",
         {{"Hair_D.001", 0, -0.879f, 4.112f, 1.893f, 0.042f, 0.042f, -1.893f},
          {"Face.001", 0, -1.164f, 4.383f, 1.948f, 0.043f, 0.043f, -1.925f},
          {"Hair_B", 0, 0.003f, 3.714f, 0.58f, 0.013f, 0.017f, -0.789f},
          {"EarringL", 0, 0.199f, 3.388f, 0.58f, 0.013f, 0.013f, -0.58f},
          {"EyeL.001", 0, -0.355f, 3.716f, 0.485f, 0.011f, 0.015f, -0.689f},
          {"EyeR.001", 0, -0.798f, 3.718f, 0.485f, 0.011f, 0.015f, -0.689f},
          {"Mouth.002", 0, -0.53f, 3.294f, 0.441f, 0.01f, 0.01f, -0.441f},
          {"Hair_A.001", 0, -1.462f, 5.291f, 2.783f, 0.062f, 0.048f, -2.18f}}},
        {"KPA",
         {{"Hair.001", 0, -4.84f, 9.034f, 4.809f, 1.075f, 0.977f, -4.374f},
          {"EyebrowR.001", 0, -4.664f, 7.392f, 0.856f, -0.081f, -0.108f, -1.142f},
          {"Head.001", 0, -4.873f, 8.296f, 4.122f, 0.0f, 0.0f, -3.369f},
          {"Eye_B.001", 0, -3.696f, 6.988f, 1.039f, 0.0f, 0.0f, -1.147f},
          {"Eye_A.001", 0, -3.907f, 6.913f, 1.039f, 0.0f, 0.0f, -1.147f},
          {"EyebrowL.001", 0, -4.51f, 7.864f, 2.043f, 0.005f, 0.004f, -1.864f},
          {"Face_A.003", 0, -6.066f, 7.967f, 6.568f, -0.6f, -0.535f, -5.854f}}},
    };
    return s_Heads[pick - 1];
}

u8* At(Picture& picture, int x, int y) { return &picture.pixels[(static_cast<size_t>(y) * picture.width + x) * 4]; }
const u8* At(const Picture& picture, int x, int y) { return &picture.pixels[(static_cast<size_t>(y) * picture.width + x) * 4]; }

Picture MakeEmpty(int width, int height) {
    Picture picture;
    picture.width = width;
    picture.height = height;
    picture.pixels.assign(static_cast<size_t>(width) * height * 4, 0);
    return picture;
}

Picture FromImage(const hd::Image& image) {
    Picture picture = MakeEmpty(image.w, image.h);
    std::copy(image.px.begin(), image.px.end(), picture.pixels.begin());
    return picture;
}

/** Lays one pixel over another. */
void Over(u8* to, const u8* from, f32 share) {
    const f32 over = from[3] / 255.0f * share, under = to[3] / 255.0f * (1.0f - over), all = over + under;
    for (int c = 0; c < 3 && all > 0.0f; c++) {
        to[c] = static_cast<u8>((from[c] * over + to[c] * under) / all + 0.5f);
    }
    to[3] = static_cast<u8>(all * 255.0f + 0.5f);
}

/** What of a picture lies between two places on it, each pixel the average of what it covers. */
void Average(const Picture& from, f32 left, f32 top, f32 right, f32 bottom, u8* out) {
    const int x0 = std::clamp(static_cast<int>(floorf(left)), 0, from.width - 1), y0 = std::clamp(static_cast<int>(floorf(top)), 0, from.height - 1);
    const int x1 = std::clamp(static_cast<int>(ceilf(right)), x0 + 1, from.width), y1 = std::clamp(static_cast<int>(ceilf(bottom)), y0 + 1, from.height);
    f32 sum[4] = {}, all = 0.0f;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            const f32 share = std::max(std::min<f32>(right, x + 1) - std::max<f32>(left, x), 0.001f) *
                              std::max(std::min<f32>(bottom, y + 1) - std::max<f32>(top, y), 0.001f);
            const u8* const pixel = At(from, x, y);
            for (int c = 0; c < 3; c++) {
                sum[c] += pixel[c] * pixel[3] * share;
            }
            sum[3] += pixel[3] * share;
            all += share;
        }
    }
    for (int c = 0; c < 3; c++) {
        out[c] = sum[3] > 0.0f ? static_cast<u8>(sum[c] / sum[3] + 0.5f) : 0;
    }
    out[3] = static_cast<u8>(sum[3] / all + 0.5f);
}

/** A place on a picture, from 0 to 1 across and down. */
struct Box {
    f32 left, top, right, bottom;
};

/** Puts `from` over `to`, as large as there is room in the box, on its ground and in its middle. */
void Put(Picture* to, const Picture& from, const Box& box, bool isTurned) {
    const f32 left = box.left * to->width, right = box.right * to->width, top = box.top * to->height, bottom = box.bottom * to->height;
    const f32 scale = std::min((right - left) / from.width, (bottom - top) / from.height);
    const int width = static_cast<int>(from.width * scale), height = static_cast<int>(from.height * scale);
    const int x0 = static_cast<int>((left + right - width) * 0.5f), y0 = static_cast<int>(bottom) - height;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            if (x0 + x < 0 || y0 + y < 0 || x0 + x >= to->width || y0 + y >= to->height) {
                continue;
            }
            const int column = isTurned ? width - 1 - x : x;
            u8 pixel[4];
            Average(from, column / scale, y / scale, (column + 1) / scale, (y + 1) / scale, pixel);
            Over(At(*to, x0 + x, y0 + y), pixel, 1.0f);
        }
    }
}

/** The white edge of a sticker, `reach` pixels wide, and if wanted its shadow below. */
Picture AddEdge(const Picture& from, int reach, bool hasShadow) {
    Picture to = MakeEmpty(from.width, from.height);
    for (int y = 0; y < from.height; y++) {
        for (int x = 0; x < from.width; x++) {
            u8 most = 0;
            f32 shadow = 0.0f;
            for (int v = -reach; v <= reach; v++) {
                for (int u = -reach; u <= reach; u++) {
                    const int px = x + u, py = y + v;
                    if (u * u + v * v <= reach * reach && px >= 0 && py >= 0 && px < from.width && py < from.height) {
                        most = std::max(most, At(from, px, py)[3]);
                    }
                    const int sx = x + 2 * u, sy = y + 2 * v - 2 * reach;
                    if (hasShadow && sx >= 0 && sy >= 0 && sx < from.width && sy < from.height) {
                        shadow += At(from, sx, sy)[3];
                    }
                }
            }
            u8* const pixel = At(to, x, y);
            pixel[3] = static_cast<u8>(0.45f * shadow / static_cast<f32>((2 * reach + 1) * (2 * reach + 1)));
            const u8 edge[4] = {255, 255, 255, most};
            Over(pixel, edge, 1.0f);
            Over(pixel, At(from, x, y), 1.0f);
        }
    }
    return to;
}

/** The game's coin with the head on it as its artists drew Mario's: dark lines, and gold between them. */
Picture MakeCoin(const Picture& coin, const Picture& head) {
    Picture made = MakeEmpty(SIZE, SIZE), relief = MakeEmpty(SIZE, SIZE);
    Put(&made, coin, {0.0f, 0.0f, 1.0f, 1.0f}, false);
    Put(&relief, head, {0.17f, 0.14f, 0.83f, 0.84f}, true);
    // Two places beside Mario's head on it say how light its gold is above and below.
    u8 above[4], below[4];
    Average(coin, 0.44f * coin.width, 0.14f * coin.height, 0.5f * coin.width, 0.17f * coin.height, above);
    Average(coin, 0.44f * coin.width, 0.86f * coin.height, 0.5f * coin.width, 0.88f * coin.height, below);
    const f32 LINE[3] = {70.0f, 24.0f, 4.0f};
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            const f32 distance = hypotf(x + 0.5f - SIZE * 0.5f, y + 0.5f - SIZE * 0.5f) / (SIZE * 0.5f);
            if (distance >= 0.8f) {
                continue;
            }
            u8* const pixel = At(made, x, y);
            const u8* const over = At(relief, x, y);
            const f32 down = static_cast<f32>(y) / SIZE, light = (0.3f * over[0] + 0.6f * over[1] + 0.1f * over[2]) / 255.0f;
            const f32 part = std::clamp((light - 0.25f) / 0.12f, 0.0f, 1.0f), share = over[3] / 255.0f;
            for (int c = 0; c < 3; c++) {
                const f32 gold = above[c] + (below[c] - above[c]) * down;
                const f32 drawn = LINE[c] * (1.0f - part) + gold * (0.62f + 0.5f * light) * part;
                pixel[c] = static_cast<u8>(std::clamp(gold * (1.0f - share) + drawn * share, 0.0f, 255.0f));
            }
        }
    }
    return made;
}

/** Luigi's head without his neck, which none of the game's heads has: his chin is round, with a line. */
void CutNeck(Picture* head) {
    const f32 width = static_cast<f32>(head->width), height = static_cast<f32>(head->height);
    for (int y = 0; y < head->height; y++) {
        for (int x = 0; x < head->width; x++) {
            const f32 aside = (x - 0.64f * width) / (0.32f * width), chin = (0.915f - 0.065f * aside * aside) * height;
            u8* const pixel = At(*head, x, y);
            if (y > chin) {
                pixel[3] = 0;
            } else if (y > chin - 0.033f * height && pixel[3] > 128) {
                pixel[0] = 60, pixel[1] = 38, pixel[2] = 20;
            }
        }
    }
    while (head->height > 1 && std::none_of(head->pixels.end() - head->width * 4, head->pixels.end(), [i = 0](u8 value) mutable { return i++ % 4 == 3 && value > 25; })) {
        head->height--;
        head->pixels.resize(static_cast<size_t>(head->width) * head->height * 4);
    }
}

/** The letter on Luigi's cap turned round in its white field, since the heads look the other way than he does. */
void TurnLetter(Picture* cap) {
    const f32 x = 0.408f * cap->width, y = 0.343f * cap->height, reach = 0.125f * cap->width;
    const Picture before = *cap;
    for (int row = 0; row < cap->height; row++) {
        for (int column = 0; column < cap->width; column++) {
            const int other = static_cast<int>(2.0f * x) - column;
            if (hypotf(column - x, row - y) < reach && other >= 0 && other < cap->width) {
                memcpy(At(*cap, column, row), At(before, other, row), 4);
            }
        }
    }
}

bool Read(const std::string& file, const std::vector<std::string>& names, std::map<std::string, Picture>* out) {
    std::vector<hd::Image> images;
    if (!paper_cut::ReadPictures(file.c_str(), names, &images)) {
        return false;
    }
    for (size_t i = 0; i < names.size(); i++) {
        (*out)[names[i]] = FromImage(images[i]);
    }
    return true;
}

/** The head on the coin of the plate that a level's Badge Points come on (plate.h), in the browns and golds of Mario's. */
void MakePlate(Set* set) {
    std::map<std::string, Picture> pictures;
    const std::vector<std::string> names = {"PlateC", "LvUpPlateC_Bld1_MM", "LvUpPlateC_Bld2_MM"};
    if (!Read(std::string("/mobj/battle/") + plate::NAME, names, &pictures)) {
        return;
    }
    Picture& face = pictures[names[0]];
    const f32 size = static_cast<f32>(face.width);
    // Below the middle lies the coin's bare gold.
    u8 gold[4];
    memcpy(gold, At(face, face.width / 2, face.height * 3 / 4), 4);
    Picture head = MakeEmpty(face.width, face.height);
    Put(&head, set->head, {0.17f, 0.15f, 0.83f, 0.83f}, true);
    const f32 LINE[3] = {96.0f, 62.0f, 32.0f}, DARK[3] = {150.0f, 100.0f, 0.0f}, BRIGHT[3] = {255.0f, 230.0f, 168.0f};
    for (int y = 0; y < face.height; y++) {
        for (int x = 0; x < face.width; x++) {
            // (the coin's gleam and its shadow lie farther out)
            if (hypotf(x + 0.5f - plate::FACE_X * size, y + 0.5f - plate::FACE_Y * size) >= 0.4f * size) {
                continue;
            }
            u8* const pixel = At(face, x, y);
            const u8* const over = At(head, x, y);
            const f32 light = (0.3f * over[0] + 0.6f * over[1] + 0.1f * over[2]) / 255.0f, share = over[3] / 255.0f;
            const f32 part = std::clamp((light - 0.2f) / 0.1f, 0.0f, 1.0f), bright = std::clamp((light - 0.3f) / 0.5f, 0.0f, 1.0f);
            for (int c = 0; c < 3; c++) {
                const f32 drawn = LINE[c] + (DARK[c] + (BRIGHT[c] - DARK[c]) * bright - LINE[c]) * part;
                pixel[c] = static_cast<u8>(gold[c] + (drawn - gold[c]) * share);
            }
        }
    }
    // Light and shadow of the carved head go.
    for (int i = 1; i <= 2; i++) {
        Picture& light = pictures[names[i]];
        u8 even[4];
        memcpy(even, At(light, static_cast<int>(plate::LIGHT_X[0] * light.width), static_cast<int>(0.0273f * light.height)), 4);
        for (int y = 0; y < light.height; y++) {
            for (int x = 0; x < light.width; x++) {
                const f32 u = (x + 0.5f) / light.width, v = (y + 0.5f) / light.height;
                for (int side = 0; side < 2; side++) {
                    if (hypotf(u - plate::LIGHT_X[side], v - plate::LIGHT_Y[side]) < (plate::RADIUS + 0.1f) * plate::LIGHT_SCALE) {
                        memcpy(At(light, x, y), even, 4);
                    }
                }
            }
        }
    }
    for (const std::string& name : names) {
        set->pictures[std::string(plate::NAME) + "/" + name] = std::move(pictures[name]);
    }
}

bool MakeHead(int pick, const wardrobe::Style& style, Picture* out) {
    const Head& of = GetPieces(pick);
    std::vector<std::string> names;
    play_as_anims::Figure figure;
    for (const Piece& piece : of.pieces) {
        names.push_back(piece.texture);
        figure.pieces.push_back(piece);
    }
    std::map<std::string, Picture> parts;
    if (!Read(std::string("/character/pera/") + of.file, names, &parts)) {
        return false;
    }
    for (auto& [name, picture] : parts) {
        wardrobe::ChangePicture(of.file, style, name.c_str(), &picture);
        if (style.isGold) {
            portGoldPaint(picture.pixels, picture.width, picture.height);
        }
    }
    if (pick == PORT_PLAY_AS_LUIGI) {
        TurnLetter(&parts["Cap.001"]);
    }
    *out = play_as_anims::DrawFigure(figure, parts, SIZE);
    if (out->width <= 0) {
        return false;
    }
    if (pick == PORT_PLAY_AS_LUIGI) {
        CutNeck(out);
    }
    return true;
}

/** The picture that a card or a list has of somebody: the head with a white edge and a shadow. */
Picture MakeIcon(const Picture& head, const Box& box) {
    Picture icon = MakeEmpty(SIZE, SIZE);
    Put(&icon, head, box, true);
    return AddEdge(icon, 7, true);
}

bool MakeCards(Set* set) {
    for (int pick = PORT_PLAY_AS_LUIGI; pick <= PORT_PLAY_AS_BOWSER; pick++) {
        Picture head;
        if (!MakeHead(pick, {}, &head)) {
            return false;
        }
        set->pictures["SaveSlot/Icon_MAR.0" + std::to_string(6 + pick)] = MakeIcon(head, {0.15f, 0.17f, 0.85f, 0.82f});
    }
    return true;
}

bool Make(Set* set) {
    std::map<std::string, Picture> others;
    if (!MakeHead(set->pick, set->style, &set->head) ||
        !Read("cmn/Btn_Select_UseItemMAR", {"Common_Hp"}, &others) || !Read("menu/MainMenu_MAR", {"Common_Bp"}, &others)) {
        return false;
    }
    const Picture &heart = others["Common_Hp"], &head = set->head;
    Picture both = MakeEmpty(SIZE, SIZE);
    Put(&both, heart, {0.46f, 0.12f, 0.95f, 0.62f}, false);
    Put(&both, head, {0.05f, 0.17f, 0.8f, 0.93f}, true);
    set->pictures["Unit_Status/Icon_Hp.0"] = both;
    both = MakeEmpty(SIZE, SIZE);
    Put(&both, heart, {0.43f, 0.11f, 0.84f, 0.54f}, false);
    Put(&both, head, {0.08f, 0.16f, 0.7f, 0.82f}, true);
    both = AddEdge(both, 10, false);
    set->pictures["AC_SpSkill1_6_TargetIcon/SpSkill1_6_Icon.01"] = both;
    for (size_t i = 0; i < both.pixels.size(); i++) {  // the same one as it lights up
        both.pixels[i] = i % 4 != 3 ? static_cast<u8>(160 + both.pixels[i] * 3 / 8) : static_cast<u8>(both.pixels[i] * 7 / 10);
    }
    set->pictures["AC_SpSkill1_6_TargetIcon/SpSkill1_6_Icon_White.01"] = std::move(both);
    both = MakeEmpty(440, 340);
    Put(&both, heart, {0.36f, 0.08f, 0.96f, 0.84f}, false);
    Put(&both, head, {0.13f, 0.38f, 0.63f, 0.95f}, true);
    set->pictures["AC_SpSkill1_6_HealIcon/SpSkill1_6_HeartIcon.01"] = std::move(both);
    set->pictures["icon/Fullbody_MAR"] = MakeIcon(head, {0.13f, 0.12f, 0.87f, 0.85f});
    const Picture coin = MakeCoin(others["Common_Bp"], head);
    both = MakeEmpty(SIZE, SIZE);
    Put(&both, coin, {0.05f, 0.07f, 0.95f, 0.89f}, false);
    set->pictures["icon/Common_Bp_Item"] = AddEdge(both, 7, true);
    set->pictures["icon/Common_Bp"] = coin;
    set->pictures["MainMenu_MAR/Common_Bp"] = coin;
    MakePlate(set);
    return true;
}

std::mutex s_Mutex;
std::shared_ptr<const Set>& GetReady() {
    static std::shared_ptr<const Set>& s_Ready = *new std::shared_ptr<const Set>;
    return s_Ready;
}
std::shared_ptr<const Set>& GetReadyCards() {
    static std::shared_ptr<const Set>& s_Cards = *new std::shared_ptr<const Set>;
    return s_Cards;
}
struct Job {
    std::shared_ptr<Set> set;
    bool isMade = false;
    std::atomic<bool> isDone{false};
};

}  // namespace

void Take(int pick, const wardrobe::Style& style) {
    static std::shared_ptr<Job>& s_Job = *new std::shared_ptr<Job>;
    static int s_Failures = 0;
    if (s_Job != nullptr) {
        if (!s_Job->isDone) {
            return;
        }
        if (s_Job->isMade) {
            std::lock_guard<std::mutex> lock(s_Mutex);
            GetReady() = s_Job->set;
        } else if (++s_Failures == 3) {
            fprintf(stderr, "[faces] the pieces of the head can't be read: Mario's stay\n");
        }
        s_Job = nullptr;
    }
    const bool isOne = pick > PORT_PLAY_AS_MARIO && pick <= PORT_PLAY_AS_BOWSER;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        std::shared_ptr<const Set>& ready = GetReady();
        if (ready != nullptr && ready->pick != pick) {
            ready = nullptr;
        }
        if (!isOne || (ready != nullptr && ready->style == style)) {
            return;
        }
    }
    if (::fs::g_Manager == nullptr || s_Failures >= 3) {
        return;
    }
    s_Job = std::make_shared<Job>();
    s_Job->set = std::make_shared<Set>();
    s_Job->set->pick = pick;
    s_Job->set->style = style;
    std::thread([job = s_Job] {
        job->isMade = Make(job->set.get());
        job->isDone = true;
    }).detach();
}

void TakeCards() {
    static bool s_IsAsked = false;
    if (s_IsAsked || ::fs::g_Manager == nullptr) {
        return;
    }
    s_IsAsked = true;
    std::thread([] {
        const auto set = std::make_shared<Set>();
        if (MakeCards(set.get())) {
            std::lock_guard<std::mutex> lock(s_Mutex);
            GetReadyCards() = set;
        }
    }).detach();
}

std::shared_ptr<const Set> GetCards() {
    std::lock_guard<std::mutex> lock(s_Mutex);
    return GetReadyCards();
}

std::shared_ptr<const Set> Get() {
    std::lock_guard<std::mutex> lock(s_Mutex);
    return GetReady();
}

const Picture* Find(const Set* set, const char* file, const char* name) {
    if (set == nullptr || (strcmp(file, plate::NAME) == 0 && !plate::IsEven())) {
        return nullptr;
    }
    const auto found = set->pictures.find(std::string(file) + "/" + name);
    return found != set->pictures.end() ? &found->second : nullptr;
}

bool HasFaces(const char* file) {
    for (const char* one : {"Unit_Status", "AC_SpSkill1_6_TargetIcon", "AC_SpSkill1_6_HealIcon", "icon", "MainMenu_MAR", "SaveSlot", plate::NAME}) {
        if (strcmp(one, file) == 0) {
            return true;
        }
    }
    return false;
}

const Picture* GetHead(const Set* set) { return set != nullptr ? &set->head : nullptr; }

}  // namespace faces
}  // namespace pce
