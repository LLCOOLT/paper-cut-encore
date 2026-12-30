// Pictures between the game's own: what moves, the second recording of a frame's commands, and its runs. The thread that shows them
// and the pace are in replay_show.cpp.

#include "replay.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "finish.h"
#include "state_bits.h"

namespace pce {
namespace vk {

namespace {

const uint32_t ALIGNMENT = 256;               // of a uniform buffer on every graphics card
const uint32_t LARGEST_UNIFORM = 0x10000;     // a larger range is read where it is
const uint32_t LARGEST_LIST = 0x200000;
// What moves further than this in a frame of the game was put there and did not go there (the game's units; Mario is 4 high).
const float MODEL_JUMP = 15.0f, CAMERA_JUMP = 40.0f;
const float MODEL_DASH = 2.5f;                 // ..and further than this only if it did much the same in the frame before
const float FLAT_JUMP = 700.0f;                // of 1920 across the screen: a menu comes in from its edge in three or four frames
const float CAMERA_TURN = 0.94f;              // the cosine of the largest turn, 20 degrees
const uint32_t CAMERA_BYTES = 0x1f0;

template <class T>
const T& Read(const uint64_t* record) {
    return *reinterpret_cast<const T*>(record);
}

double Since(Replayer::Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Replayer::Clock::now() - start).count();
}

/** What sdk/include/pce/in_between.h was told. */
struct Known {
    struct Twin {
        uint64_t other;
        size_t size;
        gfx::BytesKind kind;
        std::vector<uint16_t, gfx::SystemAllocator<uint16_t>> scrolls;
        uint64_t figure = 0, thing = 0;
        uint32_t stride = 0, room = 0;  // of a list with only what is seen in it, whose elements are these things
        std::vector<gfx::ListPart, gfx::SystemAllocator<gfx::ListPart>> parts;  // ..or of several
        std::vector<uint32_t, gfx::SystemAllocator<uint32_t>> things;
    };
    std::mutex mutex;
    std::map<uint64_t, Twin, std::less<uint64_t>, gfx::SystemAllocator<std::pair<const uint64_t, Twin>>> twins;
    SystemHashMap<uint64_t, std::pair<uint32_t, gfx::BytesName>> names;
    std::atomic<bool> wantsNames{false};

    /** The twin that has `address` in it, and how far. */
    const Twin* Find(uint64_t address, uint64_t* into) const {
        auto it = twins.upper_bound(address);
        if (it == twins.begin()) {
            return nullptr;
        }
        --it;
        *into = address - it->first;
        return *into < it->second.size ? &it->second : nullptr;
    }
};
Known& GetKnown() {
    static Known* s_Known = new Known;
    return *s_Known;
}

/** The handles of textures that the game was given (gfx::TellHandle). */
class Handles {
public:
    void Add(uint32_t handle) {
        for (uint32_t i = 0; handle != 0 && i < 64; i++) {
            std::atomic<uint32_t>& place = m_Places[(Start(handle) + i) % SIZE];
            uint32_t was = place.load(std::memory_order_relaxed);
            if (was == handle || (was == 0 && place.compare_exchange_strong(was, handle)) || was == handle) {
                return;
            }
        }
    }
    bool Has(uint32_t handle) const {
        for (uint32_t i = 0; handle != 0 && i < 64; i++) {
            const uint32_t was = m_Places[(Start(handle) + i) % SIZE].load(std::memory_order_relaxed);
            if (was == handle || was == 0) {
                return was == handle;
            }
        }
        return false;
    }

private:
    static const uint32_t SIZE = 0x20000;
    static uint32_t Start(uint32_t handle) { return handle * 0x9e3779b1u >> 15; }
    std::atomic<uint32_t> m_Places[SIZE] = {};
};
Handles s_Handles;

/** A number that can be part of the way to another one: not a small integer, a handle or packed colours. */
bool IsNumber(float v) {
    const float size = fabsf(v);
    return v == 0.0f || (size > 1.0e-12f && size < 1.0e12f);
}

// --- Matrices as the shaders have them: rows, for column vectors ---

void Multiply(const float* a, const float* b, float* out) {
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            out[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + a[r * 4 + 3] * b[12 + c];
        }
    }
}
bool Invert(const float* m, float* out) {
    double a[4][8];
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            a[r][c] = m[r * 4 + c];
            a[r][4 + c] = r == c;
        }
    }
    for (int c = 0; c < 4; c++) {
        int best = c;
        for (int r = c + 1; r < 4; r++) {
            best = fabs(a[r][c]) > fabs(a[best][c]) ? r : best;
        }
        if (fabs(a[best][c]) < 1.0e-14) {
            return false;
        }
        for (int k = 0; k < 8; k++) {
            std::swap(a[c][k], a[best][k]);
        }
        const double scale = 1.0 / a[c][c];
        for (int k = 0; k < 8; k++) {
            a[c][k] *= scale;
        }
        for (int r = 0; r < 4; r++) {
            const double factor = a[r][c];
            for (int k = 0; r != c && k < 8; k++) {
                a[r][k] -= factor * a[c][k];
            }
        }
    }
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            out[r * 4 + c] = static_cast<float>(a[r][4 + c]);
        }
    }
    return true;
}

// The words of gfx::Camera::Uniform (game/include/gfx/camera.h).
enum { VIEW = 0, INV_VIEW = 12, SHAKE_VIEW = 24, PROJ = 36, INV_PROJ = 52, VIEW_PROJ = 68, INV_VIEW_PROJ = 84, PREV_VIEW_PROJ = 100, EYE = 116 };

bool IsTurnOnly(const float* view) {
    for (int a = 0; a < 3; a++) {
        for (int b = a; b < 3; b++) {
            const float dot = view[a * 4] * view[b * 4] + view[a * 4 + 1] * view[b * 4 + 1] + view[a * 4 + 2] * view[b * 4 + 2];
            if (fabsf(dot - (a == b ? 1.0f : 0.0f)) > 1.0e-3f) {
                return false;
            }
        }
    }
    return true;
}
void EyeOf(const float* view, float* eye) {
    for (int c = 0; c < 3; c++) {
        eye[c] = -(view[c] * view[3] + view[4 + c] * view[7] + view[8 + c] * view[11]);
    }
}
void MixView(const float* from, const float* to, float time, float* out) {
    for (int i = 0; i < 12; i++) {
        out[i] = from[i] + (to[i] - from[i]) * time;
    }
    if (!IsTurnOnly(from) || !IsTurnOnly(to)) {
        return;
    }
    // The axes at right angles again, and the eye on the straight way between both.
    float* rows[3] = {out, out + 4, out + 8};
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < r; k++) {
            const float dot = rows[r][0] * rows[k][0] + rows[r][1] * rows[k][1] + rows[r][2] * rows[k][2];
            for (int c = 0; c < 3; c++) {
                rows[r][c] -= dot * rows[k][c];
            }
        }
        const float length = sqrtf(rows[r][0] * rows[r][0] + rows[r][1] * rows[r][1] + rows[r][2] * rows[r][2]);
        for (int c = 0; c < 3; c++) {
            rows[r][c] /= std::max(length, 1.0e-6f);
        }
    }
    float a[3], b[3];
    EyeOf(from, a);
    EyeOf(to, b);
    for (int r = 0; r < 3; r++) {
        float sum = 0.0f;
        for (int c = 0; c < 3; c++) {
            sum += rows[r][c] * (a[c] + (b[c] - a[c]) * time);
        }
        rows[r][3] = -sum;
    }
}
void MixCamera(const float* from, const float* to, float time, float* out) {
    for (uint32_t i = 0; i < CAMERA_BYTES / 4; i++) {
        out[i] = from[i] + (to[i] - from[i]) * time;
    }
    MixView(from + VIEW, to + VIEW, time, out + VIEW);
    MixView(from + SHAKE_VIEW, to + SHAKE_VIEW, time, out + SHAKE_VIEW);
    float view[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}, viewProj[16], inverse[16];
    memcpy(view, out + VIEW, 12 * sizeof(float));
    Multiply(out + PROJ, view, viewProj);
    if (!Invert(view, inverse)) {
        return;
    }
    memcpy(out + INV_VIEW, inverse, 12 * sizeof(float));
    for (int i = 0; i < 3; i++) {
        out[EYE + i] = inverse[i * 4 + 3];
    }
    memcpy(out + VIEW_PROJ, viewProj, sizeof(viewProj));
    if (Invert(viewProj, inverse)) {
        memcpy(out + INV_VIEW_PROJ, inverse, sizeof(inverse));
    }
    if (Invert(out + PROJ, inverse)) {
        memcpy(out + INV_PROJ, inverse, sizeof(inverse));
    }
}
bool IsPerspective(const float* camera) { return fabsf(camera[PROJ + 15]) < 0.5f; }

