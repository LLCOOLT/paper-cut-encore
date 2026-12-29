// nn::hid's vibration: a graph of players, mixers and targets (one per motor). Update() moves every player one
// sample on and hands each motor's result to the host.

#include <math.h>
#include <string.h>

#include <algorithm>
#include <mutex>
#include <new>
#include <vector>

#include "nn/hid/hid_Vibration.h"
#include "pce/input.h"

namespace {

using nn::hid::VibrationModulation;
using nn::hid::VibrationNode;

const float REST_LOW = 160.0f;
const float REST_HIGH = 320.0f;

struct Signal {
    float lowAmplitude = 0.0f;
    float lowFrequency = REST_LOW;
    float highAmplitude = 0.0f;
    float highFrequency = REST_HIGH;
};

enum Kind { Kind_Mixer, Kind_Target, Kind_Player };

// Lives in VibrationNode::_storage.
struct NodeData {
    const VibrationNode* self;
    Kind kind;
};

struct TargetData : NodeData {
    int player = 0;
    bool isRight = false;
    bool hasDevice = false;
    Signal sent;
};

// Lives in VibrationPlayer::_storage.
struct PlayerData : NodeData {
    const uint8_t* samples = nullptr;  // 4 bytes each, in the game's file data
    uint32_t count = 0;
    uint32_t position = 0;
    uint32_t loopStart = 0;
    uint32_t loopEnd = 0;
    bool loop = false;
    bool playing = false;
    Signal now;
};
static_assert(sizeof(TargetData) <= 0x48 && sizeof(PlayerData) <= 0x48, "node storage");

struct ConnectionData {
    const VibrationNode* source = nullptr;
    const VibrationNode* destination = nullptr;
    VibrationModulation modulation = {1.0f, 1.0f, 1.0f, 1.0f};
};

struct Graph {
    std::mutex mutex;
    std::vector<NodeData*> nodes;
    std::vector<ConnectionData*> connections;
    std::function<void(const pce::input::Vibration&)> callback;
};

Graph& Get() {
    static Graph* graph = new Graph;
    return *graph;
}

void Add(NodeData* node, const VibrationNode* self, Kind kind) {
    node->self = self;
    node->kind = kind;
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().nodes.push_back(node);
}

void Remove(const VibrationNode* self) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Graph& graph = Get();
    graph.nodes.erase(std::remove_if(graph.nodes.begin(), graph.nodes.end(),
                                     [self](const NodeData* node) { return node->self == self; }),
                      graph.nodes.end());
    for (ConnectionData* connection : graph.connections) {
        if (connection->source == self || connection->destination == self) {
            connection->source = nullptr;
            connection->destination = nullptr;
        }
    }
}

// The amplitudes of the inputs add up; the frequency is their mean, weighted by amplitude.
struct Mix {
    float amplitude = 0.0f;
    float weighted = 0.0f;

    void Add(float a, float frequency) {
        a = a > 0.0f ? a : 0.0f;
        amplitude += a;
        weighted += a * frequency;
    }
    float Frequency(float rest) const { return amplitude > 0.0f ? weighted / amplitude : rest; }
};

/** What `node` puts out, with the graph locked. `depth` stops a loop of connections. */
Signal Output(const NodeData* node, int depth) {
    if (node->kind == Kind_Player) {
        return static_cast<const PlayerData*>(node)->now;
    }
    Mix low;
    Mix high;
    for (const ConnectionData* connection : Get().connections) {
        if (connection->destination != node->self || depth >= 4) {
            continue;
        }
        for (const NodeData* source : Get().nodes) {
            if (source->self == connection->source) {
                const Signal in = Output(source, depth + 1);
                const VibrationModulation& m = connection->modulation;
                low.Add(in.lowAmplitude * m.gainLow, in.lowFrequency * m.frequencyLow);
                high.Add(in.highAmplitude * m.gainHigh, in.highFrequency * m.frequencyHigh);
            }
        }
    }
    Signal out;
    out.lowAmplitude = low.amplitude;
    out.lowFrequency = low.Frequency(REST_LOW);
    out.highAmplitude = high.amplitude;
    out.highFrequency = high.Frequency(REST_HIGH);
    return out;
}

