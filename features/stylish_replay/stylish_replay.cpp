// "Instant replay of stylish turns" (the feature "stylish_replay"; port/turn_replay.h in Paper Cut): a turn that was played well
// is offered to be seen once more, its last seconds. Paper Cut sets its game back to the turn's beginning and lets
// it play again. This game's battles can't be set back, so the turn is seen as it was on the screen: its last seconds are kept as
// small pictures while it goes on, and shown a little slower and nearer, while the battle stands still. For the same reason it
// can't be seen from another side. A turn can be kept until the game closes: "Turn replays" on the settings page's Practice tab.
#include <new>
#include <imgui.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "battle_info/names.h"
#include "battle_kit/battle_kit.h"
#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "pce/gfx.h"
#include "pce/input.h"
#include "photo_mode/photo_mode.h"
#include "pouch/pouch.h"
#include "port/labs.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/turn_replay.h"
#include "settings_ui.h"
#include "tool_kit/capture.h"
#include "wld/btl/ac.h"
#include "wld/btl/acrobat/constants.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

extern "C" {
int portSettingsPageIsOpen(void);
void portSettingsToggle(void);
}

namespace pce {
namespace {

using wld::btl::g_BattleWork;
using wld::btl::unit::BTLUNIT;
typedef std::chrono::steady_clock Clock;

const int WIDTH = 800, HEIGHT = 450;  // of a kept picture, with half a byte more than one for each place
const int A_SECOND = 15;              // so many are kept, 41 MB at the most
const double LONGEST = 5.0;           // seconds
const double SHORTEST = 0.7;
const double SPEED = 0.7;
const float NEARER = 0.12f;           // at the end of the replay
const int OFFER_FRAMES = 65;

struct Shot {
    double time;
    std::vector<uint8_t> picture;
};
typedef std::deque<std::shared_ptr<const Shot>> Shots;

/** Reading a picture back waits for the graphics card, so a thread of its own does it. It is never deleted. */
struct Taker {
    std::mutex mutex;
    std::condition_variable news;
    bool isAsked = false;
    unsigned turn = 0;  // pictures of an older turn are thrown away
    Shots shots;
};
Taker& GetTaker() {
    static Taker* const s_Taker = [] {
        Taker* const taker = new Taker;
        std::thread([taker] {
            gfx::Picture picture;
            for (;;) {
                unsigned turn = 0;
                {
                    std::unique_lock<std::mutex> lock(taker->mutex);
                    taker->news.wait(lock, [taker] { return taker->isAsked; });
                    turn = taker->turn;
                }
                auto shot = std::make_shared<Shot>();
                shot->time = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
                bool isTaken = gfx::CaptureScreen(&picture) && picture.width > 0 && picture.height > 0;
                try {
                    if (isTaken) {
                        shot->picture.resize(static_cast<size_t>(WIDTH) * HEIGHT * 3 / 2);
                        tools::ConvertPicture(picture, WIDTH, HEIGHT, shot->picture.data());
                    }
                } catch (const std::bad_alloc&) {
                    isTaken = false;  // (this one is left out)
                }
                std::lock_guard<std::mutex> lock(taker->mutex);
                taker->isAsked = false;
                if (isTaken && turn == taker->turn) {
                    taker->shots.push_back(shot);
                    while (shot->time - taker->shots.front()->time > LONGEST) {
                        taker->shots.pop_front();
                    }
                }
            }
        }).detach();
        return taker;
    }();
    return *s_Taker;
}

void Ask() {
    Taker& taker = GetTaker();
    std::lock_guard<std::mutex> lock(taker.mutex);
    taker.isAsked = true;
    taker.news.notify_one();
}

/** What was taken since the last call. */
Shots TakeShots() {
    Taker& taker = GetTaker();
    std::lock_guard<std::mutex> lock(taker.mutex);
    taker.turn++;
    Shots shots;
    shots.swap(taker.shots);
    return shots;
}

/** The colours of HD video back into those of the screen. */
std::shared_ptr<const std::vector<u8>> ToColours(const Shot& shot) {
    auto rgba = std::make_shared<std::vector<u8>>(static_cast<size_t>(WIDTH) * HEIGHT * 4);
    const uint8_t* const both = shot.picture.data() + static_cast<size_t>(WIDTH) * HEIGHT;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            const uint8_t* const colour = both + static_cast<size_t>(y / 2) * WIDTH + (x & ~1);
            const float light = (shot.picture[static_cast<size_t>(y) * WIDTH + x] - 16) * 1.164f, blue = colour[0] - 128.0f, red = colour[1] - 128.0f;
            u8* const out = rgba->data() + (static_cast<size_t>(y) * WIDTH + x) * 4;
            const auto limit = [](float value) { return static_cast<u8>(std::clamp(value, 0.0f, 255.0f)); };
            out[0] = limit(light + 1.793f * red);
            out[1] = limit(light - 0.213f * blue - 0.533f * red);
            out[2] = limit(light + 2.112f * blue);
            out[3] = 255;
        }
    }
    return rgba;
}