/** Whether the camera is somewhere else instead of having gone on. */
bool IsCameraCut(const float* from, const float* to) {
    float a[3], b[3], length = 0.0f;
    EyeOf(from, a);
    EyeOf(to, b);
    for (int c = 0; c < 3; c++) {
        length += (b[c] - a[c]) * (b[c] - a[c]);
    }
    if (length > CAMERA_JUMP * CAMERA_JUMP) {
        return true;
    }
    for (int r = 0; r < 3; r++) {
        if (from[r * 4] * to[r * 4] + from[r * 4 + 1] * to[r * 4 + 1] + from[r * 4 + 2] * to[r * 4 + 2] < CAMERA_TURN) {
            return true;
        }
    }
    const float zoom = to[PROJ + 5] / (from[PROJ + 5] != 0.0f ? from[PROJ + 5] : 1.0f);
    return zoom < 0.7f || zoom > 1.4f;
}

uint64_t HashOf(const uint8_t* bytes, uint32_t size) {
    uint64_t h = 0x9e3779b97f4a7c15ull;
    for (uint32_t i = 0; i < size; i += 4) {
        uint32_t word = 0;
        memcpy(&word, bytes + i, std::min<uint32_t>(4, size - i));
        h = (h ^ word) * 0xff51afd7ed558ccdull;
        h ^= h >> 32;
    }
    return h;
}

/** How many floats an attribute is; 0 when it is something else. */
uint32_t FloatsOf(uint32_t format) {
    switch (FindVertexFormat(format)) {
    case VK_FORMAT_R32_SFLOAT: return 1;
    case VK_FORMAT_R32G32_SFLOAT: return 2;
    case VK_FORMAT_R32G32B32_SFLOAT: return 3;
    case VK_FORMAT_R32G32B32A32_SFLOAT: return 4;
    default: return 0;
    }
}

}  // namespace

// --- What a frame's lists read and write ---

void Replayer::Snapshot::Clear() {
    isValid = false;
    bytes.clear();
    pieces.clear();
    byAddress.Clear();
    byName.Clear();
    layouts.clear();
    orders.clear();
    figures.clear();
}

void Replayer::Moves::Clear() {
    from.clear();
    to.clear();
    isMoved.clear();
    cameras.clear();
}

struct Replayer::Scan {
    Renderer::State state;
    Snapshot* now = nullptr;
    std::unique_lock<std::mutex> known;
    /** The first use of a target in the frame, for each of its levels and layers. */
    struct Use {
        Texture* texture;
        uint32_t whole = 0;       // how many were drawn over as a whole first
        bool isPartly = false;    // one was not
        SystemVector<uint32_t> seen;
    };
    SystemHashMap<uint64_t, uint32_t> useOf;
    SystemVector<Use> uses;
    SystemVector<uint64_t> bound;         // a bit for each texture slot that was bound so far
    AddressMap still;                     // vertices that nobody writes
    int32_t uniforms[2][16];              // the pieces bound to the vertex and the pixel stage
    uint32_t newUniforms[2] = {};         // not drawn with yet
    bool isFlat = false, isNewFlat = false;
    uint32_t newColors = 0;               // targets nothing was drawn to yet since they were set
    bool isNewDepth = false;
    int32_t camera = -1;
    int32_t layout = -1;
    bool isNewLayout = true;
    uint32_t newVertices = 0;
    uint32_t looks = 0;
    bool isFrame = false;
};

uint32_t Replayer::AddPiece(Scan* scan, uint64_t address, uint64_t size) {
    Snapshot& now = *scan->now;
    const uint32_t known = now.byAddress.Find(address);
    if (known != AddressMap::NONE && now.pieces[known].size >= size) {
        return known;
    }
    Piece piece;
    piece.address = address;
    piece.size = static_cast<uint32_t>(size);
    piece.at = static_cast<uint32_t>(now.bytes.size());
    now.bytes.resize(now.bytes.size() + (size + 15) / 16 * 16);
    memcpy(&now.bytes[piece.at], reinterpret_cast<const void*>(address), size);
    if (known != AddressMap::NONE) {
        // Bound larger than before.
        now.pieces[known].size = piece.size;
        now.pieces[known].at = piece.at;
        return known;
    }
    now.byAddress.Set(address, static_cast<uint32_t>(now.pieces.size()));
    now.pieces.push_back(piece);
    return static_cast<uint32_t>(now.pieces.size() - 1);
}

void Replayer::NoteWrite(Scan* scan, Texture* texture, const ViewDescription& view, bool isWhole) {
    if (texture == nullptr) {
        return;
    }
    auto found = scan->useOf.find(texture->id);
    if (found == scan->useOf.end()) {
        found = scan->useOf.emplace(texture->id, static_cast<uint32_t>(scan->uses.size())).first;
        scan->uses.emplace_back();
        Scan::Use& use = scan->uses.back();
        use.texture = texture;
        // Read before anything is drawn to it: what the frame before left in it counts.
        for (const auto& slot : texture->slots) {
            use.isPartly |= (scan->bound[(slot.second & 0xfffff) >> 6] >> (slot.second & 63) & 1) != 0;
        }
        scan->isFrame |= m_ScanBuffers.count(texture->id) != 0;
    }
    Scan::Use& use = scan->uses[found->second];
    if (use.isPartly) {
        return;
    }
    const bool is3d = texture->description.storageDimension == 3;
    const uint32_t layers = is3d ? 1 : texture->description.layers;
    const uint32_t first = is3d ? 0 : view.layer, count = is3d ? 1 : view.layerCount != 0 ? view.layerCount : layers - std::min(first, layers);
    for (uint32_t layer = first; layer < std::min(first + count, layers); layer++) {
        const uint32_t part = layer * 32 + view.level;
        if (std::find(use.seen.begin(), use.seen.end(), part) == use.seen.end()) {
            use.seen.push_back(part);
            use.whole += isWhole;
            use.isPartly |= !isWhole;
        }
    }
}

