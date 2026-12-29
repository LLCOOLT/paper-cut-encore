// Paper Cut's tattle cards: every enemy of the Tattle Log is a card with its own numbers. What a card is worth, the deck, how
// two cards fight, what the computer plays, the prizes and the card players across the journey are Paper Cut's own code
// (extern/paper_cut, src/aurora/cards_*.c); here are the duel in the game's windows, and the people who offer one.
//
// The duel over the table ("Classic duels") is here, the one with the cards walking on the battle stage in stage.cpp.
#include <algorithm>
#include <memory>
#include <vector>

#include "../mode_kit/kit.h"
#include "encore/card_players.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/ready.h"
#include "hud/hud.h"
#include "mode_kit/story.h"
#include "paper_cut/text_tags.h"
#include "port/cards_deck.h"
#include "port/cards_duel.h"
#include "port/cards_journey.h"
#include "port/cards_journey_list.h"
#include "port/cards_stage.h"
#include "port/labs.h"
#include "port/party.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "stage.h"
#include "tool_kit/pad.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace {

using namespace modes;

const int NOBODY = -1;

struct Side {
    std::vector<int> cards;
    unsigned used = 0;
    int score = 0;

    PortCardHand hand() const { return {cards.data(), static_cast<int>(cards.size()), used}; }
    int left() const {
        int count = 0;
        for (size_t i = 0; i < cards.size(); i++) {
            count += (used >> i & 1) == 0;
        }
        return count;
    }
};
struct Duel {
    int opponent = NOBODY;  // PORT_DUEL_*
    Side sides[2];
    int round = 0;
    int chosen = 0;  // the first player's card, while the second one chooses
    std::vector<int> pool;
};
Duel s_Duel;
PortPartyRand s_Random;
int s_Asked = NOBODY;  // the duel that the mode shall begin with
bool s_IsActive = false;
int s_Choosing = 0;  // over the table: the side whose controller the game reads

int s_StageResult = -1;  // of the last duel on the stage against one from the journey: 1 won, 0 lost
bool s_IsStageFirst = false;

void Open();
void GiveUp();
void PlayRound();
void EditDeck(int cursor);

std::string Tr(const char* english) { return portTrGame(english); }

/** "Spiny  3/3/3 *3": the rows of the game's lists are narrow, and squeeze or cut what is longer. */
std::string GetCardText(int card) {
    const PortCardStats stats = portCardStats(card);
    char numbers[48];
    snprintf(numbers, sizeof(numbers), "%d/%d/%d \xe2\x98\x85%d", stats.hp, stats.atk, stats.def, portCardStars(card));
    return std::string(portCardsName(card)) + "  " + numbers;
}

std::vector<int> GetDeck() {
    int cards[PORT_CARDS_DECK];
    const int count = portCardsDeck(cards);
    return std::vector<int>(cards, cards + count);
}

std::string GetSide(int side) {
    if (s_Duel.opponent == PORT_DUEL_PLAYER) {
        char name[48];
        snprintf(name, sizeof(name), portTrGame("Player %d"), side + 1);
        return name;
    }
    return Tr(side == 0 ? "You" : portCardsOpponent(s_Duel.opponent));
}

// ---------------------------------------------------------------------------------------------------------------------
// The duel
// ---------------------------------------------------------------------------------------------------------------------

/** What the one from the journey says when it is over. Then nobody's duel is on. */
void SayAfterwards(bool isWon, bool isFirst) {
    const int player = gPortCardsNow;
    gPortCardsNow = NOBODY;
    if (player < 0) {
        return;
    }
    const PortCardPlayer& person = gPortCardPlayers[player];
    std::string text = Tr(isWon ? person.beaten : person.won);
    if (isFirst) {
        char prize[256];
        snprintf(prize, sizeof(prize), portTrGame("You won %s's card: %s! It's in your deck builder now."), portTrGame(person.name),
                 portTrGame(person.card));
        text += std::string("\n") + prize;
    }
    Talk([text] { Say(text); });
}