/** What the turn was worth, by Paper Cut's numbers: 6 are enough for the offer. */
struct Turn {
    int stylish = 0, superguards = 0;
    bool wasStylish = false;
    std::map<int, int> hp;  // of the foes, by their numbers in the battle
};
Turn s_Turn;
bool s_IsRecording = false, s_WasChoosing = false, s_WasWon = false;
int s_Frame = 0;
Shots s_Offered, s_Playing;
std::string s_OfferedInfo, s_PlayingInfo;
bool s_IsSaveAsked = false, s_IsSaved = false, s_IsWatching = false;

/** The turns that the player keeps for as long as the game runs; the newest is the last. */
struct Kept {
    Shots shots;
    std::string info;
};
std::vector<Kept>& GetKept() {
    static std::vector<Kept>& s_Kept = *new std::vector<Kept>;  // (never deleted: the game may be gone first)
    return s_Kept;
}
Shots s_Wanted;  // one of them, to be shown once the pages are closed
int s_OfferLeft = 0;
double s_Played = 0.0;  // seconds of the recorded time
Clock::time_point s_PlayedAt;
std::shared_ptr<const std::vector<u8>> s_Shown;
const Shot* s_ShownShot = nullptr;
bool s_IsTaken = false, s_IsSkipped = false;

bool CanShow() { return portStateSyncOn() == 0 && portReplayActive() == 0; }

bool IsWanted() { return portLabOn("stylish_replay") != 0 && CanShow(); }

/** "12:04  Stylish x3, 18 damage  hei_13" */
std::string Describe(int superguards, int damage) {
    char clock[16] = "", text[160];
    const time_t now = time(nullptr);
    if (const tm* const local = localtime(&now)) {
        strftime(clock, sizeof(clock), "%H:%M", local);
    }
    std::string what;
    const auto add = [&](const char* format, int number) {
        if (number > 0) {
            snprintf(text, sizeof(text), portTr(format), number);
            what += (what.empty() ? "" : ", ") + std::string(text);
        }
    };
    add("Stylish x%d", s_Turn.stylish);
    add("Superguard x%d", superguards);
    add("%d damage", damage);
    return std::string(clock) + "  " + what + "  " + std::string(pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName : "");
}

std::map<int, int> GetFoes() {
    std::map<int, int> hp;
    for (const BTLUNIT* const unit : g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_KindId == wld::btl::UNITKIND_ENEMY && unit->m_MaxHp > 0) {
            hp[unit->m_Id] = std::max<int>(unit->m_Hp, 0);
        }
    }
    return hp;
}

void Begin() {
    TakeShots();
    s_Turn = Turn();
    s_Turn.superguards = kit::GetResult().superguards;
    s_Turn.hp = GetFoes();
    s_IsRecording = true;
}

void Judge(bool isWon) {
    s_IsRecording = false;
    Shots shots = TakeShots();
    const std::map<int, int> now = GetFoes();
    int damage = 0, fallen = 0;
    for (const auto& [id, hp] : s_Turn.hp) {
        const auto found = now.find(id);
        const int left = found != now.end() ? found->second : 0;
        damage += std::max(hp - left, 0);
        fallen += hp > 0 && left == 0 ? 1 : 0;
    }
    const int superguards = std::max(kit::GetResult().superguards - s_Turn.superguards, 0);
    const int score = s_Turn.stylish * 2 + superguards * 3 + fallen + damage / 4 + (isWon ? 2 : 0);
    static const int s_Enough = getenv("TTYD_TURN_REPLAY_MIN") != nullptr ? atoi(getenv("TTYD_TURN_REPLAY_MIN")) : 6;
    fprintf(stderr, "[stylish replay] a turn: %d stylish, %d superguards, %d damage, %d fallen: %d; %d pictures\n", s_Turn.stylish, superguards, damage,
            fallen, score, static_cast<int>(shots.size()));
    if (score >= s_Enough && shots.size() > 2 && shots.back()->time - shots.front()->time >= SHORTEST) {
        s_Offered = std::move(shots);
        s_OfferedInfo = Describe(superguards, damage);
        s_OfferLeft = OFFER_FRAMES;
    }
}