// A .bnvib sample is the low band's amplitude and frequency, then the high band's. The frequency byte is a
// logarithmic code, 32 steps to the octave from 10 Hz (as worked out publicly for HD rumble).
Signal Sample(const uint8_t* sample) {
    Signal signal;
    signal.lowAmplitude = sample[0] / 255.0f;
    signal.lowFrequency = 10.0f * exp2f(sample[1] / 32.0f);
    signal.highAmplitude = sample[2] / 255.0f;
    signal.highFrequency = 10.0f * exp2f(sample[3] / 32.0f);
    return signal;
}

void Advance(PlayerData& player) {
    player.now = Signal();
    if (!player.playing) {
        return;
    }
    if (player.loop && player.position >= player.loopEnd) {
        player.position = player.loopStart;
    }
    if (player.position >= player.count) {
        player.playing = false;
        return;
    }
    player.now = Sample(player.samples + 4 * static_cast<size_t>(player.position++));
}

uint32_t Read32(const uint8_t* bytes) {
    return bytes[0] | bytes[1] << 8 | bytes[2] << 16 | static_cast<uint32_t>(bytes[3]) << 24;
}

}  // namespace

namespace pce {
namespace input {

void SetVibrationCallback(std::function<void(const Vibration&)> callback) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().callback = std::move(callback);
}

}  // namespace input
}  // namespace pce

namespace nn {
namespace hid {

// 200 samples a second, the rate of the .bnvib files.
const TimeSpan VibrationNode::DefaultVibrationSampleInterval = {5000000};

// A handle is the player, then the side.
int GetVibrationDeviceHandles(VibrationDeviceHandle* handles, int count, const NpadIdType& npadId, NpadStyleSet) {
    const uint32_t player = npadId == NpadId_Handheld ? 0 : npadId;
    const int made = count < 2 ? (count < 0 ? 0 : count) : 2;
    for (int i = 0; i < made; i++) {
        handles[i]._storage = player << 8 | (i == 0 ? VibrationDevicePosition_Left : VibrationDevicePosition_Right);
    }
    return made;
}

void InitializeVibrationDevice(const VibrationDeviceHandle&) {}

void GetVibrationDeviceInfo(VibrationDeviceInfo* info, const VibrationDeviceHandle& handle) {
    info->deviceType = 1;  // a linear resonant actuator
    info->position = handle._storage & 0xff;
}

void VibrationNode::Update() {
    std::vector<pce::input::Vibration> changed;
    std::function<void(const pce::input::Vibration&)> callback;
    {
        std::lock_guard<std::mutex> lock(Get().mutex);
        for (NodeData* node : Get().nodes) {
            if (node->kind == Kind_Player) {
                Advance(*static_cast<PlayerData*>(node));
            }
        }
        for (NodeData* node : Get().nodes) {
            if (node->kind != Kind_Target || !static_cast<TargetData*>(node)->hasDevice) {
                continue;
            }
            TargetData& target = *static_cast<TargetData*>(node);
            Signal signal = Output(node, 0);
            signal.lowAmplitude = std::min(signal.lowAmplitude, 1.0f);
            signal.highAmplitude = std::min(signal.highAmplitude, 1.0f);
            if (memcmp(&signal, &target.sent, sizeof(signal)) != 0) {
                target.sent = signal;
                changed.push_back({target.player, target.isRight, signal.lowAmplitude, signal.lowFrequency,
                                   signal.highAmplitude, signal.highFrequency});
            }
        }
        callback = Get().callback;
    }
    // Outside the lock, so that the host may call back in.
    for (const pce::input::Vibration& vibration : changed) {
        if (callback) {
            callback(vibration);
        }
    }
}

void VibrationNode::SetModulationTo(const VibrationNode* destination, const VibrationModulation& modulation) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    for (ConnectionData* connection : Get().connections) {
        if (connection->source == this && connection->destination == destination) {
            connection->modulation = modulation;
        }
    }
}

VibrationMixer::VibrationMixer() { Add(new (_storage) NodeData, this, Kind_Mixer); }
VibrationMixer::~VibrationMixer() { Remove(this); }

VibrationTarget::VibrationTarget() { Add(new (_storage) TargetData, this, Kind_Target); }
VibrationTarget::~VibrationTarget() { Remove(this); }

void VibrationTarget::SetVibrationDeviceHandle(const VibrationDeviceHandle& handle) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    TargetData& target = *std::launder(reinterpret_cast<TargetData*>(_storage));
    target.player = static_cast<int>(handle._storage >> 8);
    target.isRight = (handle._storage & 0xff) == VibrationDevicePosition_Right;
    target.hasDevice = true;
    target.sent = Signal();
}