void Replayer::Walk(const CommandStream& stream, Scan* scan, int depth) {
    if (depth > 8) {
        return;
    }
    Renderer::State& s = scan->state;
    Snapshot& now = *scan->now;
    Known& known = GetKnown();
    const auto noteDraw = [&](int32_t count) {
        for (uint32_t bits = scan->newColors; bits != 0; bits &= bits - 1) {
            const uint32_t i = static_cast<uint32_t>(__builtin_ctz(bits));
            Texture* texture = s.colors[i].get();
            if ((s.channelMask >> (4 * i) & 0xf) == 0) {
                continue;
            }
            scan->newColors &= ~(1u << i);
            if (texture == nullptr) {
                continue;
            }
            // A pass over the whole picture leaves nothing of what was there.
            const float width = static_cast<float>(texture->Width(s.colorViews[i].level)), height = static_cast<float>(texture->Height(s.colorViews[i].level));
            const bool isWhole = count <= 6 && (s.colorState >> i & 1) == 0 && (s.channelMask >> (4 * i) & 0xf) == 0xf &&
                                 DepthStencilBits::DepthTest(s.depthStencil) == 0 && DepthStencilBits::StencilTest(s.depthStencil) == 0 &&
                                 s.viewport.x <= 0.0f && s.viewport.y <= 0.0f && s.viewport.width >= width && s.viewport.height >= height &&
                                 s.scissor.x <= 0 && s.scissor.y <= 0 && float(s.scissor.width) + s.scissor.x >= width &&
                                 float(s.scissor.height) + s.scissor.y >= height;
            NoteWrite(scan, texture, s.colorViews[i], isWhole);
        }
        if (scan->isNewDepth && s.depth &&
            ((DepthStencilBits::DepthTest(s.depthStencil) != 0 && DepthStencilBits::DepthWrite(s.depthStencil) != 0) ||
             DepthStencilBits::StencilTest(s.depthStencil) != 0)) {
            scan->isNewDepth = false;
            NoteWrite(scan, s.depth.get(), s.depthView, false);
        }
        if (scan->camera >= 0) {
            now.pieces[scan->camera].uses++;
        }
        for (int stage = 0; stage < 2; stage++) {
            for (uint32_t bits = scan->isNewFlat ? 0xffff : scan->newUniforms[stage]; bits != 0; bits &= bits - 1) {
                const int32_t index = scan->uniforms[stage][__builtin_ctz(bits)];
                if (index >= 0) {
                    now.pieces[index].isFlat |= scan->isFlat;
                }
            }
            scan->newUniforms[stage] = 0;
        }
        scan->isNewFlat = false;
        for (uint32_t bits = scan->newVertices; bits != 0; bits &= bits - 1) {
            const uint32_t slot = static_cast<uint32_t>(__builtin_ctz(bits));
            const Renderer::BoundBuffer& buffer = s.vertexBuffers[slot];
            uint64_t into = 0;
            if (buffer.address == 0 || buffer.size == 0 || buffer.size > LARGEST_LIST || scan->still.Find(buffer.address) != AddressMap::NONE) {
                continue;
            }
            if (known.names.count(buffer.address) == 0 && known.Find(buffer.address, &into) == nullptr) {
                scan->still.Set(buffer.address, 0);
                continue;
            }
            Piece& piece = now.pieces[AddPiece(scan, buffer.address, buffer.size)];
            if (scan->isNewLayout) {
                now.layouts.push_back(s.layout);
                scan->isNewLayout = false;
            }
            piece.layout = static_cast<int32_t>(now.layouts.size()) - 1;
            piece.layoutBuffer = static_cast<uint8_t>(slot);
        }
        scan->newVertices = 0;
    };
    const uint64_t* const end = stream.End();
    for (const uint64_t* at = stream.Begin(); at < end;) {
        const CommandStream::Header header = *reinterpret_cast<const CommandStream::Header*>(at);
        const uint64_t* record = at + 1;
        at = record + header.words;
        switch (header.op) {
        case Op::SetRenderTargets: {
            const auto& c = Read<CmdRenderTargets>(record);
            for (uint32_t i = 0; i < 8; i++) {
                Texture* texture = i < c.count ? c.colors[i] : nullptr;
                if (s.colors[i].get() != texture) {
                    s.colors[i] = Ref<Texture>(texture);
                }
                s.colorViews[i] = c.colorViews[i];
            }
            s.targetCount = c.count;
            if (s.depth.get() != c.depth) {
                s.depth = Ref<Texture>(c.depth);
            }
            s.depthView = c.depthView;
            scan->newColors = (1u << c.count) - 1;
            scan->isNewDepth = true;
            break;
        }
        case Op::ClearTexture: {
            const auto& c = Read<CmdClearTexture>(record);
            NoteWrite(scan, c.texture, c.view, !c.texture->format->IsDepth() || (c.color[2] != 0.0f && c.color[3] != 0.0f));
            break;
        }
        case Op::ClearTarget: {
            const auto& c = Read<CmdClearTarget>(record);
            if (c.index < s.targetCount && s.colors[c.index]) {
                const ViewDescription& view = s.colorViews[c.index];
                Texture* texture = s.colors[c.index].get();
                NoteWrite(scan, texture, view,
                          (c.mask & 0xf) == 0xf && s.scissor.x <= 0 && s.scissor.y <= 0 &&
                              int64_t(s.scissor.width) + s.scissor.x >= texture->Width(view.level) &&
                              int64_t(s.scissor.height) + s.scissor.y >= texture->Height(view.level));
                scan->newColors &= ~(1u << c.index);
            }
            break;
        }
        case Op::ClearDepthStencil: {
            const auto& c = Read<CmdClearDepthStencil>(record);
            if (s.depth) {
                NoteWrite(scan, s.depth.get(), s.depthView,
                          c.clearsDepth != 0 && s.scissor.x <= 0 && s.scissor.y <= 0 &&
                              int64_t(s.scissor.width) + s.scissor.x >= s.depth->Width(s.depthView.level) &&
                              int64_t(s.scissor.height) + s.scissor.y >= s.depth->Height(s.depthView.level));
                scan->isNewDepth = false;
            }
            break;
        }
        case Op::BindColorState: s.colorState = Read<CmdWord>(record).value; break;
        case Op::BindChannelMask: s.channelMask = Read<CmdWord>(record).value; break;
        case Op::BindDepthStencil: s.depthStencil = Read<CmdDepthStencil>(record).bits; break;
        case Op::SetViewport: s.viewport = Read<CmdViewport>(record); break;
        case Op::SetScissor: s.scissor = Read<CmdScissor>(record); break;
        case Op::BindVertexLayout:
            s.layout = Read<CmdVertexLayout>(record);
            scan->isNewLayout = true;
            break;
        case Op::BindVertexBuffer: {
            const auto& c = Read<CmdBuffer>(record);
            s.vertexBuffers[c.slot & 15] = {c.address, c.size};
            scan->newVertices |= 1u << (c.slot & 15);
            break;
        }
        case Op::BindUniformBuffer: {
            const auto& c = Read<CmdBuffer>(record);
            const bool isCamera = c.stage == STAGE_VERTEX && c.slot == 2;
            int32_t index = -1;
            if (c.address != 0 && c.size != 0 && c.size <= LARGEST_UNIFORM && m_Renderer.memory.Contains(c.address, c.size)) {
                index = static_cast<int32_t>(AddPiece(scan, c.address, c.size));
            }
            if (isCamera) {
                scan->camera = index;
                const bool isFlat = index >= 0 && now.pieces[index].size == CAMERA_BYTES &&
                                    !IsPerspective(reinterpret_cast<const float*>(&now.bytes[now.pieces[index].at]));
                scan->isNewFlat |= isFlat != scan->isFlat;
                scan->isFlat = isFlat;
            }
            if (c.stage == STAGE_VERTEX || c.stage == STAGE_PIXEL) {
                scan->uniforms[c.stage != STAGE_VERTEX][c.slot & 15] = index;
                scan->newUniforms[c.stage != STAGE_VERTEX] |= 1u << (c.slot & 15);
            }
            break;
        }
        case Op::BindStorageBuffer: {
            const auto& c = Read<CmdBuffer>(record);
            uint64_t into = 0;
            if (c.address != 0 && c.size != 0 && c.size <= LARGEST_LIST &&
                (known.names.count(c.address) != 0 || known.Find(c.address, &into) != nullptr)) {
                AddPiece(scan, c.address, c.size);
            }
            break;
        }
        case Op::BindTexture:
        case Op::BindImage: {
            const uint64_t handle = Read<CmdTexture>(record).handle;
            if (handle != ~0ull) {
                scan->bound[(handle & 0xfffff) >> 6] |= 1ull << (handle & 63);
            }
            break;
        }
        case Op::Draw: noteDraw(Read<CmdDraw>(record).count); break;
        case Op::DrawIndexed: noteDraw(Read<CmdDrawIndexed>(record).count); break;
        case Op::CopyTexture: {
            const auto& c = Read<CmdCopyTexture>(record);
            const Region& to = c.toRegion;
            NoteWrite(scan, c.to, c.toView,
                      c.to->description.storageDimension != 3 && to.x <= 0 && to.y <= 0 && to.width + to.x >= int64_t(c.to->Width(c.toView.level)) &&
                          to.height + to.y >= int64_t(c.to->Height(c.toView.level)));
            break;
        }
        case Op::CopyBufferToTexture: NoteWrite(scan, Read<CmdCopyBuffer>(record).texture, Read<CmdCopyBuffer>(record).view, false); break;
        case Op::Look: {
            const auto& c = Read<CmdLook>(record);
            NoteWrite(scan, c.target, ViewDescription(), false);
            const uint32_t index = AddPiece(scan, reinterpret_cast<uint64_t>(&c.data), sizeof(LookData));
            now.pieces[index].name.name = 0x4c6f6f6b00000000ull + ++scan->looks;
            break;
        }
        case Op::Call: Walk(*Read<CmdCall>(record).stream, scan, depth + 1); break;
        default: break;
        }
    }
}

void Replayer::FindBefore(Snapshot* now, const Snapshot& before) {
    Known& known = GetKnown();
    for (uint32_t i = 0; i < now->pieces.size(); i++) {
        Piece& piece = now->pieces[i];
        uint64_t into = 0;
        const auto named = known.names.find(piece.address);
        const Known::Twin* twin = nullptr;
        // (A pane's text is in two buffers like the rest, and drawn as vertices.)
        if (named != known.names.end()) {
            piece.name = named->second.second;
        } else if (piece.name.name == 0 && (twin = known.Find(piece.address, &into)) != nullptr) {
            piece.name.kind = twin->kind;
            piece.scrolls = into == 0 && !twin->scrolls.empty() ? 0 : -1;
        }
        if (piece.layout >= 0) {
            piece.name.kind = gfx::BYTES_VERTICES;
        }
        if (twin != nullptr && into == 0 && twin->figure != 0 && ((twin->figure & 1) == 0 || piece.isFlat)) {
            const auto it = std::find_if(now->figures.begin(), now->figures.end(), [&](const Snapshot::Figure& f) { return f.name == twin->figure; });
            piece.figure = static_cast<int32_t>(it - now->figures.begin());
            if (it == now->figures.end()) {
                now->figures.emplace_back();
                now->figures.back().name = twin->figure;
            }
        }
        if (twin != nullptr && into == 0 && (twin->stride != 0 || !twin->parts.empty())) {
            piece.order = static_cast<int32_t>(now->orders.size());
            now->orders.emplace_back();
            Snapshot::Order& order = now->orders.back();
            order.stride = twin->stride;
            order.room = twin->room;
            order.parts.assign(twin->parts.begin(), twin->parts.end());
            order.things.assign(twin->things.begin(), twin->things.end());
        }
        if (twin != nullptr && into == 0 && twin->thing != 0) {
            piece.name.name = twin->thing;
        }
        if (piece.name.name != 0) {
            now->byName.Set(piece.name.name, i);
            piece.before = static_cast<int32_t>(before.byName.Find(piece.name.name));
            continue;
        }
        // Not written since: the same place. Otherwise the other of the two.
        uint32_t old = before.byAddress.Find(piece.address);
        if (old == AddressMap::NONE && twin != nullptr) {
            old = before.byAddress.Find(twin->other + into);
        }
        piece.before = static_cast<int32_t>(old);
    }
}

