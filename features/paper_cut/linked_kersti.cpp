// Kersti at Mario's shoulder and the Pixl that follows him (port/ss_kersti.h, spm.h), who stand in the field as paper (linked_paper.h),
// from the player's own games. Kersti also answers, in Paper Cut's words, what she knows of the room, its people and its foes.
#include "linked_kersti.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "battle_kit/battle_kit.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "linked_figure.h"
#include "linked_members.h"
#include "linked_time.h"
#include "port/discover.h"
#include "port/pixl.h"
#include "port/play_as_text.h"
#include "port/rando_pool.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/ss_kersti.h"
#include "port/sticker_star.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/places.h"
#include "sound_guide/way_on.h"
#include "story_events/story_events.h"
#include "text_tags.h"
#include "touch_game.h"
#include "who_speaks/who_speaks.h"
#include "wld/base/model.h"
#include "wld/btl/battle_set_data.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

extern "C" int portCollectiblesHere(int* pieces, int* piecesTotal, int* sprites, int* spritesTotal);

namespace linked {
namespace {

using namespace pce;
using wld::fld::npc::Npc;

const float LENGTH = 4.0f / 21.8f;  // the GameCube game's in the characters' own (linked_figure.cpp)

/** One who floats beside Mario. Lengths are those of the GameCube game's models, half of what its world has. */
struct Companion {
    float ease;  // the part of the way that she makes in a sixtieth of a second
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float lastX = 0.0f, lastZ = 0.0f;
    float frame = 0.0f;
    int anim = -1;
    float speed = 0.0f;
    bool isHere = false, isLookingRight = false;
    StandIn paper{false};

    explicit Companion(float part) : ease(part) {}

    void Leave() {
        isHere = false;
        paper.Stand(nullptr, nullptr, math::Vec3(0.0f, 0.0f, 0.0f), 1.0f);
    }

    /** Goes along for `part` of the way that Mario has made since the last frame, so that at a run she isn't left behind on his face. */
    void Go(const math::Vec3& mario, float part) {
        if (isHere) {
            x += (mario.get_x() - lastX) * part;
            z += (mario.get_z() - lastZ) * part;
        }
        lastX = mario.get_x();
        lastZ = mario.get_z();
    }

    /** `unit`: one such length in the world. */
    void Follow(const math::Vec3& wanted, float unit, bool isMarioRight) {
        const float dx = wanted.get_x() - x, dy = wanted.get_y() - y, dz = wanted.get_z() - z;
        const float far = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!isHere || far > 250.0f * unit) {
            isHere = true;
            isLookingRight = isMarioRight;
            x = wanted.get_x();
            y = wanted.get_y();
            z = wanted.get_z();
            speed = 0.0f;
            return;
        }
        const float step = GetTimeStep(), part = 1.0f - powf(1.0f - ease, step);
        x += dx * part;
        y += dy * part;
        z += dz * part;
        speed = step > 0.0f ? far * part / step / unit : 0.0f;  // (for a sixtieth)
        if (fabsf(dx) * part > 0.2f * step * unit) {
            isLookingRight = dx > 0.0f;
        } else if (speed < 0.1f) {
            isLookingRight = isMarioRight;
        }
    }

