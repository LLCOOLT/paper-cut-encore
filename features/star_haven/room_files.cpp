// The converter. A map of the GameCube game is one file: joints with display lists over shared arrays, and the walls and
// floors to walk on among them (the tree "A"; what is seen is the tree "S"). This game has a model (.bfres), a collision
// mesh (.csb) with its search tree (.ctb), and the road of the camera (.cam).
//
// The model is the file of one of the game's own meadows with other vertices, bones and names: a model needs shaders,
// materials and samplers that fit each other, and only the game's files have them. The pictures are mixed from the game's
// own textures (the Palace of Shadow's tiles and borders, clouds and stars); the graphics code puts them in the place of
// that file's textures when the room is loaded.
#include "room_files.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <map>

#include "hd/remake_tex.h"

namespace pce {
namespace star_haven {
namespace {

namespace stdfs = std::filesystem;

const char VERSION[] = "6";
const char* const VERSION_FILE = "version.txt";  // written last

const u8 GAMECUBE_MAP[] = {
#include "port/haven_room_map.inc"
};

const char* const MODEL = "map/field/hei_06";
const char* const CAMERA = "map/field/las_00.cam";

typedef std::array<f32, 3> Vec;
typedef std::vector<u8> Bytes;

Vec Subtract(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec Cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
f32 GetLength(const Vec& a) { return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
Vec Normalize(const Vec& a) {
    const f32 length = GetLength(a);
    return length > 0.0f ? Vec{a[0] / length, a[1] / length, a[2] / length} : Vec{0.0f, 1.0f, 0.0f};
}
f32 Clamp(f32 value, f32 low, f32 high) { return std::min(std::max(value, low), high); }
f32 Mix(f32 a, f32 b, f32 part) { return a + (b - a) * part; }

// ---------------------------------------------------------------------------------------------------------------------
// The GameCube game's map
// ---------------------------------------------------------------------------------------------------------------------

struct Vertex {
    Vec place = {};
    Vec normal = {0.0f, 1.0f, 0.0f};
    f32 u = 0.0f, v = 0.0f;
    f32 colour[3] = {1.0f, 1.0f, 1.0f};
};
/** Three vertices each, the front counterclockwise as this game has it. */
typedef std::vector<Vertex> Triangles;

struct Joint {
    std::string name;
    u32 attribute = 0;
    std::map<std::string, Triangles> parts;  // by the material's name
};

/** Its numbers are the console's, big end first; places in it count from the end of the header. */
class GameCubeMap {
public:
    GameCubeMap() {
        const u32 info = 0;
        ReadJoint(Get32(info + 4), Vec{});
    }
    /** All joints, each at its place in the room. */
    std::vector<Joint> joints;

private:
    static u32 Get32(u32 at) {
        const u8* p = GAMECUBE_MAP + 0x20 + at;
        return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3];
    }
    static u16 Get16(u32 at) { return u16(GAMECUBE_MAP[0x20 + at] << 8 | GAMECUBE_MAP[0x21 + at]); }
    static f32 GetFloat(u32 at) {
        const u32 bits = Get32(at);
        f32 value;
        memcpy(&value, &bits, sizeof(value));
        return value;
    }
    static const char* GetText(u32 at) { return reinterpret_cast<const char*>(GAMECUBE_MAP) + 0x20 + at; }

    static Vertex ReadVertex(u32 arrays, const u16* indices, u32 mask, const Vec& origin) {
        const u32 places = Get32(arrays), normals = Get32(arrays + 4), colours = Get32(arrays + 0xc), pictures = Get32(arrays + 0x18);
        const f32 placeUnit = 1.0f / (1 << Get32(arrays + 0x44)), pictureUnit = 1.0f / (1 << Get32(arrays + 0x48));
        Vertex vertex;
        for (int i = 0; i < 3; i++) {
            vertex.place[i] = origin[i] + s16(Get16(places + 4 + indices[0] * 6 + i * 2)) * placeUnit;
            if (mask & 2) {
                vertex.normal[i] = s8(GAMECUBE_MAP[0x20 + normals + 4 + indices[1] * 3 + i]) / 64.0f;
            }
            if (mask & 4) {
                vertex.colour[i] = GAMECUBE_MAP[0x20 + colours + 4 + indices[2] * 4 + i] / 255.0f;
            }
        }
        vertex.normal = Normalize(vertex.normal);
        if (mask & 0x10) {
            vertex.u = s16(Get16(pictures + 4 + indices[3] * 4)) * pictureUnit;
            vertex.v = s16(Get16(pictures + 6 + indices[3] * 4)) * pictureUnit;
        }
        return vertex;
    }

    static void ReadMesh(u32 mesh, const Vec& origin, Triangles* triangles) {
        const u32 count = Get32(mesh + 4), mask = Get32(mesh + 8), arrays = Get32(mesh + 0xc);
        for (u32 i = 0; i < count; i++) {
            const u32 list = Get32(mesh + 0x10 + i * 8), end = list + Get32(mesh + 0x14 + i * 8);
            for (u32 at = list; at + 3 <= end && GAMECUBE_MAP[0x20 + at] == 0x98;) {  // a strip of triangles
                const u32 number = Get16(at + 1);
                at += 3;
                std::vector<Vertex> strip;
                for (u32 j = 0; j < number; j++) {
                    u16 indices[4] = {};
                    const u32 bits[4] = {1, 2, 4, 0x10};
                    for (int k = 0; k < 4; k++) {
                        if (mask & bits[k]) {
                            indices[k] = Get16(at);
                            at += 2;
                        }
                    }
                    strip.push_back(ReadVertex(arrays, indices, mask, origin));
                }
                for (u32 j = 0; j + 2 < number; j++) {
                    // Every second one is turned over, and all of them for this game.
                    const Vertex corner[3] = {strip[j], strip[j + (j % 2 == 0 ? 2 : 1)], strip[j + (j % 2 == 0 ? 1 : 2)]};
                    if (GetLength(Cross(Subtract(corner[1].place, corner[0].place), Subtract(corner[2].place, corner[0].place))) > 1e-5f) {
                        triangles->insert(triangles->end(), corner, corner + 3);
                    }
                }
            }
        }
    }

    void ReadJoint(u32 at, const Vec& parent) {
        for (; at != 0; at = Get32(at + 0x10)) {
            Joint joint;
            joint.name = GetText(Get32(at));
            const Vec place = {parent[0] + GetFloat(at + 0x30), parent[1] + GetFloat(at + 0x34), parent[2] + GetFloat(at + 0x38)};
            const u32 mode = Get32(at + 0x58), count = Get32(at + 0x5c);
            joint.attribute = mode != 0 ? Get32(mode + 8) : 0;
            for (u32 i = 0; i < count; i++) {
                const u32 material = Get32(at + 0x60 + i * 8), mesh = Get32(at + 0x64 + i * 8);
                ReadMesh(mesh, place, &joint.parts[material != 0 ? GetText(Get32(material)) : ""]);
            }
            joints.push_back(joint);
            if (const u32 child = Get32(at + 0xc)) {
                ReadJoint(child, place);
            }
        }
    }
};

// ---------------------------------------------------------------------------------------------------------------------
// The pictures
// ---------------------------------------------------------------------------------------------------------------------

/** The shared textures of the game's areas. */
class Textures {
public:
    explicit Textures(const ReadFile& read) : m_Read(read) {}

    /** False: the game's file doesn't have it, or a mod's file can't be read. */
    bool Get(const char* area, const char* name, hd::Image* image) {
        const auto [found, isNew] = m_Files.try_emplace(area);
        if (isNew && !m_Read(std::string("graphics/textures/common/") + area + ".bntx", &found->second)) {
            return false;
        }
        for (const size_t at : rtex::findBntx(found->second.data(), found->second.size())) {
            rtex::Bntx set;
            std::string error;
            if (!rtex::parseBntx(found->second.data() + at, found->second.size() - at, set, error)) {
                continue;
            }
            for (const rtex::Texture& texture : set.textures) {
                if (texture.name == name) {
                    return rtex::decodeTexture(set, texture, *image, error);
                }
            }
        }
        return false;
    }

private:
    const ReadFile& m_Read;
    std::map<std::string, Bytes> m_Files;
};

struct Colour {
    f32 r, g, b;
};
Colour Mix(const Colour& a, const Colour& b, f32 part) { return {Mix(a.r, b.r, part), Mix(a.g, b.g, part), Mix(a.b, b.b, part)}; }
/** From dark to light over three colours. */
Colour Ramp(const Colour (&colours)[3], f32 value) {
    value = Clamp(value, 0.0f, 1.0f) * 2.0f;
    return value < 1.0f ? Mix(colours[0], colours[1], value) : Mix(colours[1], colours[2], value - 1.0f);
}

/** The picture at a place from 0 to 1, repeated beyond, as four numbers from 0 to 1. */
std::array<f32, 4> Sample(const hd::Image& image, f32 u, f32 v) {
    const f32 x = (u - floorf(u)) * image.w - 0.5f, y = (v - floorf(v)) * image.h - 0.5f;
    const int left = int(floorf(x)), top = int(floorf(y));
    std::array<f32, 4> sum = {};
    for (int i = 0; i < 4; i++) {
        const int dx = i % 2, dy = i / 2;
        const f32 weight = (dx != 0 ? x - left : 1.0f - (x - left)) * (dy != 0 ? y - top : 1.0f - (y - top));
        const u8* pixel = image.at((left + dx + image.w) % image.w, (top + dy + image.h) % image.h);
        for (int c = 0; c < 4; c++) {
            sum[c] += pixel[c] / 255.0f * weight;
        }
    }
    return sum;
}
f32 GetLight(const std::array<f32, 4>& colour) { return colour[0] * 0.3f + colour[1] * 0.59f + colour[2] * 0.11f; }

void Set(hd::Image* image, int x, int y, const Colour& colour, f32 alpha = 1.0f) {
    const f32 values[4] = {colour.r, colour.g, colour.b, alpha};
    for (int i = 0; i < 4; i++) {
        image->at(x, y)[i] = u8(Clamp(values[i], 0.0f, 1.0f) * 255.0f + 0.5f);
    }
}

const Colour CREAM[3] = {{0.62f, 0.50f, 0.52f}, {0.90f, 0.82f, 0.76f}, {1.0f, 0.97f, 0.90f}};
const Colour GOLD[3] = {{0.55f, 0.36f, 0.12f}, {0.95f, 0.74f, 0.28f}, {1.0f, 0.95f, 0.66f}};

typedef std::map<std::string, hd::Image> Pictures;

bool WritePicture(const stdfs::path& file, const hd::Image& image) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    const u32 size[2] = {u32(image.w), u32(image.h)};
    out.write(reinterpret_cast<const char*>(size), sizeof(size));
    out.write(reinterpret_cast<const char*>(image.px.data()), std::streamsize(image.px.size()));
    return bool(out.flush());
}

/** The parts of the picture for everything with holes in it, and the clouds' floor. */
struct Place {
    f32 u, v, width, height;
};
const Place CLOUD = {0.0f, 0.0f, 0.5f, 0.5f}, STAR = {0.5f, 0.0f, 0.5f, 0.5f}, RAIL = {0.0f, 0.5f, 1.0f, 0.25f},
            CLOUD_FLOOR = {0.0f, 0.75f, 1.0f, 0.25f};

/** How far a point is inside a star with five points, from -1 to 1 or so; the star's points reach 1 from the middle. */
f32 GetStar(f32 x, f32 y) {
    const f32 PI = 3.14159265f, wedge = 2.0f * PI / 5.0f;
    f32 angle = atan2f(x, y);
    angle = fabsf(angle - wedge * roundf(angle / wedge));
    const f32 distance = sqrtf(x * x + y * y), inner = 0.5f, half = wedge / 2.0f;
    // the edge from a point of the star to the corner between two points
    const f32 edgeX = inner * sinf(half), edgeY = inner * cosf(half) - 1.0f;
    const f32 px = distance * sinf(angle), py = distance * cosf(angle) - 1.0f;
    return (edgeX * py - edgeY * px) / -sqrtf(edgeX * edgeX + edgeY * edgeY);
}

/** The sky's colours by height, as the map has them in its vertices. */
Colour GetSkyColour(const Triangles& sky, f32 height) {
    const Vertex* below = nullptr;
    const Vertex* above = nullptr;
    for (const Vertex& vertex : sky) {
        const f32 y = vertex.place[1];
        if (y <= height && (below == nullptr || y > below->place[1])) {
            below = &vertex;
        }
        if (y >= height && (above == nullptr || y < above->place[1])) {
            above = &vertex;
        }
    }
    below = below != nullptr ? below : above;
    above = above != nullptr ? above : below;
    if (below == nullptr) {
        return {0.5f, 0.5f, 0.9f};
    }
    const f32 span = above->place[1] - below->place[1], part = span > 0.0f ? (height - below->place[1]) / span : 0.0f;
    return Mix(Colour{below->colour[0], below->colour[1], below->colour[2]}, Colour{above->colour[0], above->colour[1], above->colour[2]}, part);
}

/** The heights at the lower and the upper edge of the sky's picture. */
struct Heights {
    f32 low, high;
};
Heights GetHeights(const Triangles& triangles) {
    Heights heights = {1e9f, -1e9f};
    for (const Vertex& vertex : triangles) {
        heights.low = std::min(heights.low, vertex.place[1]);
        heights.high = std::max(heights.high, vertex.place[1]);
    }
    return heights;
}

bool MakePictures(const ReadFile& read, const Triangles& sky, Pictures* pictures) {
    Textures textures(read);
    hd::Image tiles, border, wall, gold, fence, cloud, stars;
    if (!textures.Get("las", "Cmn_las_StarTileA1", &tiles) || !textures.Get("las", "Cmn_las_EdgeMotifA1", &border) ||
        !textures.Get("las", "Cmn_las_WallC1", &wall) || !textures.Get("default", "Cmn_MAR_gold", &gold) ||
        !textures.Get("win", "Cmn_win_FenceF", &fence) || !textures.Get("hei", "Cmn_hei_Cloud", &cloud) ||
        !textures.Get("moo", "Cmn_moo_StarB", &stars)) {
        return false;
    }
    // The floor: the palace's star tiles in cream, their stars, which are holes there, in gold.
    hd::Image& floor = (*pictures)["floor"];
    floor.resize(1024, 1024);
    for (int y = 0; y < floor.h; y++) {
        for (int x = 0; x < floor.w; x++) {
            const f32 u = (x + 0.5f) / floor.w, v = (y + 0.5f) / floor.h;
            const std::array<f32, 4> tile = Sample(tiles, u, v);
            const Colour stone = Ramp(CREAM, 0.55f + (GetLight(tile) - 0.42f) * 1.6f);
            Set(&floor, x, y, Mix(Ramp(GOLD, 0.55f + 0.3f * GetLight(Sample(gold, u * 2.0f, v * 2.0f))), stone, tile[3]));
        }
    }
    // The borders: the palace's scrolls, with cream behind them instead of brown.
    hd::Image& trim = (*pictures)["trim"];
    trim.resize(512, 256);
    for (int y = 0; y < trim.h; y++) {
        for (int x = 0; x < trim.w; x++) {
            const std::array<f32, 4> at = Sample(border, (x + 0.5f) / trim.w, (y + 0.5f) / trim.h);
            const f32 isGold = Clamp((at[0] - at[2]) * 4.0f - 0.7f, 0.0f, 1.0f);
            Set(&trim, x, y, Mix(Ramp(CREAM, 0.25f + GetLight(at)), Ramp(GOLD, GetLight(at) * 1.15f - 0.1f), isGold));
        }
    }
    // The columns: the palace's wall as light stone, with flutes.
    hd::Image& column = (*pictures)["column"];
    column.resize(512, 512);
    // The edge of the island: the same stone, darker towards its lower end.
    hd::Image& rim = (*pictures)["rim"];
    rim.resize(512, 512);
    for (int y = 0; y < column.h; y++) {
        for (int x = 0; x < column.w; x++) {
            const f32 u = (x + 0.5f) / column.w, v = (y + 0.5f) / column.h;
            const f32 stone = 0.75f + (GetLight(Sample(wall, u, v)) - 0.5f) * 1.2f;
            const f32 flute = 0.5f + 0.5f * cosf(u * 8.0f * 2.0f * 3.14159265f);
            Set(&column, x, y, Ramp(CREAM, stone - 0.35f * flute * flute));
            Set(&rim, x, y, Mix(Ramp(CREAM, stone - 0.2f), Colour{0.45f, 0.35f, 0.55f}, 0.75f * v));
        }
    }
    hd::Image& metal = (*pictures)["gold"];
    metal.resize(256, 256);
    for (int y = 0; y < metal.h; y++) {
        for (int x = 0; x < metal.w; x++) {
            Set(&metal, x, y, Ramp(GOLD, 0.35f + 0.6f * GetLight(Sample(gold, (x + 0.5f) / metal.w, (y + 0.5f) / metal.h))));
        }
    }
    // Clouds, the star on the dais, the railing, and the floor of clouds under the island.
    hd::Image& holes = (*pictures)["holes"];
    holes.resize(1024, 1024);
    for (int y = 0; y < 512; y++) {
        for (int x = 0; x < 512; x++) {
            const f32 u = (x + 0.5f) / 512.0f, v = (y + 0.5f) / 512.0f;
            // (the largest of the clouds of the game's picture, without its neighbours)
            const std::array<f32, 4> at = Sample(cloud, Mix(0.0f, 0.995f, u), Mix(0.54f, 0.985f, v));
            Set(&holes, x, y, Mix(Colour{0.93f, 0.80f, 0.93f}, Colour{1.0f, 0.98f, 0.97f}, Clamp(GetLight(at) * 2.2f - 1.0f, 0.0f, 1.0f)), at[3]);
            const f32 inside = GetStar((u - 0.5f) * 2.1f, (0.53f - v) * 2.1f);
            const f32 shine = 0.75f + 0.25f * GetLight(Sample(gold, u, v)) - 0.35f * Clamp(1.0f - inside * 14.0f, 0.0f, 1.0f);
            Set(&holes, 512 + x, y, Ramp(GOLD, shine), inside > 0.0f ? 1.0f : 0.0f);
        }
    }
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 1024; x++) {
            const f32 u = (x + 0.5f) / 1024.0f, v = (y + 0.5f) / 256.0f;
            const std::array<f32, 4> at = Sample(fence, u * 2.0f, 0.02f + 0.96f * v);
            Set(&holes, x, 512 + y, Ramp(GOLD, 0.35f + 0.5f * GetLight(at)), at[3]);
            // from the middle of the sea of clouds to its edge, which has the colour of the sky behind it
            const f32 height = GetHeights(sky).low + (GetHeights(sky).high - GetHeights(sky).low) * 0.33f;
            Set(&holes, x, 768 + y, Mix(Colour{1.0f, 0.93f, 0.96f}, GetSkyColour(sky, height), Clamp(u * 1.1f - 0.1f, 0.0f, 1.0f)));
        }
    }
    // The sky: the map's colours by height, with the Moon's stars in its upper part.
    hd::Image& air = (*pictures)["sky"];
    air.resize(2048, 1024);
    const Heights heights = GetHeights(sky);
    for (int y = 0; y < air.h; y++) {
        const f32 v = (y + 0.5f) / air.h;
        const Colour colour = GetSkyColour(sky, Mix(heights.high, heights.low, v));
        for (int x = 0; x < air.w; x++) {
            const std::array<f32, 4> star = Sample(stars, (x + 0.5f) / air.w * 6.0f, v * 3.0f);
            Set(&air, x, y, Mix(colour, Colour{1.0f, 1.0f, 0.92f}, star[3] * Clamp(1.6f - v * 2.6f, 0.0f, 1.0f)));
        }
    }
    // The sun shines on all but the sky, and its light has to fit in.
    for (auto& [name, picture] : *pictures) {
        for (size_t i = 0; name != "sky" && i < picture.px.size(); i++) {
            picture.px[i] = i % 4 == 3 ? picture.px[i] : u8(picture.px[i] * 0.66f);
        }
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The model
// ---------------------------------------------------------------------------------------------------------------------

u64 Get64(const Bytes& bytes, u64 at) {
    u64 value = 0;
    memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}
u32 Get32(const Bytes& bytes, u64 at) {
    u32 value = 0;
    memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}
template <typename T>
void Put(Bytes* bytes, u64 at, const T& value) {
    memcpy(bytes->data() + at, &value, sizeof(value));
}
std::string GetName(const Bytes& bytes, u64 at) {  // its length and its letters
    u16 length = 0;
    memcpy(&length, bytes.data() + at, sizeof(length));
    return std::string(reinterpret_cast<const char*>(bytes.data()) + at + 2, length);
}

/** One of the model's shapes: what of the map it shows, in which of the file's materials. */
struct Look {
    int shape;
    const char* material;
    const char* part;  // the end of the map's name for it: "hv_floor_v" is "floor"
    bool isStar;       // the large star over the dais, which has bones of its own
};
const char* const STAR_JOINT = "hosi";
const Look LOOKS[] = {
    {3, "Mt_FortB1", "floor", false}, {4, "Mt_FortB2", "trim", false},   {5, "Mt_FortC1", "column", false},
    {6, "Mt_FortC2", "gold", false},  {14, "Mt_Road", "rim", false},     {0, "Mt_FortC2", "gold", true},
    {13, "Mt_FortB2", "trim", true},  {1, "Mt_Cloud", "holes", false},   {15, "Mt_Sky", "sky", false},
};
/** Which texture of the file each material shows. The first five are its own, the others shared ones with a picture of the file's. */
const std::pair<const char*, const char*> MATERIAL_TEXTURES[] = {
    {"Mt_FortB1", "FortB1"}, {"Mt_FortB2", "FortB2"}, {"Mt_FortC1", "FortC1"},    {"Mt_FortC2", "FortC2"},
    {"Mt_Road", "Road"},     {"Mt_Sky", "Cliff_MM"},  {"Mt_Cloud", "FortC1_MM"},
};

/** The triangles of one look, their places in the pictures as the shape needs them. */
Triangles GetTriangles(const GameCubeMap& map, const Look& look, const Heights& sky) {
    Triangles all;
    const auto fit = [&](Triangles triangles, const Place& place, bool hasBack) {
        for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
            const f32 start = floorf(std::min({triangles[i].u, triangles[i + 1].u, triangles[i + 2].u}) + 0.001f);
            for (int j = 0; j < 3; j++) {
                Vertex& vertex = triangles[i + j];
                vertex.u = place.u + Clamp(vertex.u - start, 0.004f, 0.996f) * place.width;
                vertex.v = place.v + Clamp(vertex.v, 0.004f, 0.996f) * place.height;
            }
            all.insert(all.end(), &triangles[i], &triangles[i] + 3);
            if (hasBack) {
                all.insert(all.end(), {triangles[i], triangles[i + 2], triangles[i + 1]});
            }
        }
    };
    for (const Joint& joint : map.joints) {
        if ((joint.name == STAR_JOINT) != look.isStar) {
            continue;
        }
        for (const auto& [material, part] : joint.parts) {
            Triangles triangles = part;
            if (material == std::string("hv_") + look.part + "_v") {
                if (strcmp(look.part, "sky") == 0) {
                    for (Vertex& vertex : triangles) {
                        // Once around the room; the seam is behind the camera.
                        vertex.u = 0.5f + atan2f(vertex.place[0], -vertex.place[2] - 15.0f) / (2.0f * 3.14159265f);
                        vertex.v = Clamp((sky.high - vertex.place[1]) / (sky.high - sky.low), 0.002f, 0.998f);
                    }
                    for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
                        const f32 most = std::max({triangles[i].u, triangles[i + 1].u, triangles[i + 2].u});
                        for (int j = 0; j < 3; j++) {
                            triangles[i + j].u = most - triangles[i + j].u > 0.5f ? 1.0f : triangles[i + j].u;
                        }
                    }
                }
                all.insert(all.end(), triangles.begin(), triangles.end());
            } else if (strcmp(look.part, "holes") == 0) {
                if (material == "hv_cloud_v") {
                    fit(triangles, CLOUD, true);
                } else if (material == "hv_star_v") {
                    fit(triangles, STAR, false);
                } else if (material == "hv_rail_v") {
                    fit(triangles, RAIL, true);
                } else if (material == "hv_cloudsea_v") {
                    for (Vertex& vertex : triangles) {
                        vertex.u = Clamp(GetLength({vertex.place[0], 0.0f, vertex.place[2] + 15.0f}) / 170.0f, 0.0f, 0.99f);
                        vertex.v = 0.5f;
                    }
                    fit(triangles, CLOUD_FLOOR, false);
                }
            }
        }
    }
    return all;
}

s32 PackNormal(const Vec& normal) {
    const auto pack = [](f32 value) { return u32(s32(roundf(Clamp(value, -1.0f, 1.0f) * 511.0f))) & 0x3ff; };
    return s32(pack(normal[0]) | pack(normal[1]) << 10 | pack(normal[2]) << 20);
}
u32 PackDirection(const Vec& direction, f32 sign) {
    const auto pack = [](f32 value) { return u32(s32(roundf(Clamp(value, -1.0f, 1.0f) * 127.0f))) & 0xff; };
    return pack(direction[0]) | pack(direction[1]) << 8 | pack(direction[2]) << 16 | pack(sign) << 24;
}

/** Fills the memory that the file has for its vertices with ours. */
class Pool {
public:
    Pool(Bytes* file, u64 begin, u64 size) : m_File(file), m_Begin(begin), m_Size(size) {
        std::fill(file->begin() + begin, file->begin() + begin + size, u8(0));
    }
    /** The place in the file, or 0 when it is full. */
    u64 Add(const void* data, u64 size, u64 alignment = 8) {
        m_Used = (m_Used + alignment - 1) / alignment * alignment;
        if (m_Used + size > m_Size) {
            isFull = true;
            return 0;
        }
        memcpy(m_File->data() + m_Begin + m_Used, data, size);
        m_Used += size;
        return m_Begin + m_Used - size;
    }
    u64 AddName(const std::string& name) {
        Bytes bytes(2 + name.size() + 1);
        Put(&bytes, 0, u16(name.size()));
        memcpy(bytes.data() + 2, name.data(), name.size());
        return Add(bytes.data(), bytes.size());
    }
    u32 GetPlace(u64 at) const { return u32(at - m_Begin); }
    bool isFull = false;

private:
    Bytes* m_File;
    u64 m_Begin, m_Size, m_Used = 0;
};

/** The formats of the vertices' numbers, by the names of the attributes: three or two plain numbers, or four small ones. */
const u32 FLOAT3 = 0x1805, FLOAT2 = 0x1705, SMALL_NORMAL = 0xe02, SMALL4 = 0xb02, COLOUR4 = 0xb01;

/** The vertices of a shape. Its attributes stay as they are, and each gets the plainest format. */
void PutVertices(Bytes* file, Pool* pool, u64 shape, const Triangles& triangles) {
    const u64 vertices = Get64(*file, shape + 0x10), mesh = Get64(*file, shape + 0x18);
    const u64 attributes = Get64(*file, vertices + 8), sizes = Get64(*file, vertices + 0x30), strides = Get64(*file, vertices + 0x38);
    const int attributeCount = (*file)[vertices + 0x4c], bufferCount = (*file)[vertices + 0x4d];
    const u32 count = u32(triangles.size());
    std::vector<Bytes> rows(bufferCount);  // one vertex in each buffer
    struct Attribute {
        std::string name;
        int buffer;
        size_t offset;
    };
    std::vector<Attribute> list;
    for (int i = 0; i < attributeCount; i++) {
        const u64 at = attributes + 0x10 * i;
        const std::string name = GetName(*file, Get64(*file, at));
        const u16 buffer = u16(Get32(*file, at + 0xc) >> 16);
        const u32 format = name[1] == 'p' ? FLOAT3 : name[1] == 'u' ? FLOAT2 : name[1] == 'n' ? SMALL_NORMAL : name[1] == 'c' ? COLOUR4 : SMALL4;
        list.push_back({name, buffer, rows[buffer].size()});
        Put(file, at + 8, format);
        Put(file, at + 0xc, u16(rows[buffer].size()));
        rows[buffer].resize(rows[buffer].size() + (format == FLOAT3 ? 12 : format == FLOAT2 ? 8 : 4));
    }
    u64 first = 0;
    for (int buffer = 0; buffer < bufferCount; buffer++) {
        const size_t stride = rows[buffer].size();
        Bytes data(stride * count);
        for (u32 i = 0; i < count; i++) {
            const Vertex& vertex = triangles[i];
            // The way the picture runs to the right, from the triangle's corners.
            const Vertex* corner = &triangles[i / 3 * 3];
            const Vec sideA = Subtract(corner[1].place, corner[0].place), sideB = Subtract(corner[2].place, corner[0].place);
            const f32 va = corner[1].v - corner[0].v, vb = corner[2].v - corner[0].v;
            Vec tangent = {sideA[0] * vb - sideB[0] * va, sideA[1] * vb - sideB[1] * va, sideA[2] * vb - sideB[2] * va};
            tangent = GetLength(tangent) > 1e-6f ? Normalize(tangent) : Vec{1.0f, 0.0f, 0.0f};
            const Vec other = Normalize(Cross(vertex.normal, tangent));
            for (const Attribute& attribute : list) {
                if (attribute.buffer != buffer) {
                    continue;
                }
                const size_t at = i * stride + attribute.offset;
                switch (attribute.name[1]) {
                case 'p': Put(&data, at, vertex.place); break;
                case 'n': Put(&data, at, PackNormal(vertex.normal)); break;
                case 't': Put(&data, at, PackDirection(tangent, 1.0f)); break;
                case 'b': Put(&data, at, PackDirection(other, 1.0f)); break;
                case 'c': Put(&data, at, 0xff908088u); break;  // (the light as the meadow's stones have it)
                case 'u': Put(&data, at, std::array<f32, 2>{vertex.u, vertex.v}); break;
                default: break;
                }
            }
        }
        const u64 at = pool->Add(data.data(), data.size());  // (one after the other, as the game takes them)
        first = buffer == 0 ? at : first;
        Put(file, sizes + 0x10 * buffer, u32(data.size()));
        Put(file, strides + 0x10 * buffer, u32(stride));
    }
    std::vector<u16> indices(count);
    for (u32 i = 0; i < count; i++) {
        indices[i] = u16(i);
    }
    const u64 indexPlace = pool->Add(indices.data(), indices.size() * 2);
    if (pool->isFull || count > 0xffff) {
        pool->isFull = true;
        return;
    }
    Put(file, vertices + 0x48, pool->GetPlace(first));
    Put(file, vertices + 0x50, count);
    Put(file, Get64(*file, mesh + 0x18), count * 2);
    Put(file, mesh + 0x20, pool->GetPlace(indexPlace));
    Put(file, mesh + 0x28, u32(1));  // 16 bits
    Put(file, mesh + 0x2c, count);
    Put(file, mesh + 0x30, u32(0));
    const u64 part = Get64(*file, mesh);
    Put(file, part, u32(0));
    Put(file, part + 4, count);
}

bool MakeModel(const GameCubeMap& map, const Heights& sky, Bytes* file) {
    if (file->size() < 0x100 || memcmp(file->data(), "FRES", 4) != 0) {
        return false;
    }
    const u64 model = Get64(*file, 0x28), poolInfo = Get64(*file, 0xb0);
    const u64 shapes = Get64(*file, model + 0x28), materials = Get64(*file, model + 0x38);
    const u32 counts = Get32(*file, model + 0x68);
    const int shapeCount = counts >> 16, materialCount = Get32(*file, model + 0x6c) & 0xffff;
    Pool pool(file, Get64(*file, poolInfo + 8), Get32(*file, poolInfo + 4));

    // Every bone at the middle of the room.
    const u64 skeleton = Get64(*file, model + 0x18), bones = Get64(*file, skeleton + 0x10);
    const int boneCount = Get32(*file, skeleton + 0x38) & 0xffff;
    for (int i = 0; i < boneCount; i++) {
        const f32 PLAIN[10] = {1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        Put(file, bones + 0x60 * i + 0x34, Get32(*file, bones + 0x34));  // the flags of the first one, which is there already
        Put(file, bones + 0x60 * i + 0x38, PLAIN);
    }
    const int CLOUD_SHAPE = 1, ROAD_SHAPE = 14;
    if (shapeCount <= ROAD_SHAPE) {
        return false;
    }
    const u16 cloudBone = u16(Get32(*file, shapes + 0x60 * CLOUD_SHAPE + 0x54)), roadBone = u16(Get32(*file, shapes + 0x60 * ROAD_SHAPE + 0x54));
    std::map<std::string, int> materialNumbers;
    for (int i = 0; i < materialCount; i++) {
        const u64 material = materials + 0xa8 * i;
        const std::string name = GetName(*file, Get64(*file, material + 8));
        materialNumbers[name] = i;
        const u64 textures = Get64(*file, material + 0x30);
        const int textureCount = (*file)[material + 0x9d];
        for (const auto& [ours, texture] : MATERIAL_TEXTURES) {
            if (name != ours || textureCount == 0) {
                continue;
            }
            // The right half of the game's own pictures is the cut edge of the paper, without colour. Ours have none.
            const u64 shader = Get64(*file, material + 0x20), options = Get64(*file, shader + 0x30), names = Get64(*file, shader + 0x38);
            for (u32 j = 0; j < Get32(*file, names + 4); j++) {
                if (GetName(*file, Get64(*file, names + 0x20 + 0x10 * j)) == "use_edgearea_map") {
                    Put(file, options + 8 * j, pool.AddName("0"));
                }
            }
            Put(file, textures, pool.AddName(texture));
            for (int j = 1; j < textureCount; j++) {
                // The shadows and the light that were baked for the meadow: none.
                const std::string shadow = GetName(*file, Get64(*file, textures + 8 * j));
                if (shadow.size() > 3 && shadow.compare(shadow.size() - 3, 3, "_MM") == 0) {
                    Put(file, textures + 8 * j, pool.AddName("Cmn_Dummy_MM"));
                }
            }
        }
    }
    std::vector<bool> isUsed(shapeCount);
    for (const Look& look : LOOKS) {
        const auto material = materialNumbers.find(look.material);
        if (look.shape >= shapeCount || material == materialNumbers.end()) {
            return false;
        }
        const u64 shape = shapes + 0x60 * look.shape;
        isUsed[look.shape] = true;
        PutVertices(file, &pool, shape, GetTriangles(map, look, sky));
        Put(file, shape + 0x52, u16(material->second));
        // The bones are alike but for what they say about shadows: the road's has its shapes throw one, a cloud's none.
        const bool hasShadow = strcmp(look.part, "column") == 0 || strcmp(look.part, "trim") == 0 || strcmp(look.part, "gold") == 0;
        Put(file, shape + 0x54, hasShadow ? roadBone : cloudBone);
        // All of it is always drawn: the room is small, and nearly all of it is always in view.
        const f32 BOUNDS[12] = {0.0f, 0.0f, 0.0f, 190.0f, 190.0f, 190.0f, 0.0f, 0.0f, 0.0f, 190.0f, 190.0f, 190.0f};
        Put(file, Get64(*file, shape + 0x38), BOUNDS);
        Put(file, Get64(*file, shape + 0x40), 330.0f);
    }
    for (int i = 0; i < shapeCount; i++) {
        if (!isUsed[i]) {  // one triangle without a size
            PutVertices(file, &pool, shapes + 0x60 * i, Triangles(3));
        }
    }
    // The set of textures in the file gets the room's name, by which its pictures are found.
    for (const size_t at : rtex::findBntx(file->data(), file->size())) {
        char* name = reinterpret_cast<char*>(file->data()) + at + Get32(*file, at + 0x10);
        if (strcmp(name, strrchr(MODEL, '/') + 1) != 0 || strlen(name) != strlen(ROOM)) {
            return false;
        }
        memcpy(name, ROOM, strlen(ROOM));
    }
    return !pool.isFull;
}

// ---------------------------------------------------------------------------------------------------------------------
// Walls and floors, and the camera
// ---------------------------------------------------------------------------------------------------------------------

class Writer {
public:
    template <typename T>
    void Add(const T& value) {
        const size_t at = bytes.size();
        bytes.resize(at + sizeof(value));
        memcpy(bytes.data() + at, &value, sizeof(value));
    }
    void Skip(size_t size) { bytes.resize(bytes.size() + size); }
    Bytes bytes;
};

void MakeCollision(const GameCubeMap& map, Bytes* mesh, Bytes* tree) {
    struct Part {
        std::string name;
        u32 start, word, edges;
        u64 attribute;
        u32 ground;  // what steps on it sound like
    };
    std::vector<Part> parts = {{"Collision", 0, 0, 0, 0, 0}};
    std::vector<Vec> places;
    std::vector<std::array<u32, 3>> faces;
    for (const Joint& joint : map.joints) {
        const auto hits = joint.parts.find("hv_hit");
        // (the ways out are looked for by place, and must not stop anybody)
        if (hits == joint.parts.end() || joint.name.find("bero") != std::string::npos) {
            continue;
        }
        const bool isWall = joint.name.find("kabe") != std::string::npos;
        const u64 UNSEEN = 1 << 1, TWO_SIDES = 1 << 5;
        parts.push_back({joint.name, u32(faces.size()), 0, 0, isWall ? UNSEEN | TWO_SIDES : 0, isWall ? 0x1u : 0x5u});
        for (size_t i = 0; i + 2 < hits->second.size(); i += 3) {
            std::array<u32, 3> face;
            for (int j = 0; j < 3; j++) {
                const Vec& place = hits->second[i + j].place;
                const auto found = std::find_if(places.begin(), places.end(), [&](const Vec& other) { return GetLength(Subtract(place, other)) < 0.001f; });
                face[j] = u32(found - places.begin());
                if (found == places.end()) {
                    places.push_back(place);
                }
            }
            faces.push_back(face);
        }
    }

    Writer out;
    for (int i = 0; i < 3; i++) {
        out.Add(u32(0));  // no boxes and hulls
    }
    out.Add(u32(1));
    out.Skip(0x10);
    out.Add(u32(0));  // no names of them
    out.Add(u32(0x10002));
    out.Add(u32(parts.size()));
    std::string names;
    for (const Part& part : parts) {
        out.Add(u32(names.size()));
        names += part.name + '\0';
    }
    for (const Part& part : parts) {
        out.Add(part.start);
    }
    for (const Part& part : parts) {
        out.Add(part.word);
    }
    for (const Part& part : parts) {
        out.Add(part.attribute);
    }
    for (const Part& part : parts) {
        out.Add(part.ground);
    }
    out.Skip(4 * parts.size());  // all of them are on
    for (size_t i = 0; i < parts.size(); i++) {
        out.Add(u16(i));
    }
    out.Add(u32(names.size()));
    out.bytes.insert(out.bytes.end(), names.begin(), names.end());
    out.Add(u16(parts.size()));
    for (size_t i = 0; i < parts.size(); i++) {  // the first holds the others
        out.Add(u16(i));
        out.Add(u8(0));
        out.Add(u8(i == 0 ? parts.size() - 1 : 0));
    }
    Vec low = {1e9f, 1e9f, 1e9f}, high = {-1e9f, -1e9f, -1e9f};
    for (const Vec& place : places) {
        for (int i = 0; i < 3; i++) {
            low[i] = std::min(low[i], place[i]);
            high[i] = std::max(high[i], place[i]);
        }
    }
    out.Add(u32(3));  // the mesh
    out.Add(u16(0));
    out.Skip(sizeof(u16) + sizeof(u64) + 2 * sizeof(u32));
    char meshName[64] = "star_haven";
    out.Add(meshName);
    out.Add(s32(0));
    out.Add(u32(places.size()));
    out.Add(u32(faces.size()));
    out.Skip(3 * sizeof(Vec));
    out.Add(low);
    out.Add(high);
    for (const Vec& place : places) {
        out.Add(place);
    }
    for (const std::array<u32, 3>& face : faces) {
        out.Add(face);
        out.Add(Normalize(Cross(Subtract(places[face[1]], places[face[0]]), Subtract(places[face[2]], places[face[0]]))));
    }
    out.Skip(0xc);  // no meshes that move, and so the bounds of nothing
    for (const f32 bound : {1e5f, 1e5f, 1e5f, -1e5f, -1e5f, -1e5f}) {
        out.Add(bound);
    }
    *mesh = out.bytes;

    Writer search;  // one part of the tree with everything in it: there is little
    const Vec middle = {(low[0] + high[0]) / 2.0f, 0.0f, (low[2] + high[2]) / 2.0f};
    const f32 size = std::max(high[0] - low[0], high[2] - low[2]) / 2.0f + 1.0f;
    search.Skip(4 * sizeof(u32));
    search.Add(size);
    search.Add(1.0f);
    search.Skip(0xc);
    search.Add(u32(1));
    search.Add(u32(faces.size()));
    search.Add(middle);
    search.Add(size);
    search.Skip(2 * sizeof(u32));
    search.Add(u32(faces.size()));
    for (u32 i = 0; i < faces.size(); i++) {
        search.Add(i);
    }
    *tree = search.bytes;
}

/** The camera's road through one of the palace's halls, a straight one, becomes ours: along the plaza. */
bool MakeCamera(Bytes* file) {
    const char* const CURVE = "CamCrv_Floor";
    const auto curve = std::search(file->begin(), file->end(), CURVE, CURVE + strlen(CURVE));
    if (curve == file->end()) {
        return false;
    }
    const u64 at = u64(curve - file->begin());
    const u64 points = 0x40 + 116;  // after the camera's angle and the outlines of the floor
    if (at + 0x10c > file->size() || at < points + 8 * sizeof(Vec)) {
        return false;
    }
    const f32 HALF = 45.0f, DEPTH = -12.0f;  // it goes no further than this to a side: there Mario is seen until the walkway ends
    const f32 places[4] = {-10000.0f, -HALF, HALF, 10000.0f};
    for (int i = 0; i < 4; i++) {
        Put(file, points + i * sizeof(Vec), Vec{places[i], 0.0f, DEPTH});
    }
    Put(file, at + 0x44, 3.6f);    // the height it looks at
    Put(file, at + 0x5c, 14.0f);   // how far it follows Mario to the front and to the back
    Put(file, at + 0x60, 14.0f);
    Put(file, at + 0x6c, 64.0f);   // its distance
    Put(file, at + 0x78, 11.0f);   // its angle from above
    Put(file, at + 0x97, u8(0));   // the hall's lower end
    Put(file, at + 0x98, Vec{-90.0f, 0.0f, -70.0f});
    Put(file, at + 0xa4, Vec{90.0f, 0.0f, 40.0f});
    Put(file, at + 0xbc, s32(0));  // no floor of its own, and no outline
    Put(file, at + 0xc4, s32(0));
    return true;
}

bool WriteFile(const stdfs::path& file, const Bytes& bytes) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    return bool(out.flush());
}

const Triangles* FindSky(const GameCubeMap& map) {
    for (const Joint& joint : map.joints) {
        const auto found = joint.parts.find("hv_sky_v");
        if (found != joint.parts.end()) {
            return &found->second;
        }
    }
    return nullptr;
}

}  // namespace

