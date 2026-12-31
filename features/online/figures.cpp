// The other players in the same map: their characters and partners as paper figures that only show what the other game
// says, and their names over them. A figure is a model without a character behind it, so nothing in the map can touch it,
// talk to it or wait for it.
//
// Not proven in play: that the models of a figure can be loaded while the map is shown without a visible halt, and that
// the player's model set can be there more than once.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <memory>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "gfx/model_component.h"
#include "gfx/models/default_obj.h"
#include "gfx/scene_obj.h"
#include "hud/hud.h"
#include "hud/under.h"
#include "paper_cut/online_rows.h"
#include "paper_cut/online_seats.h"
#include "brothers/brothers.h"
#include "coop/coop.h"
#include "encore/hero_looks.h"
#include "encore/play_as.h"
#include "online.h"
#include "port/play_as_text.h"
#include "port/postgame.h"
#include "port/net_feel.h"
#include "port/net_smooth.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "tool_kit/tools.h"
#include "wld/chr/chr.h"
#include "wld/fld/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"
#include "wld/manager.h"

extern "C" unsigned long long ssNetMs(void);  // extern/paper_cut/src/common/statesync_net_pc.c: the clock of the messages

// (its place in memory, which a search for the component asks for: the game's own files never do)
const u16 gfx::OverWriteColorComponent::KIND;

namespace pce {
namespace online {
namespace {

using wld::chr::Chr;
using wld::chr::ModelCtrl;

const double SEND_SECONDS = 0.1;
const uint32_t SEND_MS = 100;
const double SEND_STILL_SECONDS = 1.5;  // who stands still says so now and then
const double SILENCE_SECONDS = 6.0;     // a figure of which nothing is heard goes away
const f32 JUMP_DISTANCE = 8.0f;         // farther between two messages is no walk
const f32 NAME_HEIGHT = 4.6f;           // over the feet, in the field's units (Mario is about 4 high)
const int PLACES = 24;                   // how many of a player's last places are kept
const int MOST_BEHIND_MS = 400;         // so far behind his own game a player is drawn at the most
const int MOST_CARRIED_MS = 150;        // and carried on so long past the last place that came
const int VECTORS = 5;                  // of a model's transform: position, scale, two rotations, their offset

/** How one character looks. */
struct Look {
    std::string model;  // "" for none
    f32 values[VECTORS][3] = {};
    s32 axisOrder[2] = {};
    std::string motion, anime;
    u8 style = 0;
    u8 hero = 0;  // who is played in Mario's place, PORT_PLAY_AS_*
    bool isFlipped = false;
    bool isVisible = false;
    bool isLeft = false;  // which way he looks
    u32 tint = 0;  // in Peach's and Bowser's parts, of the others: the colour, and in its last byte how much of it (of 255)

    bool operator==(const Look& other) const {
        return model == other.model && memcmp(values, other.values, sizeof(values)) == 0 && motion == other.motion &&
               anime == other.anime && style == other.style && hero == other.hero && isFlipped == other.isFlipped &&
               isVisible == other.isVisible && isLeft == other.isLeft && tint == other.tint;
    }

    void write(Writer* writer) const {
        writer->text(model);
        if (model.empty()) {
            return;
        }
        writer->put(values).put(axisOrder).text(motion).text(anime).put(style).put<u8>((isFlipped ? 1 : 0) |
                                                                                       (isVisible ? 2 : 0) | (isLeft ? 4 : 0));
        writer->put(hero).put(tint);
    }
    void read(Reader* reader) {
        *this = Look();
        model = reader->text();
        if (model.empty()) {
            return;
        }
        struct Values {
            f32 v[VECTORS][3];
        };
        const Values read = reader->get<Values>();
        memcpy(values, read.v, sizeof(values));
        struct Orders {
            s32 v[2];
        };
        const Orders orders = reader->get<Orders>();
        memcpy(axisOrder, orders.v, sizeof(axisOrder));
        motion = reader->text();
        anime = reader->text();
        style = reader->get<u8>();
        const u8 flags = reader->get<u8>();
        isFlipped = (flags & 1) != 0;
        isVisible = (flags & 2) != 0;
        isLeft = (flags & 4) != 0;
        hero = reader->get<u8>();
        tint = reader->get<u32>();
        reader->isGood = reader->isGood && hero < PORT_PLAY_AS_COUNT;
        for (const auto& vector : values) {
            for (f32 value : vector) {
                reader->isGood = reader->isGood && isfinite(value) && fabsf(value) < 100000.0f;
            }
        }
        reader->isGood = reader->isGood && style < 6 && axisOrder[0] >= 0 && axisOrder[0] < 4 && axisOrder[1] >= 0 &&
                         axisOrder[1] < 4;
    }
};

const f32 CLEAR_OPACITY = 0.45f;
const int WALKER_COUNT = RACER + 1;

/** A model that shows a Look. */
class Figure {
public:
    ~Figure() { release(); }

