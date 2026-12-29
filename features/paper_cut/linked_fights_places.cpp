// Where the bosses of Paper Mario 64 wait in the story, as in the GameCube game (its half: pm64_story_aurora.c): in the rooms of
// the chapters that are like theirs, or in Rogueport ("pm64_boss_places"), each once his time has come and until he is beaten.
// Talking to one begins his fight, an ordinary battle with everything that is Mario's: he can run away, a loss is the end of the
// game, and a win gives the boss's star, his partner where that is how partners join, and in his own chapter a Shine Sprite.
#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "encore/linked_fights.h"
#include "framework/kit.h"
#include "linked_boss.h"
#include "linked_boss_face.h"
#include "linked_fights.h"
#include "linked_members.h"
#include "linked_paper.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "port/pm64.h"
#include "port/pm64_foes.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "story_extras/people.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace linked {
namespace {

using namespace pce;

/** The story's points by their numbers in the GameCube version (modes::GetStory). */
enum Story {
    AFTER_CHAPTER_1 = 56,
    AFTER_CHAPTER_2 = 112,
    LEFT_GLITZVILLE = 172,
    AFTER_CHAPTER_4 = 211,
    BACK_FROM_CHAPTER_4 = 222,
    AFTER_CHAPTER_5 = 260,
    TRAIN_TICKET = 279,
    AFTER_CHAPTER_7 = 373,
    BACK_FROM_CHAPTER_7 = 378,
    CHAPTER_8 = 382,
    AFTER_THE_STORY = 405,
};

struct Place {
    int fight;
    int party;  // who has to have joined, 0: nobody
    int story;
    const char* map;
    f32 x, y, z, direction;  // the GameCube version's
    int chapter;             // 0: in Rogueport
};
const Place PLACES[] = {
    {0, 1, 0, "gor_01", -470, 0, 330, 90, 0},
    {1, 2, 0, "gor_03", -210, -5, 330, 90, 0},
    {6, 5, 0, "gor_03", 60, 0, 600, 90, 0},
    {2, 4, 0, "gor_03", -360, -5, 320, 90, 0},
    {3, 6, 0, "gor_02", -225, 0, 200, 90, 0},  // (this game has crates and barrels at Paper Cut's own place)
    {5, 6, 0, "gor_03", 360, 0, 100, 270, 0},
    {4, 0, BACK_FROM_CHAPTER_4, "gor_03", -300, 0, 430, 90, 0},
    {10, 3, 0, "gor_01", -200, 0, 470, 90, 0},
    {7, 0, BACK_FROM_CHAPTER_7, "gor_01", 240, 0, 540, 270, 0},
    {8, 0, CHAPTER_8, "gor_01", 340, 0, 270, 270, 0},  // (crates as well)
    {9, 0, AFTER_THE_STORY, "gor_02", -340, 0, 380, 90, 0},
    {0, 1, AFTER_CHAPTER_1, "hei_00", -120, 25, -80, 90, 1},
    {1, 2, AFTER_CHAPTER_1, "nok_00", 400, 0, 200, 90, 1},  // (the ground ends before Paper Cut's own place)
    {6, 5, AFTER_CHAPTER_2, "win_00", -450, 0, -10, 90, 2},
    {4, 0, LEFT_GLITZVILLE, "tou_01", 300, 0, 250, 90, 3},
    {3, 6, AFTER_CHAPTER_4, "jin_00", -300, 0, 60, 90, 4},
    {10, 3, AFTER_CHAPTER_5, "tou_01", -300, 0, 330, 90, 5},
    {2, 4, TRAIN_TICKET, "muj_01", -20, -5, 360, 90, 5},
    {5, 6, TRAIN_TICKET, "muj_01", 300, 0, 100, 90, 5},
    {7, 0, AFTER_CHAPTER_7, "bom_01", -40, 5, 260, 90, 7},
    {8, 0, CHAPTER_8, "las_00", 150, 0, -150, 270, 8},
    {9, 0, AFTER_THE_STORY, "las_00", -100, 0, 180, 90, 8},
};
const int PLACE_COUNT = static_cast<int>(sizeof(PLACES) / sizeof(*PLACES));

bool IsOn() { return portPm64BossesOn() && GetSetting("pm64_story_bosses", 1, 0, 1) != 0; }

bool IsWanted(const Place& place) {
    const bool isChapters = GetSetting("pm64_boss_places", 1, 0, 1) != 0;
    // (Peach and Bowser pass some of the chapters' rooms in their own turns)
    return IsOn() && (place.chapter == 0 || pouch::g_PouchData->side == pouch::SIDE_MARIO) && isChapters == (place.chapter > 0) && !IsPm64BossBeaten(place.fight) && fights::IsThere(place.fight) &&
           (place.party == 0 || pouch::g_PouchData->party[place.party].joined) && modes::HasReached(place.story);
}

fights::Options GetOptions(const Place& place) {
    fights::Options options;
    options.isScaled = true;
    options.isFirst = portPm64FightHasEarly(place.fight) != 0;  // (Jr. Troopa's first fight)
    return options;
}

void Meet(const Place& place) {
    if (!IsWanted(place)) {
        people::Dismiss();
        return;
    }
    const std::string battle = fights::GetBattleName(place.fight, GetOptions(place));
    fprintf(stderr, "[linked fight] %s is met in %s\n", fights::GetEnglishName(place.fight), place.map);
    fights::SetLossFinal(true);
    people::Fight(battle, [&place](bool isWon) {
        fights::SetLossFinal(false);
        if (!isWon) {
            return;
        }
        SetBossBeaten(place.fight);
        people::Dismiss();
        if (place.chapter > 0) {
            pouch::g_PouchData->superCoin++;  // (the game's count of them)
            modes::ShowNotice(portTr("A Shine Sprite, for beating it in its own chapter!"));
        }
    });
}

template <int I>
struct Entry {
    static bool IsWantedHere() { return I < PLACE_COUNT && IsWanted(PLACES[I]); }
    static void Open() { Meet(PLACES[I]); }
    static bool FindPlace(f32* x, f32* y, f32* z) {
        const math::Vec3 place = modes::ToRoom(PLACES[I].map, PLACES[I].x, PLACES[I].y, PLACES[I].z);
        *x = place.get_x();
        *y = place.get_y();
        *z = place.get_z();
        return true;
    }
};

std::string GetPersonName(int i) { return "linked_boss_" + std::to_string(i); }

template <int... I>
void Register(std::integer_sequence<int, I...>) {
    static std::string s_Names[PLACE_COUNT];
    const auto add = [](int i, bool (*isWanted)(), void (*open)(), bool (*findPlace)(f32*, f32*, f32*)) {
        s_Names[i] = GetPersonName(i);
        people::Person person = {};
        person.name = s_Names[i].c_str();
        person.kind = "NPCクリボー";
        person.map = PLACES[i].map;
        person.direction = PLACES[i].direction;
        person.isWanted = isWanted;
        person.open = open;
        person.scale = 1.0f;
        person.findPlace = findPlace;
        person.reach = 2.5f;
        people::Register registered(person);
    };
    (add(I, Entry<I>::IsWantedHere, Entry<I>::Open, Entry<I>::FindPlace), ...);
}
const bool s_IsAdded = (Register(std::make_integer_sequence<int, PLACE_COUNT>()), true);

// They look like themselves.
AfterWorld s_Show([] {
    static std::unique_ptr<fights::Portrait> s_Portraits[PLACE_COUNT];
    static BossFace s_Faces[PLACE_COUNT];
    const bool isField = features::IsInGame() && wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_NpcManager != nullptr;
    for (int i = 0; i < PLACE_COUNT; i++) {
        const Place& place = PLACES[i];
        wld::fld::npc::Npc* const npc = isField && pouch::g_PouchData->mapName == place.map ? wld::fld::g_Manager->m_NpcManager->find(GetPersonName(i).c_str()) : nullptr;
        if (npc == nullptr) {
            s_Portraits[i].reset();
            s_Faces[i].Update(nullptr, 0, 0.0f);
            continue;
        }
        if (s_Portraits[i] == nullptr) {
            s_Portraits[i] = std::make_unique<fights::Portrait>(place.fight, GetOptions(place).isFirst);
        }
        wld::base::Model* const model = npc->m_ModelLoads.m_Model.get();
        s_Portraits[i]->Update(model);
        // (Tubba Blubba's picture ends with the tuft of hair over his head)
        const int TUBBA = 3;
        s_Faces[i].Update(model, place.fight, s_Portraits[i]->GetTop() * (place.fight == TUBBA ? 0.85f : 1.0f));
    }
});

}  // namespace

int GetPlaceFight(int i) { return i >= FIGHT_PERSON ? i - FIGHT_PERSON : i >= 0 && i < PLACE_COUNT ? PLACES[i].fight : 0; }

}  // namespace linked
