// Paper Mario 64's Star Spirits in battle. One looks on from the top while Mario does a Special move, each Special having its own.
// Their own powers and the Star Beam (pm64_guests/partners_moves.cpp) have shows on the stage itself, among the fighters: the
// Spirits' sprites are the linked ROM's, the lights and glints round them this game's effects. Also the sign and the reward of the
// Stylish press after one of its partners' moves.
#include "linked_spirits.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "battle_ui/battle_ui.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "linked_paper.h"
#include "linked_sprite.h"
#include "linked_time.h"
#include "math/vector.h"
#include "new_items/own_icons.h"
#include "pm64_guests/data.h"
#include "pm64_guests/pm64_guests.h"
#include "port/achievements.h"
#include "port/pm64.h"
#include "port/pm64_sfx.h"
#include "wld/base/model.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/effect.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace pce {
namespace pm64_guests {
void RunStylish();
bool IsStylishWindowOpen();
int GetStylishFeedbackFrames();
int GetLastStylishBonus();
}  // namespace pm64_guests
}  // namespace pce

namespace linked {
namespace {

using namespace pce;
using math::Vec3;
using wld::btl::g_BattleWork;
using wld::btl::unit::BTLUNIT;

const int FIRST_SPRITE = 24;  // Eldstar in battle; the others follow
const int ROW_IDLE = 1, ROW_CAST = 2;
const int SPIRITS = pm64_guests::SPIRIT_COUNT;
const float PI = 3.14159265f;

float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float EaseOut(float t) {
    t = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return 1.0f - t * t;
}

// ---------------------------------------------------------------------------------------------------------------------
// The one who looks on while Mario does one of the game's Specials
// ---------------------------------------------------------------------------------------------------------------------

const float COMES = 24.0f;  // sixtieths of a second
int s_Watcher = -1;
float s_Watched = 0.0f, s_Leaves = 0.0f;  // since it came; when it goes away

/** Which Spirit goes with the Special that Mario does now, -1: he does none. */
int FindWatcher() {
    enum { ELDSTAR, MAMAR, SKOLAR, MUSKULAR, MISSTAR, KLEVAR, KALMAR };
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active || g_BattleWork->m_Command == nullptr) {
        return -1;
    }
    BTLUNIT* const mario = g_BattleWork->getMario();
    const wld::btl::data::WEAPON* const weapon = wld::btl::g_WeaponTargetWork.m_Weapon;
    if (mario == nullptr || g_BattleWork->m_AttackUnitId != mario->m_Id || weapon == nullptr || weapon->m_SpCost <= 0 ||
        g_BattleWork->m_Command->m_ActKind != wld::btl::seq::ACTCLASS_SUPER_ACTION || !wld::btl::unit::IsEventRunning(mario->m_AttackEventContext)) {
        return -1;
    }
    std::string name = weapon->m_Name != nullptr ? weapon->m_Name : "";
    name += weapon->m_AttackEvent != nullptr ? std::string(" ") + weapon->m_AttackEvent : "";
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    const struct {
        const char* part;
        int spirit;
    } SPECIALS[] = {{"genki", weapon->m_SpCost > 1 ? MISSTAR : ELDSTAR}, {"baku", SKOLAR}, {"scissor", MAMAR}, {"kakonde", MAMAR},
                    {"zuba", KALMAR}, {"deka", KLEVAR}, {"muki", MUSKULAR}, {"suki", KLEVAR}, {"ichigeki", KLEVAR}};
    for (const auto& special : SPECIALS) {
        if (name.find(special.part) != std::string::npos) {
            return special.spirit;
        }
    }
    return ELDSTAR;
}

void UpdateWatcher() {
    const int wanted = pm64_guests::IsStarSpiritsCameoOn() ? FindWatcher() : -1;
    if (wanted >= 0) {
        if (s_Watcher != wanted) {
            s_Watcher = wanted;
            s_Watched = 0.0f;
            portAchievementCounterBit("pm64_spirits", wanted);
            portPm64SfxStarSpirit();
            fprintf(stderr, "[spirits] %d looks on\n", wanted);
        }
        s_Leaves = s_Watched + COMES;
    }
    s_Watched += s_Watcher >= 0 ? GetTimeStep() : 0.0f;
    if (s_Watcher >= 0 && (s_Watched >= s_Leaves + COMES || g_BattleWork == nullptr || !g_BattleWork->m_Active)) {
        s_Watcher = -1;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The shows on the stage. Places and sizes are the battle's own: Mario is about 30 high
// ---------------------------------------------------------------------------------------------------------------------

/** One Spirit as paper on the stage. */
struct Paper {
    StandIn standIn{true};
    Pm64Anim anim = {};
    int row = -1;
    unsigned generation = 0;

    /** `size` 0: away. `at`: its feet. */
    void Update(wld::base::Model* beside, int spirit, int wantedRow, const Vec3& at, float size, float length) {
        const Pm64Sprite* const sprite = size > 0.0f ? portPm64NpcSprite(FIRST_SPRITE + spirit) : nullptr;
        if (sprite == nullptr || beside == nullptr) {
            standIn.Stand(beside, nullptr, Vec3(0.0f, 0.0f, 0.0f), 1.0f);
            return;
        }
        if (anim.sprite != sprite || row != wantedRow || generation != portPm64Generation()) {
            row = wantedRow;
            generation = portPm64Generation();
            portPm64AnimStart(&anim, sprite, row);
        } else {
            portPm64AnimStep(&anim, GetTimeStep());
        }
        standIn.Stand(beside, GetSpritePicture(anim), at * wld::btl::ui::g_DispScale, length * size);
    }
};

struct Show {
    int kind = -1;  // none
    float time = 0.0f, before = -1.0f;
    float scattered = -1.0f;  // since when they fly apart
    Vec3 home, target;        // over Mario; over the middle of the enemies
    float spread = 40.0f;     // half of the enemies' row
    Paper papers[SPIRITS];
    StandIn beam{true};

    /** The show has just come to that moment. */
    bool Passes(float at) const { return before < at && time >= at; }
};
std::unique_ptr<Show> s_Show;

void Effect(const char* name, const Vec3& place, f32 size = 1.0f, f32 frames = 150.0f) {
    wld::btl::effect::EffectHandle handle =
        wld::btl::effect::Entry(g_BattleWork->m_EffectManager, "", name, place * wld::btl::ui::g_DispScale, size, Vec3(0.0f, 0.0f, 0.0f));
    if (wld::btl::effect::Effect* const shown = handle.get()) {
        shown->m_LifeTime = frames;
    }
}

/** The linked ROM's sound, else this game's. */
void Sound(const char* rom, const char* own) {
    BTLUNIT* const mario = g_BattleWork->getMario();
    if (portPm64SfxPlayName(rom, 100) == 0 && mario != nullptr && own != nullptr) {
        mario->playSe(own, 0.0f, 1.0f, 0.0f);
    }
}

Vec3 GetPlace(const BTLUNIT* unit, float height) {
    return Vec3(unit->m_Position.get_x(), unit->m_Position.get_y() + unit->m_Height * height, unit->m_Position.get_z() + 6.0f);
}

template <typename Run>
void ForEach(int side, Run run) {
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_Belong == side && unit->m_Hp > 0) {
            run(unit);
        }
    }
}

/** The light of a Spirit's power, where it works. */
void ShowPower(int spirit) {
    using namespace wld::btl::unit;
    static const char* const SOUNDS[] = {"SOUND_SPIRIT_HEALS", "SOUND_SPIRIT_SONG", nullptr /* (Paper Mario has none that we know: this game's own) */, "SOUND_SPIRIT_COOLS_THEM", "SOUND_SPIRIT_KISS", "SOUND_SPIRIT_STOPS_THEM", "SOUND_SPIRIT_STARS_THEM"};
    static const char* const OWN[] = {"SE_BTL_CMN_Sp_Genki_Start", "SE_BTL_CMN_Sp_Kakonde_Start", "SE_BTL_CMN_Sp_Jikan_Start", "SE_BTL_CMN_Sp_Dekaku_Start",
                                      "SE_BTL_CMN_Sp_Genki_Start", "SE_BTL_CMN_Sp_Jikan_Start", "SE_BTL_CMN_Sp_Zubato_Start"};
    Sound(SOUNDS[spirit], OWN[spirit]);
    const Vec3 over(s_Show->target.get_x(), s_Show->target.get_y() + 40.0f, s_Show->target.get_z());
    switch (spirit) {
    case 0:  // Refresh: a golden glow on both, and what was bad on them goes up in sparkles
        ForEach(BTL_BELONG_PLAYER, [](BTLUNIT* unit) {
            Effect("Eff_MAR_BTL_Genki_Recovery", GetPlace(unit, 0.0f));
            Effect("Eff_CMN_BTL_Recovery_Status", GetPlace(unit, 0.5f));
        });
        break;
    case 1:  // Lullaby: notes over the stage and sleep on every enemy
        Effect("Eff_enPNS_BTL_Note", over);
        ForEach(BTL_BELONG_MONSTER, [](BTLUNIT* unit) { Effect("Eff_CMN_BTL_Sleep", GetPlace(unit, 0.8f)); });
        break;
    case 2:  // Star Storm: stars come down on every enemy
        ForEach(BTL_BELONG_MONSTER, [](BTLUNIT* unit) { Effect("Eff_CMN_BTL_Starpower_Spill", GetPlace(unit, 1.6f), 1.4f); });
        break;
    case 3:  // Chill Out: a wind of ice over the enemies
        ForEach(BTL_BELONG_MONSTER, [](BTLUNIT* unit) {
            Effect("Eff_CMN_BTL_Hit_Ice_Add", GetPlace(unit, 0.5f));
            Effect("Eff_CMN_BTL_Condition_Yowayowa", GetPlace(unit, 0.5f));
        });
        break;
    case 4:  // Smooch: hearts round Mario
        if (const BTLUNIT* const mario = g_BattleWork->getMario()) {
            Effect("Eff_CMN_BTL_Condition_Kiss", GetPlace(mario, 0.8f));
            Effect("Eff_MAR_BTL_Genki_Recovery", GetPlace(mario, 0.0f));
        }
        break;
    case 5:  // Time Out: the clock over the stage
        Effect("Eff_CMN_BTL_Stopwatch", over);
        break;
    default:  // Up & Away: a light on every enemy that carries it off
        ForEach(BTL_BELONG_MONSTER, [](BTLUNIT* unit) {
            Effect("Eff_CMN_BTL_Levelup_Pinspot", GetPlace(unit, 0.0f));
            Effect("Eff_CMN_BTL_Kirakira_Emy", GetPlace(unit, 0.5f));
        });
        break;
    }
}

void UpdatePower(Show& show, wld::base::Model* beside, float length) {
    const int spirit = show.kind;
    if (show.Passes(0.0f)) {
        Sound("SOUND_SPIRIT_COMES", "SE_BTL_CMN_Sp_Genki_Start");
    }
    const float CAST = 70.0f, POWER = SPIRIT_POWER - 20.0f, LEAVES = SPIRIT_POWER + SPIRIT_LEAVES - 50.0f, END = LEAVES + 50.0f;
    // It flies in on an arc from the upper left, hovers by Mario and goes up and away.
    const float in = EaseOut(show.time / 50.0f), out = Smooth((show.time - LEAVES) / 50.0f);
    const Vec3 at(show.home.get_x() + 34.0f - (1.0f - in) * 160.0f + out * 90.0f,
                  show.home.get_y() + 8.0f + sinf(show.time * 0.07f) * 3.0f + (1.0f - in) * 110.0f + out * out * 170.0f, show.home.get_z() + 4.0f);
    const bool isCasting = show.time >= CAST && show.time < LEAVES;
    show.papers[spirit].Update(beside, spirit, isCasting ? ROW_CAST : ROW_IDLE, at, show.time < END ? 1.0f : 0.0f, length);
    if (show.time < LEAVES && fmodf(show.time, 14.0f) < fmodf(show.before, 14.0f)) {
        Effect("Eff_CMN_BTL_Kirakira", at, 0.7f, 40.0f);
    }
    if (show.Passes(CAST)) {
        Sound("SOUND_SPIRIT_BEGINS", nullptr);
        Effect("Eff_MAR_BTL_Kirakira", Vec3(at.get_x(), at.get_y() + 14.0f, at.get_z() + 2.0f), 1.5f, 60.0f);
    }
    if (show.Passes(POWER)) {
        ShowPower(spirit);
    }
    if (show.Passes(LEAVES)) {
        Sound("SOUND_SPIRIT_LEAVES", nullptr);
    }
    if (show.time >= END) {
        s_Show.reset();
    }
}

/** The beam as the ROM's effect has it: a sheet of glints that runs up a column, its sides dimmer. In four steps of its way. */
std::shared_ptr<const Picture> GetBeamPicture(bool isPeach, int step) {
    const int STEPS = 8, WIDTH = 48, HEIGHT = 192, SIDE = 32;
    static std::shared_ptr<const Picture> s_Pictures[2][STEPS];
    static unsigned s_Generation = ~0u;
    if (s_Generation != portPm64Generation()) {
        s_Generation = portPm64Generation();
        for (auto& row : s_Pictures) {
            std::fill(std::begin(row), std::end(row), nullptr);
        }
    }
    step = ((step % STEPS) + STEPS) % STEPS;
    std::shared_ptr<const Picture>& picture = s_Pictures[isPeach][step];
    if (picture != nullptr) {
        return picture;
    }
    size_t size = 0;
    const uint8_t* const art = portPm64Segment(PM64_SEG_FX_STAR_BEAM, &size);
    const size_t SHEET = 0x3e8;  // 32 by 32, four bits each: three of light and one that halves it
    const auto read = [&](int x, int y) {
        if (art == nullptr || size < SHEET + SIDE * SIDE / 2) {
            return 0.6f;
        }
        const int i = (y & (SIDE - 1)) * SIDE + (x & (SIDE - 1));
        const unsigned v = i & 1 ? art[SHEET + i / 2] & 15u : art[SHEET + i / 2] >> 4;
        return static_cast<float>(v >> 1) / 7.0f * (v & 1 ? 1.0f : 0.5f);
    };
    const float light[3] = {isPeach ? 240.0f : 255.0f, isPeach ? 80.0f : 255.0f, isPeach ? 200.0f : 120.0f};
    std::vector<uint8_t> rgba(WIDTH * HEIGHT * 4);
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            const float across = (x + 0.5f) / WIDTH * 2.0f - 1.0f;
            const float side = sqrtf(1.0f - across * across);  // a round column seen from the front
            const float core = std::max(0.0f, 1.0f - fabsf(across) * 2.2f);
            const float glints = read(x * SIDE / WIDTH, y * 2 / 3 + step * SIDE / STEPS);
            const float all = std::clamp((0.35f + 0.65f * glints) * side + core * 0.5f, 0.0f, 1.0f) * std::min(1.0f, (HEIGHT - y) / 16.0f);
            const float white = std::clamp(core + glints * 0.5f, 0.0f, 1.0f);
            uint8_t* const to = &rgba[static_cast<size_t>(y * WIDTH + x) * 4];
            for (int c = 0; c < 3; c++) {
                to[c] = static_cast<uint8_t>(light[c] + (255.0f - light[c]) * white);
            }
            to[3] = static_cast<uint8_t>(all * 235.0f);
        }
    }
    return picture = MakePicture(rgba.data(), WIDTH, HEIGHT, WIDTH * 0.5f, 0.0f, 1.0f / WIDTH, false);  // (one length wide)
}