    /** `opacity`: 1 for one of solid paper. */
    void show(const Look& look, bool isPlayer, f32 opacity) {
        if (look.model.empty() || !look.isVisible) {
            hide();
            return;
        }
        if (look.model == m_Failed) {
            hide();
            return;
        }
        if (m_Ctrl == nullptr || m_Name != look.model || m_Hero != look.hero) {
            release();
            if (!load(look.model, isPlayer, look.hero)) {
                return;
            }
        }
        wld::base::Model* model = m_Ctrl->m_Model.get();
        if (model == nullptr) {
            return;
        }
        // The same order as for a character: the motion takes the animations away, the style chooses among them.
        if (!look.motion.empty() && look.motion != m_Ctrl->m_MotionName) {
            bool isKnown = false;
            for (const ModelCtrl::Motion& motion : m_Ctrl->m_Motions) {
                isKnown = isKnown || motion.name == look.motion;
            }
            if (isKnown) {
                m_Ctrl->setMotion(look.motion.c_str(), true);
            }
        }
        if (!look.anime.empty() && m_Ctrl->hasAnime(look.anime.c_str(), look.style, true)) {
            const bool isNewStyle = m_Style != look.style;
            m_Style = look.style;
            if (isNewStyle) {
                m_Ctrl->m_ModelStyle = look.style;
            }
            m_Ctrl->changeAnime(look.anime.c_str(), 0, isNewStyle, 0);
        }
        const auto set = [&look](::gfx::SrtOrderVec3* order, int index) {
            order->set(math::Vec3(look.values[index][0], look.values[index][1], look.values[index][2]));
        };
        wld::base::Srt& srt = model->getSrt();
        set(srt.m_Pos, 0);
        set(srt.m_Scale, 1);
        set(srt.m_Rotate1, 2);
        set(srt.m_Rotate2, 3);
        set(srt.m_RotateOffset, 4);
        ::gfx::SrtOrderRotateVec3* const rotations[2] = {srt.m_Rotate1, srt.m_Rotate2};
        for (int i = 0; i < 2; i++) {
            if (rotations[i]->m_AxisOrder != look.axisOrder[i]) {
                rotations[i]->m_AxisOrder = look.axisOrder[i];
                *rotations[i]->m_OwnerDirty = true;
            }
        }
        m_Ctrl->setFlip(look.isFlipped);
        if (m_Hero != PORT_PLAY_AS_MARIO) {
            pce_UpdateLook(*m_Ctrl, look.isLeft);
        }
        if (opacity != m_Opacity || (opacity < 1.0f && model->hasCurrentObj() && model->getObj() != m_Cleared)) {
            m_Opacity = opacity;
            m_Cleared = nullptr;
            if (model->hasCurrentObj()) {
                m_Cleared = model->getObj();
                m_Cleared->setTranslucentOpacity(opacity);
            }
        }
        if ((look.tint != 0 || m_Tint != 0) && model->hasCurrentObj()) {
            m_Tint = look.tint;
            const auto part = [&look](int shift) { return static_cast<f32>(look.tint >> shift & 0xff) / 255.0f; };
            ::gfx::OverWriteColorComponent* const over = model->getObj()->getComponent<::gfx::OverWriteColorComponent>();
            over->m_Enable = look.tint != 0;
            over->m_Albedo = math::Vec3(part(24), part(16), part(8));
            over->m_Alpha = part(0);
            over->m_Emission = 0.0f;
        }
        model->m_Visible = true;
    }

    void hide() {
        wld::base::Model* model = m_Ctrl != nullptr ? m_Ctrl->m_Model.get() : nullptr;
        if (model != nullptr) {
            model->m_Visible = false;
        }
    }