void EndReplay() {
    s_Playing.clear();
    s_Shown.reset();
    s_ShownShot = nullptr;
    photo_mode::HoldGame(false);
}

void Start(Shots shots, bool isWatching) {
    s_Playing = std::move(shots);
    s_Played = 0.0;
    s_PlayedAt = Clock::now();
    s_IsSkipped = s_IsSaveAsked = s_IsSaved = false;
    s_IsWatching = isWatching;
    photo_mode::HoldGame(true);
    fprintf(stderr, "[stylish replay] %d pictures, %.1f seconds\n", static_cast<int>(s_Playing.size()), s_Playing.back()->time - s_Playing.front()->time);
}

void Play() {
    const Clock::time_point now = Clock::now();
    s_Played += std::min(std::chrono::duration<double>(now - s_PlayedAt).count(), 0.1) * SPEED;
    s_PlayedAt = now;
    const double end = s_Playing.back()->time - s_Playing.front()->time;
    if (s_IsSaveAsked && !s_IsSaved && !s_IsWatching) {
        std::vector<Kept>& kept = GetKept();
        kept.push_back({s_Playing, s_PlayingInfo});
        if (kept.size() > PORT_TURN_REPLAY_SAVED) {
            kept.erase(kept.begin());
        }
        s_IsSaved = true;
        fprintf(stderr, "[stylish replay] kept: %s\n", s_PlayingInfo.c_str());
    }
    if (s_IsSkipped || s_Played >= end || !(s_IsWatching ? CanShow() : IsWanted())) {
        EndReplay();
        return;
    }
    const Shot* shot = s_Playing.front().get();
    for (const auto& other : s_Playing) {
        if (other->time - s_Playing.front()->time <= s_Played) {
            shot = other.get();
        }
    }
    if (shot != s_ShownShot) {
        s_ShownShot = shot;
        s_Shown = ToColours(*shot);
    }
}

hud::Updater s_Update([] {
    if (!s_Playing.empty()) {
        Play();
        s_IsTaken = false;
        return;
    }
    if (!s_Wanted.empty()) {
        if (!features::IsPageOpen() && (features::IsFieldFree() || (hud::IsInBattle() && battle_info::IsChoosing()))) {
            Start(std::move(s_Wanted), true);
            s_Wanted.clear();
        }
        return;
    }
    if (!IsWanted() || !hud::IsInBattle() || g_BattleWork == nullptr) {
        if (s_IsRecording || !s_Offered.empty()) {
            TakeShots();
        }
        s_IsRecording = s_WasChoosing = s_WasWon = false;
        s_Offered.clear();
        s_OfferLeft = 0;
        s_IsTaken = false;
        return;
    }
    if (features::IsPageOpen()) {
        return;
    }
    const bool isChoosing = battle_info::IsChoosing();
    const std::map<int, int> foes = s_IsRecording ? GetFoes() : std::map<int, int>();
    const bool isWon = s_IsRecording && std::all_of(foes.begin(), foes.end(), [](const auto& foe) { return foe.second == 0; });
    if (s_IsRecording) {
        const bool isStylish = g_BattleWork->m_AC != nullptr && g_BattleWork->m_AC->m_AcrobatResult == wld::btl::acrobat::ACROBAT_SUCCESS;
        s_Turn.stylish += isStylish && !s_Turn.wasStylish ? 1 : 0;
        s_Turn.wasStylish = isStylish;
        // (the last foe has fallen: its fall belongs to the turn)
        static int s_WonFrames = 0;
        s_WonFrames = isWon ? s_WonFrames + 1 : 0;
        if (isChoosing || s_WonFrames > 45) {
            Judge(isWon);
            s_WasWon = isWon;
        } else if (++s_Frame % std::max(30 / A_SECOND, 1) == 0) {
            Ask();
        }
    } else if (s_WasChoosing && !isChoosing && !s_WasWon) {
        Begin();
    }
    s_WasChoosing = isChoosing;
    if (s_OfferLeft > 0) {
        if (s_IsTaken) {
            s_OfferLeft = 0;
            s_PlayingInfo = s_OfferedInfo;
            Start(std::move(s_Offered), false);
            s_Offered.clear();
        } else if (--s_OfferLeft == 0) {
            s_Offered.clear();
        }
    }
    s_IsTaken = false;
});