void UpdateBeam(Show& show, wld::base::Model* beside, float length) {
    const bool isPeach = show.kind == SHOW_PEACH_BEAM;
    const float SHRINK = 120.0f, FLY = 150.0f, FIRE = BEAM_POWER - 90.0f, FADE = BEAM_POWER + 30.0f, LEAVE = FADE + 40.0f, END = LEAVE + 110.0f;
    const char* const HUM = isPeach ? "SOUND_LOOP_PEACH_BEAM" : "SOUND_LOOP_STAR_BEAM";
    const float time = show.time;
    const float apart = show.scattered >= 0.0f ? time - show.scattered : -1.0f;
    if (show.Passes(0.0f)) {
        Sound(HUM, "SE_BTL_CMN_Sp_Genki_Start");
    }
    if (show.Passes(FIRE)) {
        portPm64SfxStopName(HUM);
        Sound("SOUND_BEAM_OUT", "SE_BTL_CMN_Sp_Zubato_Break_Lv4");
        Effect("Eff_enMAHW_BTL_Beam_Charge", Vec3(show.target.get_x(), show.target.get_y() * 0.5f, show.target.get_z() + 4.0f), 1.5f, 60.0f);
    }
    if (show.Passes(FIRE + 40.0f)) {
        Effect("Eff_CMN_BTL_MagicCircle_Shockwave", Vec3(show.target.get_x(), 2.0f, show.target.get_z()), 1.0f, 90.0f);
    }
    if (show.Passes(LEAVE) && apart < 0.0f) {
        Sound("SOUND_SPIRIT_LEAVES", nullptr);
    }
    for (int i = 0; i < SPIRITS; i++) {
        const float angle = time * (2.5f * PI / 180.0f) + i * 2.0f * PI / SPIRITS;
        const float delay = i * 10.0f;
        const auto onRing = [&](const Vec3& middle, float radius) {  // seen a little from above
            return Vec3(middle.get_x() + cosf(angle) * radius, middle.get_y() + sinf(angle) * radius * 0.42f, middle.get_z() - sinf(angle) * radius * 0.3f);
        };
        const Vec3 above(show.target.get_x(), show.target.get_y() + 34.0f, show.target.get_z());
        const Vec3 over(show.home.get_x(), show.home.get_y() + 18.0f + 150.0f * (1.0f - EaseOut(time / 70.0f)), show.home.get_z());
        const Vec3 from = onRing(over, 44.0f - 20.0f * Smooth((time - SHRINK) / 30.0f));
        const Vec3 to = onRing(above, 52.0f);
        const float flown = Smooth((time - FLY - delay) / 60.0f);
        Vec3 at = from + (to - from) * flown;
        at = Vec3(at.get_x(), at.get_y() + sinf(flown * PI) * fabsf(to.get_x() - from.get_x()) * 0.28f, at.get_z());
        float size = 0.62f;
        if (apart >= 0.0f) {
            const float away = EaseOut(apart / 50.0f);
            at = at + Vec3(cosf(angle) * 220.0f * away, (90.0f + 60.0f * sinf(i * 1.7f)) * away, 0.0f);
            size *= 1.0f - Smooth((apart - 30.0f) / 40.0f);
        } else if (time >= LEAVE) {
            const float away = Smooth((time - LEAVE - delay * 0.8f) / 45.0f);
            at = at + Vec3(0.0f, 270.0f * away * away, 0.0f);
        }
        show.papers[i].Update(beside, i, time >= FIRE && time < FADE ? ROW_CAST : ROW_IDLE, at, size, length);
        if (apart < 0.0f && time < LEAVE && fmodf(time + i * 9.0f, 63.0f) < fmodf(show.before + i * 9.0f, 63.0f)) {
            Effect("Eff_CMN_BTL_Kirakira", at, 0.6f, 40.0f);
        }
    }
    const float light = time < FIRE ? 0.0f : apart >= 0.0f ? 1.0f - Smooth(apart / 8.0f) : Smooth((time - FIRE) / 17.0f) * (1.0f - Smooth((time - FADE) / 18.0f));
    // It opens to its width and closes again.
    const float width = std::clamp(show.spread * 1.8f + 20.0f, 80.0f, 340.0f) * light * wld::btl::ui::g_DispScale;
    show.beam.Stand(beside, light > 0.02f ? GetBeamPicture(isPeach, static_cast<int>(-time * 0.35f)) : nullptr,
                    Vec3(show.target.get_x(), 0.0f, show.target.get_z() - 14.0f) * wld::btl::ui::g_DispScale, std::max(width, 0.01f));
    if (time >= END || apart > 80.0f) {
        portPm64SfxStopName(HUM);
        s_Show.reset();
    }
}