    void release() {
        m_Ctrl.reset();
        m_Name.clear();
        m_Failed.clear();
    }

private:
    bool load(const std::string& name, bool isPlayer, u8 hero) {
        const wld::fld::data::ModelSet* set =
            isPlayer ? wld::fld::data::FindModelPlayer(name.c_str()) : wld::fld::data::FindModelNpc(name.c_str());
        if (set == nullptr) {
            m_Failed = name;  // another game may name what this one hasn't
            return false;
        }
        if (isPlayer && hero != PORT_PLAY_AS_MARIO) {
            set = pce_AddHero(set, hero);
        }
        m_Ctrl.reset(new ModelCtrl(nullptr));
        ::gfx::SceneObj* const scene = m_Ctrl->m_Scene;
        if (scene == nullptr) {
            m_Ctrl.reset();
            return false;
        }
        wld::base::Model* const model = new wld::base::Model(scene);
        scene->addUpdateObj(model);
        static_cast<util::HandleBase&>(m_Ctrl->m_Model) =
            util::Handle<wld::base::Model>(model, util::Handle<wld::base::Model>::SetTag());
        m_Ctrl->setup(set, true, nullptr, false, nullptr);
        m_Ctrl->m_ModelKind = ModelCtrl::KIND_PAPER;
        m_Ctrl->m_Set->build(model, name.c_str(), 1);
        model->disableSoundSignal(true, true);  // the steps of others make no noise here
        m_Name = name;
        m_Hero = hero;
        m_Style = 0xff;
        m_Opacity = 1.0f;
        m_Tint = 0;
        m_Cleared = nullptr;
        return true;
    }

