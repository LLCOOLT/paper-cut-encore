#include "linked_figure.h"

#include "disc_files.h"
#include "linked_time.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <thread>
#include <tuple>
#include <vector>

#include "port/anim_check.h"
#include "port/char_pack.h"
#include "port/linked_tex.h"
#include "port/spm.h"
#include "port/spm_stage.h"
#include "port/sticker_star.h"

namespace linked {
namespace {

/** A length of the GameCube game's in this one's: its Mario is 21.8 of them high, this game's about 4. */
const float LENGTH = 4.0f / 21.8f;
/** Pixels to such a length. */
const float FINE = 5.0f;
/** A new picture every so many frames: twenty in a second look smooth, and a loop is drawn only once. */
const float STEP = 3.0f;
const int MAX_TRIANGLES = 8000;
const int MAX_SIDE = 640;
const size_t MAX_PICTURES = 120;
// A plaza full of big bosses would fill a phone's memory with the pictures of all their movements: over ENOUGH bytes those that
// nobody has asked for in a while go, over TOO_MANY the oldest whoever they are. A model that nobody asks for goes as well.
#if defined(__ANDROID__) || defined(__APPLE__)
const size_t ENOUGH = 96u << 20, TOO_MANY = 224u << 20;
#else
const size_t ENOUGH = 256u << 20, TOO_MANY = 640u << 20;
#endif
const unsigned PICTURE_FRAMES = 15 * 60, MODEL_FRAMES = 60 * 60;

unsigned s_Frame = 0;
const size_t MAX_PACK_FILE = 32u << 20;

enum { NOT_ASKED, READING, READ, READY, MISSING };
enum { SUPER_PAPER_MARIO, STICKER_STAR, DISC, PACK };

bool IsLinked(int game) { return game == PACK || (game == SUPER_PAPER_MARIO ? portSpmLinked() != 0 : game == STICKER_STAR ? portSsOn() != 0 : HasDisc()); }
unsigned GetGeneration(int game) { return game == DISC ? GetDiscGeneration() : portLinkedTexGeneration(); }

struct Pixel {
    float r, g, b, a;
};

/** Where `at` (0..1 across the picture) is in it, by the way it goes on past its edge. */
float Wrap(float at, bool repeats, bool mirrors) {
    if (mirrors) {
        at = fabsf(at - 2.0f * floorf(at * 0.5f + 0.5f));
        return std::min(at, 1.0f);
    }
    return repeats ? at - floorf(at) : std::min(std::max(at, 0.0f), 1.0f);
}

Pixel Sample(const unsigned char* rgba, int width, int height, float u, float v, int wrap) {
    const bool repeatsU = (wrap & 1) != 0 && (wrap & 4) == 0, repeatsV = (wrap & 2) != 0 && (wrap & 8) == 0;
    const float x = Wrap(u, repeatsU, (wrap & 4) != 0) * width - 0.5f, y = Wrap(v, repeatsV, (wrap & 8) != 0) * height - 0.5f;
    const int left = static_cast<int>(floorf(x)), top = static_cast<int>(floorf(y));
    const float partX = x - left, partY = y - top;
    Pixel sum = {};
    for (int i = 0; i < 4; i++) {
        int px = left + (i & 1), py = top + (i >> 1);
        px = repeatsU ? (px + width) % width : std::min(std::max(px, 0), width - 1);
        py = repeatsV ? (py + height) % height : std::min(std::max(py, 0), height - 1);
        const unsigned char* const texel = rgba + (static_cast<size_t>(py) * width + px) * 4;
        // By how much each covers: a clear texel's colour is no colour.
        const float weight = ((i & 1) ? partX : 1.0f - partX) * ((i >> 1) ? partY : 1.0f - partY) * texel[3] / 255.0f;
        sum.r += texel[0] * weight;
        sum.g += texel[1] * weight;
        sum.b += texel[2] * weight;
        sum.a += weight;
    }
    if (sum.a > 0.0f) {
        sum.r /= sum.a;
        sum.g /= sum.a;
        sum.b /= sum.a;
    }
    return sum;
}

uint32_t Get32(const std::vector<uint8_t>& bytes, size_t at) {
    return at + 4 <= bytes.size() ? static_cast<uint32_t>(bytes[at]) << 24 | bytes[at + 1] << 16 | bytes[at + 2] << 8 | bytes[at + 3] : 0;
}
bool IsText(const std::vector<uint8_t>& bytes, size_t at, const std::string& text) {
    return at < bytes.size() && bytes.size() - at > text.size() && memcmp(&bytes[at], text.c_str(), text.size() + 1) == 0;
}

/**
 * Super Paper Mario's rooms put a picture of their own on its paper doors, which have only a test picture (32 by 32) themselves. Here it
 * is one of a room of the GameCube disc's: `dress` is "nok_01/nok_doa_02". False: that isn't there.
 */
bool DressDoor(PortSpmStageRaw* raw, const std::string& dress) {
    const std::string room = "m/" + dress.substr(0, dress.find('/')), name = dress.substr(dress.find('/') + 1);
    const std::vector<uint8_t> data = ReadDiscFile(room + "/d");
    // The file's tables stand behind its data, each with its place and its name.
    const size_t HEAD = 0x20, chunks = HEAD + Get32(data, 4) + Get32(data, 8) * 4, count = std::min<uint32_t>(Get32(data, 12), 64);
    const size_t names = chunks + count * 8 + Get32(data, 16) * 8;
    size_t table = 0;
    for (size_t i = 0; i < count; i++) {
        if (IsText(data, names + Get32(data, chunks + i * 8 + 4), "texture_table")) {
            table = HEAD + Get32(data, chunks + i * 8);
        }
    }
    const int all = table != 0 ? static_cast<int>(std::min<uint32_t>(Get32(data, table), PORT_SPM_STAGE_TEX_MAX)) : 0;
    int index = 0;
    while (index < all && !IsText(data, HEAD + Get32(data, table + 4 + index * 4), name)) {
        index++;
    }
    const std::vector<uint8_t> pictures = index < all ? ReadDiscFile(room + "/t") : std::vector<uint8_t>();
    if (pictures.empty()) {
        fprintf(stderr, "[gc figure] no %s in %s\n", name.c_str(), room.c_str());
        return false;
    }
    PortSpmStageRaw rooms = {};
    portSpmStageTextures(pictures.data(), pictures.size(), &rooms);
    bool isDressed = false;
    for (int i = 0; index < rooms.texCount && rooms.texRgba[index] != nullptr && i < raw->texCount; i++) {
        if (raw->texW[i] == 32 && raw->texH[i] == 32 && raw->texRgba[i] != nullptr) {
            const size_t size = static_cast<size_t>(rooms.texW[index]) * rooms.texH[index] * 4;
            free(raw->texRgba[i]);
            raw->texRgba[i] = static_cast<unsigned char*>(malloc(size));
            memcpy(raw->texRgba[i], rooms.texRgba[index], size);
            raw->texW[i] = rooms.texW[index], raw->texH[i] = rooms.texH[index];
            isDressed = true;
        }
    }
    portSpmStageRawFree(&rooms);
    return isDressed;
}

}  // namespace

struct Figure::State {
    std::string file;
    int game = SUPER_PAPER_MARIO;
    const PortRecipe* recipe = nullptr;
    std::atomic<int> state{NOT_ASKED};
    PortSpmStageRaw raw = {};
    PortSpmStageModel* model = nullptr;

