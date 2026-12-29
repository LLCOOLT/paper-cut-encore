// Merluvlee's readings of the shuffled world (port/side_jobs.h; the setting "rando_readings"): in an open-world file she offers,
// before her own fortunes, to say where the next partner, hammer, pair of boots or curse lies, for ten coins. She knows it from the
// file's own seed. In the file of an Archipelago slot she asks the server for a hint, as its page in the settings does.
#include <stdio.h>
#include <string.h>

#include <chrono>
#include <string>
#include <vector>

#include "adventure_core/core.h"
#include "as/context.h"
#include "as/register.h"
#include "framework/kit.h"
#include "port/ap_native.h"
#include "port/discover.h"
#include "port/labs.h"
#include "port/open_world.h"
#include "port/settings.h"
#include "port/side_jobs.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "randomizer/places.h"
#include "shared/places.h"
#include "text_tags.h"
#include "world_places.h"
#include "world_slot.h"

namespace {

using namespace pce;
using features::Page;

const char* const SPEAKER = "うらない師";
const int PRICE = 10;
const auto ANSWER_TIME = std::chrono::seconds(5);  // for the server's

enum Kind { KIND_PARTNER, KIND_HAMMER, KIND_BOOTS, KIND_CURSE, KIND_COUNT };
const char* const KINDS[KIND_COUNT] = {"A partner", "The next hammer", "The next boots", "A curse"};

/** The lines are Paper Cut's: "<k>" and "<o>" end a page there, "<p>" begins the next. */
std::u16string ToPage(std::string line) {
    for (const char* const mark : {"<k>", "<o>"}) {
        for (size_t at; (at = line.find(mark)) != std::string::npos;) {
            line.erase(at, strlen(mark));
        }
    }
    for (size_t at; (at = line.find("<p>")) != std::string::npos;) {
        line.replace(at, 3, "\n");
    }
    return paper_cut::ToGameText(line.c_str());
}
std::u16string Say(const char* english) { return ToPage(portTrMessage(english)); }

void SayOnly(const std::u16string& text) {
    features::CloseAllPages();
    Page page;
    page.text = [text] { return text; };
    page.rows = [] { return std::vector<Page::Row>(); };
    page.speaker = SPEAKER;
    features::OpenPage(page);
}

bool HasItem(const char* id) { return pouch::g_PouchData->checkItem(id) > 0; }

/** What the server is asked for, by its world's names; "" when Mario has all of them. */
std::string GetWanted(int kind) {
    static const struct {
        int partner;
        const char* name;
    } PARTNERS[] = {{pouch::PARTY_CHRISTINE, "Goombella"}, {pouch::PARTY_NOKOTARO, "Koops"}, {pouch::PARTY_BARREL, "Bobbery"},
                    {pouch::PARTY_YOSHI, "Yoshi"},         {pouch::PARTY_CLOUD, "Flurrie"},  {pouch::PARTY_VIVIAN, "Vivian"},
                    {pouch::PARTY_CHUCHULINA, "Ms. Mowz"}};
    static const char* const CURSES[][2] = {
        {"ITEM_KEY_SLIT", "Paper Curse"}, {"ITEM_KEY_ROLL", "Tube Curse"}, {"ITEM_KEY_PLANE", "Plane Curse"}, {"ITEM_KEY_SHIP", "Boat Curse"}};
    if (kind == KIND_PARTNER) {
        for (const auto& partner : PARTNERS) {
            if (!pouch::g_PouchData->party[partner.partner].joined) {
                return partner.name;
            }
        }
    } else if (kind == KIND_CURSE) {
        for (const auto& curse : CURSES) {
            if (!HasItem(curse[0])) {
                return curse[1];
            }
        }
    } else if (kind == KIND_HAMMER) {
        return HasItem("ITEM_KEY_HAMMER_LV3") ? "" : "Progressive Hammer";
    } else {
        return HasItem("ITEM_KEY_BELLOWS") ? "" : "Progressive Boots";
    }
    return "";
}

std::string s_Asked;  // of the server; "": nothing
std::chrono::steady_clock::time_point s_AskedAt;

void Pay() { pouch::g_PouchData->coin = static_cast<s16>(pouch::g_PouchData->coin - PRICE); }

void AskServer(int kind) {
    const std::string wanted = GetWanted(kind);
    if (wanted.empty()) {
        SayOnly(Say("My cards are quiet... You already hold all of those, dear."));
        return;
    }
    if (!portApReadingConnected() || !portApReadingAsk(wanted.c_str())) {
        SayOnly(Say("The spirits of the other worlds can't hear me... Connect to the server first, dear."));
        return;
    }
    Pay();
    s_Asked = wanted;
    s_AskedAt = std::chrono::steady_clock::now();
    SayOnly(Say("Ooooh... Cards, show me what this world has hidden...<o>"));
}

/** Where it lies, from the file's own seed. */
void Read(int kind) {
    int thing = 0, chapter = 0;
    char area[8] = "";
    if (!portOpenReading(kind, &thing, area, static_cast<int>(sizeof(area)), &chapter)) {
        SayOnly(Say("My cards are quiet... Nothing of that kind waits for you anywhere, dear."));
        return;
    }
    Pay();
    const char* const item = thing > 0 ? paper_cut::FindSeedItemName(thing) : nullptr;
    const std::string name = paper_cut::FromGameText(
        (thing < 0 ? adventure::GetPartnerName(-thing) : randomizer::GetItemName(item != nullptr ? item : "")).c_str());
    const std::string place = paper_cut::FromGameText(shared::GetGameAreaName(area).c_str());
    const bool isVague = portOpenReadingVague() || place.empty();
    const char* const line = !isVague      ? "I see... %s sleeps in %s."
                             : chapter > 0 ? "I see... %s waits in the lands of chapter %d."
                                           : "I see... %s waits close by, in Rogueport or beneath it.";
    char text[512];
    if (isVague) {
        snprintf(text, sizeof(text), portTrMessage(line), name.c_str(), chapter);
    } else {
        snprintf(text, sizeof(text), portTrMessage(line), name.c_str(), place.c_str());
    }
    fprintf(stderr, "[merluvlee] reading %d: %d in %s (chapter %d)\n", kind, thing, area, chapter);
    SayOnly(Say("Ooooh... Cards, show me what this world has hidden...<o>") + u"\n" + ToPage(text));
}

void Choose(int kind) {
    if (pouch::g_PouchData->coin < PRICE) {
        SayOnly(Say("Even the spirits want their 10 coins, dear.<k>"));
    } else if (portOpenApFile()) {
        AskServer(kind);
    } else {
        Read(kind);
    }
}

void OpenKinds() {
    Page page;
    page.text = [] { return Say("What do you seek, dear?<o>"); };
    page.rows = [] {
        std::vector<Page::Row> rows;
        for (int kind = 0; kind < KIND_COUNT; kind++) {
            rows.push_back({Say(KINDS[kind]), [kind] { Choose(kind); }});
        }
        rows.push_back({Say("Never mind"), [] { SayOnly(Say("Come back when you're ready, dear.<k>")); }});
        return rows;
    };
    page.speaker = SPEAKER;
    features::OpenPage(page);
}

bool s_WantsHers = false;  // her own fortunes, once the page is gone

bool IsOffered() {
    static const int* const s_Setting = portSettingsDeclare("rando_readings", 1, 0, 1);
    return *s_Setting != 0 && portLabOn("rando_readings") && portOpenOn();
}

/** Mario sits down at her table. */
void Talk() {
    as::Context::current()->done();
    if (!IsOffered()) {
        s_WantsHers = true;
        return;
    }
    portDiscoverUsed("rando_readings");
    Page page;
    page.text = [] {
        return Say("Oh my... Your world has been shuffled, hasn't it? My cards can see where its treasures were scattered. Shall I look?<o>");
    };
    page.rows = [] {
        return std::vector<Page::Row>{{Say("The shuffled world (10 coins)"), OpenKinds}, {Say("My usual readings"), [] {
                                           features::CloseAllPages();
                                           s_WantsHers = true;
                                       }}};
    };
    page.speaker = SPEAKER;
    features::OpenPage(page);
}
as::RegisterNamespace s_Namespace("open_world");
as::RegisterGlobalFunction s_Talk("open_world", asFUNCTION(Talk), "void AskCards()");

features::EachFrame s_Frame([] {
    static bool s_IsPut = false;
    if (!features::IsInGame() || pouch::g_PouchData == nullptr || pouch::g_PouchData->mapName != "tik_00") {
        s_IsPut = false;
        s_WantsHers = false;
        s_Asked.clear();
        return;
    }
    if (!s_Asked.empty()) {
        if (const char* const answer = portApReadingAnswer(s_Asked.c_str())) {
            s_Asked.clear();
            SayOnly(Say("The spirits of the other worlds answer...") + u"\n" + ToPage(answer));
        } else if (std::chrono::steady_clock::now() - s_AskedAt > ANSWER_TIME) {
            s_Asked.clear();
            SayOnly(Say("The spirits are slow tonight... Their answer will come to your Archipelago hints."));
        }
    }
    if (!features::IsFieldFree()) {
        return;
    }
    if (!s_IsPut && IsOffered()) {
        s_IsPut = true;
        paper_cut::RunOpenWorldScript("pce_readings", "void open_world::PutCards()");
    } else if (s_WantsHers) {
        s_WantsHers = false;
        paper_cut::RunRoomScript("tik_00::uranaisi_table_talk");
    }
});

}  // namespace
