// The bosses who wait in Star Haven, each in a place of his own, as in the GameCube game: Super Paper Mario's on the plaza's west
// side and Sticker Star's behind the dais, once their time has come, and on the east side those of Paper Mario 64 who are beaten,
// as memories of old fights: they can be fought again at any time, for no star and no Shine Sprite, and a loss leads back to the
// plaza. The Koopa Bros. are one figure for both of their fights.
#include <stdio.h>

#include <memory>
#include <string>
#include <utility>

#include "encore/linked_fights.h"
#include "framework/kit.h"
#include "linked_boss.h"
#include "linked_boss_face.h"
#include "linked_fights.h"
#include "linked_paper.h"
#include "linked_rivals.h"
#include "mode_kit/kit.h"
#include "pages/pages.h"
#include "port/pm64_foes.h"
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
using fights::FIGHT_SPM;
using fights::FIGHT_SS;

const f32 GIANT = 0.6f;  // the biggest are drawn smaller here than in their fights, so that all have room

struct Place {
    int fight;
    f32 x, z, direction;  // the GameCube version's
    f32 size = 1.0f;
};
const Place PLACES[] = {
    {FIGHT_SPM + 0, -450, -220, 90},        {FIGHT_SPM + 1, -360, -380, 90},        {FIGHT_SPM + 2, -290, -320, 90},
    {FIGHT_SPM + 3, -320, -80, 90},         {FIGHT_SPM + 4, -270, -150, 90},        {FIGHT_SPM + 5, -400, -110, 90},
    {FIGHT_SPM + 6, -550, -130, 90},        {FIGHT_SPM + 7, -210, -370, 90},        {FIGHT_SS + 0, -140, -570, 90, GIANT},
    {FIGHT_SS + 1, -230, -550, 90, GIANT},  {FIGHT_SS + 2, -280, -480, 90, GIANT},  {FIGHT_SS + 3, -10, -580, 90, GIANT},
    {FIGHT_SS + 4, 130, -490, 270},         {FIGHT_SS + 5, -150, -480, 90},         {FIGHT_SS + 6, -70, -520, 90},
    {FIGHT_SS + 7, 60, -530, 270, GIANT},   {0, 270, -150, 270},                    {1, 360, -90, 270},
    {2, 550, -120, 270},                    {3, 530, -210, 270},                    {4, 200, -80, 270},
    {5, 310, -250, 270},                    {6, 430, -340, 270},                    {7, 380, -190, 270},
    {8, 450, -130, 270},                    {9, 260, -390, 270},
};
const int PLACE_COUNT = static_cast<int>(sizeof(PLACES) / sizeof(*PLACES));
const int KOOPA_BROS = 1, KOOPA_BROS_AGAIN = 10;

bool IsMemory(const Place& place) { return place.fight < fights::FIGHT_DOJO; }

bool IsWanted(const Place& place) {
    if (!star_haven::IsOpen()) {
        return false;
    }
    if (!IsMemory(place)) {
        return rivals::HasCome(place.fight);
    }
    return portPm64BossesOn() && fights::IsThere(place.fight) &&
           (IsPm64BossBeaten(place.fight) || (place.fight == KOOPA_BROS && IsPm64BossBeaten(KOOPA_BROS_AGAIN)));
}

void Fight(int fight) {
    fights::Options options;
    options.isFirst = portPm64FightHasEarly(fight) != 0;
    fprintf(stderr, "[linked fight] %s is met in Star Haven, a memory\n", fights::GetEnglishName(fight));
    people::Fight(fights::GetBattleName(fight, options), nullptr);
}

