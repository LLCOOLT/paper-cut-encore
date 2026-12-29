// The dojo: an enemy that never falls, Mario filled up every round, and a note after each press that tells how early or
// late it was. The results are kept for each kind of command.

#include <algorithm>
#include <cstdlib>

#include "battle_kit/setup.h"
#include "pouch/pouch.h"

namespace pce {
namespace {

using namespace kit;

/** The Glitz Pit's fighters, roughly in the order in which one meets them. */
const char* const DUMMIES[] = {
    "クリボー",       "ヒンニャー",       "ハンニャー",     "トゲゾー",         "ノコノコファイター", "パタパタファイター", "サンボ",
    "ホネノコ",       "バサバサ",         "ボムへい",       "ボロドー",         "ボロドーキング",     "トゲダルマー",       "チョロボン",
    "グリーンチョロボン", "フラワーチョロボン", "クリムゾントゲメット", "ハイパーシンノスケ", "アイアンシンエモン", "ハンマーブロス",     "ブーメランブロス",
    "ファイアブロス", "ジュゲム",         "赤カメック",     "白カメック",       "緑カメック",         "パイダース",         "バーストワンワン",
    "モノクロパックン", "モノクロクロクモーン", "ウラノコ",   "ウラパタ",         "トゲノコエース",     "ダークキーパー",
};
const int DUMMY_COUNT = sizeof(DUMMIES) / sizeof(DUMMIES[0]);

/** The kinds of command whose results are kept: Mario's, one for each partner by PARTY_*, and the two guards. */
enum Kind { KIND_JUMP, KIND_HAMMER, KIND_SPECIAL, KIND_PARTNER, KIND_GUARD = KIND_PARTNER + 7, KIND_SUPERGUARD, KIND_COUNT };
const char* const KIND_NAMES[KIND_COUNT] = {"JUMP",  "HAMMER", "SPECIAL",  "GOOMBELLA", "KOOPS", "BOBBERY",
                                            "YOSHI", "FLURRIE", "VIVIAN",  "MOWZ",      "GUARD", "SUPERGUARD"};
/** So many presses are needed before the results say something. */
const int ENOUGH = 5;

const Setting ATTACKS = {"dojo.attacks", "DOJO_ATTACKS", {"DOJO_ATTACKS_ALWAYS", "DOJO_ATTACKS_DEFEND", "DOJO_ATTACKS_NEVER"}};
const Setting MOVES = {"dojo.moves", "DOJO_MOVES", {"DOJO_MOVES_OWN", "DOJO_MOVES_ALL"}};

std::string GetRecordName(int kind, const char* what) { return std::string("dojo.") + KIND_NAMES[kind] + "." + what; }
void Count(int kind, const char* what, int by = 1) { SetRecord(GetRecordName(kind, what), GetRecord(GetRecordName(kind, what)) + by); }
Text GetKindText(int kind) { return Say(std::string("DOJO_KIND_") + KIND_NAMES[kind]); }

class Dojo : public Mode {
public:
    void Next() override {
        if (m_IsOver) {
            return;
        }
        const int dummy = GetRecord("dojo.dummy");
        const Text name = dummy < DUMMY_COUNT ? GetKindName(DUMMIES[std::max(0, dummy)])
                                              : GetBossName(std::min<size_t>(static_cast<size_t>(dummy - DUMMY_COUNT), BOSSES.size() - 1));
        AskSettings(Say("DOJO_PAGE", {name}),
                    {{"DOJO_START", [this, dummy] { Start(dummy); }},
                     {"DOJO_DUMMY", [] { AskDummy(); }},
                     {"DOJO_PARTNER", [] { AskPartner(); }},
                     {"DOJO_RESULTS", [this] { ShowResults(); }}},
                    {&ATTACKS, &MOVES}, {"DOJO_LEAVE", [this] { m_IsOver = true; }}, &m_Cursor);
    }

    void Setup() override {
        m_Round = 0;
        Announce(Say("DOJO_HINT"));
    }

    void Frame() override {
        if (GetResult().rounds != m_Round) {
            m_Round = GetResult().rounds;
            Refill();
        }
    }

    bool SkipsAct(wld::btl::unit::BTLUNIT*) override {
        const int attacks = GetValue(ATTACKS);
        return IsEnemyActing() && (attacks == 2 || (attacks == 1 && !IsDefending()));
    }

    void Timed(bool isGuard, bool isSuperguard, bool isGood, bool isKnown, int offset) override {
        const int kind = GetKind(isGuard, isSuperguard);
        if (kind < 0) {
            return;
        }
        Count(kind, "tries");
        if (isGood) {
            Count(kind, "good");
        } else if (isKnown) {
            Count(kind, offset < 0 ? "early" : "late");
            Count(kind, "frames", offset);
        }
        Announce(isGood       ? Say(isSuperguard ? "DOJO_SUPERGUARD" : "DOJO_IN_TIME")
                 : !isKnown   ? Say("DOJO_MISSED")
                 : offset < 0 ? Say("DOJO_EARLY", {Number(-offset)})
                              : Say("DOJO_LATE", {Number(offset)}));
    }