    struct Known {
        std::shared_ptr<const SpriteImage> image;  // null: nothing is to be seen
        float pixel;
        std::shared_ptr<const Picture> picture;  // once it was asked for; `image` isn't kept beside it
        unsigned used;
        unsigned seen = 0;  // the frame
        size_t bytes = 0;
    };
    std::map<std::tuple<int, int, int, int, int, int>, Known> pictures;
    unsigned asked = 0;
    unsigned seen = 0;  // the frame in which somebody asked for the model
    unsigned packs = 0;  // the texture packs it was read with (portLinkedTexGeneration)

    /** On a thread of its own. */
    void Read() {
        bool isRead = false;
        if (game == SUPER_PAPER_MARIO) {
            const size_t at = file.find('@');  // ("OFF_doorL@nok_01/nok_doa_02": DressDoor)
            isRead = portSpmStageReadFile(file.substr(0, at).c_str(), &raw) != 0;
            if (isRead && at != std::string::npos && !DressDoor(&raw, file.substr(at + 1))) {
                portSpmStageRawFree(&raw);
                raw = {};
                isRead = false;
            }
        } else if (game == DISC || game == PACK) {
            isRead = ReadOwnForm();
        } else {
            uint8_t *made = nullptr, *texture = nullptr;
            uint32_t madeSize = 0, textureSize = 0;
            char why[160];
            if (portSsModelMake(file.c_str(), nullptr, file.c_str(), &made, &madeSize, &texture, &textureSize, why, sizeof(why)) != 0) {
                portSpmStageTextures(texture, textureSize, &raw);
                raw.model = made;
                raw.modelSize = madeSize;
                isRead = true;
            }
            free(texture);
        }
        state = isRead ? READ : MISSING;
    }

