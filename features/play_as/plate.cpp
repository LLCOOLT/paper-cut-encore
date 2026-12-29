#include "plate.h"

#include <math.h>
#include <string.h>

#include <atomic>

#include "encore/models.h"
#include "port/luigi.h"
#include "types.h"

namespace pce {
namespace plate {
namespace {

std::atomic<bool> s_IsEven{false};

/** A corner of the plate, as its first buffer has it. */
struct Corner {
    f32 x, y, z;
    u32 normal;  // three times ten bits
    u8 tangent[4];
    u16 face[2];   // its place on the picture
    u16 light[2];  // and on those of light and shadow
};
static_assert(sizeof(Corner) == 28, "as in the file");

// Where the file has them. A file that differs, like a mod's, stays as it is.
const u32 PLACE_NAME = 0x10, PLACE_CORNERS = 0x6a0, PLACE_START = 0x48, PLACE_COUNT = 0x50, PLACE_BUFFERS = 0x7000;
const u32 START = 0xfb50, COUNT = 7460;

const f32 MIDDLE = 3.0446f;   // the height of the coin's middle
const f32 GROUND = 0.36f;     // how far its face lies in front, on either side
const f32 LEAST = 0.25f;      // everything of the face lies farther out than this
const f32 EDGE = 2.25f;       // the head reaches in between the even part and the rim here
const f32 LOW = 0.355f, HIGH = 0.4f;  // what is neither the ground nor the rim's beginning there

u16 Pack(f32 value) { return static_cast<u16>(fminf(fmaxf(value, 0.0f), 1.0f) * 65535.0f + 0.5f); }

u32 Read(const u8* at) {
    u32 value;
    memcpy(&value, at, sizeof(value));
    return value;
}

bool Flatten(u8* file) {
    if (memcmp(file + PLACE_CORNERS, "FVTX", 4) != 0 || Read(file + PLACE_CORNERS + PLACE_START) != START ||
        Read(file + PLACE_CORNERS + PLACE_COUNT) != COUNT) {
        return false;
    }
    Corner* const corners = reinterpret_cast<Corner*>(file + PLACE_BUFFERS + START);
    for (u32 i = 0; i < COUNT; i++) {
        Corner& corner = corners[i];
        const f32 up = corner.y - MIDDLE, distance = hypotf(corner.x, up), out = fabsf(corner.z);
        if (out <= LEAST || distance >= EDGE || (distance >= RADIUS && out >= LOW && out <= HIGH)) {
            continue;
        }
        const int side = corner.z > 0.0f ? 0 : 1;
        corner.z = side == 0 ? GROUND : -GROUND;
        corner.normal = (side == 0 ? 0x1ffu : 0x201u) << 20;
        corner.face[0] = Pack(FACE_X + FACE_SCALE * corner.x);
        corner.face[1] = Pack(FACE_Y - FACE_SCALE * up);
        corner.light[0] = Pack(LIGHT_X[side] + (side == 0 ? LIGHT_SCALE : -LIGHT_SCALE) * corner.x);
        corner.light[1] = Pack(LIGHT_Y[side] - LIGHT_SCALE * up);
    }
    return true;
}

}  // namespace

bool IsEven() { return s_IsEven; }

}  // namespace plate
}  // namespace pce

void pce_ChangeModel(void* data) {
    u8* const file = static_cast<u8*>(data);
    if (file == nullptr || memcmp(file, "FRES", 4) != 0 || strcmp(reinterpret_cast<const char*>(file) + pce::plate::Read(file + pce::plate::PLACE_NAME), pce::plate::NAME) != 0) {
        return;
    }
    pce::plate::s_IsEven = portPlayAs() != PORT_PLAY_AS_MARIO && pce::plate::Flatten(file);
}