void End() {
    const int opponent = s_Duel.opponent;
    const int scores[2] = {s_Duel.sides[0].score, s_Duel.sides[1].score};
    const bool isWon = scores[0] > scores[1], isLost = scores[0] < scores[1];
    std::string text = isWon || isLost ? FormatLabel("TATTLE_CARDS_WON", {GetSide(isWon ? 0 : 1)}) : GetText("TATTLE_CARDS_DRAW");
    text += "\n" + FormatLabel("TATTLE_CARDS_SCORE", {std::to_string(scores[0]), std::to_string(scores[1])});
    const bool isBeaten = isWon && opponent < PORT_DUEL_PLAYER;
    if (isBeaten) {
        text += "\n" + FormatLabel("TATTLE_CARDS_COINS", {std::to_string(portCardsPrize(opponent))});
    }
    // The player's own file is back only when the mode is over: what he gets has to wait for it.
    AfterMode([opponent, isBeaten] {
        if (isBeaten) {
            if (portCardsJourneyCurrent() < 0) {
                portCardsCountWin(opponent);
            }
            AddCoins(portCardsPrize(opponent));
        }
        portCardsPlaybill(opponent, isBeaten);
    });
    // One who asked for it in the field is talked to again there; else the menu goes on.
    const bool isFromField = s_Asked != NOBODY;
    Say(text, isFromField ? Next() : Next(Open));
}

void Resolve(int first, int second) {
    const int a = s_Duel.sides[0].cards[first], b = s_Duel.sides[1].cards[second];
    s_Duel.sides[0].used |= 1u << first;
    s_Duel.sides[1].used |= 1u << second;
    const int winner = portCardsFight(a, b, nullptr, nullptr);
    std::string text = GetCardText(a) + "\n" + GetCardText(b) + "\n";
    if (winner < 0) {
        text += GetText("TATTLE_CARDS_BOTH_FALL");
    } else {
        s_Duel.sides[winner].score++;
        text += FormatLabel("TATTLE_CARDS_ROUND_WON", {GetSide(winner)});
    }
    Say(text, PlayRound);
}

/** The duel of portDuelBegin, from this game's frames in the field to those after the battle. */
void PlayOnStage() {
    if (!cards::GoToStage()) {
        GiveUp();
        return;
    }
    const bool isHosts = gPortDuelRemote != 0;
    Call("tattle_cards::stage", [isHosts] {
        cards::LeaveStage();
        // What the one from the journey says after the last duel; each rematch has counted.
        if (s_StageResult >= 0) {
            SayAfterwards(s_StageResult != 0, s_IsStageFirst);
        }
        s_StageResult = -1;
        s_IsStageFirst = false;
        if (s_Asked == NOBODY && !isHosts) {
            Open();
        }
    });
}

/** Leaves the duel: to the menu, or to the field when it was asked for there. */
void GiveUp() {
    if (s_Asked == NOBODY) {
        Open();
    } else {
        gPortCardsNow = NOBODY;
    }
}

void ChooseCard(int side, std::function<void(int)> next) {
    const Side& own = s_Duel.sides[side];
    std::vector<std::string> rows;
    std::vector<int> places;
    for (size_t i = 0; i < own.cards.size(); i++) {
        if ((own.used >> i & 1) == 0) {
            rows.push_back(GetCardText(own.cards[i]));
            places.push_back(static_cast<int>(i));
        }
    }
    const std::string text = FormatLabel("TATTLE_CARDS_ROUND", {std::to_string(s_Duel.round), GetSide(side), std::to_string(s_Duel.sides[0].score),
                                                                std::to_string(s_Duel.sides[1].score)});
    Ask(text, rows, [side, next, places](int row) {
        if (row >= 0) {
            next(places[static_cast<size_t>(row)]);
            return;
        }
        Ask(GetText("TATTLE_CARDS_GIVE_UP"), {GetText("MODE_KIT_YES")}, [side, next](int choice) { choice == 0 ? GiveUp() : ChooseCard(side, next); },
            "MODE_KIT_NO");
    }, "MODE_KIT_LEAVE");
}

void PlayRound() {
    Side* const sides = s_Duel.sides;
    if (sides[0].score >= PORT_CARDS_ROUNDS || sides[1].score >= PORT_CARDS_ROUNDS || sides[0].left() == 0 || sides[1].left() == 0 ||
        s_Duel.round >= PORT_CARDS_ROUNDS * 2 - 1) {
        End();
        return;
    }
    s_Duel.round++;
    if (s_Duel.opponent < PORT_DUEL_PLAYER) {
        ChooseCard(0, [](int row) {
            const PortCardHand mine = s_Duel.sides[1].hand();
            // (the card just played counts as one still in the hand: the computer hasn't seen it)
            const PortCardHand other = s_Duel.sides[0].hand();
            Resolve(row, portCardsComputerPick(s_Duel.opponent, &mine, &other, &s_Random));
        });
        return;
    }
    // Both see the same picture, so that the other one has to look away. Each has a controller, if there are two.
    s_Choosing = 0;
    Say(FormatLabel("TATTLE_CARDS_LOOK_AWAY", {"1", "2"}), [] {
        ChooseCard(0, [](int row) {
            s_Duel.chosen = row;
            s_Choosing = 1;
            Say(FormatLabel("TATTLE_CARDS_LOOK_AWAY", {"2", "1"}), [] {
                ChooseCard(1, [](int other) {
                    s_Choosing = 0;
                    Resolve(s_Duel.chosen, other);
                });
            });
        });
    });
}