    /** A file of the disc, or of a character pack ("3/a/cutout": the pack's number first). */
    std::vector<uint8_t> ReadPart(const std::string& path) const {
        if (game == DISC) {
            return ReadDiscFile(path);
        }
        size_t size = 0;
        void* const data = portCharPackRead(atoi(file.c_str()), path.c_str(), MAX_PACK_FILE, &size);
        const std::vector<uint8_t> bytes(static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + (data != nullptr ? size : 0));
        free(data);
        return bytes;
    }

    /** The GameCube game's figures, and those of the packs made for it, are in the form that Super Paper Mario's are in. */
    bool ReadOwnForm() {
        std::vector<uint8_t> bytes = ReadPart(game == DISC ? "a/" + file : file.substr(file.find('/') + 1));
        char why[160] = "not on the disc";
        if (bytes.size() < 0x1b0 || !portAnimCheckModel(bytes.data(), static_cast<uint32_t>(bytes.size()), nullptr, nullptr, why, sizeof(why))) {
            fprintf(stderr, "[gc figure] %s: %s\n", file.c_str(), why);
            return false;
        }
        if (recipe != nullptr) {
            portAnimRecipeSetLoader([](const char* model, uint32_t* size) {
                const std::vector<uint8_t> other = ReadDiscFile("a/" + std::string(model));
                uint8_t* const kept = other.empty() ? nullptr : static_cast<uint8_t*>(malloc(other.size()));
                if (kept != nullptr) {
                    memcpy(kept, other.data(), other.size());
                    *size = static_cast<uint32_t>(other.size());
                }
                return kept;
            });
            uint8_t* made = nullptr;
            uint32_t size = 0;
            if (portAnimRecipeMake(bytes.data(), static_cast<uint32_t>(bytes.size()), recipe, file.c_str(), &made, &size, why, sizeof(why)) == 0) {
                fprintf(stderr, "[gc figure] %s with its new motions: %s\n", file.c_str(), why);
                return false;
            }
            bytes.assign(made, made + size);
            free(made);
            if (!portAnimCheckModel(bytes.data(), size, nullptr, nullptr, why, sizeof(why))) {
                fprintf(stderr, "[gc figure] %s as made: %s\n", file.c_str(), why);
                return false;
            }
            fprintf(stderr, "[gc figure] %s has %d new motions\n", file.c_str(), recipe->nAnims);
        }
        // The file names that of its pictures.
        const char* const name = reinterpret_cast<const char*>(bytes.data()) + 0x44;
        const std::string pictures = "a/" + std::string(name, strnlen(name, 63));
        std::vector<uint8_t> texture = ReadPart(pictures + "-");
        texture = texture.empty() ? ReadPart(pictures) : texture;
        portSpmStageTextures(texture.data(), texture.size(), &raw);
        raw.model = static_cast<unsigned char*>(malloc(bytes.size()));
        memcpy(raw.model, bytes.data(), bytes.size());
        raw.modelSize = bytes.size();
        return true;
    }