hud::Painter s_Paint([](hud::Canvas& canvas) {
    if (s_Shown != nullptr && !s_Playing.empty()) {
        const double end = s_Playing.back()->time - s_Playing.front()->time;
        const f32 size = 1.0f + NEARER * static_cast<f32>(std::min(s_Played / end, 1.0));
        hud::ImageStyle style;
        style.cacheId = static_cast<u64>(reinterpret_cast<uintptr_t>(s_ShownShot)) + static_cast<u64>(s_ShownShot->time * 1000.0);
        canvas.image(hud::WIDTH * (1.0f - size) * 0.5f, hud::HEIGHT * (1.0f - size) * 0.5f, hud::WIDTH * size, hud::HEIGHT * size, WIDTH, HEIGHT, s_Shown, style);
        canvas.plate(hud::WIDTH - 60.0f, 60.0f, hud::GetText(s_IsWatching ? "STYLISH_REPLAY_WATCHING" : s_IsSaved ? "STYLISH_REPLAY_SAVED" : "STYLISH_REPLAY_SKIP"), {.size = 38, .color = hud::INK, .align = hud::ALIGN_RIGHT}, hud::PAPER);
    } else if (s_OfferLeft > 0) {
        canvas.plate(hud::WIDTH - 60.0f, 760.0f, hud::GetText("STYLISH_REPLAY_OFFER"), {.size = 42, .color = hud::INK, .align = hud::ALIGN_RIGHT}, hud::PAPER);
    }
});

/** ZL takes the offer. While the turn is seen again no button reaches the battle; B ends it, Y keeps it. */
keys::Filter s_Keys([] { return s_OfferLeft > 0 || !s_Playing.empty(); }, [](input::PlayerState& pad) {
    static keys::Presses s_Presses;
    const uint32_t pressed = s_Presses.update(static_cast<uint32_t>(pad.buttons));
    if (!s_Playing.empty()) {
        s_IsSkipped = s_IsSkipped || (pressed & input::Button_B) != 0;
        s_IsSaveAsked = s_IsSaveAsked || (pressed & input::Button_Y) != 0;
        keys::KeepAll(pad);
    } else if ((pressed & input::Button_ZL) != 0) {
        s_IsTaken = true;
        pad.buttons &= ~static_cast<decltype(pad.buttons)>(input::Button_ZL);
    }
});

/** Practice > Turn replays, with the words of Paper Cut's page. */
void DrawKept(int isInGame) {
    portui::hint(portTr("After a turn of Stylish moves, Superguards or a big finish, Replay shows its last seconds again; Save keeps them here "
                        "until the game closes."));
    std::vector<Kept>& kept = GetKept();
    if (kept.empty()) {
        ImGui::TextDisabled("%s", portTr("No turn replays saved yet."));
        return;
    }
    for (size_t i = 0; i < kept.size(); i++) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextUnformatted(kept[i].info.c_str());
        ImGui::BeginDisabled(isInGame == 0 || !CanShow());
        if (portui::button(portTrLabel("Watch##turnreplay"))) {
            s_Wanted = kept[i].shots;
            if (portSettingsPageIsOpen() != 0) {
                portSettingsToggle();
            }
        }
        ImGui::EndDisabled();
        portui::sameLineOrButton(portTrLabel("Delete##turnreplay"));
        const bool isDeleted = portui::button(portTrLabel("Delete##turnreplay"));
        ImGui::PopID();
        if (isDeleted) {
            kept.erase(kept.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
}

const bool s_IsAdded = [] {
    portSettingsAddSection("Practice", "Turn replays", "Stylish turns you saved from their instant replay, to watch again this session.", 0, DrawKept,
                           "replay replays instant stylish superguard turn highlight camera");
    return true;
}();

}  // namespace
}  // namespace pce

extern "C" int portTurnReplayPlaying(void) { return pce::s_Playing.empty() ? 0 : 1; }
