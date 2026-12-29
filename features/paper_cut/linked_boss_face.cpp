// As in Paper Cut (portBossBadgeDraw in port/src/aurora/pm64_story_aurora.c): a bubble with its tail down to the head, bobbing
// gently, in the world, so that a wall before it hides it. Two friends take turns. Only while Mario can walk.
#include "linked_boss_face.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <vector>

#include "framework/kit.h"
#include "linked_face_icon.h"
#include "linked_joining.h"
#include "linked_paper.h"
#include "port/pm64.h"
#include "wld/base/model.h"

namespace linked {
namespace {

const int WIDTH = 164, HEIGHT = 196;  // of the picture, in pixels
const float RADIUS = 72.0f, MIDDLE_X = 76.0f, MIDDLE_Y = 76.0f, TAIL_Y = 186.0f;
const float BUBBLE = 3.0f;  // the bubble's width in the lengths of a character
const float SHADOW = 6.0f;

/** How much of the pixel the bubble covers, 0 to 1. */
float GetCover(float x, float y) {
    const float dx = x - MIDDLE_X, dy = y - MIDDLE_Y;
    float inside = RADIUS - sqrtf(dx * dx + dy * dy);
    if (dy > 0.0f && y < TAIL_Y) {
        const float half = 26.0f * (TAIL_Y - y) / (TAIL_Y - MIDDLE_Y - 40.0f);
        inside = std::max(inside, std::min(half, 26.0f) - fabsf(dx));
    }
    return std::clamp(inside + 0.5f, 0.0f, 1.0f);
}

/** The bubble with the face in it: its visible pixels in the middle, as big as there is room. Null when he has no face. */
std::shared_ptr<const Picture> MakeBubble(int member) {
    std::vector<uint8_t> face;
    if (!ReadFace(member, &face)) {
        return nullptr;
    }
    int left = FACE_SIZE, right = -1, upper = FACE_SIZE, lower = -1;
    for (int y = 0; y < FACE_SIZE; y++) {
        for (int x = 0; x < FACE_SIZE; x++) {
            if (face[(y * FACE_SIZE + x) * 4 + 3] > 40) {
                left = std::min(left, x);
                right = std::max(right, x);
                upper = std::min(upper, y);
                lower = std::max(lower, y);
            }
        }
    }
    if (right < left) {
        return nullptr;
    }
    const float span = static_cast<float>(std::max(right - left, lower - upper) + 1), room = RADIUS * 1.45f;
    std::vector<uint8_t> rgba(WIDTH * HEIGHT * 4);
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            const float white = GetCover(px, py), all = std::max(white, GetCover(px - SHADOW, py - SHADOW));
            uint8_t* const to = &rgba[(y * WIDTH + x) * 4];
            float light = all > 0.0f ? white / all : 0.0f;
            const float fx = (px - MIDDLE_X) / room * span + static_cast<float>(left + right + 1) * 0.5f - 0.5f;
            const float fy = (py - MIDDLE_Y) / room * span + static_cast<float>(upper + lower + 1) * 0.5f - 0.5f;
            float color[3] = {light * 255.0f, light * 255.0f, light * 255.0f};
            const int ix = static_cast<int>(floorf(fx)), iy = static_cast<int>(floorf(fy));
            if (ix >= 0 && iy >= 0 && ix + 1 < FACE_SIZE && iy + 1 < FACE_SIZE) {
                float sum[4] = {};
                for (int i = 0; i < 4; i++) {
                    const uint8_t* const from = &face[((iy + i / 2) * FACE_SIZE + ix + i % 2) * 4];
                    const float part = (i % 2 != 0 ? fx - ix : 1.0f - (fx - ix)) * (i / 2 != 0 ? fy - iy : 1.0f - (fy - iy)) * from[3] / 255.0f;
                    for (int c = 0; c < 3; c++) {
                        sum[c] += from[c] * part;
                    }
                    sum[3] += part;
                }
                for (int c = 0; c < 3; c++) {
                    color[c] = color[c] * (1.0f - sum[3]) + sum[c];
                }
            }
            for (int c = 0; c < 3; c++) {
                to[c] = static_cast<uint8_t>(std::clamp(color[c], 0.0f, 255.0f));
            }
            to[3] = static_cast<uint8_t>(all * 255.0f);
        }
    }
    return MakePicture(rgba.data(), WIDTH, HEIGHT, MIDDLE_X, static_cast<float>(HEIGHT) - TAIL_Y, BUBBLE / (RADIUS * 2.0f), false);
}

std::shared_ptr<const Picture> GetBubble(int member) {
    static std::map<int, std::shared_ptr<const Picture>>& s_Bubbles = *new std::map<int, std::shared_ptr<const Picture>>;
    static unsigned s_Generation = portPm64Generation();
    if (s_Generation != portPm64Generation()) {
        s_Generation = portPm64Generation();
        s_Bubbles.clear();
    }
    const auto known = s_Bubbles.find(member);
    if (known != s_Bubbles.end() && known->second != nullptr) {
        return known->second;
    }
    return s_Bubbles[member] = MakeBubble(member);
}

}  // namespace

BossFace::BossFace() = default;
BossFace::~BossFace() = default;

void BossFace::Update(wld::base::Model* boss, int fight, float top) {
    if (boss == nullptr) {
        m_Paper.reset();
        m_Size = 0.0f;
        return;
    }
    const float COMES = 0.2f;     // of its size in a frame
    const float TURN = 75.0f;     // frames for each of two faces
    m_Time += 1.0f;
    int held[2] = {};
    const int count = GetHeld(fight, held);
    const int now = count == 2 && fmodf(m_Time, TURN * 2.0f) >= TURN ? held[1] : held[0];
    const bool isWanted = count > 0 && top > 0.0f && pce::features::IsFieldFree();
    if (isWanted && (m_Size <= 0.0f || m_Member == 0)) {
        m_Member = now;
    }
    const bool isComing = isWanted && m_Member == now;  // (the next face once this one has gone)
    m_Size = std::clamp(m_Size + (isComing ? COMES : -COMES), 0.0f, 1.0f);
    const std::shared_ptr<const Picture> bubble = m_Size > 0.0f && top > 0.0f ? GetBubble(m_Member) : nullptr;
    if (bubble == nullptr) {
        m_Paper.reset();
        return;
    }
    if (m_Paper == nullptr) {
        m_Paper = std::make_unique<StandIn>(false);
    }
    boss->getSrt().update();
    float m[4][4];
    memcpy(m, &boss->getSrt().m_WorldMatrix._m, sizeof(m));
    const float length = sqrtf(m[1][0] * m[1][0] + m[1][1] * m[1][1] + m[1][2] * m[1][2]);
    const float size = m_Size * m_Size * (3.0f - 2.0f * m_Size);
    const float up = top + 0.15f + 0.15f * sinf(m_Time * 0.14f + static_cast<float>(fight) * 1.3f);
    const float before = 0.6f;  // towards the one who looks, so that it isn't in the boss's own picture
    m_Paper->Stand(boss, bubble, math::Vec3(m[3][0], m[3][1] + up * length, m[3][2] + before * length), length * size);
}

}  // namespace linked