// --- What of it moves ---

void Replayer::PlanNumbers(const float* older, const float* before, const float* now, uint32_t words, uint32_t at, Moves* moves) {
    for (uint32_t i = 0; i < words; i++) {
        const float a = before[i], b = now[i];
        if (memcmp(&a, &b, 4) == 0 || !IsNumber(a) || !IsNumber(b)) {
            continue;
        }
        uint32_t handles[2];
        memcpy(&handles[0], &a, 4);
        memcpy(&handles[1], &b, 4);
        if (s_Handles.Has(handles[1]) && (a == 0.0f || s_Handles.Has(handles[0]))) {
            continue;
        }
        if (older != nullptr && IsNumber(older[i])) {
            // Something that goes round has come to its end: it goes on from the start, not back through all of it.
            const float last = a - older[i], move = b - a;
            if (last * move < 0.0f && fabsf(move) > 8.0f * fabsf(last) && fabsf(move) > 0.05f * std::max(fabsf(a), fabsf(b))) {
                continue;
            }
        }
        moves->from[at + i] = a;
        moves->isMoved[at + i] = ~0u;
    }
}

/** Whether a matrix is on its way from `before` to `now`, and was not put there. */
bool Replayer::GoesOn(const float* older, const float* before, const float* now, float jump) {
    float way = 0.0f;
    for (int r = 0; r < 3; r++) {
        way += (now[r * 4 + 3] - before[r * 4 + 3]) * (now[r * 4 + 3] - before[r * 4 + 3]);
    }
    if (!(way <= jump * jump)) {
        return false;
    }
    if (jump == MODEL_JUMP && way > MODEL_DASH * MODEL_DASH) {
        float change = 0.0f;
        for (int r = 0; older != nullptr && r < 3; r++) {
            const float a = before[r * 4 + 3] - older[r * 4 + 3], b = now[r * 4 + 3] - before[r * 4 + 3];
            change += (b - a) * (b - a);
        }
        if (older == nullptr || change > 0.5f * way) {
            return false;
        }
    }
    for (int c = 0; c < 3; c++) {
        float dot = 0.0f, a = 0.0f, b = 0.0f;
        for (int r = 0; r < 3; r++) {
            dot += before[r * 4 + c] * now[r * 4 + c];
            a += before[r * 4 + c] * before[r * 4 + c];
            b += now[r * 4 + c] * now[r * 4 + c];
        }
        // Turned over at once: half of the way would be an edge.
        if (a > 1.0e-6f && b > 1.0e-6f && dot < 0.4f * sqrtf(a * b)) {
            return false;
        }
    }
    return true;
}

void Replayer::PlanMatrix(const float* older, const float* before, const float* now, uint32_t at, float jump, Moves* moves) {
    if (memcmp(before, now, 48) == 0 || !GoesOn(older, before, now, jump)) {
        return;
    }
    for (int i = 0; i < 12; i++) {
        if (memcmp(&before[i], &now[i], 4) != 0) {
            moves->from[at + i] = before[i];
            moves->isMoved[at + i] = ~0u;
        }
    }
}

/**
 * A figure is of many parts, and some have a new pose at once or are drawn for the first time, which are not put halfway. With the
 * others halfway it would come apart, so all of it has the new pose then and goes the way that most of it goes.
 */
void Replayer::PlanFigures(Snapshot* now, const Snapshot& before, const Snapshot& older) {
    SystemVector<SystemVector<float>> ways(now->figures.size() * 6);  // of each part, by axis; then the same of the frame before
    SystemVector<uint8_t> isFlat(now->figures.size());
    for (const Piece& piece : now->pieces) {
        if (piece.figure < 0 || (piece.name.kind != gfx::BYTES_MATRICES && piece.name.kind != gfx::BYTES_SHAPE)) {
            continue;
        }
        Snapshot::Figure& figure = now->figures[piece.figure];
        isFlat[piece.figure] |= piece.isFlat;
        const Piece* old = piece.before >= 0 ? &before.pieces[piece.before] : nullptr;
        if (old == nullptr || old->size != piece.size) {
            figure.isWhole = true;
            continue;
        }
        const Piece* third = old->before >= 0 && old->before < static_cast<int32_t>(older.pieces.size()) ? &older.pieces[old->before] : nullptr;
        const float *b = reinterpret_cast<const float*>(&now->bytes[piece.at]), *a = reinterpret_cast<const float*>(&before.bytes[old->at]);
        const float* c = third != nullptr && third->size == piece.size ? reinterpret_cast<const float*>(&older.bytes[third->at]) : nullptr;
        const uint32_t words = piece.name.kind == gfx::BYTES_SHAPE ? 12 : piece.size / 4;
        for (uint32_t i = 0; i + 12 <= words; i += 12) {
            figure.isWhole |= memcmp(a + i, b + i, 48) != 0 && !GoesOn(c != nullptr ? c + i : nullptr, a + i, b + i, piece.isFlat ? FLAT_JUMP : MODEL_JUMP);
            for (int r = 0; r < 3; r++) {
                ways[piece.figure * 6 + r].push_back(b[i + r * 4 + 3] - a[i + r * 4 + 3]);
                if (c != nullptr) {
                    ways[piece.figure * 6 + 3 + r].push_back(a[i + r * 4 + 3] - c[i + r * 4 + 3]);
                }
            }
        }
    }
    for (size_t f = 0; f < now->figures.size(); f++) {
        Snapshot::Figure& figure = now->figures[f];
        float last[3] = {}, way = 0.0f, change = 0.0f;
        for (int r = 0; r < 6 && figure.isWhole; r++) {
            SystemVector<float>& all = ways[f * 6 + r];
            if (!all.empty()) {
                std::nth_element(all.begin(), all.begin() + all.size() / 2, all.end());
                (r < 3 ? figure.way[r] : last[r - 3]) = all[all.size() / 2];
            }
        }
        for (int r = 0; r < 3; r++) {
            way += figure.way[r] * figure.way[r];
            change += (figure.way[r] - last[r]) * (figure.way[r] - last[r]);
        }
        const float jump = isFlat[f] ? FLAT_JUMP : MODEL_JUMP;
        if (!(way <= jump * jump) || (!isFlat[f] && way > MODEL_DASH * MODEL_DASH && change > 0.5f * way)) {
            figure.way[0] = figure.way[1] = figure.way[2] = 0.0f;
        }
    }
}