    std::unique_ptr<ModelCtrl> m_Ctrl;
    std::string m_Name, m_Failed;
    u8 m_Style = 0xff, m_Hero = 0;
    f32 m_Opacity = 1.0f;
    u32 m_Tint = 0;
    ::gfx::models::DefaultObj* m_Cleared = nullptr;  // which of its render objects is see-through
};

/** Where the player and his partner were at a moment of his own game's clock. */
const int BODIES = 5;  // the player, his partner, and whom players 2 to 4 of his computer or his room have
struct Place {
    uint32_t ms;
    f32 at[BODIES][3];
};

struct Other {
    std::string map;
    uint32_t id = 0;  // of the player
    s32 floor = -1;   // GetRoomFloor of his game
    Look looks[BODIES];  // the player and his partner, as the last message says
    std::deque<Place> places;    // the newest last; only those that are one walk
    PortNetSmooth smooth = {};   // how late he is drawn
    PortNetEase eases[BODIES] = {};   // what a new word corrects, eased out
    f32 shown[BODIES][3] = {};
    double at = -100.0;
    bool isInBattle = false;
    bool isShown = false;
    Figure figures[BODIES];
};
Other s_Others[MAX_PLAYERS];

/** The walkers of a hub (ShowWalker), by their place there. */
struct Walker {
    Figure figure;
    bool isShown = false;
};
Walker s_Walkers[WALKER_COUNT];

Look s_Sent[BODIES];
std::string s_SentMap;
s32 s_SentFloor = -1;
s32 s_PitFloor = -1;  // of the room of the Pit that this game has entered
double s_SendAt = 0.0, s_SentAt = 0.0;

void ReadLook(Chr* chr, const char* model, Look* look) {
    wld::base::Model* const shown = chr->m_ModelLoads.m_Model.get();
    if (shown == nullptr || model == nullptr) {
        return;
    }
    wld::base::Srt& srt = shown->getSrt();
    look->model = model;
    const ::gfx::SrtOrderVec3* const orders[VECTORS] = {srt.m_Pos, srt.m_Scale, srt.m_Rotate1, srt.m_Rotate2,
                                                      srt.m_RotateOffset};
    for (int i = 0; i < VECTORS; i++) {
        for (int j = 0; j < 3; j++) {
            look->values[i][j] = orders[i]->m_Vec[j];
        }
    }
    look->axisOrder[0] = srt.m_Rotate1->m_AxisOrder;
    look->axisOrder[1] = srt.m_Rotate2->m_AxisOrder;
    look->motion = chr->m_ModelLoads.m_MotionName;
    look->anime = chr->m_ModelLoads.m_AnimeNames.empty() ? "" : chr->m_ModelLoads.m_AnimeNames[0];
    look->style = static_cast<u8>(chr->m_ModelLoads.m_ModelStyle);
    // As Chr::updateModelPlacement works the flip out.
    const f32 flip =
        (chr->m_ImageFlip ? -chr->m_Direction.m_FlipScale : chr->m_Direction.m_FlipScale) * chr->m_Direction.m_FlipDir;
    look->isFlipped = flip < 0.0f;
    look->isVisible = shown->m_Visible;
    look->isLeft = chr->m_Direction.isLeft();
}

/** The model of a partner or of an NPC, such as Luigi. */
const char* GetModelOf(Chr* chr) {
    if (auto* const party = dynamic_cast<wld::fld::party::Party*>(chr)) {
        return party->m_Data != nullptr ? party->m_Data->model : nullptr;
    }
    auto* const npc = dynamic_cast<wld::fld::npc::Npc*>(chr);
    return npc != nullptr && npc->m_Data != nullptr ? npc->m_Data->model : nullptr;
}

/** The model of who is played now, as player::Manager::entry chooses it. */
const char* GetPlayerModel() {
    const s32 side = pouch::g_PouchData->side;
    return side == pouch::SIDE_KOOPA ? "P_KPA" : side == pouch::SIDE_PEACH ? "P_PCH" : "P_MAR";
}

/** Another Peach than the host's is of light, as beside him on one screen (features/coop/interludes.cpp); another Bowser has his colour. */
u32 GetOwnTint() {
    const s32 side = pouch::g_PouchData->side;
    if (side == pouch::SIDE_MARIO || GetRoom().isHost()) {
        return 0;
    }
    return side == pouch::SIDE_PEACH ? 0x78ebff8cu : (coop::GetPlayerColor(GetRoom().getSeat() % coop::PLAYER_COUNT) & 0xffffff00u) | 0x4c;
}

void Send() {
    const double now = GetTime();
    if (now < s_SendAt || !IsTogether()) {
        return;
    }
    s_SendAt = now + SEND_SECONDS;
    wld::fld::player::Player* const mario = tools::GetMario();
    const bool isInBattle = tools::IsInBattle();
    std::string map = GetMapName();
    Look looks[BODIES];
    if (mario != nullptr && !map.empty() && !tools::IsLoadingMap()) {
        ReadLook(mario, GetPlayerModel(), &looks[0]);
        looks[0].hero = static_cast<u8>(portPlayAs());
        looks[0].tint = GetOwnTint();
        wld::fld::party::Party* const partner =
            wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr;
        if (partner != nullptr && partner->m_Data != nullptr) {
            ReadLook(partner, partner->m_Data->model, &looks[1]);
        }
        // Luigi of Brothers mode also goes with nobody at his controller.
        for (int player = 1; player < coop::PLAYER_COUNT; player++) {
            Chr* const interlude = coop::GetInterludeFigure(player);
            Chr* const body = interlude != nullptr ? interlude : player == 1 ? brothers::GetFigureChr() : coop::IsPlaying(player) ? coop::GetBody(player) : nullptr;
            const char* const model = GetModelOf(body);
            if (body != nullptr && body != partner && model != nullptr) {
                ReadLook(body, model, &looks[1 + player]);
                looks[1 + player].tint = interlude != nullptr ? coop::GetInterludeTint(player) : 0;
            }
        }
    } else {
        map.clear();
    }
    static bool s_IsRestTold = false;
    const s32 floor = GetRoomFloor();
    if (map == s_SentMap && floor == s_SentFloor && std::equal(looks, looks + BODIES, s_Sent)) {
        // Said once more, or the others would carry him on along his way.
        if (s_IsRestTold && now - s_SentAt < SEND_STILL_SECONDS) {
            return;
        }
        s_IsRestTold = true;
    } else {
        s_IsRestTold = false;
    }
    s_SentAt = now;
    s_SentMap = map;
    s_SentFloor = floor;
    std::copy(looks, looks + BODIES, s_Sent);
    Writer writer;
    writer.text(map).put<u8>(isInBattle ? 1 : 0).put<u32>(static_cast<u32>(ssNetMs()));
    for (const Look& look : looks) {
        look.write(&writer);
    }
    writer.put<s16>(static_cast<s16>(floor));
    GetRoom().send(MESSAGE_FIGURE, writer.bytes, EVERYONE, false);
}

/** Maps are called by small letters, digits and "_". The name is shown, so nothing else may be in it. */
bool IsMapName(const std::string& map) {
    return map.size() < 32 && std::all_of(map.begin(), map.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    });
}

/** Where he and his partner are at the moment that is drawn now, by the places that came; `now`: this game's clock. */
void GetPlaces(const Other& other, uint32_t now, f32 out[BODIES][3]) {
    const uint32_t moment = now - static_cast<uint32_t>(portNetSmoothNow(&other.smooth));
    const std::deque<Place>& places = other.places;
    size_t to = places.size() - 1;
    while (to > 0 && static_cast<int32_t>(places[to - 1].ms - moment) >= 0) {
        to--;
    }
    const Place* a = &places[to];
    const Place* b = a;
    f32 part = 0.0f;
    if (static_cast<int32_t>(moment - places.back().ms) > 0) {
        // Past the last word: on along the way he went.
        uint32_t clocks[PORT_NET_CARRY_BACK];
        int count = 0;
        for (auto it = places.rbegin(); it != places.rend() && count < PORT_NET_CARRY_BACK; ++it) {
            clocks[count++] = it->ms;
        }
        const int from = portNetCarryFrom(clocks, count);
        a = b = &places.back();
        if (from > 0) {
            const Place* const start = &places[places.size() - 1 - from];
            const long long at = static_cast<long long>(b->ms) + static_cast<int32_t>(moment - b->ms);
            if (portNetCarryTo(start->ms, b->ms, at, MOST_CARRIED_MS, &part)) {
                a = start;
            }
        }
    } else if (to > 0) {
        a = &places[to - 1];
        b = &places[to];
        part = b->ms != a->ms ? static_cast<f32>(moment - a->ms) / static_cast<f32>(b->ms - a->ms) : 1.0f;
    }
    for (int i = 0; i < BODIES; i++) {
        for (int j = 0; j < 3; j++) {
            out[i][j] = a->at[i][j] + (b->at[i][j] - a->at[i][j]) * part;
        }
    }
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    Other& other = s_Others[message.from];
    const std::string map = reader.text();
    const bool isInBattle = (reader.get<u8>() & 1) != 0;
    Place place = {};
    place.ms = reader.get<u32>();
    Look looks[BODIES];
    for (Look& look : looks) {
        look.read(&reader);
    }
    const s32 floor = reader.left() != 0 ? reader.get<s16>() : -1;  // (0.1.0 doesn't say it)
    if (!reader.isGood || !IsMapName(map)) {
        return;
    }
    const unsigned long long now = ssNetMs();
    const uint32_t nowMs = static_cast<uint32_t>(now);
    f32 distance = 0.0f;
    for (int i = 0; i < BODIES; i++) {
        for (int j = 0; j < 3; j++) {
            place.at[i][j] = looks[i].values[0][j];
        }
    }
    bool isWalk = map == other.map && floor == other.floor && std::equal(looks, looks + BODIES, other.looks, [](const Look& a, const Look& b) { return a.model == b.model; }) &&
                  !other.places.empty() && static_cast<int32_t>(place.ms - other.places.back().ms) > 0;
    if (isWalk) {
        const Place& last = other.places.back();
        const f32 frames = fminf((place.ms - last.ms) / 100.0f, 5.0f);  // farther in a longer time
        for (int i = 0; i < BODIES; i++) {
            distance = fmaxf(distance, fabsf(place.at[i][0] - last.at[i][0]) + fabsf(place.at[i][1] - last.at[i][1]) +
                                           fabsf(place.at[i][2] - last.at[i][2]));
        }
        isWalk = distance < JUMP_DISTANCE * fmaxf(frames, 1.0f);
    }
    const int player = message.from + 1;
    portNetFeelHeard(portNetFeel(), now, player, 1, place.ms, distance == 0.0f ? static_cast<unsigned>(SEND_STILL_SECONDS * 1000) : 0);
    f32 before[BODIES][3];
    const bool wasShown = isWalk && other.isShown;
    if (wasShown) {
        GetPlaces(other, portNetSmoothHeldAt(&other.smooth, nowMs), before);
    }
    if (!isWalk) {
        other.places.clear();
        std::fill(other.eases, other.eases + BODIES, PortNetEase());
        portNetSmoothReset(&other.smooth);
    }
    // It can be drawn once the way to it can: from the place before. Who stood still had said nothing on purpose.
    const bool wasStill = other.places.empty() || place.ms - other.places.back().ms > 3 * SEND_MS;
    portNetSmoothAdd(&other.smooth, nowMs, static_cast<int32_t>(nowMs - (wasStill ? place.ms - SEND_MS : other.places.back().ms)));
    if (wasStill && !other.places.empty()) {
        // He began to walk just before this place, not when he was last heard of.
        Place start = other.places.back();
        start.ms = place.ms - SEND_MS;
        other.places.push_back(start);
    }
    other.places.push_back(place);
    while (other.places.size() > PLACES) {
        other.places.pop_front();
    }
    if (wasShown) {
        f32 after[BODIES][3];
        GetPlaces(other, portNetSmoothHeldAt(&other.smooth, nowMs), after);
        for (int i = 0; i < BODIES; i++) {
            const f32 x = before[i][0] - after[i][0], y = before[i][1] - after[i][1], z = before[i][2] - after[i][2];
            if (i < 2) {
            portNetFeelCorrect(portNetFeel(), now, i == 0 ? PORT_FEEL_PLAYER(player) : PORT_FEEL_PARTNER(player),
                               sqrtf(x * x + y * y + z * z) * RELAY_SCALE);
            }
            if (x != 0.0f || y != 0.0f || z != 0.0f) {
                portNetEaseAdd(&other.eases[i], nowMs, x, y, z);
            }
        }
    }
    for (int i = 0; i < BODIES; i++) {
        other.looks[i] = looks[i];
    }
    other.map = map;
    other.floor = floor;
    other.isInBattle = isInBattle;
    other.at = GetTime();
}

/** The files of the figures are freed with the map, but the scene they stand in stays: they have to go before. */
void Drop() {
    for (Other& other : s_Others) {
        for (Figure& figure : other.figures) {
            figure.release();
        }
    }
    for (Walker& walker : s_Walkers) {
        walker.figure.release();
        walker.isShown = false;
    }
}
features::OnEvent s_MapEnds("map_ends", [](s32 value) {
    Drop();
    return value;
});
game_ui::SceneEnd s_SceneEnd(Drop);

/** Read once as the room stands: the word of the story can be another floor's before this player goes there. */
void ReadPitFloor() {
    static bool s_IsRead = false;
    if (!tools::IsInGame() || tools::IsLoadingMap() || GetMapName().empty()) {
        s_IsRead = false;
        s_PitFloor = -1;
    } else if (!s_IsRead) {
        s_IsRead = true;
        s_PitFloor = IsInPit(GetMapName()) ? pouch::g_Switch->getGsw(PIT_FLOOR) : -1;
    }
}

void Update() {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_FIGURE, Take);
        return true;
    }();
    (void)s_IsListening;
    ReadPitFloor();
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if (s_Others[seat].id != GetRoom().getPlayer(seat).id) {
            // Somebody else, or a game that was started again: he is on no map until he says so.
            s_Others[seat].id = GetRoom().getPlayer(seat).id;
            s_Others[seat].map.clear();
        }
    }
    if (g_Wld == nullptr || !tools::IsInGame()) {
        return;  // (after a game over the map is still there for a while: Drop comes with its end)
    }
    if (tools::IsLoadingMap()) {
        for (int i = 0; i < WALKER_COUNT; i++) {
            HideWalker(i);
        }
    }
    Send();
    const double now = GetTime();
    const std::string map = GetMapName();
    const bool isLeaving = tools::IsLoadingMap() || map.empty();
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        Other& other = s_Others[seat];
        const bool isHere = IsTogether() && seat != GetRoom().getSeat() && GetRoom().getPlayer(seat).isHere;
        if (!isHere) {
            other.map.clear();
        }
        other.isShown = isHere && !isLeaving && other.map == map && !IsOnOtherFloor(seat) && !other.places.empty() && now - other.at < SILENCE_SECONDS;
        if (!other.isShown) {
            // Gone with the map: what a figure loaded must not outlive it.
            for (Figure& figure : other.figures) {
                figure.release();
            }
            continue;
        }
        // As late as his messages need, so that they look like a walk (port/net_smooth.h).
        const unsigned long long clock = ssNetMs();
        const uint32_t nowMs = static_cast<uint32_t>(clock);
        portNetSmoothCalm(&other.smooth, 1);
        const size_t count = other.places.size();
        const bool isStill = count < 2 || memcmp(other.places[count - 1].at, other.places[count - 2].at, sizeof(Place::at)) == 0;
        const uint32_t behind = static_cast<uint32_t>(portNetSmoothStep(&other.smooth, nowMs, MOST_BEHIND_MS, isStill));
        portNetFeelDrawn(portNetFeel(), clock, seat + 1, nowMs - behind);
        f32 places[BODIES][3];
        GetPlaces(other, nowMs, places);
        for (int i = 0; i < BODIES; i++) {
            Look look = other.looks[i];
            portNetEaseAt(&other.eases[i], nowMs, &places[i][0], &places[i][1], &places[i][2]);
            for (int j = 0; j < 3; j++) {
                look.values[0][j] = other.shown[i][j] = places[i][j];
            }
            if (i < 2 && !look.model.empty()) {
                portNetFeelPlace(portNetFeel(), clock, i == 0 ? PORT_FEEL_PLAYER(seat + 1) : PORT_FEEL_PARTNER(seat + 1),
                                 places[i][0] * RELAY_SCALE, places[i][1] * RELAY_SCALE, places[i][2] * RELAY_SCALE,
                                 look.isVisible ? 0 : PORT_FEEL_UNSEEN);
            }
            look.isVisible = look.isVisible && !tools::IsInBattle();  // (he would stand on the stage)
            other.figures[i].show(look, i == 0, ArePlayersClear() ? CLEAR_OPACITY : 1.0f);
        }
    }
}
tools::Task s_Task(Update);

