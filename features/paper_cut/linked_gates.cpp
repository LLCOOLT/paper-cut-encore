// What the Pixls find in the rooms (Paper Cut's pixl_gates_pc.c): stakes for Thudley, blocks for Cudge, rocks for Boomer, small doors
// for Dottie, narrow gaps for Slim. The places and the rewards are in each Pixl's own table. They are there only while their Pixl is
// with Mario, so that a room without her is as it always was, and nothing that the story needs is in them. Each opens once in a file;
// what was in it and wasn't taken lies there again when he comes back.
#include "disc_files.h"
#include "linked_gates.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "encore/linked_field.h"
#include "field_numbers.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "global/c_collision_scene.h"
#include "linked_figure.h"
#include "linked_time.h"
#include "linked_members.h"
#include "linked_paper.h"
#include "mode_kit/kit.h"
#include "port/pixl.h"
#include "port/spm.h"
#include "pouch/pouch.h"
#include "script/game.h"
#include "story_events/story_events.h"
#include "wld/base/model.h"
#include "wld/cam/manager.h"
#include "wld/chr/chr.h"
#include "wld/fld/constants.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace linked {
namespace {

using namespace pce;
using math::Vec3;
using wld::fld::player::Player;

// A unit of the GameCube version is a tenth of one here, and Mario is 21.8 of its lengths high and 4 of a character's here.
const f32 UNIT = 0.1f, LENGTH = 4.0f / 21.8f;
const f32 MARIO_WIDTH = 1.2f;
const char COIN[] = "ITEM_USE_COIN";
const int OUT = 8, TAKEN = 16;  // beside a gate's own bit: its reward has come out, and he has it

struct Gate {
    const PixlGate* gate = nullptr;
    Vec3 at;
    std::string model;
    f32 size = 1.0f;
    StandIn paper{false};
    Figure* figure = nullptr;
    int anim = -1;
    f32 frame = 0.0f;
    bool isOpening = false, isGone = false;
    bool hasLain = false;  // his reward, since Mario came into the room
};
struct Room {
    std::string map;
    int pixl = 0;
    std::vector<std::unique_ptr<Gate>> gates;
    int calm = 0;
};
Room& GetRoom() {
    static Room& s_Room = *new Room;  // (never deleted: the game may be gone first)
    return s_Room;
}

std::string GetKey(int pixl) { return "gates" + std::to_string(pixl); }
bool HasBit(int pixl, int bit) { return (GetKept(GetKey(pixl)) >> bit & 1) != 0; }
void SetBit(int pixl, int bit) { Keep(GetKey(pixl), GetKept(GetKey(pixl)) | 1 << bit); }

int GetPixlBeside(const Player* mario) {
    const wld::fld::party::Party* const party = mario->m_Party;
    return party != nullptr && party->m_PartyMemberType > 0 && party->m_PartyMemberType < pouch::PARTY_COUNT ? GetWornPixl(party->m_PartyMemberType) : 0;
}

std::string GetRewardName(int pixl, int bit) { return "pce_pixl_gate_" + std::to_string(pixl) + "_" + std::to_string(bit); }

void PutOut(const char* id, const char* name, const Vec3& at) {
    wld::fld::item::SetupParam param;
    param.name = name;
    param.itemId = id;
    param.pos = at + Vec3(0.0f, 1.0f, 0.0f);
    wld::fld::g_Manager->m_ItemManager->entry(&param);
}

void GiveReward(int pixl, const PixlGate& gate, const Vec3& at) {
    if (gate.reward == 0 || HasBit(pixl, gate.bit + TAKEN)) {
        return;
    }
    const char* const item = gate.reward > 0 ? field::GetItemName(gate.reward) : nullptr;
    if (item != nullptr) {
        PutOut(item, GetRewardName(pixl, gate.bit).c_str(), at);
        SetBit(pixl, gate.bit + OUT);
    } else {
        const int coins = gate.reward < 0 ? std::min<int>(-gate.reward, 20) : 10;
        for (int i = 0; i < coins; i++) {
            PutOut(COIN, ("pce_pixl_coin_" + std::to_string(i)).c_str(), at);
        }
        SetBit(pixl, gate.bit + TAKEN);
    }
    fprintf(stderr, "[gates] %s's %d gives %s\n", portSpmPixlName(pixl), gate.bit, item != nullptr ? item : "coins");
}

void Open(Gate& one) {
    Room& room = GetRoom();
    const PixlGate& gate = *one.gate;
    SetBit(room.pixl, gate.bit);
    fprintf(stderr, "[gates] %s's %d in %s is open\n", portSpmPixlName(room.pixl), gate.bit, gate.map);
    one.anim = one.figure != nullptr && gate.solvedAnim != nullptr ? one.figure->FindAnim(gate.solvedAnim) : -1;
    one.frame = 0.0f;
    one.isOpening = one.anim >= 0;
    one.isGone = !one.isOpening && gate.keepSolved == 0;
    const Player* const mario = features::GetPlayer();
    // What Thoreau has fetched lies before Mario, not where it stood.
    const bool isFetched = gate.kind == PIXL_GATE_GRAB && mario != nullptr && hypotf(one.at.get_x() - mario->m_Position.get_x(), one.at.get_z() - mario->m_Position.get_z()) > 4.0f;
    if (isFetched) {
        const Vec3 way = one.at - mario->m_Position;
        const f32 length = hypotf(way.get_x(), way.get_z());
        GiveReward(room.pixl, gate, mario->m_Position + Vec3(way.get_x() / length * 3.5f, 0.0f, way.get_z() / length * 3.5f));
        return;
    }
    GiveReward(room.pixl, gate, one.at);
}

/** The rooms are built a little differently from the GameCube version's. */
void PutOnGround(Vec3* at) {
    CollisionSegment segment(*at + Vec3(0.0f, 4.0f, 0.0f), *at - Vec3(0.0f, 6.0f, 0.0f));
    CollisionResult result;
    if (g_CollisionScene != nullptr && g_CollisionScene->checkSegment(&result, segment, nullptr, wld::fld::COL_FLAG_IGNORE_PLAYER_MASK)) {
        at->set_y(result.m_Hit.m_Pos.get_y());
    }
}

/** Where this game has something else standing, or no floor. */
const struct Moved {
    const char* map;
    int kind;
    f32 x, y, z;
} MOVED[] = {
    {"gor_03", PIXL_GATE_SMALL, 0.0f, 0.0f, 5.0f},      // crates
    {"pik_01", PIXL_GATE_HAZARD, 0.0f, 0.0f, 7.5f},     // the fountain's bowl
    {"jin_00", PIXL_GATE_SONG, 0.0f, -20.0f, -4.0f},    // the gallery isn't there
    {"las_01", PIXL_GATE_SONG, -9.0f, 0.0f, 0.0f},      // beside the stairs
    {"tou_12", PIXL_GATE_SMASH, -17.5f, 0.0f, -7.0f},   // the big yellow block
    {"muj_04", PIXL_GATE_HAZARD, -31.0f, 0.0f, 27.5f},  // deep water: the ledge before it
    {"las_24", PIXL_GATE_SMASH, 2.5f, 0.0f, 0.0f},      // the stone block is wider
    {"aji_12", PIXL_GATE_HINT, 53.0f, 0.0f, -2.0f},     // the floor that throws Mario back: the landing by the door
};

/** The GameCube version's two rooms beside the pipes are one with them in this game: beside the same big blocks. */
const struct Merged {
    const char* map;
    const char* room;
    Vec3 at;
} MERGED[] = {
    {"tik_16", "tik_22", Vec3(-1.0f, 0.0f, -51.0f)},
    {"tik_17", "tik_22", Vec3(-27.0f, 0.0f, -51.0f)},
};

const Merged* FindMerged(const char* map) {
    for (const Merged& merged : MERGED) {
        if (map != nullptr && strcmp(merged.map, map) == 0) {
            return &merged;
        }
    }
    return nullptr;
}

void Fill(const Player* mario, int pixl) {
    Room& room = GetRoom();
    room.gates.clear();
    room.map = pouch::g_PouchData->mapName.c_str();
    room.pixl = pixl;
    room.calm = 0;
    const PixlDef* const def = pixl != 0 ? pixlDef(pixl) : nullptr;
    const int story = story_events::GetHere();
    for (int i = 0; def != nullptr && i < def->gateCount; i++) {
        const PixlGate& gate = def->gates[i];
        const Merged* const merged = FindMerged(gate.map);
        if (gate.map == nullptr || room.map != (merged != nullptr ? merged->room : gate.map) || (gate.storyMin >= 0 && story < gate.storyMin) || (gate.storyMax >= 0 && story > gate.storyMax)) {
            continue;
        }
        auto one = std::make_unique<Gate>();
        one->gate = &gate;
        one->at = merged != nullptr ? merged->at : modes::ToRoom(gate.map, gate.x, gate.y, gate.z);
        for (const Moved& moved : MOVED) {
            if (gate.kind == moved.kind && room.map == moved.map) {
                one->at = one->at + Vec3(moved.x, moved.y, moved.z);
            }
        }
        if (gate.kind != PIXL_GATE_HINT && gate.kind != PIXL_GATE_GRAB && gate.kind != PIXL_GATE_HAZARD && gate.kind != PIXL_GATE_FLIP) {
            PutOnGround(&one->at);
        }
        one->size = gate.scale > 0.0f ? gate.scale : 1.0f;
        one->isGone = HasBit(pixl, gate.bit) && gate.keepSolved == 0;
        one->model = gate.model != nullptr ? gate.model : "";
        // Pipes and dressed doors are from the GameCube disc's own rooms: without it a pipe of Super Paper Mario stands there.
        if (HasDisc() && one->model.compare(0, 5, "ttyd:") == 0 && HasDiscFile("a/" + one->model.substr(5))) {
            one->figure = &Figure::GetDisc(one->model.substr(5));
        } else if (HasDisc() && one->model.find('@') != std::string::npos) {
            one->figure = &Figure::GetSpm(one->model);
        } else if (one->model.compare(0, 5, "ttyd:") == 0 || one->model.find('@') != std::string::npos) {
            one->model = "n_dokan";
            one->size = 0.35f;
        }
        fprintf(stderr, "[gates] %s's %d (%s) at %.1f %.1f %.1f%s\n", portSpmPixlName(pixl), gate.bit, one->model.c_str(), one->at.get_x(), one->at.get_y(),
                one->at.get_z(), HasBit(pixl, gate.bit) ? ", open" : "");
        room.gates.push_back(std::move(one));
    }
}

bool IsClosed(const Gate& one) { return !HasBit(GetRoom().pixl, one.gate->bit); }

/** How far apart they are along the ground; a great length when their heights don't meet. */
f32 GetDistance(const Gate& one, const Vec3& at, f32 reach) {
    const f32 height = (one.gate->h > 0.0f ? one.gate->h : 60.0f) * UNIT;
    if (at.get_y() + reach < one.at.get_y() || at.get_y() - reach > one.at.get_y() + height) {
        return 1000.0f;
    }
    return hypotf(at.get_x() - one.at.get_x(), at.get_z() - one.at.get_z());
}

/** In what state Mario goes through it. */
bool GoesThrough(int kind) {
    switch (kind) {
        case PIXL_GATE_THIN: return pce_IsThin();
        case PIXL_GATE_SMALL: return pce_IsSmall();
        case PIXL_GATE_HAZARD: return pce_GetRide() == PIXL_CARRIE;
        default: return false;
    }
}

void Keep(Player* mario, const Gate& one) {
    if (one.gate->block == 0 || GoesThrough(one.gate->kind) || (!IsClosed(one) && one.gate->kind != PIXL_GATE_SMALL && one.gate->kind != PIXL_GATE_THIN)) {
        return;
    }
    const f32 width = one.gate->r * UNIT + MARIO_WIDTH, away = GetDistance(one, mario->m_Position, 0.0f);
    if (away >= width) {
        return;
    }
    const f32 part = away > 0.001f ? width / away : 0.0f;
    mario->m_Position.set_x(away > 0.001f ? one.at.get_x() + (mario->m_Position.get_x() - one.at.get_x()) * part : one.at.get_x() + width);
    mario->m_Position.set_z(one.at.get_z() + (mario->m_Position.get_z() - one.at.get_z()) * part);
}

features::EachFrame s_Frame([] {
    Player* const mario = features::GetPlayer();
    Room& room = GetRoom();
    if (mario == nullptr || !features::IsInGame() || wld::fld::g_Manager->isBattle()) {
        return;
    }
    const int pixl = HasPixls() && !features::IsModeOn() ? GetPixlBeside(mario) : 0;
    if (room.map != pouch::g_PouchData->mapName.c_str() || room.pixl != pixl) {
        Fill(mario, pixl);
    }
    if (room.gates.empty() || !features::IsFieldFree()) {
        room.calm = 0;
        return;
    }
    for (const auto& one : room.gates) {
        Keep(mario, *one);
        // Those that are open to a state of his own open as he comes.
        const int kind = one->gate->kind;
        if (IsClosed(*one) && GoesThrough(kind) && GetDistance(*one, mario->m_Position, 2.0f) < one->gate->r * UNIT + 1.8f &&
            (kind == PIXL_GATE_SMALL || kind == PIXL_GATE_THIN || !mario->isOnGround())) {
            Open(*one);
        }
    }
    // A reward that lay there and is gone was taken. One that Mario left behind lies there again when he comes back.
    room.calm = std::min(room.calm + 1, 60);
    for (const auto& one : room.gates) {
        const PixlGate& gate = *one->gate;
        if (gate.reward <= 0 || !HasBit(pixl, gate.bit + OUT) || HasBit(pixl, gate.bit + TAKEN)) {
            continue;
        }
        if (wld::fld::item::GetHandle(GetRewardName(pixl, gate.bit).c_str(), wld::fld::item::ItemHandle()).get() != nullptr) {
            one->hasLain = true;
        } else if (one->hasLain) {
            SetBit(pixl, gate.bit + TAKEN);
        } else if (room.calm >= 60) {
            room.calm = 0;
            GiveReward(pixl, gate, one->at);
        }
    }
});

void Show() {
    const Player* const mario = features::GetPlayer();
    wld::base::Model* const model = mario != nullptr ? mario->m_ModelLoads.m_Model.get() : nullptr;
    Room& room = GetRoom();
    if (room.gates.empty()) {
        return;
    }
    const bool isHere = model != nullptr && features::IsInGame() && !wld::fld::g_Manager->isBattle();
    f32 unit = 1.0f;
    if (isHere) {
        model->getSrt().update();
        float m[4][4];
        memcpy(m, &model->getSrt().m_WorldMatrix._m, sizeof(m));
        unit = sqrtf(m[2][0] * m[2][0] + m[2][1] * m[2][1] + m[2][2] * m[2][2]);  // (its depth: Dottie and Slim leave that)
    }
    for (const auto& one : room.gates) {
        const PixlGate& gate = *one->gate;
        if (!isHere || one->isGone || one->model.empty()) {
            one->paper.Stand(nullptr, nullptr, one->at, 1.0f);
            continue;
        }
        if (one->figure == nullptr) {
            one->figure = &Figure::GetSpm(one->model);
        }
        if (!one->figure->IsReady()) {
            continue;
        }
        if (one->anim < 0) {
            const char* const name = !IsClosed(*one) && gate.solvedAnim != nullptr ? gate.solvedAnim : gate.idle;
            one->anim = name != nullptr ? std::max(one->figure->FindAnim(name), 0) : 0;
            one->frame = IsClosed(*one) ? 0.0f : 10000.0f;
            // The models have all sorts of sizes; the place that it takes on the ground says how big it is meant to be.
            if (const auto whole = one->figure->GetPicture(one->anim, 0.0f, View())) {
                const f32 wide = std::max(whole->right - whole->left, whole->top - whole->bottom);
                const f32 wanted = 0.8f * UNIT * std::min(gate.h > 0.0f ? gate.h : 60.0f, 2.0f * gate.r);
                one->size = wide > 0.0f ? wanted / wide : one->size;
            }
        }
        const f32 length = one->figure->GetLength(one->anim);
        one->frame += GetTimeStep();
        if (one->frame >= length) {
            if (one->isOpening) {
                one->isOpening = false;
                one->isGone = gate.keepSolved == 0;
            }
            one->frame = IsClosed(*one) && length > 0.0f ? fmodf(one->frame, length) : std::max(length - 1.0f, 0.0f);
        }
        View view;
        view.size = one->size;
        one->paper.Stand(model, one->figure->GetPicture(one->anim, one->frame, view), one->at, unit);
    }
}
AfterWorld s_Shown(Show);

}  // namespace