    void End() override {
        Log("result: " + std::to_string(GetResult().rounds) + " rounds");
        Show(Say("DOJO_DONE", {Number(GetResult().rounds), Number(GetResult().stylish), Number(GetResult().superguards)}));
        ShowResults();
    }

private:
    static int GetKind(bool isGuard, bool isSuperguard) {
        if (isGuard) {
            return isSuperguard ? KIND_SUPERGUARD : KIND_GUARD;
        }
        const int partner = GetActingPartner();
        if (partner > 0) {
            return KIND_PARTNER + partner - 1;
        }
        switch (GetResult().lastAct) {
        case ACT_JUMP:
            return KIND_JUMP;
        case ACT_HAMMER:
            return KIND_HAMMER;
        case ACT_SPECIAL:
            return KIND_SPECIAL;
        default:
            return -1;
        }
    }

    static void AskDummy() {
        std::vector<Row> rows;
        for (int i = 0; i < DUMMY_COUNT; i++) {
            rows.push_back({GetKindName(DUMMIES[i]), [i] { SetRecord("dojo.dummy", i); }});
        }
        // The bosses the player has met in the story.
        for (size_t i = 0; i < BOSSES.size(); i++) {
            if (IsBossBeaten(i)) {
                rows.push_back({GetBossName(i), [i] { SetRecord("dojo.dummy", DUMMY_COUNT + static_cast<int>(i)); }});
            }
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("DOJO_WHO"), rows, static_cast<size_t>(std::max(0, std::min(GetRecord("dojo.dummy"), static_cast<int>(rows.size()) - 1))));
    }

    static void AskPartner() {
        std::vector<Row> rows;
        for (int i = 1; i < pouch::PARTY_COUNT; i++) {
            if (GetValue(MOVES) == 1 || pouch::g_PouchData->party[i].joined) {
                rows.push_back({GetKindText(KIND_PARTNER + i - 1), [i] { SetRecord("dojo.partner", i); }});
            }
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("DOJO_WHICH_PARTNER"), rows);
    }

    void Start(int dummy) {
        if (GetValue(MOVES) == 1) {
            Gear gear = GetLoadout(true);
            gear.badges = {"ITEM_BADGE_GATSUN_JUMP",   "ITEM_BADGE_TUGITUGI_JUMP",     "ITEM_BADGE_RENZOKU_JUMP",  "ITEM_BADGE_TATSUMAKI_JUMP",
                           "ITEM_BADGE_MINIMINI_FUMI", "ITEM_BADGE_NEMURASE_FUMI",     "ITEM_BADGE_FUNYAFUNYA_JUMP", "ITEM_BADGE_GATSUN_NAGURI",
                           "ITEM_BADGE_JISHIN_HAMMER", "ITEM_BADGE_HAMMER_NAGERU",     "ITEM_BADGE_TSURANUKI_NAGURI", "ITEM_BADGE_CONFUSE_HAMMER",
                           "ITEM_BADGE_FIRE_NAGURI",   "ITEM_BADGE_ICE_NAGURI"};
            Wear(gear);
        }
        const int partner = GetRecord("dojo.partner");
        if (partner > 0 && partner < pouch::PARTY_COUNT && pouch::g_PouchData->party[partner].joined) {
            SetPartner(partner);
        }
        Rest(100);
        Battle battle;
        if (dummy < DUMMY_COUNT) {
            battle.name = "tou";
            battle.stage = "tou_rank_19";
            battle.foes = {{DUMMIES[std::max(0, dummy)], 1}};
        } else {
            battle.name = BOSSES[std::min<size_t>(static_cast<size_t>(dummy - DUMMY_COUNT), BOSSES.size() - 1)].battle;
        }
        battle.isPractice = true;
        Fight(battle);
    }

    void ShowResults() {
        bool isAny = false;
        for (int kind = 0; kind < KIND_COUNT; kind++) {
            const int tries = GetRecord(GetRecordName(kind, "tries"));
            if (tries == 0) {
                continue;
            }
            isAny = true;
            const int good = GetRecord(GetRecordName(kind, "good")) * 100 / tries;
            const int misses = GetRecord(GetRecordName(kind, "early")) + GetRecord(GetRecordName(kind, "late"));
            const int frames = misses > 0 ? GetRecord(GetRecordName(kind, "frames")) / misses : 0;
            const Text average = misses == 0  ? Text()
                                 : frames < 0 ? Say("DOJO_AVERAGE_EARLY", {Number(-frames)})
                                              : Say("DOJO_AVERAGE_LATE", {Number(frames)});
            const char* advice = tries < ENOUGH ? "DOJO_ADVICE_MORE"
                                 : good >= 85   ? "DOJO_ADVICE_GOOD"
                                 : good >= 65   ? "DOJO_ADVICE_FAIR"
                                                : "DOJO_ADVICE_POOR";
            Show(Say("DOJO_RESULT", {GetKindText(kind), Number(tries), Number(good)}) + u"\n" + (average.empty() ? Say(advice) : average) +
                 (average.empty() ? Text() : u"\n" + Say(advice)));
        }
        if (!isAny) {
            Show(Say("DOJO_NO_RESULTS"));
            return;
        }
        Ask(Say("DOJO_KEEP_RESULTS"), {{Say("DOJO_RESET"),
                                        [] {
                                            for (int kind = 0; kind < KIND_COUNT; kind++) {
                                                for (const char* what : {"tries", "good", "early", "late", "frames"}) {
                                                    SetRecord(GetRecordName(kind, what), 0);
                                                }
                                            }
                                        }},
                                       {Say("DOJO_KEEP"), {}}},
            1);
    }

    size_t m_Cursor = 0;
    int m_Round = 0;
    bool m_IsOver = false;
};

const ModeEntry s_Entry("dojo", [] { return static_cast<Mode*>(new Dojo); });

}  // namespace
}  // namespace pce