/** Two players take cards in turns. */
void Draft() {
    const int taken = static_cast<int>(s_Duel.sides[0].cards.size() + s_Duel.sides[1].cards.size());
    if (taken >= 2 * PORT_CARDS_HAND || s_Duel.pool.empty()) {
        s_Choosing = 0;
        PlayRound();
        return;
    }
    const int side = portCardsDrafter(taken);
    s_Choosing = side;
    std::vector<std::string> rows;
    for (const int card : s_Duel.pool) {
        rows.push_back(GetCardText(card));
    }
    Ask(FormatLabel("TATTLE_CARDS_DRAFT",
                    {std::to_string(side + 1), std::to_string(s_Duel.sides[side].cards.size() + 1), std::to_string(PORT_CARDS_HAND)}),
        rows,
        [side](int row) {
            if (row < 0) {
                GiveUp();
                return;
            }
            s_Duel.sides[side].cards.push_back(s_Duel.pool[static_cast<size_t>(row)]);
            s_Duel.pool.erase(s_Duel.pool.begin() + row);
            Draft();
        },
        "MODE_KIT_LEAVE");
}

void BeginDuel(int opponent) {
    s_Duel = Duel();
    s_Choosing = 0;
    int deck[PORT_CARDS_DECK];
    // (a room's duel is always the one on the stage: over the table both would need to see one picture)
    const bool isRooms = opponent == PORT_DUEL_PLAYER && portStateSyncPartyRole() == 1;
    const int cards = portCardsStageOn() != 0 || isRooms ? portCardsStageDeck(deck) : 0;
    if (cards > 0) {
        portDuelBegin(opponent, cards, deck, s_Random.s);
        PlayOnStage();
        return;
    }
    if (isRooms) {
        Say(Tr("Tattle at least five enemies for a deck first."), GiveUp);
        return;
    }
    s_Duel.opponent = opponent;
    if (opponent == PORT_DUEL_PLAYER) {
        int pool[PORT_CARDS_POOL];
        const int count = portCardsPool(pool, PORT_CARDS_POOL, &s_Random, -1);
        s_Duel.pool.assign(pool, pool + count);
        Draft();
        return;
    }
    s_Duel.sides[0].cards = GetDeck();
    if (s_Duel.sides[0].cards.size() < PORT_CARDS_ROUNDS * 2 - 1) {
        Say(Tr("Tattle at least five enemies for a deck first."), [] { s_Asked == NOBODY ? EditDeck(0) : GiveUp(); });
        return;
    }
    int others[PORT_CARDS_DECK];
    const int count = portCardsJourneyCurrent() >= 0 ? portCardsJourneyDeal(others, s_Random.s) : portCardsComputerDeck(opponent, others, s_Random, -1);
    s_Duel.sides[1].cards.assign(others, others + count);
    PlayRound();
}

// ---------------------------------------------------------------------------------------------------------------------
// The menu
// ---------------------------------------------------------------------------------------------------------------------

void ChooseOpponent() {
    std::vector<std::string> rows;
    for (int i = 0; i < PORT_DUEL_NPCS; i++) {
        rows.push_back(FormatLabel("TATTLE_CARDS_OPPONENT", {Tr(portCardsOpponent(i)), std::to_string(portCardsWins(i))}));
    }
    Ask(GetText("TATTLE_CARDS_WHOM"), rows, [](int row) { row < 0 ? Open() : BeginDuel(row); });
}

