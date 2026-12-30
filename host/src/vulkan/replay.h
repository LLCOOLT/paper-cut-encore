#pragma once
// Pictures between the game's own (docs/FRAME_INTERPOLATION.md). The game draws 30 a second. Each of its frames is a list of commands; here the
// list is recorded a second time with everything that moves in a buffer of ours, and run again for each picture in between with
// that buffer's numbers part of the way from the frame before. The game's code takes no part in it, and nothing the lists write
// (targets, buffers) reaches what the game's own commands see: each has a double for this.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "commands.h"
#include "memory.h"
#include "pce/gfx.h"
#include "pce/in_between.h"
#include "renderer.h"

namespace pce {
namespace vk {

// The game's heaps have no room for this: all of it is the system's memory.
template <class T>
using SystemVector = std::vector<T, gfx::SystemAllocator<T>>;
template <class K, class V>
using SystemHashMap = std::unordered_map<K, V, std::hash<K>, std::equal_to<K>, gfx::SystemAllocator<std::pair<const K, V>>>;

/** From addresses to small numbers; made anew for each frame, so it only ever grows and is cleared as a whole. */
class AddressMap {
public:
    static const uint32_t NONE = ~0u;
    void Clear() {
        std::fill(m_Slots.begin(), m_Slots.end(), Slot{0, NONE});
        m_Count = 0;
    }
    uint32_t Find(uint64_t key) const {
        if (m_Slots.empty()) {
            return NONE;
        }
        for (size_t i = Place(key);; i = (i + 1) & (m_Slots.size() - 1)) {
            if (m_Slots[i].value == NONE || m_Slots[i].key == key) {
                return m_Slots[i].value;
            }
        }
    }
    void Set(uint64_t key, uint32_t value) {
        if (m_Count * 2 >= m_Slots.size()) {
            SystemVector<Slot> old = std::move(m_Slots);
            m_Slots.assign(std::max<size_t>(old.size() * 2, 1024), Slot{0, NONE});
            m_Count = 0;
            for (const Slot& slot : old) {
                if (slot.value != NONE) {
                    Set(slot.key, slot.value);
                }
            }
        }
        size_t i = Place(key);
        while (m_Slots[i].value != NONE && m_Slots[i].key != key) {
            i = (i + 1) & (m_Slots.size() - 1);
        }
        m_Count += m_Slots[i].value == NONE;
        m_Slots[i] = {key, value};
    }

private:
    struct Slot {
        uint64_t key;
        uint32_t value;
    };
    size_t Place(uint64_t key) const { return (key * 0x9e3779b97f4a7c15ull >> 32) & (m_Slots.size() - 1); }
    SystemVector<Slot> m_Slots;
    size_t m_Count = 0;
};

class Replayer {
public:
    using Clock = std::chrono::steady_clock;

    ~Replayer();

    /** Pictures a second; 0: the game's own only. Any thread. */
    static void SetRate(float rate);
    /** The next frame gets no pictures before it. */
    static void Hold();
    static bool IsHeld();
    /** Whether the game's next frame gets pictures before it. The renderer's lock is held for all below. */
    bool IsOn();

    // --- The renderer's submission of a frame ---

    /** Records `stream` for the pictures before it. False: it is not a frame, or it can't be done. */
    bool Record(const CommandStream& stream);
    /** Into the commands of the frame itself, before all of its own: keeps what it is about to change. */
    void CopyBefore(VkCommandBuffer commands);
    void Submitted(uint64_t serial, double milliseconds);

    // --- While recording: what a command gets instead of what it names ---

    BufferPlace Locate(uint64_t address, uint64_t size, bool isWritten);
    Texture* Written(Texture* texture);

    // --- Showing ---