    std::shared_ptr<const SpriteImage> Draw(int anim, float frame, const View& view, float* pixel);
    Known* Find(int anim, float frame, const View& view);
};

std::vector<Figure*>& GetAll() {
    static auto& s_All = *new std::vector<Figure*>;
    return s_All;
}

Figure& Figure::Get(const std::string& file, int game) {
    static auto& s_Figures = *new std::map<std::string, std::unique_ptr<Figure>>;  // (never deleted: a thread may still read)
    std::unique_ptr<Figure>& figure = s_Figures[std::to_string(game) + "/" + file];
    if (figure == nullptr) {
        auto state = std::make_shared<State>();
        state->file = file;
        state->game = game;
        figure.reset(new Figure(std::move(state)));
        GetAll().push_back(figure.get());
    }
    return *figure;
}

Figure& Figure::GetSpm(const std::string& file) { return Get(file, SUPER_PAPER_MARIO); }
Figure& Figure::GetStickerStar(const std::string& file) { return Get(file, STICKER_STAR); }
Figure& Figure::GetDisc(const std::string& file) { return Get(file, DISC); }
Figure& Figure::GetMade(const PortRecipe& recipe) {
    static auto& s_Figures = *new std::map<const PortRecipe*, std::unique_ptr<Figure>>;
    std::unique_ptr<Figure>& figure = s_Figures[&recipe];
    if (figure == nullptr) {
        auto state = std::make_shared<State>();
        state->file = recipe.model;
        state->game = DISC;
        state->recipe = &recipe;
        figure.reset(new Figure(std::move(state)));
        GetAll().push_back(figure.get());
    }
    return *figure;
}
Figure& Figure::GetPack(int pack, const std::string& model) { return Get(std::to_string(pack) + "/a/" + model, PACK); }

bool Figure::IsReady() {
    State& state = *m_State;
    state.seen = s_Frame;
    const bool isLinked = IsLinked(state.game);
    if (!isLinked) {
        // Another disc may be linked next: a model that wasn't there is looked for again.
        int missing = MISSING;
        state.state.compare_exchange_strong(missing, NOT_ASKED);
        return false;
    }
    if (state.state == READY && state.packs != GetGeneration(state.game)) {
        Release();  // (other texture packs, or another disc: it is read anew)
    }
    if (state.state == NOT_ASKED) {
        state.state = READING;
        state.packs = GetGeneration(state.game);
        std::thread([kept = m_State] { kept->Read(); }).detach();
    }
    if (state.state == READ) {
        state.model = portSpmStageOpen(&state.raw, state.file.c_str());
        state.state = state.model != nullptr ? READY : MISSING;
        if (state.model == nullptr) {
            portSpmStageRawFree(&state.raw);
        }
    }
    return state.state == READY;
}

/** Once a second: lets go of what nobody looks at. */
void Figure::Tidy() {
    s_Frame++;
    if (s_Frame % 60 != 0) {
        return;
    }
    size_t bytes = 0;
    int models = 0;
    for (Figure* const figure : GetAll()) {
        State& state = *figure->m_State;
        if (state.state == READY && s_Frame - state.seen > MODEL_FRAMES) {
            fprintf(stderr, "[figures] %s goes, with %d pictures\n", state.file.c_str(), static_cast<int>(state.pictures.size()));
            figure->Release();
        }
        models += state.state == READY;
        for (const auto& picture : state.pictures) {
            bytes += picture.second.bytes;
        }
    }
    static size_t s_Told = 0;
    if (bytes / (64u << 20) != s_Told) {
        s_Told = bytes / (64u << 20);
        fprintf(stderr, "[figures] %d models, pictures of %d MB\n", models, static_cast<int>(bytes >> 20));
    }
    if (bytes <= ENOUGH) {
        return;
    }
    // The oldest first.
    std::vector<std::pair<unsigned, State*>> frames;
    for (Figure* const figure : GetAll()) {
        for (const auto& picture : figure->m_State->pictures) {
            frames.push_back({picture.second.seen, figure->m_State.get()});
        }
    }
    std::sort(frames.begin(), frames.end());
    frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
    for (const auto& frame : frames) {
        if (bytes <= ENOUGH || (bytes <= TOO_MANY && s_Frame - frame.first <= PICTURE_FRAMES)) {
            break;
        }
        auto& pictures = frame.second->pictures;
        for (auto it = pictures.begin(); it != pictures.end();) {
            if (it->second.seen == frame.first) {
                bytes -= it->second.bytes;
                it = pictures.erase(it);
            } else {
                ++it;
            }
        }
    }
}
AfterWorld s_Tidy(Figure::Tidy);

void Figure::Release() {
    State& state = *m_State;
    if (state.state != READY) {
        return;
    }
    portSpmStageClose(state.model);
    state.model = nullptr;
    portSpmStageRawFree(&state.raw);
    state.pictures.clear();
    state.state = NOT_ASKED;
}

int Figure::FindAnim(const char* name) { return IsReady() ? portSpmStageAnim(m_State->model, name) : -1; }
int Figure::GetAnimCount() { return IsReady() ? portSpmStageAnimCount(m_State->model) : 0; }
const char* Figure::GetAnimName(int anim) { return IsReady() ? portSpmStageAnimName(m_State->model, anim) : ""; }
float Figure::GetLength(int anim) { return IsReady() ? portSpmStageAnimEnd(m_State->model, anim) : 0.0f; }

void Figure::GetHeights(float* bottom, float* top) {
    float low[3] = {}, high[3] = {};
    if (IsReady()) {
        portSpmStageBounds(m_State->model, low, high);
    }
    *bottom = low[1];
    *top = high[1];
}

void Figure::GetHeights(int anim, float* bottom, float* top) {
    *bottom = *top = 0.0f;
    if (!IsReady() || anim < 0) {
        return;
    }
    static std::vector<PortSpmStageVtx> s_Corners(MAX_TRIANGLES * 3);
    static std::vector<int> s_Textures(MAX_TRIANGLES);
    const float plain[3][4] = {{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}};
    const int count = portSpmStageTris(m_State->model, anim, 0.0f, plain, s_Corners.data(), s_Textures.data(), MAX_TRIANGLES);
    for (int i = 0; i < count * 3; i++) {
        *bottom = i == 0 ? s_Corners[i].y : std::min(*bottom, s_Corners[i].y);
        *top = i == 0 ? s_Corners[i].y : std::max(*top, s_Corners[i].y);
    }
}

void Figure::GetCorners(int anim, std::vector<std::pair<float, float>>* corners) {
    corners->clear();
    if (!IsReady() || anim < 0) {
        return;
    }
    std::vector<PortSpmStageVtx> all(MAX_TRIANGLES * 3);
    std::vector<int> textures(MAX_TRIANGLES);
    const float plain[3][4] = {{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}};
    const int count = portSpmStageTris(m_State->model, anim, 0.0f, plain, all.data(), textures.data(), MAX_TRIANGLES);
    for (int i = 0; i < count * 3; i++) {
        corners->emplace_back(all[i].x, all[i].y);
    }
}

std::shared_ptr<const SpriteImage> Figure::State::Draw(int anim, float frame, const View& view, float* pixel) {
    static std::vector<PortSpmStageVtx> s_Corners(MAX_TRIANGLES * 3);
    static std::vector<int> s_Textures(MAX_TRIANGLES);
    static std::vector<unsigned char> s_Wraps(MAX_TRIANGLES);
    const float turn = view.turn * 0.017453292f, tip = view.tip * 0.017453292f;
    const float ct = cosf(turn), st = sinf(turn), cp = cosf(tip), sp = sinf(tip);
    // Turned, then tipped; the picture's rows go down.
    const float place[3][4] = {
        {FINE * ct, 0.0f, FINE * st, 0.0f},
        {-FINE * sp * st, -FINE * cp, FINE * sp * ct, 0.0f},
        {-FINE * cp * st, FINE * sp, FINE * cp * ct, 0.0f},
    };
    portSpmStageWraps(model, s_Wraps.data());
    const int count = portSpmStageTris(model, anim, frame, place, s_Corners.data(), s_Textures.data(), MAX_TRIANGLES);
    float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
    for (int i = 0; i < count * 3; i++) {
        left = std::min(left, s_Corners[i].x);
        right = std::max(right, s_Corners[i].x);
        top = std::min(top, s_Corners[i].y);
        bottom = std::max(bottom, s_Corners[i].y);
    }
    if (count <= 0 || !(right - left > 0.5f) || !(bottom - top > 0.5f)) {
        return nullptr;
    }
    // One that is huge is drawn with fewer pixels, or less of what sticks out far.
    const float coarse = std::max(1.0f, std::max(right - left, bottom - top) / MAX_SIDE);
    const int width = static_cast<int>(ceilf((right - left) / coarse)), height = static_cast<int>(ceilf((bottom - top) / coarse));

    // The far ones first, as paper lies on paper; those at one depth in the model's own order.
    std::vector<int> order(count);
    for (int i = 0; i < count; i++) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [](int a, int b) {
        const PortSpmStageVtx *const p = &s_Corners[a * 3], *const q = &s_Corners[b * 3];
        return p[0].z + p[1].z + p[2].z < q[0].z + q[1].z + q[2].z - 1e-3f;
    });

