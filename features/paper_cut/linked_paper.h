#pragma once
// Characters of other games as paper in this one's world: a picture in the place of a character's model. The character stays
// who he is for the game, which moves him, turns him and hides him; only what is drawn is another's.
#include <stdint.h>

#include <memory>
#include <vector>

#include "math/matrix.h"
#include "math/vector.h"
#include "types.h"

namespace wld {
namespace base {
class Model;
}  // namespace base
}  // namespace wld

typedef struct Pm64Anim Pm64Anim;

namespace gfx {
namespace models {
class DefaultObj;
}  // namespace models
}  // namespace gfx

namespace linked {

struct Texture;  // linked_paper.cpp

/** A picture that the graphics card has, and where its character stands in it. */
struct Picture {
    std::shared_ptr<Texture> texture;
    // In the character's own lengths, in which Mario is about 4 high: the edges from the point between his feet.
    float left = 0.0f, right = 0.0f, bottom = 0.0f, top = 0.0f;
};

/**
 * `rgba`, rows from the top, as a picture whose pixel is `pixel` long. `footX`, `footY`: his feet, in pixels from the left and
 * from the lower edge. `hasEdge`: with the white edge of a paper character round it. Null when it is empty.
 */
std::shared_ptr<const Picture> MakePicture(const uint8_t* rgba, int width, int height, float footX, float footY, float pixel, bool hasEdge);

/** The same without a border or an edge, to stand in for a texture of the game that has this size. */
std::shared_ptr<const Picture> MakeWholePicture(const uint8_t* rgba, int width, int height);

/** `ref`: a nn::g3d::TextureRef, which shows the picture from now on. */
void GetTextureRef(const Picture& picture, void* ref);

/** A sprite put together: `fine` pixels for each of its own, his feet as for MakePicture. */
struct SpriteImage {
    std::vector<uint8_t> rgba;
    int width = 0, height = 0, fine = 1;
    float footX = 0.0f, footY = 0.0f;
};
bool ComposeSprite(const Pm64Anim& anim, bool isSmooth, SpriteImage* out);

/**
 * What a Paper Mario 64 sprite shows now. The same moment of an animation is made once. Null when there is nothing to show.
 * `isSomebody`: he has a face, which Cool Mode puts sunglasses on; a thing that is thrown has none.
 */
std::shared_ptr<const Picture> GetSpritePicture(const Pm64Anim& anim, bool isSomebody = false);
/** The length of a pixel of that game's sprites, for a partner as tall beside Mario as he was there. */
float GetSpritePixel();

/** Shows a picture instead of the model of one character. Main thread only. */
class StandIn {
public:
    explicit StandIn(bool isBattle);
    ~StandIn();
    StandIn(const StandIn&) = delete;
    StandIn& operator=(const StandIn&) = delete;

    /** Every frame, after the world has moved. Null for either gives the character his own look back. */
    void Update(wld::base::Model* character, const std::shared_ptr<const Picture>& picture);

    /**
     * The same for one who stands beside somebody: the picture in the scene of `beside`, whose own look stays. `foot`: where the
     * picture's feet are; `length`: how long one of the characters' lengths is there; `turn`: round the upright axis, in radians.
     * Null takes it away.
     */
    void Stand(wld::base::Model* beside, const std::shared_ptr<const Picture>& picture, const math::Vec3& foot, float length, float turn = 0.0f);

    /** The same with the picture where a matrix of the characters puts it (one that `beside` had earlier), so solid: 0 to 1. */
    void Stand(wld::base::Model* beside, const std::shared_ptr<const Picture>& picture, const math::Mtx43& place, float opacity);

    /** Another stand-in shows its picture in this character's place. */
    bool IsTaken(const wld::base::Model* character) const;

private:
    /** The paper is there, belongs to this character and has the picture on it. */
    bool Hold(wld::base::Model* character, const std::shared_ptr<const Picture>& picture);
    struct State;
    std::unique_ptr<State> m_State;
};

/** Puts the picture in the place of a texture of the model, wherever its materials have it. */
void SetTexture(gfx::models::DefaultObj* obj, const char* name, const Picture& picture);
void SetMaterialTextures(gfx::models::DefaultObj* obj, const char* material, const Picture& picture);

/** The model's file whose one flat piece takes the pictures, in the game's folder of characters. */
extern const char PAPER_FILE[];

/** The paper as a layout has it: a model of that file whose piece shows a picture. */
class PaperPiece {
public:
    /** `scale`, `move`: how the model has to be put so that the picture has its size and its feet are at 0. False: it is not as it should be. */
    bool Put(gfx::models::DefaultObj* obj, const std::shared_ptr<const Picture>& picture, math::Vec3* scale, math::Vec3* move);

private:
    /** `obj` is just made: only its one piece shows. */
    bool Prepare(gfx::models::DefaultObj* obj);
    gfx::models::DefaultObj* m_Obj = nullptr;
    bool m_IsGood = false;
    math::Vec3 m_Min, m_Max;  // the piece in its model
    std::shared_ptr<const Picture> m_Picture;
};

/** What a character does, by the name of his animation ("N_WalkA1"). The names are alike for all of this game's characters. */
enum Doing {
    DOING_IDLE, DOING_WALK, DOING_RUN, DOING_JUMP, DOING_FALL, DOING_TALK, DOING_HURT, DOING_GLAD, DOING_ACT,
    // The others are told apart only in battle.
    DOING_TIRED, DOING_DEAD, DOING_STILL, DOING_SLEEP, DOING_DIZZY, DOING_GUARD, DOING_APPEAL, DOING_ITEM, DOING_BURN,
};
Doing GetDoing(const wld::base::Model* character);
/** The name itself; "" for a character without an animation. */
const char* GetAnimeName(const wld::base::Model* character);

/** Runs `run` in every frame in which the world has moved, before it is drawn. A global object. */
struct AfterWorld {
    explicit AfterWorld(void (*run)());
};

}  // namespace linked
