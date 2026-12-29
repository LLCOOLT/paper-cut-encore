// Challenge seals: what is finished with a challenge rule on from its start is noted in the player's file. Each frame the
// rules that are off fall out of those held since the chapter began, and out of those held since the new game.
#include "encore/open_world.h"
#include "port/open_world.h"
#include "challenge_seals.h"

#include <string>

#include "adventure_core/core.h"
#include "mode_kit/kit.h"
#include "paper_cut/fights_rules.h"
#include "port/achievements.h"
#include "port/battlex.h"
#include "port/discover.h"
#include "port/tr.h"

namespace pce {
namespace challenge_seals {
namespace {

using namespace adventure;

// The file's record: rules are held as bits, in the order of RULES.
const char HELD[] = "SEAL_HELD";
const char HELD_CHAPTER[] = "SEAL_HELD_CHAPTER";  // the chapter HELD is of
const char RUN[] = "SEAL_RUN";                    // held since the new game
const char CHAPTER[] = "SEAL_CHAPTER_";           // and its number: the rules of its seal
const char BOSSES[] = "SEAL_BOSSES";              // those beaten under a rule, a bit each
const char STORY[] = "SEAL_STORY";

const s32 CHAPTERS = 9;  // the prologue and chapters 1 to 8

/** The rules a seal is for, in the order of their bits; the names are Paper Cut's. */
struct Rule {
    const char* key;  // of the challenge; null for the last two, which are none
    const char* name;
};
const Rule RULES[] = {
    {"challenge_ohko", "One-hit KO"},
    {"challenge_no_battle_items", "No items in battle"},
    {"challenge_guard", "Superguards only"},
    {"challenge_commands", "Harder attack commands"},
    {"challenge_no_levels", "No level-ups"},
    {"challenge_one_partner", "One partner only"},
    {"challenge_no_badges", "No badges"},
    {"challenge_permadeath", "Partner permadeath"},
    {"challenge_luigi", "Luigi's challenge"},
    {nullptr, "Hardcore"},
    {nullptr, "Hard"},
};
const s32 RULE_COUNT = static_cast<s32>(sizeof(RULES) / sizeof(RULES[0]));
const s32 HARDCORE = RULE_COUNT - 2;
const s32 HARD = RULE_COUNT - 1;

/** The story's step at which each chapter is over, by Paper Cut's numbers (mode_kit's GetStory): the prologue first. */
const s32 CHAPTER_ENDS[CHAPTERS] = {22, 70, 126, 177, 229, 281, 351, 381, 402};

/** The bosses who have a seal: the step right after the fight, and the enemy's number. */
struct Boss {
    s32 story;
    s32 kind;
};
const Boss SEALED_BOSSES[] = {{22, 8},   {56, 23},   {112, 34},  {158, 64},  {165, 65},  {212, 79}, {254, 93},
                              {261, 99}, {333, 107}, {373, 121}, {389, 132}, {401, 146}, {402, 150}};
const s32 BOSS_COUNT = static_cast<s32>(sizeof(SEALED_BOSSES) / sizeof(SEALED_BOSSES[0]));

s32 GetRules() {
    s32 rules = 0;
    for (s32 i = 0; i < RULE_COUNT; i++) {
        rules |= RULES[i].key != nullptr && fights::GetChallenge(RULES[i].key) != 0 ? 1 << i : 0;
    }
    rules |= GetRecord("HARDCORE_ID") != 0 ? 1 << HARDCORE : 0;
    // The places in the setting "difficulty".
    enum { LEVEL_HARD = 2, LEVEL_CUSTOM = 3, LEVEL_LEGEND = 4 };
    const s32 level = fights::GetRule("difficulty");
    const bool isHard = level == LEVEL_HARD || level == LEVEL_LEGEND ||
                        (level == LEVEL_CUSTOM && fights::GetRule("difficulty_enemy_hp") >= 150 && fights::GetRule("difficulty_enemy_attack") >= 150);
    return rules | (isHard ? 1 << HARD : 0);
}

void Tell(const std::string& what, s32 rules) {
    std::string names;
    for (s32 i = 0; i < RULE_COUNT; i++) {
        if ((rules & (1 << i)) != 0) {
            names += (names.empty() ? "" : ", ") + std::string(portTr(RULES[i].name));
        }
    }
    fights::Notice(portTr("Challenge seal"), what + "\n" + names);
}

std::string GetChapterKey(s32 chapter) { return CHAPTER + std::to_string(chapter); }

/** The chapter whose end comes next: 0 the prologue, 9 after the last. */
s32 GetPlayedChapter(s32 story) {
    s32 chapter = 0;
    while (chapter < CHAPTERS && story >= CHAPTER_ENDS[chapter]) {
        chapter++;
    }
    return chapter;
}

void SealChapter(s32 chapter, s32 held) {
    if (held != 0) {
        SetRecord(GetChapterKey(chapter).c_str(), held);
        portAchievementCounterBit("seal_chapters", chapter);
        portDiscoverUsed("challenge_seals");
        Tell(chapter == 0 ? portTr("The prologue sealed") : portTrf("Chapter %d sealed", chapter), held);
    }
    if (chapter == CHAPTERS - 1 && GetRecord(RUN) != 0) {
        SetRecord(STORY, GetRecord(RUN));
        portAchievementCounterMax("seal_story", 1);
        Tell(portTr("The whole story sealed"), GetRecord(RUN));
    }
}

void SealBoss(s32 i, s32 held) {
    if (held != 0) {
        SetRecord(BOSSES, GetRecord(BOSSES) | (1 << i));
        portAchievementCounterBit("seal_bosses", i);
        char name[64];
        Tell(portTrf("%s beaten under the rules", portBattlexEnemyName(SEALED_BOSSES[i].kind, name, sizeof(name))), held);
    }
}

void SealBosses(s32 from, s32 to) {
    for (s32 i = 0; i < BOSS_COUNT; i++) {
        if (from < SEALED_BOSSES[i].story && to >= SEALED_BOSSES[i].story) {
            SealBoss(i, GetRecord(HELD));
        }
    }
}

/** In an open world the chapters have stories of their own, begun and ended in any order: each holds its rules for itself. */
void UpdateOpen(s32 rules, bool isFresh) {
    static bool s_BossDone[BOSS_COUNT], s_EndDone[CHAPTERS];
    const auto getKey = [](s32 chapter) { return "OPEN_HELD_" + std::to_string(chapter); };
    for (s32 i = 0; i < CHAPTERS; i++) {
        const bool isDone = portStoryMomentReached(CHAPTER_ENDS[i]) != 0;
        // A chapter that hasn't begun holds the rules on now, whatever they were before.
        const s32 before = GetRecord(getKey(i).c_str());
        const s32 held = isDone && s_EndDone[i] ? 0 : i > 0 && !portOpenChapterBegun(i) ? rules : before & rules;
        if (!isDone && held != before) {
            SetRecord(getKey(i).c_str(), held);
        }
    }
    for (s32 i = 0; i < BOSS_COUNT; i++) {
        const bool isDone = portStoryMomentReached(SEALED_BOSSES[i].story) != 0;
        if (isDone && !isFresh && !s_BossDone[i]) {
            SealBoss(i, GetRecord(getKey(GetPlayedChapter(SEALED_BOSSES[i].story - 1)).c_str()));
        }
        s_BossDone[i] = isDone;
    }
    for (s32 i = 0; i < CHAPTERS; i++) {
        const bool isDone = portStoryMomentReached(CHAPTER_ENDS[i]) != 0;
        if (isDone && !isFresh && !s_EndDone[i]) {
            SealChapter(i, GetRecord(getKey(i).c_str()));
        }
        s_EndDone[i] = isDone;
    }
}

void Update() {
    static s32 s_Story = -1;  // as last seen in this file
    if (!IsOwnFile()) {
        s_Story = -1;
        return;
    }
    if (fights::GetRule("challenge_seals") == 0) {
        // (nothing goes into a file that never had one)
        if (GetRecord(HELD) != 0 || GetRecord(RUN) != 0) {
            SetRecord(HELD, 0);
            SetRecord(RUN, 0);
        }
        s_Story = -1;
        return;
    }
    const s32 rules = GetRules();
    if ((GetRecord(HELD) & ~rules) != 0 || (GetRecord(RUN) & ~rules) != 0) {
        SetRecord(HELD, GetRecord(HELD) & rules);
        SetRecord(RUN, GetRecord(RUN) & rules);
    }
    if (pce_IsOpenWorld()) {
        UpdateOpen(rules, s_Story != -2);
        s_Story = -2;
        return;
    }
    const s32 story = modes::GetStory();
    if (story == s_Story) {
        return;
    }
    const s32 chapter = GetPlayedChapter(story);
    if (s_Story >= 0 && story > s_Story) {
        const s32 last = GetPlayedChapter(s_Story);
        // A jump over chapters earns nothing.
        if (chapter <= last + 1) {
            SealBosses(s_Story, story);
        }
        if (chapter == last + 1) {
            SealChapter(last, GetRecord(HELD_CHAPTER) == last ? GetRecord(HELD) : 0);
        }
        if (chapter != last && (rules != 0 || GetRecord(HELD_CHAPTER) != 0)) {
            SetRecord(HELD, chapter == last + 1 ? rules : 0);
            SetRecord(HELD_CHAPTER, chapter);
        }
    }
    s_Story = story;
}
FrameFunction s_Update(Update);

s32 s_Counts[4];  // of the files in the file select

}  // namespace

void Begin() {
    const s32 rules = fights::GetRule("challenge_seals") != 0 ? GetRules() : 0;
    if (rules != 0) {
        SetRecord(HELD, rules);
        SetRecord(RUN, rules);
        SetRecord("OPEN_HELD_0", rules);  // (an open world's prologue)
    }
}

void NoteFile(s32 slot) {
    s_Counts[slot] = GetRecord(STORY) != 0 ? 1 : 0;
    for (s32 i = 0; i < CHAPTERS; i++) {
        s_Counts[slot] += GetRecord((CHAPTER + std::to_string(i)).c_str()) != 0 ? 1 : 0;
    }
    for (s32 bosses = GetRecord(BOSSES); bosses != 0; bosses &= bosses - 1) {
        s_Counts[slot]++;
    }
}

}  // namespace challenge_seals
}  // namespace pce

/** The seals of a file in the file select: of chapters, bosses and the story; none with the setting off. */
extern "C" int portSealsCount(int slot) {
    using namespace pce;
    return slot >= 0 && slot < 4 && fights::GetRule("challenge_seals") != 0 ? challenge_seals::s_Counts[slot] : 0;
}
