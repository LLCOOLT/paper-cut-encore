// Rawk Hawk in his locker room, the mayor with the cannon, the Boo with the quiz, the newsletter's editor and readers, and
// the seller of tokens. Where each stands is taken from the GameCube version of this feature, moved as the game moved its
// own people there; that nothing is in the way in this version is not proven.
#include <string.h>

#include <string>
#include <vector>

#include "encore/features.h"
#include "encore/story.h"
#include "framework/kit.h"
#include "math/vec3.h"
#include "pages/pages.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "story_extras/people.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace {

using pages::Format;
using pages::GetText;
using pages::Number;
using pages::Page;
using pages::Row;

bool HasTouch(const char* option) { return pce_GetOption(option) != 0; }
bool IsToadsworthHidden() { return pce_GetOption("after_story.hide_toadsworth") != 0 && people::IsStoryAt("STG9_02"); }

// ---------------------------------------------------------------------------------------------------------------------
// Rawk Hawk
// ---------------------------------------------------------------------------------------------------------------------

/** From the day Mario leaves Glitzville with the story done there. The ending has a scene in this room. */
bool IsHawkWanted() { return HasTouch("after_story.rawk_hawk") && people::IsStoryAt("STG3_34") && pouch::g_PouchData->side == pouch::SIDE_MARIO; }
void TalkHawk() { pages::OpenText(GetText(people::IsStoryAt("STG8_END") ? "AFTER_STORY_HAWK_AFTER" : "AFTER_STORY_HAWK_BEFORE")); }
const people::Register s_Hawk({"after_story_hawk", "ゴールド・ホークNPC", "tou_08", 20.0f, 0.0f, 13.0f, 270.0f, IsHawkWanted, TalkHawk});

// ---------------------------------------------------------------------------------------------------------------------
// The cannon to the Moon
// ---------------------------------------------------------------------------------------------------------------------

bool IsCannonWanted() { return HasTouch("after_story.moon_cannon") && people::IsStoryAt("STG8_END"); }

/**
 * The trip begins once the window is closed and Mario can walk again. He lands as in the story: the Moon has that scene for
 * one who comes from the cannon before the event LANDED, and is told that it is before it. The scene ends with a step of the
 * story, which only ever goes on, so nothing is set back.
 */
enum Trip { TRIP_NONE, TRIP_WANTED, TRIP_FLIES };
const char LANDED[] = "STG7_06", MOON[] = "moo_00";
Trip s_Trip = TRIP_NONE;
features::EachFrame s_TripFrame([] {
    if (s_Trip == TRIP_WANTED && people::GoTo(MOON, "from_moo_04")) {
        s_Trip = TRIP_FLIES;
    } else if (!features::IsInGame() || (s_Trip == TRIP_FLIES && features::IsFieldFree() && pouch::g_PouchData->mapName == MOON)) {
        s_Trip = TRIP_NONE;
    }
});

void TalkMayor() {
    Page page;
    page.text = [] { return GetText("AFTER_STORY_MOON_ASK"); };
    page.rows = [] {
        return std::vector<Row>{{GetText("AFTER_STORY_MOON_GO"),
                                 [] {
                                     pages::CloseAll();
                                     s_Trip = TRIP_WANTED;
                                 }},
                                {GetText("AFTER_STORY_MOON_TALK"), [] {
                                     pages::CloseAll();
                                     people::TalkAsUsual();
                                 }}};
    };
    pages::Open(page);
}
const people::Register s_Mayor({"村長", nullptr, "bom_01", 0.0f, 0.0f, 0.0f, 0.0f, IsCannonWanted, TalkMayor});

// ---------------------------------------------------------------------------------------------------------------------
// The quiz
// ---------------------------------------------------------------------------------------------------------------------

const char QUIZ_WON[] = "GSWF_PCE_BOO_QUIZ";  // ours, in the save: the prize was given
const s32 QUIZ_COINS = 50;
const s32 RIGHT[] = {0, 1, 2, 0, 2, 1, 0, 1, 2, 2, 0, 1, 1, 0, 2};
const s32 QUESTIONS = sizeof(RIGHT) / sizeof(RIGHT[0]);

void AskQuestion(s32 question, s32 rightAnswers);

void EndQuiz(s32 rightAnswers) {
    if (rightAnswers < QUESTIONS) {
        pages::OpenText(Format("AFTER_STORY_QUIZ_SOME", {Number(rightAnswers)}));
    } else if (pouch::g_Switch->getGswf(QUIZ_WON)) {
        pages::OpenText(GetText("AFTER_STORY_QUIZ_AGAIN"));
    } else {
        pouch::g_Switch->setGswf(QUIZ_WON, true);
        people::AddCoins(QUIZ_COINS);
        pages::OpenText(GetText(pouch::AddItem("ITEM_USE_TERESANO_FUKU") ? "AFTER_STORY_QUIZ_PRIZE" : "AFTER_STORY_QUIZ_PRIZE_FULL"));
    }
}