    std::vector<Pixel> canvas(static_cast<size_t>(width) * height, Pixel{});
    for (const int triangle : order) {
        const PortSpmStageVtx* const v = &s_Corners[triangle * 3];
        const int texture = s_Textures[triangle];
        const bool isTextured = texture >= 0 && texture < PORT_SPM_STAGE_TEX_MAX && raw.texRgba[texture] != nullptr;
        const float x0 = (v[0].x - left) / coarse, y0 = (v[0].y - top) / coarse;
        const float x1 = (v[1].x - left) / coarse, y1 = (v[1].y - top) / coarse;
        const float x2 = (v[2].x - left) / coarse, y2 = (v[2].y - top) / coarse;
        const float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        if (fabsf(area) < 1e-4f) {
            continue;
        }
        const int firstX = std::max(0, static_cast<int>(floorf(std::min({x0, x1, x2})))), lastX = std::min(width - 1, static_cast<int>(std::max({x0, x1, x2})));
        const int firstY = std::max(0, static_cast<int>(floorf(std::min({y0, y1, y2})))), lastY = std::min(height - 1, static_cast<int>(std::max({y0, y1, y2})));
        for (int y = firstY; y <= lastY; y++) {
            for (int x = firstX; x <= lastX; x++) {
                const float px = x + 0.5f, py = y + 0.5f;
                const float b = ((px - x0) * (y2 - y0) - (py - y0) * (x2 - x0)) / area;
                const float c = ((x1 - x0) * (py - y0) - (y1 - y0) * (px - x0)) / area;
                const float a = 1.0f - b - c;
                if (a < 0.0f || b < 0.0f || c < 0.0f) {
                    continue;
                }
                const auto between = [&](float p, float q, float r) { return p * a + q * b + r * c; };
                Pixel color = {255.0f, 255.0f, 255.0f, 1.0f};
                if (isTextured) {
                    color = Sample(raw.texRgba[texture], raw.texW[texture], raw.texH[texture], between(v[0].u, v[1].u, v[2].u),
                                   between(v[0].v, v[1].v, v[2].v), s_Wraps[triangle]);
                }
                color.r *= between(v[0].rgba[0], v[1].rgba[0], v[2].rgba[0]) / 255.0f;
                color.g *= between(v[0].rgba[1], v[1].rgba[1], v[2].rgba[1]) / 255.0f;
                color.b *= between(v[0].rgba[2], v[1].rgba[2], v[2].rgba[2]) / 255.0f;
                color.a *= between(v[0].rgba[3], v[1].rgba[3], v[2].rgba[3]) / 255.0f;
                if (color.a <= 0.0f) {
                    continue;
                }
                Pixel& under = canvas[static_cast<size_t>(y) * width + x];
                const float rest = under.a * (1.0f - color.a), all = color.a + rest;
                under = {(color.r * color.a + under.r * rest) / all, (color.g * color.a + under.g * rest) / all,
                         (color.b * color.a + under.b * rest) / all, all};
            }
        }
    }
    auto image = std::make_shared<SpriteImage>();
    std::vector<uint8_t>& rgba = image->rgba;
    rgba.resize(canvas.size() * 4);
    for (size_t i = 0; i < canvas.size(); i++) {
        const float values[4] = {canvas[i].r, canvas[i].g, canvas[i].b, canvas[i].a * 255.0f};
        for (int k = 0; k < 4; k++) {
            rgba[i * 4 + k] = static_cast<uint8_t>(std::min(std::max(values[k] + 0.5f, 0.0f), 255.0f));
        }
    }
    *pixel = LENGTH * view.size * coarse / FINE;
    image->width = width;
    image->height = height;
    // The model stands at 0, `lift` over the ground.
    image->footX = -left / coarse;
    image->footY = bottom / coarse - view.lift * LENGTH / *pixel;
    if (view.isMirrored) {
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width / 2; x++) {
                std::swap_ranges(&rgba[(static_cast<size_t>(y) * width + x) * 4], &rgba[(static_cast<size_t>(y) * width + x) * 4] + 4,
                                 &rgba[(static_cast<size_t>(y) * width + width - 1 - x) * 4]);
            }
        }
        image->footX = width - image->footX;
    }
    return image;
}