void Meet(const Place& place) {
    if (!IsWanted(place)) {
        people::Dismiss();
        return;
    }
    if (!IsMemory(place)) {
        rivals::Meet(place.fight);
        return;
    }
    if (place.fight != KOOPA_BROS || !IsPm64BossBeaten(KOOPA_BROS_AGAIN)) {
        Fight(place.fight);
        return;
    }
    if (!IsPm64BossBeaten(KOOPA_BROS)) {
        Fight(KOOPA_BROS_AGAIN);
        return;
    }
    pages::Page page;
    page.text = [] { return modes::MakePages(portTr("Koopa Bros., ready to strike a pose! Which of our fights is it this time?<o>")); };
    page.rows = [] {
        const std::string words = portTr("Our fortress|Bowser's Castle|Not now");
        const size_t first = words.find('|'), second = words.find('|', first + 1);
        const auto fight = [](int number) {
            return [number] {
                pages::CloseAll();
                Fight(number);
            };
        };
        return std::vector<pages::Row>{{modes::MakePages(words.substr(0, first)), fight(KOOPA_BROS)},
                                       {modes::MakePages(words.substr(first + 1, second - first - 1)), fight(KOOPA_BROS_AGAIN)},
                                       {modes::MakePages(words.substr(second + 1)), [] { pages::CloseAll(); }}};
    };
    pages::Open(page);
}

template <int I>
struct Entry {
    static bool IsWantedHere() { return IsWanted(PLACES[I]); }
    static void Open() { Meet(PLACES[I]); }
    static bool FindPlace(f32* x, f32* y, f32* z) {
        const math::Vec3 place = modes::ToRoom(star_haven::ROOM, PLACES[I].x, 0.0f, PLACES[I].z);
        *x = place.get_x();
        *y = place.get_y();
        *z = place.get_z();
        return true;
    }
};

/** Goombella knows them by the number (tattles.cpp). */
std::string GetPersonName(int i) { return "linked_boss_" + std::to_string(FIGHT_PERSON + PLACES[i].fight); }

template <int... I>
bool Register(std::integer_sequence<int, I...>) {
    static std::string s_Names[PLACE_COUNT];
    const auto add = [](int i, bool (*isWanted)(), void (*open)(), bool (*findPlace)(f32*, f32*, f32*)) {
        s_Names[i] = GetPersonName(i);
        people::Person person = {};
        person.name = s_Names[i].c_str();
        person.kind = "NPCクリボー";
        person.map = star_haven::ROOM;
        person.direction = PLACES[i].direction;
        person.isWanted = isWanted;
        person.open = open;
        person.scale = 1.0f;
        person.findPlace = findPlace;
        people::Register registered(person);
    };
    (add(I, Entry<I>::IsWantedHere, Entry<I>::Open, Entry<I>::FindPlace), ...);
    return true;
}
const bool s_IsAdded = Register(std::make_integer_sequence<int, PLACE_COUNT>());

// They look like themselves.
AfterWorld s_Show([] {
    static std::unique_ptr<fights::Portrait> s_Portraits[PLACE_COUNT];
    static BossFace s_Faces[PLACE_COUNT];
    static bool s_IsShown = false;
    const bool isField = star_haven::IsHere() && wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_NpcManager != nullptr;
    if (!isField && !s_IsShown) {
        return;
    }
    s_IsShown = isField;
    for (int i = 0; i < PLACE_COUNT; i++) {
        const Place& place = PLACES[i];
        wld::fld::npc::Npc* const npc = isField ? wld::fld::g_Manager->m_NpcManager->find(GetPersonName(i).c_str()) : nullptr;
        if (npc == nullptr) {
            s_Portraits[i].reset();
            s_Faces[i].Update(nullptr, 0, 0.0f);
            continue;
        }
        if (s_Portraits[i] == nullptr) {
            s_Portraits[i] = std::make_unique<fights::Portrait>(place.fight, IsMemory(place) && portPm64FightHasEarly(place.fight) != 0, place.size);
        }
        wld::base::Model* const model = npc->m_ModelLoads.m_Model.get();
        s_Portraits[i]->Update(model);
        s_Faces[i].Update(model, place.fight, s_Portraits[i]->GetTop());
    }
});

}  // namespace
}  // namespace linked
