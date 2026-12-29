// The bosses of Super Paper Mario and Sticker Star about the world, and Paper Mario 64's dojo. After each chapter one more boss of
// either game comes (port/haven_rivals.h) and waits for Mario; a first win gives a badge, and those who are beaten can be fought
// again. The dojo's three offer their fights in Paper Mario 64's order: each first win is a rank, the last one the Diploma. None
// of these fights is the end of the game when it is lost. What everybody says is in Paper Cut's shared texts.
#include <stdio.h>

#include <memory>
#include <string>
#include <vector>

#include "encore/linked_fights.h"
#include "framework/kit.h"
#include "linked_boss.h"
#include "linked_boss_face.h"
#include "linked_fights.h"
#include "linked_members.h"
#include "linked_paper.h"
#include "linked_rivals.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "pages/pages.h"
#include "port/achievements.h"
#include "port/haven_rivals.h"
#include "port/pm64_foes.h"
#include "online/online.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "star_haven/haven.h"
#include "star_haven/room_files.h"
#include "story_extras/people.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace linked {
namespace {

using namespace pce;
using fights::FIGHT_DOJO;
using fights::FIGHT_SPM;
using fights::FIGHT_SS;

struct Rival {
    int fight;
    int story;  // comes from this point of the story on (as modes::GetStory counts)
    int after;  // only once this other fight is won, -1: no matter
    std::string tag;     // his words are "pc_" + which game + "_ask" + tag
    const char* reward;  // for the first win
};
struct Group {
    const char* setting;
    const char* prefix;  // of the texts' tags
    const char* person;
    // While Star Haven isn't open: there each has a place of his own (linked_fights_haven.cpp).
    const char* map;
    f32 x, y, z, direction;  // the GameCube version's
    std::vector<Rival> rivals;
};

const Group SPM = {
    "spm_bosses", "pc_spmb_", "linked_rival_spm", "gor_01", -330, 0, 420, 90,
    {{FIGHT_SPM + 0, PORT_HAVEN_AFTER_CH1, -1, "3", "ITEM_BADGE_PINCH_DE_LUCKY"},
     {FIGHT_SPM + 1, PORT_HAVEN_AFTER_CH2, -1, "0", "ITEM_BADGE_PINCH_DE_GANBARU"},
     {FIGHT_SPM + 2, PORT_HAVEN_AFTER_CH3, -1, "4", "ITEM_BADGE_HP_MIERU"},
     {FIGHT_SPM + 3, PORT_HAVEN_AFTER_CH4, -1, "1", "ITEM_BADGE_TAMA_NI_LUCKY"},
     {FIGHT_SPM + 4, PORT_HAVEN_AFTER_CH5, -1, "5", "ITEM_BADGE_JUMP_ONLY"},
     {FIGHT_SPM + 5, PORT_HAVEN_AFTER_CH6, -1, "2", "ITEM_BADGE_QUICK_CHANGE"},
     {FIGHT_SPM + 6, PORT_HAVEN_AFTER_CH7, -1, "6", "ITEM_BADGE_ICENO_CHIKARA"},
     {FIGHT_SPM + 8, PORT_HAVEN_AFTER_CH7, FIGHT_SPM + 4, "5l", "ITEM_BADGE_POWER_PLUS"},
     {FIGHT_SPM + 7, PORT_HAVEN_AFTER_CH8, -1, "7", "ITEM_BADGE_ITI_KA_BATI_KA"}}};
const int RIVAL_L_TYPE = 7, L_FIGHT = 4;  // Mr. L's robot among the rivals, and his own fight

const Group SS = {
    "ss_bosses", "pc_ssb_", "linked_rival_ss", "gor_01", 330, 0, 420, 270,
    {{FIGHT_SS + 0, PORT_HAVEN_AFTER_CH1, -1, "0", "ITEM_BADGE_TUGITUGI_JUMP"},
     {FIGHT_SS + 1, PORT_HAVEN_AFTER_CH2, -1, "1", "ITEM_BADGE_TOGE_WO_GUARD"},
     {FIGHT_SS + 2, PORT_HAVEN_AFTER_CH3, -1, "2", "ITEM_BADGE_ITUMO_GENKI"},
     {FIGHT_SS + 3, PORT_HAVEN_AFTER_CH4, -1, "3", "ITEM_BADGE_HEART_SUITORU"},
     {FIGHT_SS + 4, PORT_HAVEN_AFTER_CH5, -1, "4", "ITEM_BADGE_ICE_NAGURI"},
     {FIGHT_SS + 5, PORT_HAVEN_AFTER_CH6, -1, "5", "ITEM_BADGE_FLOWER_SETUYAKU"},
     {FIGHT_SS + 6, PORT_HAVEN_AFTER_CH7, -1, "6", "ITEM_BADGE_POWER_PLUS"},
     {FIGHT_SS + 7, PORT_HAVEN_AFTER_CH8, -1, "7", "ITEM_BADGE_FIRE_NAGURI"}}};

// ---- Words ----

std::u16string GetWords(const std::string& tag) { return modes::MakePages(fights::GetText(tag.c_str())); }

/** The rows of a choice, from a text with "|" between them. */
std::vector<std::string> GetRows(const std::string& tag) {
    std::vector<std::string> rows(1);
    for (const char c : fights::GetText(tag.c_str())) {
        if (c == '|') {
            rows.emplace_back();
        } else {
            rows.back() += c;
        }
    }
    return rows;
}

/** A fight to the choice `row`; the window closes and the battle begins. */
pages::Row MakeFightRow(const std::string& text, int fight, void (*end)(int fight, bool isWon, bool isFirst)) {
    return {modes::MakePages(text), [fight, end] {
                pages::CloseAll();
                const bool isFirst = !IsBossBeaten(fight);
                fprintf(stderr, "[linked fight] %s is challenged%s\n", fights::GetEnglishName(fight), isFirst ? "" : " again");
                people::Fight(fights::GetBattleName(fight, fights::Options()), [fight, end, isFirst](bool isWon) {
                    if (isWon) {
                        SetBossBeaten(fight);
                    }
                    end(fight, isWon, isFirst);
                });
            }};
}

// ---- The rivals ----

/** Not in a session or a replay, whose other side has nobody there. */
bool IsOn(const Group& group) { return GetSetting(group.setting, 1, 0, 1) != 0 && !portStateSyncOn() && !portReplayActive(); }

/** He has come, whether he is beaten or not. */
bool HasCome(const Rival& rival) {
    return modes::HasReached(rival.story) && (rival.after < 0 || IsBossBeaten(rival.after)) && fights::IsThere(rival.fight);
}
/** Who stands there: the first who isn't beaten, or else the last who was. Null: nobody yet. */
const Rival* GetWaiting(const Group& group) {
    const Rival* last = nullptr;
    for (const Rival& rival : group.rivals) {
        if (HasCome(rival)) {
            last = &rival;
            if (!IsBossBeaten(rival.fight)) {
                break;
            }
        }
    }
    return last;
}

/** The name of the next who will come, and the chapter after which he does; null when all have. */
const char* GetNext(const Group& group, int* chapter) {
    const Rival* next = nullptr;
    for (const Rival& rival : group.rivals) {
        if (!modes::HasReached(rival.story) && fights::IsThere(rival.fight) && (next == nullptr || rival.story < next->story)) {
            next = &rival;
        }
    }
    *chapter = next != nullptr ? portHavenChapterOf(next->story) : 0;
    return next != nullptr ? fights::GetEnglishName(next->fight) : nullptr;
}

const Rival* FindRival(int fight, const Group** group) {
    for (const Group* const each : {&SPM, &SS}) {
        for (const Rival& rival : each->rivals) {
            if (rival.fight == fight) {
                *group = each;
                return &rival;
            }
        }
    }
    return nullptr;
}

void EndRival(int fight, bool isWon, bool isFirst) {
    const Group* group = nullptr;
    const Rival* const rival = FindRival(fight, &group);
    if (rival == nullptr || !isWon) {
        return;
    }
    // (No room for the badge: it waits for the next win.)
    const std::string owed = "boss_badge_" + std::to_string(fight);
    if (GetKept(owed) == 0 && pouch::AddItem(rival->reward)) {
        modes::ShowNotice(modes::Format(portTr("You got %s!"), {modes::GetItemName(rival->reward)}));
        Keep(owed, 1);
    }
    if (isFirst) {
        pages::OpenText(GetWords(group->prefix + std::string("win") + rival->tag));
    }
}

/** `isAlone`: he stands for all of his game, so whoever is beaten can be fought again through him. */
void MeetRival(const Group& group, const Rival* rival, bool isAlone) {
    const Rival* const rematch = &group.rivals[RIVAL_L_TYPE];
    // Mr. L offers his robot once he has it, and himself.
    const bool isTwo = !isAlone && rival->fight == FIGHT_SPM + L_FIGHT && HasCome(*rematch);
    const std::string tag = isTwo ? rematch->tag : rival->tag;
    pages::Page page;
    page.text = [&group, tag] { return GetWords(group.prefix + std::string("ask") + tag); };
    page.rows = [&group, rival, rematch, isAlone, isTwo] {
        std::vector<pages::Row> rows;
        const std::vector<std::string> words = GetRows(group.prefix + std::string(isTwo ? "rows5l" : "rows"));
        if (isTwo) {
            rows.push_back(MakeFightRow(words[0], rematch->fight, EndRival));
        }
        rows.push_back(MakeFightRow(words[isTwo && words.size() > 2 ? 1 : 0], rival->fight, EndRival));
        for (const Rival& other : group.rivals) {
            if (isAlone && &other != rival && HasCome(other) && IsBossBeaten(other.fight)) {
                rows.push_back(MakeFightRow(fights::GetName(other.fight), other.fight, EndRival));
            }
        }
        rows.push_back({modes::MakePages(words.back()), [&group, rival] {
                            pages::CloseAll();
                            pages::OpenText(GetWords(group.prefix + std::string("no") + (rival->tag == "5l" ? "5" : rival->tag)));
                        }});
        return rows;
    };
    pages::Open(page);
}

template <const Group& GROUP>
struct RivalPerson {
    static bool IsWanted() { return IsOn(GROUP) && GetWaiting(GROUP) != nullptr && !star_haven::IsOpen(); }
    static void Open() {
        const Rival* const rival = GetWaiting(GROUP);
        IsOn(GROUP) && rival != nullptr ? MeetRival(GROUP, rival, true) : people::Dismiss();
    }
    static bool FindPlace(f32* x, f32* y, f32* z) {
        const math::Vec3 place = modes::ToRoom(GROUP.map, GROUP.x, GROUP.y, GROUP.z);
        *x = place.get_x();
        *y = place.get_y();
        *z = place.get_z();
        return true;
    }
    people::Register person{{GROUP.person, "NPCクリボー", GROUP.map, 0, 0, 0, GROUP.direction, IsWanted, Open, 1.0f, false, 0, FindPlace}};
};
const RivalPerson<SPM> s_Spm;
const RivalPerson<SS> s_Ss;

// ---- The dojo ----

const int DOJO_FIGHTS = 5;  // Chan, Lee and three rounds of The Master's
const char DOJO_BADGE[] = "ITEM_BADGE_PINCH_DE_GANBARU";
const char DOJO_MAP[] = "tou_01";
enum Fighter { CHAN, LEE, MASTER, FIGHTER_COUNT };
const struct {
    const char* name;
    struct {
        f32 x, z;
    } places[2];  // in Glitzville, and in Star Haven once that is open
} FIGHTERS[] = {{"linked_dojo_chan", {{-120, 330}, {-300, 110}}}, {"linked_dojo_lee", {{-40, 330}, {-225, 110}}}, {"linked_dojo_master", {{40, 330}, {-150, 110}}}};
const char* GetDojoMap(int place) { return place != 0 ? star_haven::ROOM : DOJO_MAP; }

bool IsDojoOn() { return GetSetting("pm64_dojo", 1, 0, 1) != 0 && !online::IsTogether() && portReplayPlaying() == 0 && portPm64BossesReady() && fights::IsThere(FIGHT_DOJO); }
bool IsWon(int round) { return IsBossBeaten(FIGHT_DOJO + round); }
/** The next fight, DOJO_FIGHTS: all are won. */
int GetNext() {
    int round = 0;
    while (round < DOJO_FIGHTS && IsWon(round)) {
        round++;
    }
    return round;
}

void EndDojo(int fight, bool isWon, bool isFirst) {
    const int round = fight - FIGHT_DOJO;
    std::string line = "lost";
    if (isWon) {
        portAchievementCounterBit("pm64_dojo", round);
        line = isFirst ? "win" + std::to_string(round) : "win5";
        if (IsWon(DOJO_FIGHTS - 1) && round >= MASTER && GetKept("pm64_dojo_badge") == 0) {
            if (pouch::AddItem(DOJO_BADGE)) {
                Keep("pm64_dojo_badge", 1);
                modes::ShowNotice(modes::Format(portTr("You got %s!"), {modes::GetItemName(DOJO_BADGE)}));
                line = isFirst ? "win4" : "badge";
            } else if (isFirst) {
                line = "win4full";
            }
        }
    }
    pages::OpenText(GetWords("pc_pm64dj_" + line));
}

void OpenDojo(int fighter) {
    pages::Page page;
    const int next = GetNext();
    const bool isRematch = fighter != MASTER && IsWon(fighter);  // (theirs, in their own words)
    page.text = [fighter, next, isRematch] {
        const std::string tag = isRematch ? "re" + std::to_string(fighter) : "ask" + std::to_string(next);
        if (Keep("pm64_dojo_welcome", 1); !isRematch && next == 0) {
            return GetWords("pc_pm64dj_intro") + u"\n\n" + GetWords("pc_pm64dj_" + tag);
        }
        return GetWords("pc_pm64dj_" + tag);
    };
    page.rows = [fighter, next, isRematch] {
        std::vector<pages::Row> rows;
        const std::vector<std::string> words = GetRows("pc_pm64dj_rows");
        const std::vector<std::string> rounds = GetRows("pc_pm64dj_rounds3");  // Round 3, 2, 1
        if (isRematch) {
            rows.push_back(MakeFightRow(words.front(), FIGHT_DOJO + fighter, EndDojo));
        } else {
            if (next < DOJO_FIGHTS) {
                rows.push_back(MakeFightRow(next > MASTER ? rounds[DOJO_FIGHTS - 1 - next] : words.front(), FIGHT_DOJO + next, EndDojo));
            }
            for (int round = DOJO_FIGHTS - 1; round >= MASTER; round--) {
                if (IsWon(round)) {
                    rows.push_back(MakeFightRow(rounds[DOJO_FIGHTS - 1 - round], FIGHT_DOJO + round, EndDojo));
                }
            }
        }
        rows.push_back({modes::MakePages(words.back()), [] {
                            pages::CloseAll();
                            pages::OpenText(GetWords("pc_pm64dj_no"));
                        }});
        return rows;
    };
    pages::Open(page);
}

template <int FIGHTER, int PLACE>
struct DojoPerson {
    static bool IsWanted() { return IsDojoOn() && star_haven::IsOpen() == (PLACE != 0); }
    static void Open() { IsDojoOn() ? OpenDojo(FIGHTER) : people::Dismiss(); }
    static bool FindPlace(f32* x, f32* y, f32* z) {
        const math::Vec3 place = modes::ToRoom(GetDojoMap(PLACE), FIGHTERS[FIGHTER].places[PLACE].x, 0, FIGHTERS[FIGHTER].places[PLACE].z);
        *x = place.get_x();
        *y = place.get_y();
        *z = place.get_z();
        return true;
    }
    people::Register person{{FIGHTERS[FIGHTER].name, "NPCクリボー", GetDojoMap(PLACE), 0, 0, 0, 90, IsWanted, Open, 1.0f, false, 0, FindPlace}};
};
const DojoPerson<CHAN, 0> s_Chan;
const DojoPerson<LEE, 0> s_Lee;
const DojoPerson<MASTER, 0> s_Master;
const DojoPerson<CHAN, 1> s_ChanInHaven;
const DojoPerson<LEE, 1> s_LeeInHaven;
const DojoPerson<MASTER, 1> s_MasterInHaven;

// ---- How they look ----

struct Shown {
    int fight = -1;
    std::unique_ptr<fights::Portrait> portrait;
    BossFace face;

