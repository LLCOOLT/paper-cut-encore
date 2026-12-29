#pragma once
// A paper character that belongs to nobody in the game: only a model, without a character that moves, talks or is bumped
// into. The costumes and the stickers of characters are such figures. Main thread only, unless it says otherwise.

#include <memory>
#include <string>
#include <vector>

#include "math/matrix.h"
#include "types.h"

namespace gfx {
class SceneObj;
namespace models {
class DefaultObj;
}  // namespace models
}  // namespace gfx
namespace wld {
namespace base {
class Model;
}  // namespace base
namespace fld {
namespace data {
struct ModelSet;
}  // namespace data
}  // namespace fld
namespace chr {
class ModelCtrl;
}  // namespace chr
}  // namespace wld

namespace pce {
namespace wardrobe {

/** The render object `index` of the model, or null. */
gfx::models::DefaultObj* GetObj(const wld::base::Model* model, size_t index);

/**
 * It stands in the scene of `host`, another model, and is deleted when that one is, because the scene's memory goes soon
 * after. From then on isGone() is true, and all that is left to do with it is to delete it.
 */
class Figure {
public:
    /** Asks for the files of the characters ("KURTG"); the game's loading thread reads them. */
    Figure(const wld::base::Model* host, const std::vector<std::string>& files, bool isBattle);
    /** One without a host, in a scene that stays: who made it deletes it. */
    Figure(gfx::SceneObj* scene, const std::vector<std::string>& files);
    /** The same with the files and the motions of one of the game's own sets, also one that isn't of paper. */
    Figure(gfx::SceneObj* scene, const wld::fld::data::ModelSet* set);
    ~Figure();
    Figure(const Figure&) = delete;
    Figure& operator=(const Figure&) = delete;

    const wld::base::Model* getHost() const { return m_Host; }
    bool isGone() const { return m_Loads == nullptr; }
    /** Makes the model once the files are there, hidden, a render object for each file. True: just now. */
    bool build();
    /** Null until it is made. */
    wld::base::Model* getModel() const;
    /** Where it stands from now on. */
    void setPlace(const math::Mtx43& place);
    void show(bool isShown);
    /** What the game's own functions for characters take. */
    wld::chr::ModelCtrl* getLoads() const { return m_Loads.get(); }

    /** For pce_ForgetWearer, from any thread. */
    static void ForgetHost(const wld::base::Model* host);

private:
    void ask(const std::vector<std::string>& files, bool isBattle);

    const wld::base::Model* m_Host;
    std::unique_ptr<wld::chr::ModelCtrl> m_Loads;
};

}  // namespace wardrobe
}  // namespace pce