/** The same deck as on Paper Cut's page (settings/features/cards.cpp). */
void EditDeck(int cursor) {
    int built[PORT_CARDS_DECK];
    const std::vector<int> deck(built, built + portCardsBuilt(built));
    std::vector<int> ids(PORT_CARD_IDS), owned;
    ids.resize(static_cast<size_t>(portCardIds(ids.data())));
    for (const int id : ids) {
        if (portCardsOwned(id) && portCardStars(id) > 0) {
            owned.push_back(id);
        }
    }
    int stars = 0;
    for (const int card : deck) {
        stars += portCardStars(card);
    }
    std::vector<std::string> rows = {Tr("The strongest deck")};
    for (const int card : owned) {
        const bool isIn = std::find(deck.begin(), deck.end(), card) != deck.end();
        rows.push_back((isIn ? GetText("TATTLE_CARDS_MARK") + " " : "") + GetCardText(card));
    }
    Ask(FormatLabel("TATTLE_CARDS_DECK",
                    {std::to_string(deck.size()), std::to_string(PORT_CARDS_DECK), std::to_string(stars), std::to_string(PORT_CARDS_STARS)}),
        rows,
        [owned, deck, stars](int row) {
            if (row < 0) {
                Open();
                return;
            }
            std::vector<int> changed = deck;
            if (row == 0) {
                int best[PORT_CARDS_DECK];
                changed.assign(best, best + portCardsAutoDeck(best, portCardsOwned, PORT_CARDS_STARS, 5, nullptr, -1));
            } else {
                const int card = owned[static_cast<size_t>(row) - 1];
                const auto found = std::find(changed.begin(), changed.end(), card);
                if (found != changed.end()) {
                    changed.erase(found);
                } else if (deck.size() >= PORT_CARDS_DECK || stars + portCardStars(card) > PORT_CARDS_STARS) {
                    Say(GetText("TATTLE_CARDS_NO_ROOM"), [row] { EditDeck(row); });
                    return;
                } else {
                    changed.push_back(card);
                }
            }
            portCardsSetDeck(changed.data(), static_cast<int>(changed.size()));
            EditDeck(row);
        },
        "MODE_KIT_BACK", cursor);
}

void Open() {
    int owned = 0;
    std::vector<int> ids(PORT_CARD_IDS);
    ids.resize(static_cast<size_t>(portCardIds(ids.data())));
    for (const int id : ids) {
        owned += portCardsOwned(id) != 0;
    }
    Ask(FormatLabel("TATTLE_CARDS_OPEN", {std::to_string(owned), std::to_string(GetDeck().size())}),
        {GetText("TATTLE_CARDS_DUEL"), GetText("TATTLE_CARDS_EDIT"), GetText("TATTLE_CARDS_TWO"), GetText("TATTLE_CARDS_RULES")}, [](int row) {
            if (row == 0) {
                ChooseOpponent();
            } else if (row == 1) {
                EditDeck(0);
            } else if (row == 2) {
                BeginDuel(PORT_DUEL_PLAYER);
            } else if (row == 3) {
                Say(GetText("TATTLE_CARDS_RULES_TEXT"), Open);
            }
        });
}

/** The mode begins: from the list of modes with its menu, from the field and Paper Cut's pages with the duel asked for. */
void Begin() {
    s_IsActive = true;
    s_Duel = Duel();
    s_Random.s = portPartyRandHash(MakeSeed().c_str());
    s_StageResult = -1;
    s_IsStageFirst = false;
    if (gPortDuelRemote != 0) {
        PlayOnStage();  // the duel of the room's host
    } else if (s_Asked == NOBODY) {
        gPortCardsNow = NOBODY;
        Open();
    } else {
        BeginDuel(s_Asked);
    }
}
Mode s_Mode("tattle_cards", Begin);

// ---------------------------------------------------------------------------------------------------------------------
// The people who play
// ---------------------------------------------------------------------------------------------------------------------

/** The card players' names in their rooms, in the order of gPortCardPlayers; that list has the GameCube game's bytes. */
const char* const NAMES[PORT_CARD_PLAYERS] = {
    "水夫Ｂ", "キノじい", "ボロドー３", "ダマス", "マフィア１", "マフィアボス", "ノコノコA", "ノコタロウ父", "プニ族１", "トゲ族１",
    "プニ族長老", "ホットドッグ", "アイアン", "チャンピョン", "村人Ｆ", "村長", "コブロン", "ボロ水夫A", "コルテス", "サラリーマン",
    "運転手", "ナリキンパパ", "村長", "ニトロ", nullptr, "フランクリ", "うらない師",
};
/** Those at the table of the Westside, by PORT_DUEL_*. */
const char TABLE_MAP[] = "gor_02";
const char* const TABLE_NAMES[PORT_DUEL_NPCS] = {"チューさん３", "クリボー４", "ボロドー１"};