#define PLAYER (*std::launder(reinterpret_cast<PlayerData*>(_storage)))

VibrationPlayer::VibrationPlayer() { Add(new (_storage) PlayerData, this, Kind_Player); }
VibrationPlayer::~VibrationPlayer() { Remove(this); }

// A .bnvib file: the size of what follows before the data's size (4, 12 or 16), the format (3) and the sample rate,
// then the loop's start and end and the pause between loops as far as that size goes; the data's size and data.
void VibrationPlayer::Load(const void* data, size_t size) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    PlayerData& player = PLAYER;
    player.samples = nullptr;
    player.count = 0;
    player.position = 0;
    player.playing = false;
    player.now = Signal();
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    if (bytes == nullptr || size < 12) {
        return;
    }
    const uint32_t meta = Read32(bytes);
    if ((meta != 4 && meta != 12 && meta != 16) || size < meta + 8 || (bytes[4] | bytes[5] << 8) != 3) {
        return;
    }
    const uint32_t length = Read32(bytes + 4 + meta);
    player.samples = bytes + meta + 8;
    player.count = static_cast<uint32_t>(std::min<size_t>(length, size - meta - 8) / 4);
    player.loopStart = 0;
    player.loopEnd = player.count;
    if (meta >= 12) {
        const uint32_t start = Read32(bytes + 8);
        const uint32_t end = Read32(bytes + 12);
        if (start < end && end <= player.count) {
            player.loopStart = start;
            player.loopEnd = end;
        }
    }
}

void VibrationPlayer::Play() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    // A player that ran to its end starts over.
    if (PLAYER.position >= PLAYER.count) {
        PLAYER.position = 0;
    }
    PLAYER.playing = PLAYER.count != 0;
}

void VibrationPlayer::Stop() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    PLAYER.playing = false;
    PLAYER.now = Signal();
}

bool VibrationPlayer::IsPlaying() const {
    std::lock_guard<std::mutex> lock(Get().mutex);
    return std::launder(reinterpret_cast<const PlayerData*>(_storage))->playing;
}

void VibrationPlayer::SetLoop(bool loop) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    PLAYER.loop = loop;
}

void VibrationPlayer::SetCurrentPosition(int position) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    PLAYER.position = position < 0 ? 0 : static_cast<uint32_t>(position);
}

// Its constructor is not imported: the game never makes one that would hold anything.
VibrationWriter::~VibrationWriter() {}

VibrationNodeConnection::VibrationNodeConnection() {
    static_assert(sizeof(ConnectionData) <= sizeof(_storage), "connection storage");
    ConnectionData* data = new (_storage) ConnectionData;
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().connections.push_back(data);
}

VibrationNodeConnection::~VibrationNodeConnection() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    std::vector<ConnectionData*>& all = Get().connections;
    all.erase(std::remove(all.begin(), all.end(), reinterpret_cast<ConnectionData*>(_storage)), all.end());
}

void VibrationNodeConnection::Connect(VibrationNode* source, VibrationNode* destination) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    ConnectionData& data = *std::launder(reinterpret_cast<ConnectionData*>(_storage));
    data.source = source;
    data.destination = destination;
    data.modulation = {1.0f, 1.0f, 1.0f, 1.0f};
}

void VibrationNodeConnection::Disconnect() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    ConnectionData& data = *std::launder(reinterpret_cast<ConnectionData*>(_storage));
    data.source = nullptr;
    data.destination = nullptr;
}

void VibrationNodeConnection::SetModulation(const VibrationModulation& modulation) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    std::launder(reinterpret_cast<ConnectionData*>(_storage))->modulation = modulation;
}

}  // namespace hid
}  // namespace nn