/** Where the name of `seat` belongs: over his own Mario, or over whom he plays in the host's game. */
bool GetNamePlace(int seat, math::Vec3* place) {
    const int character = GetCharacter(seat);
    if (character == 0 || character == WATCHER) {
        // (his own Mario is put out of sight while he only watches, or stands behind a curtain)
        return s_Others[seat].looks[0].isVisible && GetFigurePlace(seat, place);
    }
    if (seat == GetRoom().getSeat() || character == 1) {
        return false;
    }
    if (GetRoom().getSeat() != 0 && !IsRiding()) {
        return GetFigurePlace(0, place, character - 1);
    }
    // The host's own people stand in this game itself.
    wld::chr::Chr* const body = coop::GetBody(character - 1);
    if (body == nullptr || !body->isVisible()) {
        return false;
    }
    *place = body->m_Position;
    return true;
}

hud::UnderPainter s_Painter([](hud::Canvas& canvas) {
    if (pce::paper_cut::IsFieldCovered()) {
        return;
    }
    if (!IsTogether() || tools::IsInBattle()) {
        return;
    }
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        math::Vec3 place;
        hud::Point point;
        if (!GetNamePlace(seat, &place) ||
            !hud::Project(math::Vec3(place.get_x(), place.get_y() + NAME_HEIGHT, place.get_z()), &point) ||
            point.x < 0.0f || point.x > hud::WIDTH || point.y < 0.0f || point.y > hud::HEIGHT) {
            continue;
        }
        hud::TextStyle style;
        style.size = 26.0f;
        style.color = GetSeatColor(seat);
        style.align = hud::ALIGN_CENTER;
        style.outline = hud::INK;
        const std::u16string name = GetShownName(seat);
        canvas.text(point.x, point.y - style.size,
                    s_Others[seat].isInBattle ? hud::GetText("ONLINE_IN_BATTLE", {name}) : name, style);
    }
});

}  // namespace