    /** Which picture of the swap chain the last recorded list has drawn. */
    void NotePicture(Texture* scanBuffer, const Region& crop);
    /** The game's own finished picture, and when it is due. It and the ones before it are shown from here on. */
    void Present(Texture* finished, const Region& crop, Clock::time_point due, int interval);
    void LogTally();
    /** For tests of the pace: how late the game is with a picture of its own, with this on or off. */
    void NoteOwn(Clock::time_point due);
    /** The renderer goes without: nothing is kept any more. */
    void Forget();
    /** What was released since the oldest kept recording was made must stay until this. */
    uint64_t GetHeldSerial() const { return m_HeldSerial; }
    /** Ends the thread. Without the lock. */
    void Stop();
    void Destroy();

private:
    // --- What a frame's lists read ---

    /** One range of the game's memory that commands read, with its bytes. */
    struct Piece {
        uint64_t address = 0;
        uint32_t size = 0, at = 0;     // in Snapshot::bytes
        uint32_t uses = 0;             // draws, of a camera
        int32_t before = -1;           // the same thing's in the snapshot before
        uint32_t offset = 0;           // in the recording's buffer
        gfx::BytesName name;
        int32_t scrolls = -1;          // in m_Scrolls
        int32_t layout = -1;           // in Snapshot::layouts
        uint8_t layoutBuffer = 0;
        bool isFlat = false;           // drawn with a camera without depth, whose lengths are the screen's
        int32_t order = -1;            // in Snapshot::orders
        int32_t figure = -1;           // in Snapshot::figures
    };
    struct Snapshot {
        bool isValid = false;
        SystemVector<uint8_t> bytes;
        SystemVector<Piece> pieces;
        AddressMap byAddress, byName;
        SystemVector<CmdVertexLayout> layouts;
        /** Of a list with only what is seen in it (gfx::TellOrder). */
        struct Order {
            uint32_t stride = 0, room = 0;
            SystemVector<gfx::ListPart> parts;  // or several lists (gfx::TellLists)
            SystemVector<uint32_t> things;
        };
        SystemVector<Order> orders;
        /** Of matrices that move together (gfx::TellFigure). */
        struct Figure {
            uint64_t name = 0;
            bool isWhole = false;  // a part has a new pose or was not there before: all go the same way, in the new pose
            float way[3] = {};
        };
        SystemVector<Figure> figures;
        void Clear();
    };
    struct TwinBytes {
        uint64_t other = 0;
        size_t size = 0;
        gfx::BytesKind kind = gfx::BYTES_NUMBERS;
        int32_t scrolls = -1;
    };

    /** The numbers that move, all in a row as in the buffer's first part. */
    struct Moves {
        SystemVector<float> from, to;
        SystemVector<uint32_t> isMoved;  // all ones or zero
        struct Camera {
            uint32_t word;
            float from[124], to[124];
        };
        SystemVector<Camera> cameras;
        void Clear();
    };

    /** A target's double: `now` is drawn to, `before` has what the game's own held before the frame. */
    struct Double {
        Ref<Texture> now, before;
        uint64_t frame = 0;
        bool isKept = false;
    };
    struct DoubleBuffer {
        uint64_t address = 0, size = 0;
        Buffer now, before;
        uint64_t frame = 0;
    };

    /** One eye's list, ready to run. */
    struct Recording {
        Renderer::Context* context = nullptr;
        Buffer buffer;
        VkDeviceSize movesSize = 0;
        Moves moves;
        bool isCut = true;
        uint64_t serial = 0;  // of the game's own
        uint64_t last = 0;    // of the last run
        Ref<Texture> picture;
        Region crop = {};
        int eye = 0;
    };
    struct Frame {
        Recording recordings[2];
        int count = 0;
        Ref<Texture> own;  // a copy of the game's finished picture
        Region crop = {};
        Clock::time_point at;
        uint64_t number = 0;
        bool isCut = true;
    };

