#pragma once
// The host's rules in the guests' games (online_rules.cpp).

#include <string>
#include <vector>

namespace pce {
namespace online {

struct RuleDifference {
    std::string key;
    int own, host;
};
/** The host's settings that change play and differ from this player's own; empty for the host himself. */
std::vector<RuleDifference> GetRuleDifferences();
/** The setting's name as its row has it, or its key. */
std::string GetRuleName(const std::string& key);
/** One of its values in words. */
std::string GetRuleValue(const std::string& key, int value);

}  // namespace online
}  // namespace pce