bool GetFigurePlace(int seat, math::Vec3* place, int player) {
    const Other& other = s_Others[seat];
    // Without a body of his own player 2 is the partner.
    const int body = player == 0 ? 0 : player == 1 && other.looks[2].model.empty() ? 1 : 1 + player;
    if (!other.isShown || other.looks[body].model.empty()) {
        return false;
    }
    *place = math::Vec3(other.shown[body][0], other.shown[body][1], other.shown[body][2]);
    return true;
}

std::string GetFigureMap(int seat) { return s_Others[seat].map; }

bool IsInPit(const std::string& map) { return map.compare(0, 4, "jon_") == 0; }

s32 GetRoomFloor() {
    const s32 TOWER_FIRST = 1000;  // apart from the Pit's
    return portTowerActive() != 0 ? TOWER_FIRST + portTowerFloor() : s_PitFloor;
}

bool IsOnOtherFloor(int seat) {
    const s32 own = GetRoomFloor(), other = s_Others[seat].floor;
    return own >= 0 && other >= 0 && own != other;
}

namespace {
void TellWalk(const Look& look, Walk* walk) {
    walk->model = look.model;
    walk->motion = look.motion;
    walk->anime = look.anime;
    walk->style = look.style;
    walk->hero = look.hero;
    walk->isFlipped = look.isFlipped;
    walk->turn = look.values[2][1];
    walk->place = math::Vec3(look.values[0][0], look.values[0][1], look.values[0][2]);
}
}  // namespace

