// How far Mario's HP, FP and BP can rise.
#include <algorithm>

#include "encore/adventure.h"
#include "paper_cut/fights_rules.h"

s32 pce_GetStatCap(s32 stat) {
    // The steps of a level-up (10 + 5n HP, 5 + 5n FP, 3 + 3n BP) end on these; the displays have room for three digits.
    static const s32 s_Caps[3][3] = {{200, 200, 99}, {400, 400, 198}, {995, 995, 999}};
    return s_Caps[std::clamp(pce::fights::GetRule("stat_caps"), 0, 2)][stat];
}