Figure::State::Known* Figure::State::Find(int anim, float frame, const View& view) {
    float length = 0.0f;
    portSpmStageAnimRate(model, anim, &length);
    const float end = portSpmStageAnimEnd(model, anim);
    if (frame > end) {
        frame = length > 0.0f ? end - length + fmodf(frame - end, length) : end;
    }
    const int step = static_cast<int>(std::max(frame, 0.0f) / STEP);
    const auto key = std::make_tuple(anim, step, static_cast<int>(view.turn) * 2 + view.isMirrored, static_cast<int>(view.tip), static_cast<int>(view.size * 1000.0f),
                                     static_cast<int>(view.lift * 10.0f));
    const auto found = pictures.find(key);
    if (found != pictures.end()) {
        found->second.used = ++asked;
        found->second.seen = s_Frame;
        return &found->second;
    }
    if (pictures.size() >= MAX_PICTURES) {
        auto oldest = pictures.begin();
        for (auto it = pictures.begin(); it != pictures.end(); ++it) {
            oldest = it->second.used < oldest->second.used ? it : oldest;
        }
        pictures.erase(oldest);
    }
    Known& known = pictures[key];
    known.image = Draw(anim, step * STEP, view, &known.pixel);
    known.used = ++asked;
    known.seen = s_Frame;
    known.bytes = known.image != nullptr ? known.image->rgba.size() : 0;
    return &known;
}