    void Update(const char* name, int wanted) {
        const bool isField = features::IsInGame() && wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_NpcManager != nullptr;
        wld::fld::npc::Npc* const npc = isField ? wld::fld::g_Manager->m_NpcManager->find(name) : nullptr;
        if (npc == nullptr) {
            portrait.reset();
            face.Update(nullptr, 0, 0.0f);
            return;
        }
        if (wanted >= 0 && (portrait == nullptr || fight != wanted)) {
            fight = wanted;
            portrait = std::make_unique<fights::Portrait>(fight);
        }
        if (portrait != nullptr) {
            wld::base::Model* const model = npc->m_ModelLoads.m_Model.get();
            portrait->Update(model);
            face.Update(model, fight, portrait->GetTop());
        }
    }
};

AfterWorld s_Show([] {
    static Shown s_Rivals[2], s_Fighters[FIGHTER_COUNT];
    int i = 0;
    for (const Group* const group : {&SPM, &SS}) {
        const Rival* const rival = features::IsInGame() && IsOn(*group) ? GetWaiting(*group) : nullptr;
        s_Rivals[i++].Update(group->person, rival != nullptr ? rival->fight : -1);
    }
    for (int fighter = 0; fighter < FIGHTER_COUNT; fighter++) {
        // The Master stands as he does in his next round.
        const int round = fighter == MASTER ? std::max(MASTER + 0, std::min(features::IsInGame() ? GetNext() : 0, DOJO_FIGHTS - 1)) : fighter;
        s_Fighters[fighter].Update(FIGHTERS[fighter].name, IsDojoOn() ? FIGHT_DOJO + round : -1);
    }
});

}  // namespace

