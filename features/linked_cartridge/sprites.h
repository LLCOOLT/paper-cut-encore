#pragma once
// The paper sprites of a linked cartridge. A sprite is a set of small pictures with 16 colours, palettes for them, and
// animations. An animation moves several parts at once, each with a list of commands of its own: show a picture, wait,
// move, turn, scale, jump back.

#include <vector>

#include "bytes.h"

namespace pce {
namespace cartridge {

/** A picture as 8-bit RGBA, rows from the top. */
struct Picture {
    int width = 0;
    int height = 0;
    Bytes pixels;
};

class Sprite {
public:
    /** Takes an unpacked sprite. False when its lists do not fit into it. */
    bool Open(Bytes&& data);

    int GetPictureCount() const { return static_cast<int>(m_Pictures.size()); }
    int GetPaletteCount() const { return static_cast<int>(m_Palettes.size()); }
    int GetAnimationCount() const { return static_cast<int>(m_Animations.size()); }
    /** A picture in its own palette, or in `palette` when that is not -1. False: there is no such picture. */
    bool GetPicture(int index, int palette, Picture* out) const;

    struct Part {
        View commands;  // numbers of 16 bits
        int x, y, z;    // where it rests
    };
    /** The parts of an animation, in the order they are drawn; empty when there is no such animation. */
    std::vector<Part> GetParts(int animation) const;

private:
    std::vector<uint32_t> ReadList(size_t at, size_t most) const;

    Bytes m_Data;
    std::vector<uint32_t> m_Pictures, m_Palettes, m_Animations;  // where each begins
};

/** The number of sprites of characters in the sprite section, 0 when it is damaged. */
int GetSpriteCount(const View& section);
/** Unpacks one of them. */
bool OpenSprite(const View& section, int index, Sprite* out);

/** Plays an animation of a sprite, which has to stay where it is meanwhile. */
class AnimationPlayer {
public:
    /** What to draw of one part now. Lengths are pixels, y upwards; angles are degrees. */
    struct Part {
        int picture = -1;  // -1: nothing
        int palette = -1;  // -1: the picture's own
        float x = 0, y = 0, z = 0;
        float turnX = 0, turnY = 0, turnZ = 0;
        float scaleX = 1, scaleY = 1, scaleZ = 1;
    };

    void Start(const Sprite* sprite, int animation);
    /** Goes on by `frames` 60ths of a second. */
    void Step(float frames);
    const std::vector<Part>& GetParts() const { return m_Shown; }

private:
    struct State {
        Sprite::Part source;
        size_t at = 0;       // the next command
        float wait = 0;
        int loops = 0;
        int parent = -1;     // the part it moves with
        float offset[3] = {};
        float place[3] = {};  // with its parent's
    };
    void StepPart(State* state, Part* shown, float frames);

    std::vector<State> m_States;
    std::vector<Part> m_Shown;
};

}  // namespace cartridge
}  // namespace pce