float GetLength(wld::base::Model* body) {
    const float* const across = reinterpret_cast<const float*>(&body->getSrt().m_WorldMatrix._m);
    return sqrtf(across[4] * across[4] + across[5] * across[5] + across[6] * across[6]);
}

AfterWorld s_AfterWorld([] {
    if (s_Show == nullptr) {
        return;
    }
    BTLUNIT* const mario = g_BattleWork != nullptr && g_BattleWork->m_Active ? g_BattleWork->getMario() : nullptr;
    wld::base::Model* const body = mario != nullptr ? GetBody(mario) : nullptr;
    if (body == nullptr) {
        s_Show.reset();
        return;
    }
    const float length = GetLength(body);
    s_Show->kind < SPIRITS ? UpdatePower(*s_Show, body, length) : UpdateBeam(*s_Show, body, length);
    if (s_Show != nullptr) {
        s_Show->before = s_Show->time;
        s_Show->time += GetTimeStep();
    }
});

features::EachFrame s_Update([] {
    pm64_guests::RunStylish();
    UpdateWatcher();
});

/** One Spirit with its feet at that height; `phase` tells the seven apart. */
void Draw(hud::Canvas& canvas, int spirit, f32 x, f32 y, f32 size, int row) {
    struct Slot {
        Pm64Anim anim = {};
        int row = -1;
        unsigned generation = 0;
    };
    static Slot s_Slots[SPIRITS];
    const Pm64Sprite* const sprite = portPm64NpcSprite(FIRST_SPRITE + spirit);
    if (sprite == nullptr) {
        return;
    }
    Slot& slot = s_Slots[spirit];
    if (slot.anim.sprite != sprite || slot.row != row || slot.generation != portPm64Generation()) {
        slot.row = row;
        slot.generation = portPm64Generation();
        portPm64AnimStart(&slot.anim, sprite, row);
    } else {
        portPm64AnimStep(&slot.anim, GetTimeStep());
    }
    SpriteImage image;
    const bool isSmooth = pm64_guests::IsSpritesSmooth();
    if (!ComposeSprite(slot.anim, isSmooth, &image)) {
        return;
    }
    const f32 pixel = size / image.fine;
    canvas.image(x - image.footX * pixel, y - (image.height - image.footY) * pixel, image.width * pixel, image.height * pixel, image.width,
                 image.height, std::make_shared<const std::vector<u8>>(std::move(image.rgba)), {.smooth = isSmooth});
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (s_Watcher >= 0 && portPm64Linked() != PM64_NONE) {
        const f32 in = std::min(1.0f, s_Watched / COMES);
        const f32 out = std::max(0.0f, std::min(1.0f, (s_Watched - s_Leaves) / COMES));
        const f32 up = (1.0f - in) * (1.0f - in) + out * out;
        Draw(canvas, s_Watcher, hud::WIDTH * 0.5f, 230.0f + sinf(s_Watched * 0.07f) * 10.0f - up * 300.0f, 4.0f, ROW_IDLE);
    }
    if (pm64_guests::IsStylishWindowOpen()) {
        // The game's own mark for a Stylish press, and a word in the letters of its judgements.
        static battle_ui::Mark s_Prompt("Battle_Acrobat_Icon");
        s_Prompt.set({hud::WIDTH * 0.5f, 170.0f}, 1.6f, {{"Acrobat_Icon_On"}});
    } else if (pm64_guests::GetStylishFeedbackFrames() > 0) {
        static battle_ui::Mark s_Word("Battle_Txt_AttackJudge");
        battle_ui::SetWord(s_Word, {hud::WIDTH * 0.5f, 170.0f}, 0.8f,
                           features::GetText("PM64_GUESTS_STYLISH_NICE", {hud::ToText(pm64_guests::GetLastStylishBonus())}), battle_ui::WORD_YELLOW);
    }
});