bool rivals::HasCome(int fight) {
    const Group* group = nullptr;
    const Rival* const rival = FindRival(fight, &group);
    return rival != nullptr && IsOn(*group) && linked::HasCome(*rival);
}

int rivals::GetChapter(int fight) {
    const Group* group = nullptr;
    const Rival* const rival = FindRival(fight, &group);
    return rival != nullptr ? portHavenChapterOf(rival->story) : 0;
}

void rivals::Meet(int fight) {
    const Group* group = nullptr;
    const Rival* const rival = FindRival(fight, &group);
    HasCome(fight) ? MeetRival(*group, rival, false) : people::Dismiss();
}

}  // namespace linked

// What Star Haven's list of the rivals asks for (port/haven_rivals.h).
extern "C" {
int portSpmBossesHaven(void) { return pce::star_haven::IsOpen() && linked::IsOn(linked::SPM) && linked::fights::IsThere(linked::fights::FIGHT_SPM); }
const char* portSpmBossNext(int* chapter) { return linked::GetNext(linked::SPM, chapter); }
int portSsBossesHaven(void) { return pce::star_haven::IsOpen() && linked::IsOn(linked::SS) && linked::fights::IsThere(linked::fights::FIGHT_SS); }
const char* portSsBossNext(int* chapter) { return linked::GetNext(linked::SS, chapter); }
}
