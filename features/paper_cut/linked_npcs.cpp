// Paper Mario 64's partners about the world (port/pm64_npc_spots.h, the setting "pm64_npcs"): one who has joined but isn't in
// his place beside Mario waits in a room that suits him once its story is over, drawn from the ROM over the Toad that stands
// there. He has a line of his own and comes along if he is asked to. In Star Haven (star_haven/haven.h) all of them wait who
// aren't with Mario or in such a room.
#include <stdio.h>

#include <string>

#include "field_numbers.h"
#include "framework/kit.h"
#include "mode_kit/kit.h"
#include "framework/mode.h"
#include "linked_members.h"
#include "linked_sprite.h"
#include "pages/pages.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/pm64_music.h"
#include "port/pm64_npc_spots.h"
#include "port/pm64_partner_rows.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "snd/bgm.h"
#include "star_haven/haven.h"
#include "star_haven/room_files.h"
#include "story_extras/people.h"
#include "text_tags.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"

namespace linked {
namespace {

using namespace pce;

const int BOO_SWARM_BEATEN = 2226;  // the flag of the Atomic Boo in the Creepy Steeple's hall

const char* GetName(int partner) {
    static char s_Names[PM64_PARTNER_COUNT][24];
    if (s_Names[partner][0] == '\0') {
        snprintf(s_Names[partner], sizeof(s_Names[partner]), "linked_npc_%d", partner);
    }
    return s_Names[partner];
}

int GetMember(int partner) { return PORT_MEMBER_PM64_FIRST + partner - 1; }
int GetHost(int partner) { return gPm64PartnerWho[partner].host; }

bool IsWanted(int partner, bool isDoorstep) {
    const bool isSwarm = partner == PM64_PARTNER_BOW && !field::IsSet(BOO_SWARM_BEATEN);
    if (GetSetting("pm64_npcs", 0, 0, 1) == 0 || !HasPm64Partners() || isDoorstep != isSwarm || features::IsModeOn()) {
        return false;
    }
    return field::HasReached(portPm64NpcSpot(partner, isSwarm)->story) && IsAvailable(GetMember(partner)) &&
           GetWornPm64(GetHost(partner)) != partner;
}

bool IsWantedInHaven(int partner) {
    return star_haven::IsOpen() && HasPm64Partners() && IsAvailable(GetMember(partner)) && GetWornPm64(GetHost(partner)) != partner &&
           !IsWanted(partner, false) && !IsWanted(partner, true);
}

/** The partner `place` takes the place of the one who walks behind Mario. */
void SwitchTo(int place) {
    using namespace wld::fld;
    party::Manager* const manager = wld::fld::g_Manager->m_PartyManager;
    party::Party* const old = manager->m_Following;
    if (old == nullptr || old->m_PartyMemberType == place) {
        return;
    }
    const math::Vec3 position = old->m_Position;
    manager->removeParty(old);
    manager->remove(old);
    const char* const name = party::g_PartyNames[place];
    party::PartyHandle next = manager->create(party::EntryParam{name, data::FindPartyData(name)});
    if (next.get() == nullptr) {
        return;
    }
    manager->addParty(next.get(), false);
    next.get()->m_Position = next.get()->m_SetPos = next.get()->m_SetPosPrev = position;
    pouch::g_PouchData->followingParty = pouch::g_PouchData->followerPartyId = place;
}

bool s_IsTheme = false;
int s_Coming = 0;  // who comes along once his talk is over

void OpenTalk(int partner) {
    pages::Page page;
    page.text = [partner] {
        return paper_cut::ToGameText(portTrMessage(star_haven::IsHere() ? "Ready when you are, Mario! Shall I come along?<o>" : portPm64NpcHello(partner)));
    };
    page.rows = [partner] {
        const auto close = [] { pages::CloseAll(); };
        return std::vector<pages::Row>{{paper_cut::ToGameText(portTrMessage("Come along")), [partner] {
                                            s_Coming = partner;
                                            people::Dismiss();
                                            pages::CloseAll();
                                        }},
                                       {paper_cut::ToGameText(portTrMessage("Not now")), close}};
    };
    pages::Open(page);
    if (star_haven::IsHere() && portPm64MusicTitleReady() != 0) {
        // With Paper Mario 64's music its title theme plays while one of them is talked to.
        portPm64MusicTitleHold(1);
        snd::bgm::Play("BGM_SYS_Title", 0.5f, 0.0f, 1.0f, 0);
        s_IsTheme = true;
    }
}

/** The room's own music comes back after the talk. */
features::EachFrame s_EndTheme([] {
    if (!s_IsTheme || (features::IsInGame() && !features::IsFieldFree())) {
        return;
    }
    s_IsTheme = false;
    portPm64MusicTitleHold(0);
    if (star_haven::IsHere()) {
        snd::bgm::Play("BGM_FLD_TTYD_S7", 0.5f, 0.0f, 1.0f, 0);
    }
});

template <int PARTNER, bool IS_DOORSTEP>
struct Waiting {
    static bool IsWantedNow() { return IsWanted(PARTNER, IS_DOORSTEP); }
    static void Open() { OpenTalk(PARTNER); }
    static people::Person Get() {
        const Pm64NpcSpot& spot = *portPm64NpcSpot(PARTNER, IS_DOORSTEP);
        const math::Vec3 place = modes::ToRoom(spot.map, spot.x, spot.y, spot.z);
        people::Person person = {GetName(PARTNER), "キノピオ", spot.map, place.get_x(), place.get_y(), place.get_z(),
                                 spot.x < 0 ? 90.0f : 270.0f, IsWantedNow, Open};
        return person;
    }
    people::Register added = people::Register(Get());
};
Waiting<1, false> s_Goombario;
Waiting<2, false> s_Kooper;
Waiting<3, false> s_Bombette;
Waiting<4, false> s_Parakarry;
Waiting<5, false> s_Watt;
Waiting<6, false> s_Sushie;
Waiting<7, false> s_Lakilester;
Waiting<8, false> s_Bow;
Waiting<8, true> s_BowOutside;

/** On an arc before the dais in Star Haven, from the left to the right. */
template <int PARTNER>
struct InHaven {
    static bool IsWantedNow() { return IsWantedInHaven(PARTNER); }
    static void Open() { OpenTalk(PARTNER); }
    static people::Person Get() {
        const f32 PLACES[PM64_PARTNER_COUNT][2] = {{0, 0}, {-22.2f, -23.9f}, {-18.0f, -17.1f}, {-11.6f, -12.0f}, {-4.0f, -9.3f},
                                                   {4.1f, -9.4f}, {11.7f, -12.1f}, {18.0f, -17.1f}, {22.3f, -24.0f}};
        const f32* const place = PLACES[PARTNER];
        return {GetName(PARTNER), "キノピオ", star_haven::ROOM, place[0], 0.0f, place[1], place[0] < 0.0f ? 90.0f : 270.0f, IsWantedNow, Open};
    }
    people::Register added = people::Register(Get());
};
InHaven<1> s_Haven1;
InHaven<2> s_Haven2;
InHaven<3> s_Haven3;
InHaven<4> s_Haven4;
InHaven<5> s_Haven5;
InHaven<6> s_Haven6;
InHaven<7> s_Haven7;
InHaven<8> s_Haven8;

/** Now and then one of them is glad for a moment. */
void Draw() {
    static Sprite* s_Sprites[PM64_PARTNER_COUNT] = {};
    static int s_Clocks[PM64_PARTNER_COUNT] = {};
    const bool isField = features::IsInGame() && wld::fld::npc::g_Manager != nullptr && features::GetPlayer() != nullptr;
    for (int partner = 1; partner < PM64_PARTNER_COUNT; partner++) {
        wld::fld::npc::Npc* const npc = isField ? wld::fld::npc::g_Manager->find(GetName(partner)) : nullptr;
        wld::base::Model* const model = npc != nullptr ? npc->m_ModelLoads.m_Model.get() : nullptr;
        if (model == nullptr) {
            if (s_Sprites[partner] != nullptr) {
                s_Sprites[partner]->Update(nullptr, -1, 0);
            }
            s_Clocks[partner] = 0;
            continue;
        }
        if (s_Sprites[partner] == nullptr) {
            s_Sprites[partner] = new Sprite(false);
        }
        const Doing doing = GetDoing(model);
        const bool isGlad = (++s_Clocks[partner] + partner * 70) % 540 < 90;
        const int row = doing == DOING_TALK ? A_TALK : doing == DOING_WALK || doing == DOING_RUN ? A_WALK : isGlad ? A_GLAD : A_IDLE;
        s_Sprites[partner]->Update(model, gPm64PartnerWho[partner].sprite, gPm64PartnerAnims[partner][0][row]);
    }
}
AfterWorld s_Drawn(Draw);

features::EachFrame s_Frame([] {
    if (s_Coming == 0 || !features::IsInGame() || !features::IsFieldFree()) {
        return;
    }
    const int partner = s_Coming;
    s_Coming = 0;
    fprintf(stderr, "[linked] %s comes along\n", portPm64PartnerName(partner));
    Wear(GetHost(partner), GetMember(partner));
    SwitchTo(GetHost(partner));
});

}  // namespace
}  // namespace linked