const int ASK_FRAMES = 12;    // Mario has to be free for so long after the talk
const int WAIT_FRAMES = 180;  // a scene followed the talk: he isn't asked any more

struct Offer {
    int opponent = NOBODY;
    int player = NOBODY;  // of gPortCardPlayers
    int free = 0, waited = 0;
};
Offer s_Offer;

bool IsOn() { return features::IsReady("tattle_cards") && portModeOn("cards") && !portReplayActive() && !features::IsModeOn(); }

/** The computer plays by the player's tier. */
int GetLevel(int tier) { return tier <= 2 ? PORT_DUEL_ROOKIE : tier == 3 ? PORT_DUEL_REGULAR : PORT_DUEL_CHAMPION; }

bool IsInRoom(const PortCardPlayer& player, const std::string& map) {
    // (rsh_04 stands for rsh_04_a and the others)
    const size_t length = strlen(player.map);
    return map.compare(0, length, player.map) == 0 && (map.size() == length || map[length] == '_');
}

/** The offer of the one Mario has just talked to; none: he doesn't play, or not yet. */
Offer FindOffer(const std::string& name) {
    Offer offer;
    const std::string map = pouch::g_PouchData->mapName;
    for (int i = 0; i < PORT_CARD_PLAYERS && !portStateSyncOn(); i++) {
        const PortCardPlayer& player = gPortCardPlayers[i];
        if (NAMES[i] != nullptr && name == NAMES[i] && IsInRoom(player, map) && modes::HasReached(player.story) &&
            (player.storyMax == 0 || !modes::HasReached(player.storyMax + 1)) && (i != PORT_CARD_MASTER || portCardsJourneyMasterReady())) {
            offer.opponent = GetLevel(player.tier);
            offer.player = i;
            return offer;
        }
    }
    const int* talk = portSettingsFind("cards_talk");
    for (int i = 0; i < PORT_DUEL_NPCS && map == TABLE_MAP && (talk == nullptr || *talk != 0); i++) {
        if (name == TABLE_NAMES[i]) {
            offer.opponent = i;
        }
    }
    return offer;
}

void AskForDuel(const Offer& offer) {
    features::Page page;
    page.text = [offer] {
        return paper_cut::ToGameText(portTrGame(offer.player >= 0 ? gPortCardPlayers[offer.player].challenge : "Want a card duel?"));
    };
    page.rows = [offer] {
        std::vector<features::Page::Row> rows;
        rows.push_back({paper_cut::ToGameText(portTrGame("Play cards")), [offer] {
                            features::ClosePage();
                            const char* why = nullptr;
                            gPortCardsNow = offer.player;
                            gPortCardsAsking = 1;
                            const bool isAsked = portCardsDuel(offer.opponent, &why) != 0;
                            gPortCardsAsking = 0;
                            if (!isAsked) {
                                gPortCardsNow = NOBODY;
                                ShowNotice(Tr(why));
                            }
                        }});
        return rows;
    };
    features::OpenPage(page);
}

void Update() {
    if (s_IsActive && !features::IsModeOn()) {
        s_IsActive = false;
        s_Asked = NOBODY;
    }
    if (s_Offer.opponent == NOBODY) {
        return;
    }
    s_Offer.free = features::IsFieldFree() && !features::IsPageOpen() && !IsTalking() ? s_Offer.free + 1 : 0;
    if (++s_Offer.waited > WAIT_FRAMES || !IsOn()) {
        s_Offer = Offer();
    } else if (s_Offer.free >= ASK_FRAMES) {
        const Offer offer = s_Offer;
        s_Offer = Offer();
        AskForDuel(offer);
    }
}
features::EachFrame s_Frame(Update);

/** The rounds won, on the game's window at the top right. (The modes' box makes room for every message, and here is always one.) */
hud::Painter s_CardsHud([](hud::Canvas& canvas) {
    if (!s_IsActive || !features::IsModeOn() || s_Duel.round == 0) {
        return;
    }
    const std::string line = GetSide(0) + " " + std::to_string(s_Duel.sides[0].score) + " - " + std::to_string(s_Duel.sides[1].score) + " " + GetSide(1);
    canvas.plate(hud::WIDTH - 32.0f, 110.0f,  // under the status bar
                 paper_cut::ToPlainText(line.c_str()), {.size = 28.0f, .color = hud::INK, .align = hud::ALIGN_RIGHT}, hud::PAPER);
});