/** A Spirit's first picture, cut to what it shows. */
bool ReadSpirit(int spirit, SpriteImage* out) {
    const Pm64Sprite* const sprite = portPm64NpcSprite(FIRST_SPRITE + spirit);
    Pm64Anim anim = {};
    SpriteImage whole;
    if (sprite == nullptr) {
        return false;
    }
    portPm64AnimStart(&anim, sprite, ROW_IDLE);
    if (!ComposeSprite(anim, true, &whole)) {
        return false;
    }
    int left = whole.width, right = -1, top = whole.height, bottom = -1;
    for (int y = 0; y < whole.height; y++) {
        for (int x = 0; x < whole.width; x++) {
            if (whole.rgba[static_cast<size_t>(y * whole.width + x) * 4 + 3] >= 128) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    if (right < left) {
        return false;
    }
    out->width = right - left + 1;
    out->height = bottom - top + 1;
    out->rgba.resize(static_cast<size_t>(out->width) * out->height * 4);
    for (int y = 0; y < out->height; y++) {
        memcpy(&out->rgba[static_cast<size_t>(y) * out->width * 4], &whole.rgba[static_cast<size_t>((top + y) * whole.width + left) * 4],
               static_cast<size_t>(out->width) * 4);
    }
    return true;
}

bool ReadSpiritIcon(int show, uint8_t* rgba) {
    const int SIZE = new_items::ICON_SIZE;
    if (show < SPIRITS) {
        SpriteImage image;
        return ReadSpirit(show, &image) && portStickerFromPictureFill(image.rgba.data(), image.width, image.height, SIZE, 0.84f, rgba) != 0;
    }
    std::vector<uint8_t> ring(static_cast<size_t>(SIZE) * SIZE * 4);
    const int WIDE = 44, AWAY = 40;
    for (int i = 0; i < SPIRITS; i++) {
        SpriteImage image;
        if (!ReadSpirit(i, &image)) {
            return false;
        }
        const float angle = i * 2.0f * PI / SPIRITS - PI / 2.0f;
        const int most = std::max(image.width, image.height), wide = image.width * WIDE / most, high = image.height * WIDE / most;
        const int left = SIZE / 2 + static_cast<int>(cosf(angle) * AWAY) - wide / 2, top = SIZE / 2 + static_cast<int>(sinf(angle) * AWAY) - high / 2;
        for (int y = 0; y < high; y++) {
            for (int x = 0; x < wide; x++) {
                const uint8_t* const from = &image.rgba[static_cast<size_t>(y * image.height / high * image.width + x * image.width / wide) * 4];
                if (from[3] >= 128 && left + x >= 0 && left + x < SIZE && top + y >= 0 && top + y < SIZE) {
                    memcpy(&ring[static_cast<size_t>((top + y) * SIZE + left + x) * 4], from, 4);
                }
            }
        }
    }
    return portStickerFromPictureFill(ring.data(), SIZE, SIZE, SIZE, 0.9f, rgba) != 0;
}

}  // namespace

const char* GetSpiritIcon(int show, const char* like) {
    static const char* s_Names[SHOW_PEACH_BEAM + 1] = {};
    static unsigned s_Generation = ~0u;
    if (s_Generation != portPm64Generation()) {
        s_Generation = portPm64Generation();
        std::fill(std::begin(s_Names), std::end(s_Names), nullptr);
    }
    if (s_Names[show] == nullptr) {
        s_Names[show] = new_items::PutIcon("ICON_PCE_SPIRIT_" + std::to_string(show), like, [show](u8* rgba) { return ReadSpiritIcon(show, rgba); });
    }
    return s_Names[show];
}

void BeginSpiritShow(int kind) {
    if (portPm64Linked() == PM64_NONE || g_BattleWork == nullptr || g_BattleWork->getMario() == nullptr) {
        return;
    }
    s_Show.reset(new Show);
    s_Show->kind = kind;
    const BTLUNIT* const mario = g_BattleWork->getMario();
    s_Show->home = Vec3(mario->m_HomePosition.get_x(), mario->m_HomePosition.get_y() + mario->m_Height, mario->m_HomePosition.get_z());
    f32 low = 1e9f, high = -1e9f, top = 0.0f, depth = 0.0f;
    int count = 0;
    ForEach(wld::btl::unit::BTL_BELONG_MONSTER, [&](BTLUNIT* unit) {
        const f32 half = unit->m_Width * 0.5f;
        low = std::min(low, unit->m_Position.get_x() - half);
        high = std::max(high, unit->m_Position.get_x() + half);
        top += unit->m_Position.get_y() + unit->m_Height;
        depth += unit->m_Position.get_z();
        count++;
    });
    s_Show->target = count > 0 ? Vec3((low + high) * 0.5f, top / count, depth / count) : Vec3(80.0f, 40.0f, 0.0f);
    s_Show->spread = count > 0 ? (high - low) * 0.5f : 40.0f;
    fprintf(stderr, "[spirits] show %d, %d enemies\n", kind, count);
}

void ScatterSpirits() {
    if (s_Show != nullptr) {
        s_Show->scattered = s_Show->time;
    }
}

}  // namespace linked