bool FindGate(int kind, const Vec3& at, f32 reach, Vec3* place) {
    f32 best = 1000.0f;
    for (const auto& one : GetRoom().gates) {
        const f32 away = GetDistance(*one, at, reach);
        if (one->gate->kind == kind && IsClosed(*one) && away < reach + one->gate->r * UNIT && away < best) {
            best = away;
            *place = one->at + Vec3(0.0f, (one->gate->h > 0.0f ? one->gate->h : 60.0f) * UNIT * 0.5f, 0.0f);
        }
    }
    return best < 1000.0f;
}

namespace {
/** Cudge breaks no more than Mario's hammer would let him: his yellow blocks want the Super Hammer, the grey ones the Ultra Hammer. */
bool IsTooHard(const PixlGate& gate) {
    const int needed = gate.model != nullptr && strstr(gate.model, "lv2") != nullptr ? 3 : 2;
    return gate.kind == PIXL_GATE_SMASH && pouch::g_PouchData->hammerLv < needed;
}
}  // namespace

int OpenGates(int kind, const Vec3& at, f32 reach) {
    int opened = 0;
    for (const auto& one : GetRoom().gates) {
        if (one->gate->kind == kind && IsClosed(*one) && GetDistance(*one, at, reach) < reach + one->gate->r * UNIT) {
            if (IsTooHard(*one->gate)) {
                fprintf(stderr, "[friend] too hard for this hammer: %s\n", one->gate->model);
                if (Player* const mario = features::GetPlayer()) {
                    mario->playSE("SE_MAR_Hammer_Hit_Brick4", 1.0f, 0.0f);
                }
                continue;
            }
            Open(*one);
            opened++;
        }
    }
    return opened;
}

}  // namespace linked
