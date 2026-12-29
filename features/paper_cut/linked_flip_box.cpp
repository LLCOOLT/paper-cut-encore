#include "linked_flip_box.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "framework/kit.h"
#include "linked_paper.h"
#include "port/pm64.h"
#include "port/spm.h"
#include "port/spm_sound.h"
#include "wld/cam/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"


namespace linked {
namespace {

using namespace pce;
using math::Vec3;

const int CARD_FRAMES = 30, RING_FRAMES = 60, FADE_FROM = 46, FADES = 8;  // the card's two turns, the ring's life
const float PIXEL = 0.09f;                                               // of that game's picture, in lengths of this one's rooms
const float INNER = 2.484f, OUTER = 4.984f;                              // the ring's own size
const float BOX_HIGH = 160.0f * PIXEL, BOX_WIDE = BOX_HIGH * 4.0f / 3.0f, CHEST = 2.2f;
const int RING_SIZE = 256;

int s_Frame = -1;  // -1: none
bool s_IsDue = false;
std::shared_ptr<const Picture> s_Rings[FADES], s_Box;
std::unique_ptr<StandIn> s_RingPaper, s_BoxPaper;

unsigned Read32(const uint8_t* p) { return unsigned(p[0]) << 24 | unsigned(p[1]) << 16 | unsigned(p[2]) << 8 | p[3]; }

/** The disc's soft quarter of a circle, 64 by 64. */
bool ReadQuarter(std::vector<uint8_t>* rgba) {
    size_t size = 0;
    uint8_t* const file = static_cast<uint8_t*>(portSpmLoad("eff/effdata.tpl", 16u << 20, &size));
    const unsigned NUMBER = 1;
    bool isRead = false;
    if (file != nullptr && size > 12 && Read32(file) == 0x0020af30u && Read32(file + 4) > NUMBER) {
        const size_t entry = size_t(Read32(file + 8)) + NUMBER * 8;
        const size_t head = entry + 8 <= size ? Read32(file + entry) : size;
        if (head + 12 <= size && Read32(file + head) == (64u << 16 | 64u)) {
            const size_t data = Read32(file + head + 8);
            rgba->resize(64 * 64 * 4);
            isRead = data < size && size - data >= 64 * 64 * 4 && portPm64DecodeTexture(file + data, static_cast<int>(Read32(file + head + 4)), 64, 64, rgba->data()) != 0;
        }
    }
    free(file);
    return isRead;
}

/** The ring as a picture, once for each step of its fading. */
bool MakePictures() {
    static bool s_IsMade = false, s_IsGood = false;
    if (s_IsMade) {
        return s_IsGood;
    }
    s_IsMade = true;
    std::vector<uint8_t> quarter;
    if (!ReadQuarter(&quarter)) {
        fprintf(stderr, "[flip3d] no ring on the disc: the view turns at once\n");
        return false;
    }
    std::vector<uint8_t> ring(RING_SIZE * RING_SIZE * 4, 0);
    const float middle = RING_SIZE * 0.5f;
    for (int fade = 0; fade < FADES; fade++) {
        for (int y = 0; y < RING_SIZE; y++) {
            for (int x = 0; x < RING_SIZE; x++) {
                const float dx = (x + 0.5f - middle) / middle, dy = (y + 0.5f - middle) / middle, far = hypotf(dx, dy) * OUTER;
                uint8_t* const to = &ring[(static_cast<size_t>(y) * RING_SIZE + x) * 4];
                memset(to, 0, 4);
                if (far < INNER || far >= OUTER) {
                    continue;
                }
                // Each quarter of it shows the picture's arc: its outer edge a length from the picture's corner, its inner one 0.62.
                const float length = (0.62f + 0.38f * (far - INNER) / (OUTER - INNER)) / (far / OUTER);
                const int u = std::clamp(static_cast<int>((1.0f - fabsf(dx) * length) * 64.0f), 0, 63), v = std::clamp(static_cast<int>((1.0f - fabsf(dy) * length) * 64.0f), 0, 63);
                const uint8_t light = quarter[(static_cast<size_t>(v) * 64 + u) * 4];
                to[0] = to[1] = to[2] = light;
                to[3] = static_cast<uint8_t>(light * (FADES - fade) / FADES);
            }
        }
        // (a length of 1 from its middle to its edge)
        s_Rings[fade] = MakePicture(ring.data(), RING_SIZE, RING_SIZE, middle, middle, 1.0f / middle, false);
    }
    std::vector<uint8_t> box(32 * 24 * 4, 0);
    for (size_t i = 3; i < box.size(); i += 4) {
        box[i] = 255;
    }
    s_Box = MakePicture(box.data(), 32, 24, 16.0f, 12.0f, BOX_HIGH / 24.0f, false);
    s_IsGood = s_Rings[0] != nullptr && s_Box != nullptr;
    return s_IsGood;
}

float GetRingScale(float frame) { return 2.0f + 116.0f * powf(std::clamp((frame - 1.0f) / 39.0f, 0.0f, 1.0f), 2.7f); }

void Show() {
    wld::fld::player::Player* const mario = features::GetPlayer();
    wld::base::Model* const body = mario != nullptr ? mario->m_ModelLoads.m_Model.get() : nullptr;
    if (s_Frame < 0 || body == nullptr) {
        if (s_RingPaper != nullptr) {
            s_RingPaper->Stand(nullptr, nullptr, Vec3(0.0f, 0.0f, 0.0f), 1.0f);
            s_BoxPaper->Stand(nullptr, nullptr, Vec3(0.0f, 0.0f, 0.0f), 1.0f);
        }
        return;
    }
    if (s_RingPaper == nullptr) {
        s_RingPaper = std::make_unique<StandIn>(false);
        s_BoxPaper = std::make_unique<StandIn>(false);
    }
    // They stand across the view, the box behind Mario and the ring before him.
    const f32* const eye = reinterpret_cast<const f32*>(&wld::cam::GetCamera()->m_View->m_Eye);
    const Vec3 chest = mario->m_Position + Vec3(0.0f, CHEST, 0.0f);
    const f32 x = eye[0] - chest.get_x(), z = eye[2] - chest.get_z(), length = std::max(hypotf(x, z), 0.01f), turn = atan2f(x, z);
    const Vec3 near(x / length, 0.0f, z / length);
    s_BoxPaper->Stand(body, s_Frame < 2 * CARD_FRAMES ? s_Box : nullptr, chest - near * 1.2f, 1.0f, turn);
    const int fade = std::clamp((s_Frame - FADE_FROM) * FADES / (RING_FRAMES - FADE_FROM), 0, FADES - 1);
    s_RingPaper->Stand(body, s_Frame < RING_FRAMES ? s_Rings[fade] : nullptr, chest + near * 1.2f, GetRingScale(static_cast<float>(s_Frame)) * 2.0f * OUTER * PIXEL, turn);
}

/** Mario turns like the card in the box: a quarter until the view turns, and the other quarter after it. */
void TurnMario(bool isOver) {
    wld::fld::player::Player* const mario = features::GetPlayer();
    if (mario == nullptr) {
        return;
    }
    const f32 part = isOver ? 1.0f : std::max(fabsf(cosf(static_cast<f32>(s_Frame) / CARD_FRAMES * 1.5707964f)), 0.03f);
    mario->m_Scale = Vec3(part, 1.0f, 1.0f);
}

features::EachFrame s_EachFrame([] {
    if (s_Frame < 0) {
        return;
    }
    if (features::GetPlayer() == nullptr || wld::fld::g_Manager->isBattle()) {
        EndFlipBox();
        return;
    }
    s_Frame++;
    if (s_Frame == CARD_FRAMES) {
        s_IsDue = true;
    }
    if (s_Frame <= 2 * CARD_FRAMES) {
        TurnMario(s_Frame == 2 * CARD_FRAMES);
    }
    if (s_Frame > RING_FRAMES) {
        EndFlipBox();
    }
});

AfterWorld s_World(Show);

}  // namespace

bool BeginFlipBox() {
    if (s_Frame >= 0 || !MakePictures()) {
        return false;
    }
    s_Frame = 0;
    s_IsDue = false;
    portSpmSfxPlay("SFX_P_MARIO_3D2D_EFFECT1", 127, 64, 1.0f);
    portSpmSfxPlay("SFX_P_MARIO_3D2D_CURSOR1", 127, 64, 1.0f);
    fprintf(stderr, "[flip3d] the box and the ring\n");
    return true;
}

bool IsFlipDue() {
    const bool isDue = s_IsDue;
    s_IsDue = false;
    return isDue;
}

bool IsFlipBoxOn() { return s_Frame >= 0; }

void EndFlipBox() {
    if (s_Frame >= 0) {
        s_Frame = -1;
        s_IsDue = false;
        TurnMario(true);
    }
}

}  // namespace linked