bool ReadOwnWalk(Walk* walk) {
    wld::fld::player::Player* const mario = tools::GetMario();
    Look look;
    if (mario == nullptr || tools::IsLoadingMap()) {
        return false;
    }
    ReadLook(mario, GetPlayerModel(), &look);
    if (look.model.empty() || !look.isVisible) {
        return false;
    }
    look.hero = static_cast<u8>(portPlayAs());
    TellWalk(look, walk);
    return true;
}

bool ReadNpcWalk(wld::fld::npc::Npc* npc, Walk* walk) {
    const char* const model = GetModelOf(npc);
    Look look;
    if (model == nullptr || tools::IsLoadingMap()) {
        return false;
    }
    ReadLook(npc, model, &look);
    if (look.model.empty() || !look.isVisible) {
        return false;
    }
    TellWalk(look, walk);
    walk->isNpc = true;
    walk->scale = math::Vec3(look.values[1][0], look.values[1][1], look.values[1][2]);
    return true;
}
namespace {
int* GetClearSetting() {
    static int* const setting = portSettingsDeclare("ghost_see_through", 0, 0, 1);
    return setting;
}
}  // namespace

bool ArePlayersClear() { return *GetClearSetting() != 0; }
void SetPlayersClear(bool areClear) {
    *GetClearSetting() = areClear ? 1 : 0;
    portSettingsSave();
}