/** A list with only what is seen in it: each thing goes on from where it was itself, not from what had its place in the list. */
void Replayer::PlanList(const Snapshot& now, const Piece& piece, const Snapshot& before, const Snapshot& older, uint32_t at, Moves* moves) {
    const Piece& old = before.pieces[piece.before];
    if (old.order < 0) {
        return;
    }
    const Snapshot::Order &order = now.orders[piece.order], &oldOrder = before.orders[old.order];
    const Piece* third = old.before >= 0 && old.before < static_cast<int32_t>(older.pieces.size()) ? &older.pieces[old.before] : nullptr;
    const Snapshot::Order* thirdOrder = third != nullptr && third->order >= 0 ? &older.orders[third->order] : nullptr;
    const uint32_t words = order.stride / 4;
    if (oldOrder.stride != order.stride || oldOrder.room != order.room || oldOrder.parts.size() != order.parts.size() ||
        (order.parts.empty() ? order.room == 0 : old.size != piece.size)) {
        return;
    }
    // Most things keep their order: the one after the last that was found is looked at first.
    const auto placeOf = [](const Snapshot::Order& list, uint32_t thing, uint32_t* next) {
        const uint32_t count = static_cast<uint32_t>(list.things.size());
        for (uint32_t k = 0; k < count; k++) {
            const uint32_t place = (*next + k) % count;
            if (list.things[place] == thing) {
                *next = place + 1;
                return place;
            }
        }
        return ~0u;
    };
    uint32_t nextOld = 0, nextThird = 0;
    const float *b = reinterpret_cast<const float*>(&now.bytes[piece.at]), *a = reinterpret_cast<const float*>(&before.bytes[old.at]);
    if (!order.parts.empty()) {
        const float* c = third != nullptr && third->size == piece.size ? reinterpret_cast<const float*>(&older.bytes[third->at]) : nullptr;
        uint32_t done = 0;
        for (const gfx::ListPart& part : order.parts) {
            PlanNumbers(c != nullptr ? c + done : nullptr, a + done, b + done, part.offset / 4 - done, at + done, moves);
            done = (part.offset + part.stride * part.room) / 4;
        }
        PlanNumbers(c != nullptr ? c + done : nullptr, a + done, b + done, piece.size / 4 - done, at + done, moves);
        for (uint32_t i = 0; i < order.things.size(); i++) {
            const uint32_t from = placeOf(oldOrder, order.things[i], &nextOld);
            const uint32_t first = thirdOrder != nullptr ? placeOf(*thirdOrder, order.things[i], &nextThird) : ~0u;
            for (const gfx::ListPart& part : order.parts) {
                if (part.kind == gfx::BYTES_CUES || i >= part.room || from >= part.room) {
                    continue;
                }
                const uint32_t start = part.offset / 4, size = part.stride / 4, to = start + i * size;
                const float* oldest = c != nullptr && first < part.room ? c + start + first * size : nullptr;
                if (part.kind == gfx::BYTES_MATRICES) {
                    PlanMatrix(oldest, a + start + from * size, b + to, at + to, MODEL_JUMP, moves);
                } else {
                    PlanNumbers(oldest, a + start + from * size, b + to, size, at + to, moves);
                }
            }
        }
        return;
    }
    for (uint32_t i = 0; i < std::min<size_t>(order.things.size(), order.room); i++) {
        const uint32_t from = placeOf(oldOrder, order.things[i], &nextOld);
        if (from == ~0u) {
            continue;  // not seen in the frame before: it is where it is now
        }
        const uint32_t first = thirdOrder != nullptr ? placeOf(*thirdOrder, order.things[i], &nextThird) : ~0u;
        for (uint32_t list = 0; (list * order.room + std::max(i, from) + 1) * order.stride <= std::min(piece.size, old.size); list++) {
            const uint32_t to = (list * order.room + i) * words, was = (list * order.room + from) * words, wasFirst = (list * order.room + first) * words;
            const float* c = first != ~0u && (wasFirst + words) * 4 <= third->size ? reinterpret_cast<const float*>(&older.bytes[third->at]) + wasFirst : nullptr;
            if (piece.name.kind == gfx::BYTES_MATRICES) {
                PlanMatrix(c, a + was, b + to, at + to, MODEL_JUMP, moves);
            } else {
                PlanNumbers(c, a + was, b + to, words, at + to, moves);
            }
        }
    }
}

void Replayer::PlanVertices(const Snapshot& now, const Piece& piece, const Snapshot& before, uint32_t at, Moves* moves) {
    if (piece.layout < 0) {
        return;
    }
    const Piece& old = before.pieces[piece.before];
    const CmdVertexLayout& layout = now.layouts[piece.layout];
    const uint32_t stride = layout.strides[piece.layoutBuffer];
    if (stride < 4 || stride % 4 != 0) {
        return;
    }
    struct Part {
        uint32_t word, floats;
    } parts[16];
    uint32_t partCount = 0;
    for (uint32_t i = 0; i < layout.attributeCount; i++) {
        const VertexAttribute& a = layout.attributes[i];
        const uint32_t floats = a.buffer == piece.layoutBuffer ? FloatsOf(a.format) : 0;
        if (floats != 0 && a.offset % 4 == 0 && a.offset + floats * 4u <= stride) {
            parts[partCount++] = {a.offset / 4u, floats};
        }
    }
    const uint32_t count = piece.size / stride, oldCount = old.size / stride;
    const uint8_t *bytes = &now.bytes[piece.at], *oldBytes = &before.bytes[old.at];
    const bool hasIds = piece.name.idBytes != 0 && piece.name.idOffset + piece.name.idBytes <= stride;
    SystemHashMap<uint64_t, uint32_t> places;
    for (uint32_t i = 0; hasIds && i < oldCount; i++) {
        places[HashOf(oldBytes + i * stride + piece.name.idOffset, piece.name.idBytes)] = i;
    }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t from = i;
        if (hasIds) {
            const auto it = places.find(HashOf(bytes + i * stride + piece.name.idOffset, piece.name.idBytes));
            from = it != places.end() ? it->second : ~0u;
        }
        if (from >= oldCount) {
            continue;
        }
        const float* b = reinterpret_cast<const float*>(bytes + i * stride);
        const float* a = reinterpret_cast<const float*>(oldBytes + from * stride);
        bool isSame = true;
        for (uint32_t k = 0; !hasIds && piece.name.name == 0 && k < partCount; k++) {
            // Another part of the texture: another letter stands there now. (What a vertex begins with is its place.)
            isSame &= parts[k].floats != 2 || parts[k].word == 0 || memcmp(a + parts[k].word, b + parts[k].word, 8) == 0;
        }
        for (uint32_t k = 0; isSame && k < partCount; k++) {
            for (uint32_t w = parts[k].word; w < parts[k].word + parts[k].floats; w++) {
                if (memcmp(&a[w], &b[w], 4) != 0 && IsNumber(a[w]) && IsNumber(b[w])) {
                    moves->from[at + i * stride / 4 + w] = a[w];
                    moves->isMoved[at + i * stride / 4 + w] = ~0u;
                }
            }
        }
    }
}