    struct Scan;
    void Walk(const CommandStream& stream, Scan* scan, int depth);
    uint32_t AddPiece(Scan* scan, uint64_t address, uint64_t size);
    void NoteWrite(Scan* scan, Texture* texture, const ViewDescription& view, bool isWhole);
    void FindBefore(Snapshot* now, const Snapshot& before);
    bool Plan(const Snapshot& now, const Snapshot& before, const Snapshot& older, Recording* recording, bool* isCut);
    void PlanNumbers(const float* older, const float* before, const float* now, uint32_t words, uint32_t at, Moves* moves);
    void PlanMatrix(const float* older, const float* before, const float* now, uint32_t at, float jump, Moves* moves);
    static bool GoesOn(const float* older, const float* before, const float* now, float jump);
    void PlanFigures(Snapshot* now, const Snapshot& before, const Snapshot& older);
    void PlanList(const Snapshot& now, const Piece& piece, const Snapshot& before, const Snapshot& older, uint32_t at, Moves* moves);
    void PlanVertices(const Snapshot& now, const Piece& piece, const Snapshot& before, uint32_t at, Moves* moves);
    static void Mix(const Moves& moves, float time, float* out);
    Double* MakeDouble(Texture* texture, bool isKept);

    void Release(Recording* recording);
    void Release(Frame* frame);
    void UpdateHeld();
    /** Whether all of its buffers are still there. If not, there are no more pictures between: a list that names one ends the program. */
    bool HasBuffers(const Recording* recording);
    /** The picture at `time` of the way to `frame`. Null: not now. */
    Texture* MakePicture(Frame* frame, float time, Region* crop);
    void ShowForTest(Texture* picture, const Region& crop, uint64_t number, float time);
    void Run();
    bool IsBehind();

    Renderer& m_Renderer = Renderer::Get();
    Snapshot m_Snapshots[2][3];  // of each eye, the last three in turn
    int m_Newest[2] = {};
    Recording m_New[2];
    int m_NewCount = 0;
    uint64_t m_FrameNumber = 0;

    SystemHashMap<uint64_t, Double> m_Doubles;
    SystemVector<DoubleBuffer> m_DoubleBuffers;
    SystemVector<Texture*> m_Marked;  // those with a double in the recording that is made
    Recording* m_Current = nullptr;
    const Snapshot* m_CurrentSnapshot = nullptr;
    SystemVector<Buffer> m_FreeBuffers;
    SystemHashMap<uint64_t, int> m_ScanBuffers;  // the pictures' ids that were presented
    std::atomic<uint64_t> m_HeldSerial{~0ull};
    bool m_IsTooLarge = false;

    // The frames whose pictures are to come; the first one's own is the last that was shown.
    std::deque<Frame, gfx::SystemAllocator<Frame>> m_Frames;
    Ref<Texture> m_Own[5];
    uint64_t m_Presented = 0;
    Clock::time_point m_NextSlot;
    int m_Step = 0;
    double m_Cost = 0.002;  // seconds that making a picture takes here
    uint64_t m_LastRuns[2] = {};  // the last work of the newest picture between, and of the one before it
    double m_TestTime = 0.0, m_TestSlot = 0.0;
    int m_TestCount = 0;
    double m_Latency = 0.0;  // seconds from when the game's picture is due to when it is shown
    double m_NeededLatency[64] = {};
    // How many pictures the graphics card has been able to do, and what it couldn't.
    int m_Allowed = 8;
    double m_LateShare = 0.0, m_LateAlone = 0.0;  // the part of the game's frames that come late: lately, and without any in between
    int m_SinceAllowed = 0;
    Clock::time_point m_AllowedAt;
    double m_Pause = 1.0;

    std::thread m_Thread;
    std::condition_variable m_Changed;
    bool m_Stops = false;

    struct Tally {
        uint64_t frames = 0, between = 0, cuts = 0, left = 0, dropped = 0;
        double scan = 0, plan = 0, record = 0, run = 0, own = 0;
        uint64_t bytes = 0, moved = 0;
    } m_Tally;
};

}  // namespace vk
}  // namespace pce
