#pragma once
// Where Luigi's partners wait who can join now (luigi_join.cpp).
#include <vector>

namespace linked {

struct WaitingFriend {
    int member;
    const char* where;  // Paper Cut's words for the place, for portTrGame
};
std::vector<WaitingFriend> GetWaitingFriends();

}  // namespace linked