const char* const ROOM = "tik_hv";

const std::vector<PicturePlace>& GetPictures() {
    static const std::vector<PicturePlace> s_Pictures = {
        {"FortB1", "floor.picture"}, {"FortB2", "trim.picture"},  {"FortC1", "column.picture"},   {"FortC2", "gold.picture"},
        {"Road", "rim.picture"},     {"Cliff_MM", "sky.picture"}, {"FortC1_MM", "holes.picture"},
    };
    return s_Pictures;
}

bool HasFiles(const stdfs::path& folder) {
    std::ifstream in(folder / VERSION_FILE);
    std::string version;
    return std::getline(in, version) && version == VERSION;
}

bool MakeFiles(const stdfs::path& folder, const ReadFile& read) {
    if (HasFiles(folder)) {
        return true;
    }
    std::error_code error;
    stdfs::create_directories(folder, error);
    const GameCubeMap map;
    const Triangles* sky = FindSky(map);
    Bytes model, camera, mesh, tree;
    Pictures pictures;
    if (sky == nullptr || !read(std::string(MODEL) + ".bfres", &model) || !read(CAMERA, &camera)) {
        fprintf(stderr, "[star_haven] the game's files for the room can't be read\n");
        return false;
    }
    if (!MakePictures(read, *sky, &pictures) || !MakeModel(map, GetHeights(*sky), &model) || !MakeCamera(&camera)) {
        fprintf(stderr, "[star_haven] the room can't be made from these files\n");
        return false;
    }
    MakeCollision(map, &mesh, &tree);
    const stdfs::path name = folder / ROOM;
    const auto with = [&name](const char* extension) {
        stdfs::path file = name;
        file += extension;
        return file;
    };
    bool isGood = WriteFile(with(".bfres"), model) && WriteFile(with(".cam"), camera) && WriteFile(with(".csb"), mesh) && WriteFile(with(".ctb"), tree);
    // The light that the meadow's surroundings throw back is good for this one, too.
    for (const char* extension : {".probe.bntx", ".probe.header"}) {
        Bytes light;
        if (read(std::string(MODEL) + extension, &light)) {
            isGood = WriteFile(with(extension), light) && isGood;
        }
    }
    for (const PicturePlace& place : GetPictures()) {
        const std::string file = place.file;
        isGood = WritePicture(folder / file, pictures[file.substr(0, file.find('.'))]) && isGood;
    }
    if (!isGood) {
        fprintf(stderr, "[star_haven] the room's files can't be written\n");
        return false;
    }
    std::ofstream(folder / VERSION_FILE) << VERSION << "\n";
    return HasFiles(folder);
}

bool ReadPictureFile(const stdfs::path& file, u32* width, u32* height, std::vector<u8>* pixels) {
    std::ifstream in(file, std::ios::binary);
    u32 size[2] = {};
    if (!in.read(reinterpret_cast<char*>(size), sizeof(size)) || size[0] == 0 || size[1] == 0 || size[0] > 4096 || size[1] > 4096) {
        return false;
    }
    *width = size[0];
    *height = size[1];
    pixels->resize(size_t(size[0]) * size[1] * 4);
    return bool(in.read(reinterpret_cast<char*>(pixels->data()), std::streamsize(pixels->size())));
}

}  // namespace star_haven
}  // namespace pce
