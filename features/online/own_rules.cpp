// "Each in their own game": the flags and words that aren't simply "either has it" or "the higher" when two files are joined, by Paper
// Cut's table (port/online_share.h). It has the GameCube game's numbers, which import_saves/gamecube_tables.inc has by their names here.
#include <iterator>
#include <map>
#include <string>

#include "own_files.h"
#include "port/online_share.h"

namespace pce {
namespace online {
namespace {

struct Pair {
    int number;
    const char* name;
};
struct StoryFlag {
    const char* event;
    const char* flag;
};
#include "import_saves/gamecube_tables.inc"

struct Row {
    int first, last, chapter, rule;
};
#define TO_ROW_OF(first, last, chapter, rule, what) {first, last, chapter, SHARE_##rule},
#define TO_ROW(...) TO_ROW_OF(__VA_ARGS__)  // (SHARE_GSW_OF stands for two of them)
const Row s_WordRows[] = {PORT_SHARE_GSW(TO_ROW)}, s_FlagRows[] = {PORT_SHARE_GSWF(TO_ROW)};
#undef TO_ROW
#undef TO_ROW_OF

template <size_t PAIRS, size_t ROWS>
void AddRules(const Pair (&pairs)[PAIRS], const Row (&rows)[ROWS], std::map<std::string, OwnRule>* rules) {
    for (const Pair& pair : pairs) {
        for (const Row& row : rows) {
            if (pair.number < row.first || pair.number > row.last) {
                continue;
            }
            if (row.rule == SHARE_STORY) {
                (*rules)[pair.name] = OWN_RULE_STORY;
            } else if (row.rule == SHARE_SET && row.chapter == 0) {
                (*rules)[pair.name] = OWN_RULE_TROUBLE;
            }
        }
    }
}

}  // namespace

OwnRule GetOwnRule(const std::string& name) {
    static const std::map<std::string, OwnRule> s_Rules = [] {
        std::map<std::string, OwnRule> rules;
        AddRules(WORDS, s_WordRows, &rules);
        AddRules(FLAGS, s_FlagRows, &rules);
        return rules;
    }();
    const auto it = s_Rules.find(name);
    return it != s_Rules.end() ? it->second : OWN_RULE_MORE;
}

}  // namespace online
}  // namespace pce