// The X-Naut off duty: nobody of the fortress talks while Mario is there, so he stands in its corridor for the duel, as in Paper
// Cut.
int FindOffDuty() {
    int player = 0;
    while (player < PORT_CARD_PLAYERS && strcmp(gPortCardPlayers[player].key, "xnaut") != 0) {
        player++;
    }
    return player;
}
features::EachFrame s_OffDuty([] {
    static bool s_IsAdded = false;
    const int player = s_IsAdded ? PORT_CARD_PLAYERS : FindOffDuty();
    s_IsAdded = true;
    if (player == PORT_CARD_PLAYERS) {
        return;
    }
    const PortCardPlayer& person = gPortCardPlayers[player];
    modes::AddPerson({"tattle_cards_xnaut", "第三勢力部下", person.map, 300.0f, 0.0f, -50.0f,
                      [&person] { return IsOn() && modes::HasReached(person.story) && !modes::HasReached(person.storyMax + 1); },
                      [&person, player] {
                          Offer offer;
                          offer.opponent = GetLevel(person.tier);
                          offer.player = player;
                          AskForDuel(offer);
                      }});
});

/** Over the table each of two players chooses with his own controller. */
features::EachFrame s_FindPads([] {
    static bool s_WasOn = false;
    const bool isOn = s_IsActive && s_Duel.opponent == PORT_DUEL_PLAYER && !cards::IsOnStage();
    if (isOn && !s_WasOn) {
        cards::GetPads().start();
    }
    if (isOn) {
        cards::GetPads().read(false);
    }
    s_WasOn = isOn;
});
tools::PadFilter s_OwnPads(tools::PAD_ORDER_REPLAY, [](tools::Pad* pad) {
    if (s_IsActive && s_Choosing == 1 && s_Duel.opponent == PORT_DUEL_PLAYER && !cards::IsOnStage() && cards::GetPads().isConnected(1)) {
        *pad = cards::GetPads().readWhole(1);
    }
});

}  // namespace
}  // namespace pce

void pce_TalkedTo(const wld::fld::npc::Npc* npc) {
    using namespace pce;
    if (npc != nullptr && features::IsInGame() && IsOn()) {
        s_Offer = FindOffer(npc->m_Name);
    }
}

extern "C" {

int portCardsAtTable(void) { return pce::features::IsInGame() && pouch::g_PouchData->mapName == pce::TABLE_MAP; }

int portCardsActive(void) { return pce::s_IsActive; }

int portCardsDuel(int opponent, const char** why) {
    using namespace pce;
    const bool isJourney = portCardsJourneyCurrent() >= 0 && gPortCardsAsking && opponent < PORT_DUEL_PLAYER;
    portCardsJourneyCancel();  // (unless it is that player's own)
    int deck[PORT_CARDS_DECK];
    if (!features::IsReady("tattle_cards")) {
        *why = "Card duels aren't in this version yet.";
    } else if (portReplayActive()) {
        *why = "Not during a replay.";
    } else if (!features::IsInGame()) {
        *why = "Start it in the field, with a file loaded.";
    } else if (features::IsModeOn()) {
        *why = "Not while a mode runs.";
    } else if (opponent == PORT_DUEL_PLAYER && portStateSyncPartyRole() == 2) {
        *why = "The host chooses: you go straight in.";
    } else if (opponent < PORT_DUEL_PLAYER && !isJourney && !portCardsAtTable()) {
        *why = "The card players sit at Rogueport's Westside.";
    } else if (opponent < PORT_DUEL_PLAYER && portCardsDeck(deck) < PORT_CARDS_ROUNDS * 2 - 1) {
        *why = "Tattle at least five enemies for a deck first.";
    } else {
        s_Asked = opponent;
        features::RequestMode("tattle_cards");
        return 1;
    }
    return 0;
}

void portCardsJourneyResult(int won) {
    const bool isFirst = portCardsJourneyCount(won) != 0;
    if (pce::cards::IsOnStage()) {
        pce::s_StageResult = won != 0 ? 1 : 0;
        pce::s_IsStageFirst = pce::s_IsStageFirst || isFirst;
    } else {
        pce::SayAfterwards(won != 0, isFirst);
    }
}

// The player's own file is back only when the mode is over: what he gets has to wait for it.
void portCardsStageWon(int opponent, int prize) {
    const bool isJourney = portCardsJourneyCurrent() >= 0;
    pce::modes::AfterMode([opponent, prize, isJourney] {
        if (!isJourney) {
            portCardsCountWin(opponent);
        }
        pce::modes::AddCoins(prize);
    });
}

}  // extern "C"