bool Replayer::Plan(const Snapshot& now, const Snapshot& before, const Snapshot& older, Recording* recording, bool* isCut) {
    Moves& moves = recording->moves;
    moves.Clear();
    uint32_t held = 0, paired = 0, models = 0;
    const Piece* camera = nullptr;
    Known& known = GetKnown();
    for (const Piece& constPiece : now.pieces) {
        Piece& piece = const_cast<Piece&>(constPiece);
        const float* b = reinterpret_cast<const float*>(&now.bytes[piece.at]);
        const uint32_t words = piece.size / 4, room = (piece.size + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT / 4;
        const gfx::BytesKind kind = piece.name.kind;
        if (kind == gfx::BYTES_CAMERA && piece.size == CAMERA_BYTES && IsPerspective(b) && (camera == nullptr || piece.uses > camera->uses)) {
            camera = &piece;
        }
        if (kind == gfx::BYTES_MATRICES || kind == gfx::BYTES_SHAPE) {
            models++;
            paired += piece.before >= 0;
        }
        bool isMoved = false;
        const bool isPart = piece.figure >= 0 && (kind == gfx::BYTES_MATRICES || kind == gfx::BYTES_SHAPE) && now.figures[piece.figure].isWhole;
        if (isPart) {
            const float* way = now.figures[piece.figure].way;
            const uint32_t at = static_cast<uint32_t>(moves.to.size()), count = kind == gfx::BYTES_SHAPE ? 12 : words;
            if (way[0] != 0.0f || way[1] != 0.0f || way[2] != 0.0f) {
                moves.to.resize(at + room);
                memcpy(&moves.to[at], b, piece.size);
                moves.from.resize(at + room);
                moves.isMoved.resize(at + room);
                for (uint32_t i = 0; i + 12 <= count; i += 12) {
                    for (int r = 0; r < 3; r++) {
                        moves.from[at + i + r * 4 + 3] = b[i + r * 4 + 3] - way[r];
                        moves.isMoved[at + i + r * 4 + 3] = ~0u;
                    }
                }
                piece.offset = at * 4;
                isMoved = true;
            }
        } else if (piece.before >= 0) {
            const Piece& old = before.pieces[piece.before];
            const float* a = reinterpret_cast<const float*>(&before.bytes[old.at]);
            const bool isList = kind == gfx::BYTES_VERTICES;
            if ((old.size == piece.size || isList || piece.order >= 0) && kind != gfx::BYTES_CUES && (old.size != piece.size || memcmp(a, b, piece.size) != 0)) {
                const uint32_t at = static_cast<uint32_t>(moves.to.size());
                moves.to.resize(at + room);
                memcpy(&moves.to[at], b, piece.size);
                moves.from.resize(at + room);
                moves.isMoved.resize(at + room);
                const Piece* third = old.before >= 0 && old.before < static_cast<int32_t>(older.pieces.size()) ? &older.pieces[old.before] : nullptr;
                const float* c = third != nullptr && third->size == piece.size ? reinterpret_cast<const float*>(&older.bytes[third->at]) : nullptr;
                switch (piece.order >= 0 ? gfx::BYTES_CUES : kind) {
                case gfx::BYTES_CUES: PlanList(now, piece, before, older, at, &moves); break;
                case gfx::BYTES_MATRICES:
                    for (uint32_t i = 0; i + 12 <= words; i += 12) {
                        PlanMatrix(c != nullptr ? c + i : nullptr, a + i, b + i, at + i, piece.isFlat ? FLAT_JUMP : MODEL_JUMP, &moves);
                    }
                    break;
                case gfx::BYTES_SHAPE:
                    PlanMatrix(c, a, b, at, piece.isFlat ? FLAT_JUMP : MODEL_JUMP, &moves);
                    PlanNumbers(c != nullptr ? c + 12 : nullptr, a + 12, b + 12, words - 12, at + 12, &moves);
                    break;
                case gfx::BYTES_VERTICES: PlanVertices(now, piece, before, at, &moves); break;
                case gfx::BYTES_CAMERA:
                    if (piece.size == CAMERA_BYTES && !IsCameraCut(a, b)) {
                        moves.cameras.emplace_back();
                        Moves::Camera& own = moves.cameras.back();
                        own.word = at;
                        memcpy(own.from, a, CAMERA_BYTES);
                        memcpy(own.to, b, CAMERA_BYTES);
                        moves.isMoved[at] = ~0u;  // it all is; Mix writes it again as a whole
                        moves.from[at] = b[0];
                    }
                    break;
                default: PlanNumbers(c, a, b, words, at, &moves); break;
                }
                uint64_t into = 0;
                const Known::Twin* twin = piece.scrolls >= 0 ? known.Find(piece.address, &into) : nullptr;
                for (size_t k = 0; twin != nullptr && k < twin->scrolls.size(); k++) {
                    const uint32_t w = twin->scrolls[k] / 4u;
                    if (w + 8 > words) {
                        continue;
                    }
                    // A texture that is moved on goes round at 1, and one with several drawings on it jumps from one to the next: it only
                    // counts as moving when it did so the frame before, too.
                    bool isSteady = c != nullptr;
                    float step[2] = {};
                    for (int n = 0; isSteady && n < 2; n++) {
                        step[n] = b[w + 4 + n] - a[w + 4 + n];
                        step[n] -= roundf(step[n]);
                        float last = a[w + 4 + n] - c[w + 4 + n];
                        last -= roundf(last);
                        isSteady = fabsf(step[n] - last) <= 0.5f * std::max(fabsf(step[n]), fabsf(last)) + 1.0e-6f;
                    }
                    for (int n = 0; n < 8; n++) {
                        if (!isSteady) {
                            moves.isMoved[at + w + n] = 0;
                        } else if (n == 4 || n == 5) {
                            moves.from[at + w + n] = b[w + n] - step[n - 4];
                            moves.isMoved[at + w + n] = step[n - 4] != 0.0f ? ~0u : 0;
                        }
                    }
                }
                for (uint32_t i = at; i < at + room && !isMoved; i++) {
                    isMoved = moves.isMoved[i] != 0;
                }
                if (isMoved) {
                    piece.offset = at * 4;
                } else {
                    moves.to.resize(at);
                    moves.from.resize(at);
                    moves.isMoved.resize(at);
                }
            }
        }
        // For tests: which numbers change and are not part of the way.
        static const bool s_ListsStill = getenv("PCE_BETWEEN_STILL") != nullptr;
        if (s_ListsStill && !isMoved) {
            char line[160] = "";
            const float* a = piece.before >= 0 ? reinterpret_cast<const float*>(&before.bytes[before.pieces[piece.before].at]) : nullptr;
            const uint32_t oldWords = a != nullptr ? before.pieces[piece.before].size / 4 : 0;
            int count = 0;
            size_t length = 0;
            for (uint32_t i = 0; i < std::min(words, oldWords); i++) {
                if (memcmp(&a[i], &b[i], 4) != 0 && ++count <= 3) {
                    length += snprintf(line + length, sizeof(line) - length, " %x: %g > %g", i * 4, a[i], b[i]);
                }
            }
            if (a == nullptr || count != 0) {
                Log("[still] frame %llu size 0x%x kind %d layout %d flat %d %s%d%s", static_cast<unsigned long long>(m_FrameNumber), piece.size, kind,
                    piece.layout, piece.isFlat, a == nullptr ? "new " : "changed ", count, line);
            }
        }
        if (!isMoved) {
            piece.offset = held | 1;  // not known yet where the second part begins
            held += room * 4;
        }
    }
    *isCut = !before.isValid || (camera != nullptr && camera->before < 0) || (models > 8 && paired * 3 < models);
    if (camera != nullptr && camera->before >= 0) {
        *isCut |= IsCameraCut(reinterpret_cast<const float*>(&before.bytes[before.pieces[camera->before].at]),
                              reinterpret_cast<const float*>(&now.bytes[camera->at]));
    }
    if (*isCut) {
        return true;
    }
    // From here on `from` is where it was and `to` the way it goes; a number that stays has neither, and its bits come after.
    for (size_t i = 0; i < moves.to.size(); i++) {
        if (moves.isMoved[i] != 0) {
            moves.to[i] -= moves.from[i];
            moves.isMoved[i] = 0;
        } else {
            memcpy(&moves.isMoved[i], &moves.to[i], 4);
            moves.from[i] = moves.to[i] = 0.0f;
        }
    }
    recording->movesSize = moves.to.size() * 4;
    const VkDeviceSize size = recording->movesSize + held;
    // The buffer: one that is large enough and free, or a new one.
    size_t best = m_FreeBuffers.size();
    for (size_t i = 0; i < m_FreeBuffers.size(); i++) {
        best = m_FreeBuffers[i].size >= size ? i : best;
    }
    if (best < m_FreeBuffers.size()) {
        recording->buffer = m_FreeBuffers[best];
        m_FreeBuffers.erase(m_FreeBuffers.begin() + best);
    } else {
        recording->buffer = m_Renderer.device.CreateBuffer(
            (size + size / 4 + 0xfffff) & ~VkDeviceSize(0xfffff),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
    }
    if (held != 0) {
        Renderer::Staging staging = m_Renderer.AllocateStaging(held, ALIGNMENT);
        for (const Piece& constPiece : now.pieces) {
            Piece& piece = const_cast<Piece&>(constPiece);
            if ((piece.offset & 1) != 0) {
                memcpy(staging.mapped + (piece.offset & ~1u), &now.bytes[piece.at], piece.size);
                piece.offset = static_cast<uint32_t>(recording->movesSize) + (piece.offset & ~1u);
            }
        }
        m_Renderer.m_Uploads.emplace_back();
        Renderer::Upload& upload = m_Renderer.m_Uploads.back();
        upload.kind = Renderer::Upload::BUFFER;
        upload.staging = staging;
        upload.buffer = recording->buffer.buffer;
        upload.offset = recording->movesSize;
        upload.size = held;
    }
    m_Tally.bytes += size;
    m_Tally.moved += recording->movesSize;
    return true;
}

void Replayer::Mix(const Moves& moves, float time, float* out) {
    const float *from = moves.from.data(), *way = moves.to.data();
    const uint32_t* bits = moves.isMoved.data();
    const size_t count = moves.to.size();
    for (size_t i = 0; i < count; i++) {
        const float v = from[i] + way[i] * time;
        uint32_t word;
        memcpy(&word, &v, 4);
        word |= bits[i];
        memcpy(&out[i], &word, 4);
    }
    for (const Moves::Camera& camera : moves.cameras) {
        float mixed[CAMERA_BYTES / 4];
        MixCamera(camera.from, camera.to, time, mixed);
        memcpy(out + camera.word, mixed, sizeof(mixed));
    }
}

// --- The second recording ---

Replayer::Double* Replayer::MakeDouble(Texture* texture, bool isKept) {
    Double& own = m_Doubles[texture->id];
    if (!own.now) {
        Texture* made = new Texture(texture->description, nullptr, false);
        made->name = texture->name + " (between)";
        own.now = Ref<Texture>(made);
        made->Release();
    }
    if (isKept && !own.before) {
        Texture* made = new Texture(texture->description, nullptr, false);
        made->name = texture->name + " (before)";
        own.before = Ref<Texture>(made);
        made->Release();
    }
    own.frame = m_FrameNumber;
    own.isKept = isKept;
    if (texture->between == nullptr) {
        texture->between = own.now.get();
        m_Marked.push_back(texture);
    }
    return &own;
}

Texture* Replayer::Written(Texture* texture) {
    if (texture == nullptr) {
        return nullptr;
    }
    if (texture->between == nullptr) {
        MakeDouble(texture, true);
    }
    return texture->between;
}

BufferPlace Replayer::Locate(uint64_t address, uint64_t size, bool isWritten) {
    const BufferPlace place = m_Renderer.memory.Resolve(address);
    size = std::min<uint64_t>(size, place.available) & ~3ull;
    for (DoubleBuffer& own : m_DoubleBuffers) {
        // All of it, or it is another one: a room before this one may have had a smaller buffer at the same place, and what is
        // past its end would be missing from every picture between.
        if (address >= own.address && address < own.address + own.size && address + size <= own.address + own.size &&
            (isWritten || own.frame == m_FrameNumber)) {
            own.frame = m_FrameNumber;
            return {own.now.buffer, address - own.address, own.size - (address - own.address)};
        }
    }
    if (isWritten) {
        if (place.buffer == VK_NULL_HANDLE || size == 0) {
            return place;
        }
        DoubleBuffer own;
        own.address = address;
        own.size = size;
        const VkBufferUsageFlags usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        own.now = m_Renderer.device.CreateBuffer(size, usage, false);
        own.before = m_Renderer.device.CreateBuffer(size, usage, false);
        own.frame = m_FrameNumber;
        m_DoubleBuffers.push_back(own);
        return {own.now.buffer, 0, size};
    }
    const uint32_t index = m_CurrentSnapshot->byAddress.Find(address);
    if (index != AddressMap::NONE) {
        const Piece& piece = m_CurrentSnapshot->pieces[index];
        return {m_Current->buffer.buffer, piece.offset, piece.size};
    }
    return place;
}

/** All of `from` to `to`, which is the same but for what is in it. */
static void CopyWhole(VkCommandBuffer commands, const Texture& from, const Texture& to) {
    SystemVector<VkImageCopy> copies;
    const bool is3d = from.description.storageDimension == 3;
    for (uint32_t level = 0; level < from.description.levels; level++) {
        VkImageCopy copy = {};
        copy.srcSubresource = copy.dstSubresource = {from.format->aspects, level, 0, is3d ? 1 : from.description.layers};
        copy.extent = {from.Width(level), from.description.storageDimension == 1 ? 1 : from.Height(level), is3d ? from.Depth(level) : 1};
        copies.push_back(copy);
    }
    vkCmdCopyImage(commands, from.image, VK_IMAGE_LAYOUT_GENERAL, to.image, VK_IMAGE_LAYOUT_GENERAL, static_cast<uint32_t>(copies.size()), copies.data());
}

bool Replayer::HasBuffers(const Recording* recording) {
    static const bool s_IsBroken = getenv("PCE_BETWEEN_BREAK") != nullptr;  // a test: one is taken away
    if (s_IsBroken && m_FrameNumber > 400 && !m_DoubleBuffers.empty() && !m_IsTooLarge) {
        Buffer other = m_DoubleBuffers.back().before;
        vkDeviceWaitIdle(m_Renderer.device.device);
        m_Renderer.device.DestroyBuffer(other);
    }
    Device& device = m_Renderer.device;
    const char* lost = nullptr;
    for (const DoubleBuffer& own : m_DoubleBuffers) {
        lost = !device.IsOwn(own.now) ? "now" : !device.IsOwn(own.before) ? "before" : lost;
    }
    if (recording != nullptr && recording->buffer.buffer != VK_NULL_HANDLE && !device.IsOwn(recording->buffer)) {
        lost = "the list's";
    }
    if (lost != nullptr && !m_IsTooLarge) {
        Log("A buffer of the pictures between the game's is gone (%s): without them from here on", lost);
        m_IsTooLarge = true;
    }
    return !m_IsTooLarge;
}

bool Replayer::Record(const CommandStream& stream) {
    if (!HasBuffers(nullptr)) {
        return false;
    }
    const int eye = Finisher::GetEye();
    if (eye == 0 || m_NewCount >= 2) {
        for (Recording& left : m_New) {
            Release(&left);  // nobody presented it
        }
        m_NewCount = 0;
    }
    if (eye == 0 && !Finisher::HasTwoViews()) {
        for (Snapshot& left : m_Snapshots[1]) {
            left.isValid = false;  // a second view that comes back later has nothing to do with the last one
        }
    }
    const int newest = (m_Newest[eye] + 1) % 3;
    Snapshot& now = m_Snapshots[eye][newest];
    const Snapshot& before = m_Snapshots[eye][m_Newest[eye]];
    const Snapshot& older = m_Snapshots[eye][(newest + 1) % 3];
    now.Clear();
    const Clock::time_point start = Clock::now();
    Scan scan;
    scan.state = m_Renderer.m_State;
    scan.now = &now;
    scan.bound.resize((0xfffff >> 6) + 1);
    memset(scan.uniforms, -1, sizeof(scan.uniforms));
    scan.newColors = (1u << m_Renderer.m_State.targetCount) - 1;
    scan.isNewDepth = true;
    scan.known = std::unique_lock<std::mutex>(GetKnown().mutex);
    Walk(stream, &scan, 0);
    if (!scan.isFrame) {
        now.Clear();
        return false;
    }
    m_FrameNumber++;
    FindBefore(&now, before);
    PlanFigures(&now, before, older);
    now.isValid = true;
    m_Tally.scan += Since(start);
    const Clock::time_point planned = Clock::now();
    Recording& recording = m_New[m_NewCount++];
    recording.isCut = true;
    recording.eye = eye;
    bool isCut = true;
    Plan(now, before, older, &recording, &isCut);
    isCut |= IsHeld();
    GetKnown().names.clear();
    scan.known.unlock();
    m_Tally.plan += Since(planned);
    m_Newest[eye] = newest;
    m_Tally.frames++;
    m_Tally.cuts += isCut;
    if (isCut || m_IsTooLarge) {
        return true;
    }

    const Clock::time_point recorded = Clock::now();
    for (const Scan::Use& use : scan.uses) {
        const TextureDescription& d = use.texture->description;
        const uint32_t parts = d.levels * (d.storageDimension == 3 ? 1 : d.layers);
        if (use.texture->Prepare()) {
            MakeDouble(use.texture, use.isPartly || use.whole < parts);
        }
    }
    const Renderer::State state = m_Renderer.m_State;
    const gfx::Statistics statistics = m_Renderer.m_Current;
    m_Current = &recording;
    m_CurrentSnapshot = &now;
    Renderer::Context& context = m_Renderer.Begin(true);
    m_Renderer.m_Recording = this;
    m_Renderer.Execute(stream, 0);
    m_Renderer.FlushPendingClears();
    m_Renderer.EndPass();
    m_Renderer.m_Recording = nullptr;
    Renderer::MemoryBarrier(context.commands);
    Check(vkEndCommandBuffer(context.commands), "vkEndCommandBuffer");
    // Its targets begin with what the game's had before the frame.
    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
    Check(vkBeginCommandBuffer(context.uploadCommands, &begin), "vkBeginCommandBuffer");
    for (auto& entry : m_Doubles) {
        Double& own = entry.second;
        if (own.frame == m_FrameNumber && own.isKept && own.now->Prepare() && own.before->Prepare()) {
            CopyWhole(context.uploadCommands, *own.before.get(), *own.now.get());
        }
    }
    for (const DoubleBuffer& own : m_DoubleBuffers) {
        if (own.frame == m_FrameNumber) {
            const VkBufferCopy copy = {0, 0, own.size};
            vkCmdCopyBuffer(context.uploadCommands, own.before.buffer, own.now.buffer, 1, &copy);
        }
    }
    Renderer::MemoryBarrier(context.uploadCommands);
    Check(vkEndCommandBuffer(context.uploadCommands), "vkEndCommandBuffer");
    context.serial = ~0ull;  // nobody else's until it is released
    m_Renderer.m_Context = nullptr;
    m_Renderer.m_State = state;
    m_Renderer.m_Current = statistics;
    m_Renderer.m_ComputeDirty = true;
    recording.context = &context;
    recording.isCut = false;
    m_Current = nullptr;
    m_Tally.record += Since(recorded);

    // The doubles that no frame has used for a while, and how much there is.
    uint64_t bytes = 0;
    for (auto it = m_Doubles.begin(); it != m_Doubles.end();) {
        if (it->second.frame + 90 < m_FrameNumber) {
            it = m_Doubles.erase(it);
            continue;
        }
        for (const Ref<Texture>* texture : {&it->second.now, &it->second.before}) {
            bytes += texture->get() != nullptr ? (*texture)->GetBytes() : 0;
        }
        ++it;
    }
    for (size_t i = 0; i < m_DoubleBuffers.size();) {
        if (m_DoubleBuffers[i].frame + 90 < m_FrameNumber) {
            Buffer now_ = m_DoubleBuffers[i].now, before_ = m_DoubleBuffers[i].before;
            m_Renderer.Defer([now_, before_]() mutable {
                Renderer::Get().device.DestroyBuffer(now_);
                Renderer::Get().device.DestroyBuffer(before_);
            });
            m_DoubleBuffers.erase(m_DoubleBuffers.begin() + i);
            continue;
        }
        bytes += m_DoubleBuffers[i].size * 2;
        i++;
    }
    const Device& device = m_Renderer.device;
    VkDeviceSize largest = 0;
    for (uint32_t i = 0; i < device.memoryProperties.memoryHeapCount; i++) {
        const VkMemoryHeap& heap = device.memoryProperties.memoryHeaps[i];
        largest = std::max(largest, (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0 ? heap.size : 0);
    }
    const bool isPhone = device.hasPortabilitySubset || device.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    const VkDeviceSize limit = std::min<VkDeviceSize>(largest / 4, isPhone ? 600ull << 20 : 3072ull << 20);
    if (bytes > limit) {
        Log("Pictures between the game's would take %llu MB, more than there is room for: without them until the size changes",
            static_cast<unsigned long long>(bytes >> 20));
        m_IsTooLarge = true;
    }
    if (m_Tally.frames % 120 == 1 && getenv("PCE_BETWEEN_LOG") != nullptr) {
        Log("[between] doubles %zu, %llu MB, %zu buffers; pieces %zu, %u KB, moving %u KB", m_Doubles.size(),
            static_cast<unsigned long long>(bytes >> 20), m_DoubleBuffers.size(), now.pieces.size(), static_cast<unsigned>(now.bytes.size() >> 10),
            static_cast<unsigned>(recording.movesSize >> 10));
        for (const auto& entry : m_Doubles) {
            if (entry.second.frame == m_FrameNumber && entry.second.isKept) {
                const Texture& t = *entry.second.now.get();
                Log("[between]   kept: %s %ux%u format 0x%x layers %u levels %u", t.name.c_str(), t.description.width, t.description.height,
                    t.description.format, t.description.layers, t.description.levels);
            }
        }
    }
    return true;
}

void Replayer::CopyBefore(VkCommandBuffer commands) {
    for (Texture* texture : m_Marked) {
        const auto it = m_Doubles.find(texture->id);
        if (it != m_Doubles.end() && it->second.isKept && texture->Prepare() && it->second.before->Prepare()) {
            CopyWhole(commands, *texture, *it->second.before.get());
        }
        texture->between = nullptr;
    }
    m_Marked.clear();
    for (const DoubleBuffer& own : m_DoubleBuffers) {
        const BufferPlace place = own.frame == m_FrameNumber ? m_Renderer.memory.Resolve(own.address) : BufferPlace();
        if (place.buffer != VK_NULL_HANDLE && place.available >= own.size && m_Renderer.device.IsAlive(own.before.buffer, "the pictures between")) {
            const VkBufferCopy copy = {place.offset, 0, own.size};
            vkCmdCopyBuffer(commands, place.buffer, own.before.buffer, 1, &copy);
        }
    }
    Renderer::MemoryBarrier(commands);
}

void Replayer::Submitted(uint64_t serial, double milliseconds) {
    m_Tally.own += milliseconds;
    m_New[m_NewCount - 1].serial = serial;
    UpdateHeld();
}

void Replayer::Release(Recording* recording) {
    if (recording->context != nullptr) {
        recording->context->serial = std::max(recording->last, recording->serial);
        if (recording->context->serial == 0) {
            recording->context->serial = m_Renderer.m_NextSerial.load();
        }
        recording->context = nullptr;
    }
    if (recording->buffer.buffer != VK_NULL_HANDLE) {
        if (m_FreeBuffers.size() < 4) {
            // Its last run is before whatever writes to it next, in the one queue there is.
            m_FreeBuffers.push_back(recording->buffer);
        } else {
            Buffer buffer = recording->buffer;
            m_Renderer.Defer([buffer]() mutable { Renderer::Get().device.DestroyBuffer(buffer); });
        }
        recording->buffer = Buffer();
    }
    recording->isCut = true;
    recording->serial = recording->last = 0;
    recording->picture = Ref<Texture>();
}

void Replayer::Release(Frame* frame) {
    for (int i = 0; i < frame->count; i++) {
        Release(&frame->recordings[i]);
    }
    frame->count = 0;
    frame->isCut = true;
}

void Replayer::UpdateHeld() {
    uint64_t held = ~0ull;
    const auto look = [&held](const Recording& recording) {
        if (recording.context != nullptr) {
            held = std::min(held, recording.serial);
        }
    };
    for (int i = 0; i < m_NewCount; i++) {
        look(m_New[i]);
    }
    for (const Frame& frame : m_Frames) {
        for (int i = 0; i < frame.count; i++) {
            look(frame.recordings[i]);
        }
    }
    m_HeldSerial = held;
}

Texture* Replayer::MakePicture(Frame* frame, float time, Region* crop) {
    const Clock::time_point start = Clock::now();
    Texture* picture = nullptr;
    for (int i = 0; i < frame->count; i++) {
        Recording& recording = frame->recordings[i];
        if (recording.context == nullptr || !recording.picture) {
            return nullptr;
        }
        Renderer::Context& context = m_Renderer.Begin();
        if (!HasBuffers(&recording)) {
            m_Renderer.End();
            return nullptr;
        }
        if (recording.movesSize != 0) {
            Renderer::Staging staging = m_Renderer.AllocateStaging(recording.movesSize, ALIGNMENT);
            Mix(recording.moves, time, reinterpret_cast<float*>(staging.mapped));
            const VkBufferCopy copy = {staging.offset, 0, recording.movesSize};
            vkCmdCopyBuffer(context.commands, staging.buffer, recording.buffer.buffer, 1, &copy);
        }
        const VkCommandBuffer more[2] = {recording.context->uploadCommands, recording.context->commands};
        recording.last = m_Renderer.End(VK_NULL_HANDLE, VK_NULL_HANDLE, more, 2);
        *crop = recording.crop;
        picture = m_Renderer.m_Finisher->FinishBetween(recording.picture.get(), crop, recording.eye, time);
    }
    m_Tally.run += Since(start);
    m_Tally.between++;
    return picture;
}

}  // namespace vk

namespace gfx {

void AddTwinBytes(uint64_t a, uint64_t b, size_t size, BytesKind kind, const uint16_t* scrolls, size_t scrollCount) {
    vk::Known& known = vk::GetKnown();
    std::lock_guard<std::mutex> lock(known.mutex);
    for (const auto& [address, other] : {std::pair<uint64_t, uint64_t>(a, b), std::pair<uint64_t, uint64_t>(b, a)}) {
        vk::Known::Twin& twin = known.twins[address];
        twin.other = other;
        twin.size = size;
        twin.kind = kind;
        twin.scrolls.assign(scrolls, scrolls + scrollCount);
        twin.stride = 0;
        twin.parts.clear();
        twin.figure = 0;
        twin.thing = 0;
    }
}

void TellFigure(uint64_t address, uint64_t figure) {
    vk::Known& known = vk::GetKnown();
    std::lock_guard<std::mutex> lock(known.mutex);
    const auto it = known.twins.find(address);
    if (it != known.twins.end()) {
        it->second.figure = figure;
        const auto other = known.twins.find(it->second.other);
        if (other != known.twins.end()) {
            other->second.figure = figure;
        }
    }
}

void TellThing(uint64_t address, uint64_t thing) {
    vk::Known& known = vk::GetKnown();
    std::lock_guard<std::mutex> lock(known.mutex);
    const auto it = known.twins.find(address);
    if (it != known.twins.end()) {
        it->second.thing = thing;
    }
}

void TellOrder(uint64_t address, uint32_t stride, uint32_t room, const uint32_t* things, size_t count) {
    vk::Known& known = vk::GetKnown();
    std::lock_guard<std::mutex> lock(known.mutex);
    const auto it = known.twins.find(address);
    if (it != known.twins.end()) {
        it->second.stride = stride;
        it->second.room = room;
        it->second.things.assign(things, things + count);
    }
}

void TellLists(uint64_t address, const ListPart* parts, size_t partCount, const uint32_t* things, size_t count) {
    vk::Known& known = vk::GetKnown();
    std::lock_guard<std::mutex> lock(known.mutex);
    const auto it = known.twins.find(address);
    if (it != known.twins.end()) {
        it->second.parts.assign(parts, parts + partCount);
        it->second.things.assign(things, things + count);
    }
}

void TellHandle(uint32_t handle) { vk::s_Handles.Add(handle); }

void RemoveTwinBytes(uint64_t a) {
    vk::Known& known = vk::GetKnown();
    std::lock_guard<std::mutex> lock(known.mutex);
    const auto it = known.twins.find(a);
    if (it != known.twins.end()) {
        const uint64_t other = it->second.other;
        known.twins.erase(it);
        known.twins.erase(other);
    }
}

void NameBytes(const void* address, size_t size, const BytesName& name) {
    vk::Known& known = vk::GetKnown();
    if (known.wantsNames && address != nullptr) {
        std::lock_guard<std::mutex> lock(known.mutex);
        known.names[reinterpret_cast<uint64_t>(address)] = {static_cast<uint32_t>(size), name};
    }
}
bool WantsNames() { return vk::GetKnown().wantsNames; }
void SetWantsNames(bool wants) {
    vk::Known& known = vk::GetKnown();
    if (known.wantsNames.exchange(wants) && !wants) {
        std::lock_guard<std::mutex> lock(known.mutex);
        known.names.clear();
    }
}

}  // namespace gfx
}  // namespace pce