void AnswerQuestion(s32 question, s32 answer, s32 rightAnswers) {
    const bool isRight = answer == RIGHT[question];
    const s32 count = rightAnswers + isRight;
    pages::CloseAll();
    Page page;
    page.text = [isRight] { return GetText(isRight ? "AFTER_STORY_QUIZ_RIGHT" : "AFTER_STORY_QUIZ_WRONG"); };
    page.rows = [question, count] {
        return std::vector<Row>{{GetText("AFTER_STORY_NEXT"), [question, count] {
                                     pages::CloseAll();
                                     if (question + 1 < QUESTIONS) {
                                         AskQuestion(question + 1, count);
                                     } else {
                                         EndQuiz(count);
                                     }
                                 }}};
    };
    pages::Open(page);
}

void AskQuestion(s32 question, s32 rightAnswers) {
    const std::string label = "AFTER_STORY_Q" + std::to_string(question);
    Page page;
    page.text = [label] { return GetText(label); };
    page.rows = [label, question, rightAnswers] {
        std::vector<Row> rows;
        for (s32 i = 0; i < 3; i++) {
            rows.push_back({GetText(label + "_" + static_cast<char>('A' + i)), [=] { AnswerQuestion(question, i, rightAnswers); }});
        }
        return rows;
    };
    pages::Open(page);
}

bool IsQuizWanted() { return pce_GetOption("after_story.boo_quiz") != 0 && people::IsStoryAt("STG8_END"); }
void TalkQuiz() {
    Page page;
    page.text = [] { return GetText("AFTER_STORY_QUIZ_ASK"); };
    page.rows = [] {
        return std::vector<Row>{{GetText("AFTER_STORY_YES"), [] {
                                     pages::CloseAll();
                                     AskQuestion(0, 0);
                                 }}};
    };
    page.noLabel = "AFTER_STORY_NO";
    page.no = [] { pages::OpenText(GetText("AFTER_STORY_QUIZ_NO")); };
    pages::Open(page);
}
const people::Register s_Quiz({"after_story_quiz", "NPCテレサ", "jin_00", 50.0f, 2.0f, -6.0f, 270.0f, IsQuizWanted, TalkQuiz});

// ---------------------------------------------------------------------------------------------------------------------
// The newsletter
// ---------------------------------------------------------------------------------------------------------------------

// Ours, in the save.
const char NEWS_TAKEN[] = "GSWF_PCE_NEWS_TAKEN";
const char NEWS_DONE[] = "GSWF_PCE_NEWS_DONE";
const char* const NEWS_READ[] = {"GSWF_PCE_NEWS_1", "GSWF_PCE_NEWS_2", "GSWF_PCE_NEWS_3"};
const s32 NEWS_COINS = 100;

bool IsSet(const char* flag) { return pouch::g_Switch->getGswf(flag); }
s32 CountReaders() { return IsSet(NEWS_READ[0]) + IsSet(NEWS_READ[1]) + IsSet(NEWS_READ[2]); }

/** Chapter 7 is over with the event after the X-Naut Fortress. */
bool IsEditorWanted() { return pce_GetOption("after_story.newsletter") != 0 && people::IsStoryAt("STG8_00"); }

void TalkEditor() {
    if (IsSet(NEWS_DONE)) {
        pages::OpenText(GetText("AFTER_STORY_NEWS_AFTER"));
    } else if (!IsSet(NEWS_TAKEN)) {
        Page page;
        page.text = [] { return GetText("AFTER_STORY_NEWS_ASK"); };
        page.rows = [] {
            return std::vector<Row>{{GetText("AFTER_STORY_YES"), [] {
                                         pages::CloseAll();
                                         pouch::g_Switch->setGswf(NEWS_TAKEN, true);
                                         pages::OpenText(GetText("AFTER_STORY_NEWS_TAKEN"));
                                     }}};
        };
        page.noLabel = "AFTER_STORY_NO";
        page.no = [] { pages::OpenText(GetText("AFTER_STORY_NEWS_NO")); };
        pages::Open(page);
    } else if (CountReaders() < 3) {
        pages::OpenText(Format("AFTER_STORY_NEWS_WAIT", {Number(CountReaders())}));
    } else if (pouch::AddItem("ITEM_USE_ROYAL_JELLY")) {
        pouch::g_Switch->setGswf(NEWS_DONE, true);
        people::AddCoins(NEWS_COINS);
        pages::OpenText(GetText("AFTER_STORY_NEWS_DONE"));
    } else {
        pages::OpenText(GetText("AFTER_STORY_NEWS_NO_ROOM"));
    }
}
const people::Register s_Editor({"after_story_editor", "キノピオ", "gor_01", 28.0f, 0.0f, -38.0f, 270.0f, IsEditorWanted, TalkEditor});

bool IsReaderWanted() { return pce_GetOption("after_story.newsletter") != 0 && IsSet(NEWS_TAKEN) && !IsSet(NEWS_DONE); }
template <s32 Reader>
void TalkReader() {
    pages::OpenText(GetText(IsSet(NEWS_READ[Reader]) ? "AFTER_STORY_NEWS_READING" : "AFTER_STORY_NEWS_READER"));
    pouch::g_Switch->setGswf(NEWS_READ[Reader], true);
}
const people::Register s_Reader1({"after_story_reader", "キノピオ", "nok_00", 49.0f, 0.0f, 5.0f, 270.0f, IsReaderWanted, TalkReader<0>});
const people::Register s_Reader2({"after_story_reader", "キノピオ", "tou_01", -25.0f, 0.0f, -24.0f, 90.0f, IsReaderWanted, TalkReader<1>});
const people::Register s_Reader3({"after_story_reader", "キノピオ", "usu_00", 31.0f, 0.0f, -1.0f, 270.0f, IsReaderWanted, TalkReader<2>});

