#pragma once
// The characters of Super Paper Mario and Sticker Star. Their models, read from the player's own disc or ROM and posed by Paper
// Cut's code (port/spm_stage.h), are drawn into pictures here, which stand in this game's world as paper (linked_paper.h).
#include <memory>
#include <string>

#include "linked_paper.h"
#include "port/anim_recipe.h"

namespace linked {

/** How a model is seen. */
struct View {
    float turn = 0.0f;  // round the upright axis, in degrees; 0: as paper, looking to the left
    float tip = 0.0f;   // towards the one who looks, in degrees
    float size = 1.0f;  // 1: as big beside Mario as in its own game
    bool isMirrored = false;  // looking to the right
    float lift = 0.0f;  // over the place where it stands, in the GameCube game's lengths (Mario is about 22 high)
};

class Figure {
public:
    /** `file`: a model of Super Paper Mario's disc ("e_kuribo"). */
    static Figure& GetSpm(const std::string& file);
    /** `file`: a model of Sticker Star ("p_lucie02"). */
    static Figure& GetStickerStar(const std::string& file);
    /** `file`: a figure of the GameCube disc ("c_kinopio"). */
    static Figure& GetDisc(const std::string& file);
    /** A figure of the GameCube disc with the motions that a recipe (port/anim_recipe.h) adds to it. */
    static Figure& GetMade(const PortRecipe& recipe);
    /** `model`: a model of a character pack (port/char_pack.h), as its character.txt names it. */
    static Figure& GetPack(int pack, const std::string& model);

    /** False while it is still being read, and for good when it can't be. The first question has it read. */
    bool IsReady();
    /** The number of an animation, -1 when the model hasn't got it. */
    int FindAnim(const char* name);
    int GetAnimCount();
    const char* GetAnimName(int anim);
    /** How long it plays, in frames. */
    float GetLength(int anim);

    /** The model at a frame of an animation. The same moment is drawn once. Null when nothing is to be seen. */
    std::shared_ptr<const Picture> GetPicture(int anim, float frame, const View& view);
    /** The same for the port's own layer, with what one of its pixels is long (linked_paper.h's lengths). */
    std::shared_ptr<const SpriteImage> GetImage(int anim, float frame, const View& view, float* pixel);

    /** Lets go of the model and its pictures; whoever asks again has it read anew. */
    void Release();
    /** Every frame: the same for all models that nobody has asked for in a minute, and for pictures when there are too many. */
    static void Tidy();

    /** The heights of the model's lower and upper end over the place where it stands. */
    void GetHeights(float* bottom, float* top);
    /** The same of how it stands as this animation begins. */
    void GetHeights(int anim, float* bottom, float* top);
    /** The corners of its triangles as this animation begins, three after each other: aside and up of where it stands. */
    void GetCorners(int anim, std::vector<std::pair<float, float>>* corners);

private:
    struct State;
    explicit Figure(std::shared_ptr<State> state) : m_State(std::move(state)) {}
    static Figure& Get(const std::string& file, int game);
    std::shared_ptr<State> m_State;
};

/** How a Pixl stands in a partner's place: he floats, and a butterfly is turned so that her wings are seen. */
View GetPixlView(Figure* figure, int pixl);

/** A character with one of these models in the place of his own. */
class Actor {
public:
    explicit Actor(bool isBattle) : m_StandIn(isBattle) {}

    /** Every frame, after the world has moved. `anim` below 0 or no figure gives him his own look back. */
    void Update(wld::base::Model* character, Figure* figure, int anim, float speed, const View& view);
    /** Another look stands in this character's place already. */
    bool IsTaken(const wld::base::Model* character) const { return m_StandIn.IsTaken(character); }

private:
    StandIn m_StandIn;
    Figure* m_Figure = nullptr;
    int m_Anim = -1;
    float m_Frame = 0.0f;
};

}  // namespace linked