bool ShowWalker(int i, const Walk& walk, f32 opacity) {
    wld::fld::player::Player* const mario = tools::GetMario();
    Look look;
    if (i < 0 || i >= WALKER_COUNT || mario == nullptr || g_Wld == nullptr || tools::IsLoadingMap()) {
        return false;
    }
    // What isn't said is as this player's own model has it: they stand in the same map, under the same camera.
    ReadLook(mario, GetPlayerModel(), &look);
    if (look.model.empty() || walk.style >= 6) {
        return false;
    }
    look.model = walk.model;
    look.motion = walk.motion;
    look.anime = walk.anime;
    look.style = walk.style;
    look.hero = !walk.isNpc && walk.hero < PORT_PLAY_AS_COUNT ? walk.hero : 0;
    look.isFlipped = walk.isFlipped;
    look.tint = walk.tint;
    look.isVisible = true;
    look.values[0][0] = walk.place.get_x();
    look.values[0][1] = walk.place.get_y();
    look.values[0][2] = walk.place.get_z();
    look.values[2][1] = walk.turn;
    if (walk.scale.get_x() != 0.0f) {
        look.values[1][0] = walk.scale.get_x();
        look.values[1][1] = walk.scale.get_y();
        look.values[1][2] = walk.scale.get_z();
    }
    s_Walkers[i].isShown = true;
    s_Walkers[i].figure.show(look, !walk.isNpc, opacity);
    return true;
}

void HideWalker(int i) {
    if (i >= 0 && i < WALKER_COUNT && s_Walkers[i].isShown) {
        s_Walkers[i].figure.release();
        s_Walkers[i].isShown = false;
    }
}

}  // namespace online
}  // namespace pce