std::shared_ptr<const Picture> Figure::GetPicture(int anim, float frame, const View& view) {
    State::Known* const known = IsReady() && anim >= 0 ? m_State->Find(anim, frame, view) : nullptr;
    if (known == nullptr) {
        return nullptr;
    }
    if (known->picture == nullptr && known->image != nullptr) {
        const SpriteImage& image = *known->image;
        known->picture = MakePicture(image.rgba.data(), image.width, image.height, image.footX, image.footY, known->pixel, false);
        if (known->picture != nullptr) {
            known->image = nullptr;
        }
    }
    return known->picture;
}

std::shared_ptr<const SpriteImage> Figure::GetImage(int anim, float frame, const View& view, float* pixel) {
    State::Known* const known = IsReady() && anim >= 0 ? m_State->Find(anim, frame, view) : nullptr;
    *pixel = known != nullptr ? known->pixel : 0.0f;
    if (known != nullptr && known->image == nullptr && known->picture != nullptr) {
        // (for one who wants both; the picture is as before)
        const int step = static_cast<int>(std::max(frame, 0.0f) / STEP);
        return m_State->Draw(anim, step * STEP, view, pixel);
    }
    return known != nullptr ? known->image : nullptr;
}

void Actor::Update(wld::base::Model* character, Figure* figure, int anim, float speed, const View& view) {
    if (character == nullptr || figure == nullptr || anim < 0 || !figure->IsReady()) {
        m_Figure = nullptr;
        m_StandIn.Update(character, nullptr);
        return;
    }
    if (m_Figure != figure || m_Anim != anim) {
        m_Figure = figure;
        m_Anim = anim;
        m_Frame = 0.0f;
    } else {
        m_Frame += speed * GetTimeStep();
    }
    m_StandIn.Update(character, figure->GetPicture(anim, m_Frame, view));
}

}  // namespace linked