    void Show(wld::base::Model* mario, Figure* figure, int wanted, float rate, View view, float unit) {
        if (!isHere || wanted < 0) {
            return;
        }
        frame = wanted == anim ? frame + rate * GetTimeStep() : 0.0f;
        anim = wanted;
        view.isMirrored = isLookingRight;
        paper.Stand(mario, figure->GetPicture(anim, frame, view), math::Vec3(x, y, z), unit / LENGTH);
    }
};

// (never deleted: the game may be gone first)
Companion& GetKersti() {
    static Companion& s_Kersti = *new Companion(0.12f);
    return s_Kersti;
}
Companion& GetPixl() {
    static Companion& s_Pixl = *new Companion(0.09f);
    return s_Pixl;
}
float s_Talks = 0.0f;    // sixtieths of a second for which Kersti still speaks
bool s_IsAsked = false;  // the page that is open is hers
const char* s_Mood = nullptr;  // the end of the name of the animation that goes with her answer, null: she only talks
math::Vec3 s_Focus(0.0f, 0.0f, 0.0f);  // the one she talks about: she floats over to him
bool s_HasFocus = false;
float s_Reach = 0.0f;  // how far from her middle a press on the picture is hers, 0: she isn't there
hud::Point s_Middle = {};

/** The Pixl that follows Mario, 0: none. One who stands in a partner's place doesn't follow too. */
int GetFollowingPixl() {
    return portSpmLinked() != 0 ? GetSetting("spm_pixl", 0, 0, PORT_SPM_PIXLS) : 0;
}

/** The first animation whose name ends so. */
int FindByEnd(Figure* figure, const char* end) {
    for (int i = 0; i < figure->GetAnimCount(); i++) {
        const char* const name = figure->GetAnimName(i);
        const size_t length = strlen(name), wanted = strlen(end);
        if (length >= wanted && strcmp(name + length - wanted, end) == 0) {
            return i;
        }
    }
    return -1;
}

/** How far beside Mario she is and how high her middle, for the one who plays his part. */
void GetKerstiPlace(float* back, float* up) {
    static const float PLACES[][2] = {{11.0f, 15.0f}, {13.0f, 17.0f}, {14.0f, 18.0f}, {22.0f, 26.0f}};
    const int who = portPlayAs();
    const int row = who == PORT_PLAY_AS_LUIGI ? 1 : who == PORT_PLAY_AS_PEACH ? 2 : who == PORT_PLAY_AS_BOWSER ? 3 : 0;
    *back = PLACES[row][0];
    *up = PLACES[row][1];
}

/** Which of Mario's sides is hers, 1 the right one: the one where his partner isn't. A moment's crossing never changes it. */
float GetKerstiSide(const wld::fld::player::Player& player, bool isMarioRight, float unit, bool isNew) {
    static float s_Side = 0.0f;
    static float s_Wishes = 0.0f;
    const float away = player.m_Party != nullptr && player.m_Party->m_ModelLoads.m_Model.get() != nullptr
                           ? player.m_Party->m_Position.get_x() - player.m_Position.get_x()
                           : 0.0f;
    const float side = fabsf(away) > 2.0f * unit ? (away > 0.0f ? -1.0f : 1.0f) : isMarioRight ? -1.0f : 1.0f;
    s_Wishes = side == s_Side ? 0.0f : s_Wishes + GetTimeStep();
    if (isNew || s_Side == 0.0f || s_Wishes > 40.0f) {
        s_Side = side;
        s_Wishes = 0;
    }
    return s_Side;
}

/** The nearest of the room's people or foes, and how many there are. */
Npc* FindNearest(bool isEnemy, int* count) {
    *count = 0;
    wld::fld::player::Player* const player = features::GetPlayer();
    if (player == nullptr || wld::fld::npc::g_Manager == nullptr) {
        return nullptr;
    }
    Npc* nearest = nullptr;
    float least = 0.0f;
    const math::Vec3 mario(player->m_SystemCtrl->pos);
    for (Npc* const npc : wld::fld::npc::g_Manager->getNpcList()) {
        wld::base::Model* const model = npc->m_ModelLoads.m_Model.get();
        if (npc->m_IsEnemy != isEnemy || model == nullptr || !model->m_Visible) {
            continue;
        }
        ++*count;
        const float dx = npc->m_Position.get_x() - mario.get_x(), dz = npc->m_Position.get_z() - mario.get_z();
        if (nearest == nullptr || dx * dx + dz * dz < least) {
            nearest = npc;
            least = dx * dx + dz * dz;
        }
    }
    return nearest;
}

/** Where he stands as the world is drawn. */
math::Vec3 GetPlace(const Npc& npc) {
    wld::base::Model* const model = npc.m_ModelLoads.m_Model.get();
    if (model == nullptr) {
        return npc.m_Position;
    }
    model->getSrt().update();
    float m[4][4];
    memcpy(m, &model->getSrt().m_WorldMatrix._m, sizeof(m));
    return math::Vec3(m[3][0], m[3][1], m[3][2]);
}

AfterWorld s_World([] {
    static float s_Busy = 0.0f;   // sixtieths of a second of a scene: a short one doesn't send her away
    static float s_Still = 0.0f;  // sixtieths of a second for which she had nothing to do
    static float s_Time = 0.0f;
    wld::fld::player::Player* const player = features::IsInGame() ? features::GetPlayer() : nullptr;
    wld::base::Model* const model = player != nullptr ? player->m_ModelLoads.m_Model.get() : nullptr;
    const bool isKerstiOn = portSsOn() != 0 && GetSetting("ss_kersti", 1, 0, 1) != 0;
    const int pixl = GetFollowingPixl();
    s_Talks = s_IsAsked && features::IsPageOpen() ? 30.0f : std::max(s_Talks - GetTimeStep(), 0.0f);  // as long as her words are there
    s_IsAsked = s_IsAsked && s_Talks > 0;
    if (!s_IsAsked) {
        s_Mood = nullptr;
        s_HasFocus = false;
    }
    s_Busy = features::IsFieldFree() || s_Talks > 0.0f ? 0.0f : s_Busy + GetTimeStep();
    s_Reach = 0.0f;
    if (model == nullptr || !model->m_Visible || (!isKerstiOn && pixl == 0) || s_Busy > 90.0f || wld::fld::g_Manager == nullptr ||
        wld::fld::g_Manager->isBattle()) {
        GetKersti().Leave();
        GetPixl().Leave();
        return;
    }
    model->getSrt().update();
    float m[4][4];
    memcpy(m, &model->getSrt().m_WorldMatrix._m, sizeof(m));
    const float unit = sqrtf(m[1][0] * m[1][0] + m[1][1] * m[1][1] + m[1][2] * m[1][2]) * LENGTH;
    if (unit <= 0.0f) {
        return;
    }
    s_Time += GetTimeStep();
    const math::Vec3 mario(m[3][0], m[3][1], m[3][2]);
    const bool isRight = !player->m_Direction.isLeft();
    Figure& body = Figure::GetStickerStar("p_lucie02");
    if (isKerstiOn && body.IsReady()) {
        Companion& kersti = GetKersti();
        float back, up;
        GetKerstiPlace(&back, &up);
        const float side = GetKerstiSide(*player, isRight, unit, !kersti.isHere);
        kersti.Go(mario, 0.85f);
        const bool isAsleep = s_Talks <= 0.0f && GetDoing(model) == DOING_SLEEP;  // (she dozes with Mario, a little lower at his shoulder)
        math::Vec3 wanted = mario + math::Vec3(side * back * unit, (up - (isAsleep ? 3.0f : 0.0f) + 0.75f * sinf(s_Time * 0.06f)) * unit, 5.0f * unit);
        // By the head of the one she talks about, or whom Goombella tells about, on Mario's side of him.
        math::Vec3 other = s_Focus;
        bool hasOther = s_HasFocus;
        const int GOOMBELLA = 1;
        if (!hasOther && pouch::g_PouchData != nullptr && pouch::g_PouchData->followingParty == GOOMBELLA && player->m_Party != nullptr && player->m_Party->m_ActionRunning) {
            int count;
            const Npc* const npc = FindNearest(false, &count);
            const float NEAR = 80.0f * unit;
            if (npc != nullptr && fabsf(npc->m_Position.get_x() - mario.get_x()) < NEAR && fabsf(npc->m_Position.get_z() - mario.get_z()) < NEAR) {
                other = GetPlace(*npc);
                hasOther = true;
            }
        }
        if (hasOther) {
            wanted = other + math::Vec3((mario.get_x() < other.get_x() ? -9.0f : 9.0f) * unit, 26.0f * unit, 5.0f * unit);
        }
        kersti.Follow(wanted, unit, hasOther ? mario.get_x() < other.get_x() : isRight);
        // Flying she keeps her stand: her own flight folds her face flat, and from here she would be a scrap of paper. After
        // some time without anything to do she plays about once.
        const int stand = FindByEnd(&body, "_s"), talk = FindByEnd(&body, "_t"), idle = FindByEnd(&body, "_z");
        int anim = stand;
        const int mood = s_Mood != nullptr ? FindByEnd(&body, s_Mood) : -1;
        if (s_Talks > 0 && (mood >= 0 || talk >= 0)) {
            anim = mood >= 0 ? mood : talk;
            s_Still = 0;
        } else if (isAsleep) {
            s_Still = 0;
        } else if (kersti.speed > 0.15f) {
            s_Still = 0;
        } else if (idle >= 0 && (s_Still += GetTimeStep()) > 420.0f) {
            anim = idle;
            if (s_Still > 420.0f + body.GetLength(idle)) {
                s_Still = 0;
            }
        }
        // Her model holds the card that shines behind her, twice as high as she: with it she is 13 high.
        float bottom, top;
        body.GetHeights(&bottom, &top);
        View view;
        view.size = top - bottom > 1.0f ? 13.0f / (top - bottom) : 1.0f;
        view.lift = -(top + bottom) * 0.5f * view.size;
        kersti.Show(model, &body, anim, isAsleep ? 0.4f : 1.0f, view, unit);
        hud::Point above;
        const math::Vec3 at(kersti.x, kersti.y, kersti.z);
        if (hud::Project(at, &s_Middle) && hud::Project(at + math::Vec3(0.0f, 6.5f * unit, 0.0f), &above)) {
            s_Reach = std::clamp(fabsf(s_Middle.y - above.y), 60.0f, 160.0f) + 32.0f;
        }
    } else {
        GetKersti().Leave();
    }
    Figure* const figure = pixl != 0 ? &Figure::GetSpm(gPortPixlHosts[pixl - 1].file) : nullptr;
    if (figure == nullptr || !figure->IsReady()) {
        GetPixl().Leave();
        return;
    }
    Companion& companion = GetPixl();
    companion.Follow(mario + math::Vec3((isRight ? -24.0f : 24.0f) * unit, (12.0f + 0.75f * sinf(s_Time * 0.06f + 2.0f)) * unit, -1.0f * unit), unit,
                     isRight);
    const bool isButterfly = pixl == PIXL_TIPPI || pixl == PIXL_TIPTRON;
    int anim = figure->FindAnim(companion.speed > 0.6f ? "W_1" : isButterfly ? "S_2" : "S_1");
    anim = anim >= 0 ? anim : figure->FindAnim("S_1");
    View view;
    view.turn = isButterfly ? 220.0f : 0.0f;
    view.tip = isButterfly ? 30.0f : 0.0f;
    companion.Show(model, figure, anim, PORT_SPM_PIXL_LOOP_RATE, view, unit);
});

/**
 * The game's Y asks her, when Mario is on his feet and nothing else has a use for it. (With L it belongs to the partners' wheel.)
 * She waits a moment: on a panel for the boat or the plane, or before a door, the game has begun something by then. A tap on
 * her asks too.
 */
features::EachFrame s_Buttons([] {
    static int s_Wait = 0;
    const auto isFree = [] {
        const wld::fld::player::Player* const player = features::GetPlayer();
        const auto* const states = player != nullptr ? player->m_StateManager.get() : nullptr;
        const s32 id = states != nullptr && states->m_Current != nullptr ? states->m_Current->m_Id : -1;
        return IsKerstiHere() && !features::IsPageOpen() && (id == wld::fld::player::STATE_STAY || id == wld::fld::player::STATE_WALK || id == wld::fld::player::STATE_RUN);
    };
    if (s_Reach > 0.0f && isFree() && paper_cut::TakeTapIn(s_Middle.x - s_Reach, s_Middle.y - s_Reach, 2.0f * s_Reach, 2.0f * s_Reach)) {
        portSsKerstiAsk(PORT_KERSTI_BY_TAP);
        return;
    }
    if (s_Wait > 0) {
        if (!isFree()) {
            s_Wait = 0;
        } else if (--s_Wait == 0) {
            portSsKerstiAsk(PORT_KERSTI_BY_Y);
        }
    } else if (hid::g_Manager != nullptr && (hid::g_Manager->m_PadTrigger & hid::PAD_Y) != 0 && (hid::g_Manager->m_PadHold & hid::PAD_L) == 0 && isFree()) {
        s_Wait = 4;
    }
});

// ---- What she says ----

std::string Fill(const char* format, const std::string& a) {
    std::string text = portTrMessage(format);
    const size_t at = text.find("%s");
    return at != std::string::npos ? text.replace(at, 2, a) : text;
}

std::string Fill(const char* format, int number) {
    std::string text = portTrMessage(format);
    const size_t at = text.find("%d");
    return at != std::string::npos ? text.replace(at, 2, std::to_string(number)) : text;
}

void Add(std::string* text, const std::string& line) { *text += (text->empty() ? "" : " ") + line; }

const char* const GLAD = "_test_fun";

/** She turns to somebody of the room. */
void TurnTo(const Npc* npc) {
    s_HasFocus = npc != nullptr;
    if (npc != nullptr) {
        s_Focus = GetPlace(*npc);
    }
}

std::string TellRoom() {
    std::string text;
    s_Mood = nullptr;
    const std::string map = pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName.c_str() : "";
    const std::string here = shared::GetAreaName(map), next = shared::GetAreaName(sound_guide::GetNextPlace());
    if (next.empty()) {
        if (!here.empty()) {
            Add(&text, Fill("We're in %s.", here));
        }
        if (story_events::IsAtOrPast("STG8_END")) {
            Add(&text, portTrMessage("The story's all done. Let's go wherever you like!"));
            s_Mood = GLAD;
        }
    } else if (next == here) {
        Add(&text, Fill("What we need next is right here in %s. Keep looking!", here));
    } else {
        if (!here.empty()) {
            Add(&text, Fill("We're in %s.", here));
        }
        Add(&text, Fill("Nothing for the story here. Next stop: %s.", next));
    }
    int pieces = 0, allPieces = 0, sprites = 0, allSprites = 0;
    if (portCollectiblesHere(&pieces, &allPieces, &sprites, &allSprites) != 0) {
        if (allPieces > pieces) {
            Add(&text, Fill("Star Pieces still hidden in this room: %d.", allPieces - pieces));
        }
        if (allSprites > sprites) {
            Add(&text, Fill("Shine Sprites still hidden in this room: %d.", allSprites - sprites));
        }
        if (allPieces <= pieces && allSprites <= sprites) {
            Add(&text, portTrMessage("You've found everything hidden in this room. Nice work!"));
            s_Mood = GLAD;
        } else {
            s_Mood = "_test_surprise";
        }
    }
    return text;
}

std::string TellPeople() {
    static const char* const NAMED[] = {
        "That's %s over there. Go on, talk to them: folks always know more than they let on.",
        "%s? Worth a chat. You never know what someone's heard.",
        "See %s? Say hi. People around here love to talk.",
    };
    int count;
    Npc* const npc = FindNearest(false, &count);
    s_Mood = npc != nullptr ? GLAD : "_test_sad";
    TurnTo(npc);
    if (npc == nullptr) {
        return portTrMessage("Nobody here but us. Quiet, isn't it?");
    }
    std::string text;
    if (count > 1) {
        Add(&text, Fill("People in this room: %d.", count));
    }
    const std::string name = paper_cut::FromGameText(::who_speaks::GetNpcName(*npc).c_str());
    unsigned hash = 0;
    for (const char c : name) {
        hash = hash * 31u + static_cast<unsigned char>(c);
    }
    Add(&text, !name.empty() ? Fill(NAMED[hash % 3u], name) : portTrMessage("Someone's over there. Go say hello: they might know something."));
    return text;
}

std::string TellFoes() {
    using namespace wld::btl;
    int count;
    Npc* const npc = FindNearest(true, &count);
    s_Mood = npc != nullptr ? "_test_angry" : GLAD;
    TurnTo(npc);
    if (npc == nullptr) {
        return portTrMessage("No foes around. Let's enjoy the peace while it lasts.");
    }
    const auto* const group = reinterpret_cast<const data::BattleGroupData*>(npc->m_BattleSetData.m_Group);
    const char* const kind = group != nullptr && group->unitNum > 0 ? group->units[0].kindName : nullptr;
    const data::UNITFIXDATA* const fixed = kind != nullptr ? data::g_UnitFixDataTable.Find(kind) : nullptr;
    const data::UNITDATA* const unit = fixed != nullptr ? data::g_UnitDataTable.Find(fixed->m_BasicParam) : nullptr;
    const data::UNITPARTSFIXDATA* const parts = fixed != nullptr ? data::g_UnitPartsFixDataTable.Find(fixed->m_Parts) : nullptr;
    if (unit == nullptr) {
        return portTrMessage("That one's a foe, but I can't tell what kind. Careful!");
    }
    u32 counter = 0;
    int defence = 0;
    if (parts != nullptr) {
        // Its body, and what any part of it does to one who touches it.
        const data::UNITPARTSFIXDATA* body = &parts[0];
        for (int i = 0; i < fixed->m_PartsNum; i++) {
            counter |= parts[i].m_CounterAttribute;
            if ((parts[i].m_Attribute & unit::PARTSATTR_Body) != 0 && (body->m_Attribute & unit::PARTSATTR_Body) == 0) {
                body = &parts[i];
            }
        }
        const s32* const defences = body->m_Defence != nullptr ? data::g_DefenceTable.Find(body->m_Defence) : nullptr;
        defence = defences != nullptr ? defences[0] : 0;
    }
    std::string first = Fill("Look out, %s! HP: %d. Defense: %d.", paper_cut::FromGameText(kit::GetKindName(kind).c_str()));
    for (const int number : {static_cast<int>(unit->m_MaxHp), defence}) {
        const size_t at = first.find("%d");
        if (at != std::string::npos) {
            first.replace(at, 2, std::to_string(number));
        }
    }
    std::string text = first;
    if (group->unitNum > 1) {
        Add(&text, Fill("It's not alone: %d foes in that fight.", group->unitNum));
    }
    const char* way;
    if ((counter & unit::PARTSATTRCOUNTER_ThornHead) != 0) {
        way = "Spikes on top: don't jump on it. Use your hammer.";
    } else if ((counter & unit::PARTSATTRCOUNTER_ThornFront) != 0) {
        way = "Spikes in front: hammering it hurts. Jump on it instead.";
    } else if ((counter & (unit::PARTSATTRCOUNTER_Fire | unit::PARTSATTRCOUNTER_Spread_Fire)) != 0) {
        way = "It's on fire! Stomping it burns. Try ice, or keep your distance.";
    } else if ((counter & (unit::PARTSATTRCOUNTER_Ice | unit::PARTSATTRCOUNTER_Spread_Ice)) != 0) {
        way = "It's freezing to the touch. Fire works wonders on it.";
    } else if ((counter & (unit::PARTSATTRCOUNTER_Thunder | unit::PARTSATTRCOUNTER_Spread_Thunder)) != 0) {
        way = "It's all charged up: touching it gives you a shock.";
    } else if ((counter & (unit::PARTSATTRCOUNTER_Poison | unit::PARTSATTRCOUNTER_Spread_Poison)) != 0) {
        way = "Touching it poisons you. Careful!";
    } else if ((counter & (unit::PARTSATTRCOUNTER_Mine | unit::PARTSATTRCOUNTER_Bomb)) != 0) {
        way = "It blows up when it's hit! Don't stand too close.";
    } else if ((fixed->m_Attribute & unit::UNITATTR_Ceil) != 0) {
        way = "It hangs from the ceiling, out of your hammer's reach. Jump!";
    } else if ((fixed->m_Attribute & unit::UNITATTR_Fly) != 0) {
        way = "It flies. Jump on it to bring it down to earth.";
    } else if ((fixed->m_Attribute & unit::UNITATTR_KouraGuard) != 0) {
        way = "Flip it over first, and that shell won't help it one bit.";
    } else if (defence >= 2) {
        way = "That's one tough hide. Moves that pierce defense will help.";
    } else {
        way = "Nothing tricky about it. Just stomp it!";
    }
    Add(&text, portTrMessage(way));
    return text;
}

void Say(const std::string& text) {
    features::Page page;
    const std::u16string words = paper_cut::ToPlainText(text.c_str());  // (the window breaks the lines itself)
    page.text = [words] { return words; };
    page.rows = [] { return std::vector<features::Page::Row>(); };
    features::OpenPage(page);
}

}  // namespace

bool IsKerstiHere() {
    return portSsOn() != 0 && GetSetting("ss_kersti", 1, 0, 1) != 0 && !portRandoPoolKerstiLocked() && features::IsFieldFree() && Figure::GetStickerStar("p_lucie02").IsReady();
}

bool IsOnKersti(float x, float y) { return s_Reach > 0.0f && IsKerstiHere() && fabsf(x - s_Middle.x) <= s_Reach && fabsf(y - s_Middle.y) <= s_Reach; }

void AskKersti() {
    portDiscoverUsed("ss_kersti");
    features::Page page;
    page.text = [] { return paper_cut::ToPlainText(portTrMessage("Need something? Ask away.")); };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        rows.push_back({paper_cut::ToPlainText(portTrMessage("This room")), [] { Say(TellRoom()); }});
        rows.push_back({paper_cut::ToPlainText(portTrMessage("The people here")), [] { Say(TellPeople()); }});
        rows.push_back({paper_cut::ToPlainText(portTrMessage("The foes here")), [] { Say(TellFoes()); }});
        return rows;
    };
    features::OpenPage(page);
    s_IsAsked = true;
    s_Talks = 240.0f;
}

}  // namespace linked
