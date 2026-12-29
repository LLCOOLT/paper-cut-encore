#pragma once
// The face of the friend whom a boss holds, in a bubble over the boss's head, until he is beaten.
#include <memory>

namespace wld {
namespace base {
class Model;
}
}  // namespace wld

namespace linked {

class StandIn;

class BossFace {
public:
    BossFace();
    ~BossFace();
    /** Every frame, after the world has moved. `boss`: he as he stands about the world, null: he doesn't. `top`: how high his head is, in the lengths of a character. */
    void Update(wld::base::Model* boss, int fight, float top);

private:
    std::unique_ptr<StandIn> m_Paper;
    int m_Member = 0;
    float m_Size = 0.0f;  // it comes and goes
    float m_Time = 0.0f;
};

}  // namespace linked