// ---------------------------------------------------------------------------------------------------------------------
// The seller of tokens
// ---------------------------------------------------------------------------------------------------------------------

const s32 TOKENS[] = {50, 250, 300};
const s32 TOKEN_PRICE = 3;

bool IsSellerWanted() { return pce_GetOption("after_story.buy_tokens") != 0 && people::IsStoryAt("STG2_44"); }

void BuyTokens(s32 number) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    if (pouch->coin < number * TOKEN_PRICE) {
        pages::OpenText(GetText("AFTER_STORY_TOKENS_POOR"));
    } else if (pouch->yuugijouWork.monte + number > pouch::COIN_MAX) {
        pages::OpenText(GetText("AFTER_STORY_TOKENS_FULL"));
    } else {
        pouch->coin -= number * TOKEN_PRICE;
        pouch->yuugijouWork.monte += number;
        pages::CloseAll();
        pages::OpenText(GetText("AFTER_STORY_TOKENS_DONE"));
    }
}

void TalkSeller() {
    Page page;
    page.text = [] { return Format("AFTER_STORY_TOKENS_ASK", {Number(pouch::g_PouchData->coin), Number(pouch::g_PouchData->yuugijouWork.monte)}); };
    page.rows = [] {
        std::vector<Row> rows;
        for (const s32 number : TOKENS) {
            rows.push_back({Format("AFTER_STORY_TOKENS_ROW", {Number(number), Number(number * TOKEN_PRICE)}), [number] { BuyTokens(number); }});
        }
        return rows;
    };
    page.noLabel = "AFTER_STORY_TOKENS_ROW_NO";
    page.no = [] { pages::OpenText(GetText("AFTER_STORY_TOKENS_NO")); };
    pages::Open(page);
}
const people::Register s_Seller({"after_story_seller", "マフィア", "gor_03", -64.5f, 16.0f, -43.0f, 270.0f, IsSellerWanted, TalkSeller});

// ---------------------------------------------------------------------------------------------------------------------
// Toadette, back in the plaza where she gave the lesson about the Ultra Hammer
// ---------------------------------------------------------------------------------------------------------------------

/** Always there after the story, as in Paper Cut; her first talk since the game began is the longer one. */
bool IsToadetteWanted() { return people::IsStoryAt("STG8_END"); }
void TalkToadette() {
    static bool s_HasTalked = false;
    if (s_HasTalked) {
        pages::OpenText(GetText("AFTER_STORY_TOADETTE_AGAIN"));
        return;
    }
    s_HasTalked = true;
    for (const char* label : {"AFTER_STORY_TOADETTE_3", "AFTER_STORY_TOADETTE_2", "AFTER_STORY_TOADETTE_1"}) {
        pages::OpenText(GetText(label));  // (the page opened last shows first)
    }
}
const people::Register s_Toadette({"after_story_toadette", "情開キノピコ", "gor_01", 25.0f, 0.0f, -7.5f, 270.0f, IsToadetteWanted, TalkToadette});

// ---------------------------------------------------------------------------------------------------------------------
// Toadsworth, who stays at Rogueport's inn after the ending
// ---------------------------------------------------------------------------------------------------------------------

/** Out of sight and out of reach, but still in the room: its scripts ask for him by name. */
const f32 AWAY = -100.0f;
features::EachFrame s_ToadsworthFrame([] {
    static bool s_IsAway = false;
    static math::Vec3 s_Place;
    wld::fld::npc::Npc* const toadsworth = features::IsInGame() && pouch::g_PouchData != nullptr && pouch::g_PouchData->mapName == "gor_01" &&
                                    wld::fld::npc::g_Manager != nullptr
                                ? wld::fld::npc::g_Manager->find("キノじい")
                                : nullptr;
    if (toadsworth == nullptr) {
        s_IsAway = false;
        return;
    }
    const math::Vec3 place = toadsworth->getPos();
    if (IsToadsworthHidden()) {
        if (!s_IsAway || place.get_y() > AWAY) {
            s_Place = place;
            s_IsAway = true;
        }
        toadsworth->hide();
        toadsworth->setPos(s_Place.get_x(), AWAY, s_Place.get_z());
    } else if (s_IsAway) {
        s_IsAway = false;
        toadsworth->setPos(s_Place.get_x(), s_Place.get_y(), s_Place.get_z());
        toadsworth->show();
    }
});

}  // namespace
}  // namespace pce

bool pouch::pce_PlaysAgainBefore(const char* name) {
    return pce::s_Trip == pce::TRIP_FLIES && strcmp(name, pce::LANDED) == 0 && pouch::g_PouchData->mapName == pce::MOON;
}
