// Emitter sets: what the game holds a handle to.

#include <new>

#include "emitter.h"

namespace nn {
namespace vfx {
namespace detail {

bool EmitterSetWork::Initialize(SystemWork* system, const EmitterSetFile* file, s32 resourceId, s32 group) {
    const s32 createId = m_CreateId;
    memset(static_cast<void*>(this), 0, sizeof(*this));
    m_CreateId = createId;
    m_System = system;
    m_Group = group;
    m_ResourceId = resourceId;
    m_pEmitterSetResource = const_cast<EmitterSetFile*>(file);
    m_Matrix = Matrix::Identity();
    m_Scale = vdupq_n_f32(1.0f);
    const f32 white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    memcpy(&m_Color, white, sizeof(white));
    m_ColorScale[0] = m_ColorScale[1] = {1.0f, 1.0f, 1.0f, 1.0f};
    m_EmissionRatio = m_EmissionInterval = m_LifeScale = 1.0f;
    m_IsCalc = m_IsDraw = true;
    m_Seed = Random(static_cast<u32>(createId)).GetBits();

    m_Emitters = Allocate<EmitterWork*>(system->GetHeap(), file->m_EmitterCount);
    if (m_Emitters == nullptr) {
        return false;
    }
    m_CreatedEmitterCount = file->m_EmitterCount;
    for (s32 i = 0; i < file->m_EmitterCount; i++) {
        EmitterWork* emitter = system->AllocateEmitter();
        if (emitter == nullptr) {
            break;  // the set runs with those there was room for
        }
        emitter->Initialize(system, this, &file->emitters[i], nullptr, -1);
        m_Emitters[i] = emitter;
        m_EmitterCount++;
    }
    m_IsReady = true;
    m_IsUsed = true;
    return m_EmitterCount > 0 || file->m_EmitterCount == 0;
}

void EmitterSetWork::Finalize() {
    for (s32 i = 0; i < m_CreatedEmitterCount; i++) {
        if (m_Emitters[i] != nullptr) {
            m_Emitters[i]->Finalize();
            m_Emitters[i] = nullptr;
        }
    }
    if (m_Emitters != nullptr) {
        m_System->GetHeap()->Free(m_Emitters);
        m_Emitters = nullptr;
    }
    m_CreatedEmitterCount = 0;
    m_EmitterCount = 0;
    m_IsReady = false;
    m_IsUsed = false;
    m_CreateId = 0;  // no handle's
}

void EmitterSetWork::Calculate(f32 rate) {
    if (!(rate > 0.0f) || m_IsKilled) {
        return;
    }
    rate = std::min(rate, 100.0f);
    for (s32 i = 0; i < m_CreatedEmitterCount; i++) {
        EmitterWork* emitter = m_Emitters[i];
        if (emitter == nullptr) {
            continue;
        }
        emitter->Calculate(rate);
        if (emitter->IsFinished()) {
            m_Emitters[i] = nullptr;
            emitter->Finalize();
            m_EmitterCount--;
        }
    }
}

namespace {

EmitterSetWork* ToWork(EmitterSet* set) { return static_cast<EmitterSetWork*>(set); }

template <typename Function>
void ForEachEmitter(EmitterWork* emitter, const Function& function) {
    function(emitter);
    for (EmitterWork* child = emitter->GetFirstChild(); child != nullptr; child = child->GetNext()) {
        ForEachEmitter(child, function);
    }
}

}  // namespace

}  // namespace detail

using detail::ToWork;

Emitter* EmitterSet::GetAliveEmitter(s32 index) { return ToWork(this)->GetEmitter(index); }

/** An emitter of the first level that does not end by itself makes the set endless. */
bool EmitterSet::IsLoop() const {
    const detail::EmitterSetFile& file = static_cast<const detail::EmitterSetWork*>(this)->GetFile();
    for (s32 i = 0; i < file.m_EmitterCount; i++) {
        const detail::EmitterData& data = *file.emitters[i].data;
        if (!data.isOneTime || data.isInfinite) {
            return true;
        }
    }
    return false;
}

void EmitterSet::Fade() {
    if (m_IsFadeRequest) {
        return;
    }
    m_IsFadeRequest = true;
    for (s32 i = 0; i < m_CreatedEmitterCount; i++) {
        if (detail::EmitterWork* emitter = ToWork(this)->GetEmitter(i)) {
            emitter->Fade();
        }
    }
}

void EmitterSet::Kill(bool immediate) {
    detail::EmitterSetWork* work = ToWork(this);
    if (!work->m_IsUsed) {
        return;
    }
    if (immediate) {
        work->Finalize();
    } else {
        // The next Calculate takes it away.
        work->m_IsKilled = true;
        m_IsDraw = false;
    }
}

void EmitterSet::SetEmissionRatioScale(f32 scale) { ToWork(this)->m_EmissionRatio = detail::Clamp(scale, 0.0f, 1.0f); }

void EmitterSet::SetEmissionIntervalScale(f32 scale) {
    ToWork(this)->m_EmissionInterval = detail::Clamp(scale, 1.0f, 1.0e6f);
}

void EmitterSet::SetParticleLifeScale(f32 scale) { ToWork(this)->m_LifeScale = detail::Clamp(scale, 0.0f, 1.0f); }

void EmitterSet::SetEmitterColor0(const nn::util::neon::Vector4fType& color) {
    memcpy(&ToWork(this)->m_ColorScale[0], &color, sizeof(detail::Vec4));
}

void EmitterSet::SetEmitterColor1(const nn::util::neon::Vector4fType& color) {
    memcpy(&ToWork(this)->m_ColorScale[1], &color, sizeof(detail::Vec4));
}

void EmitterSet::SetEmitterVisible(const char* name, bool visible) {
    for (s32 i = 0; name != nullptr && i < m_CreatedEmitterCount; i++) {
        if (detail::EmitterWork* first = ToWork(this)->GetEmitter(i)) {
            detail::ForEachEmitter(first, [&](detail::EmitterWork* emitter) {
                if (strcmp(emitter->GetData().name, name) == 0) {
                    emitter->SetVisible(visible);
                }
            });
        }
    }
}

void EmitterSet::SetMatrix(const nn::util::MatrixRowMajor4x3fType& matrix) {
    detail::Matrix& m = ToWork(this)->m_Matrix;
    for (int i = 0; i < 3; i++) {
        m.axes[i] = detail::ToVec3(matrix._m.val[i]);
    }
    m.position = detail::ToVec3(matrix._m.val[3]);
    m_Position = detail::ToNeon(m.position, 1.0f);
    m_Scale = detail::ToNeon({detail::Length(m.axes[0]), detail::Length(m.axes[1]), detail::Length(m.axes[2])}, 1.0f);
}

void EmitterSet::ForceCalc(s32 numLoop) {
    // The set stays, even empty, until the system's next Calculate: the caller goes on using it.
    for (s32 i = detail::Clamp(numLoop, 0, 36000); i > 0 && m_EmitterCount > 0; i--) {
        ToWork(this)->Calculate(1.0f);
    }
}

EmitterSet* Handle::GetEmitterSet() { return IsValid() ? m_pEmitterSet : nullptr; }

const EmitterSet* Handle::GetEmitterSet() const { return IsValid() ? m_pEmitterSet : nullptr; }

}  // namespace vfx
}  // namespace nn
