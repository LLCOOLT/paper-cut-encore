// Runs every emitter set of every effect file without drawing: the particles stay finite and within their limits, equal
// runs give equal results whatever was in memory before, handles end with their sets, all memory comes back, a full heap
// and damaged files do no harm.
// usage: simulate [FILE...] (default: all), "quick" as a name leaves out the long damaged-file runs.

#include <math.h>

#include "common.h"
#include "vfx/emitter.h"

int g_Failures = 0;

using namespace nn::vfx;

namespace {

struct Run {
    uint64_t hash = 1469598103934665603ull;
    long long particles = 0;  // summed over the frames
    int mostParticles = 0, mostEmitters = 0;
    int calls[4] = {};  // emit, remove, calc, post

    void Add(const void* data, size_t size) {
        for (size_t i = 0; i < size; i++) {
            hash = (hash ^ static_cast<const unsigned char*>(data)[i]) * 1099511628211ull;
        }
    }
};
Run* s_Run;
bool s_IsDamaged;

nn::util::MatrixRowMajor4x3fType MakeMatrix(int frame) {
    nn::util::MatrixRowMajor4x3fType matrix;
    const float a = frame * 0.02f;
    const float rows[4][4] = {{2 * cosf(a), 0, -2 * sinf(a), 0}, {0, 2, 0, 0}, {2 * sinf(a), 0, 2 * cosf(a), 0},
                              {frame * 0.1f, 1.0f, 0, 0}};
    for (int i = 0; i < 4; i++) {
        matrix._m.val[i] = vld1q_f32(rows[i]);
    }
    return matrix;
}

void CheckEmitter(const detail::EmitterWork* emitter, const char* name, Run* run, int* emitters, int* particles) {
    const detail::Particles& p = emitter->GetParticles();
    (*emitters)++;
    *particles += p.count;
    for (int i = 0; i < p.count; i++) {
        const detail::Vec4 &a = p.position[i], &b = p.velocity[i], &c = p.scale[i], &r = p.rotation[i];
        const float sum = a.x + a.y + a.z + b.x + b.y + b.z + c.x + c.y + c.z + c.w + r.x + r.y + r.z;
        // Damaged values may send a particle far away, but never to infinity.
        const bool isFar = fabsf(a.x) > 1.0e5f || fabsf(a.y) > 1.0e5f || fabsf(a.z) > 1.0e5f;
        if (!isfinite(sum) || (isFar && !s_IsDamaged)) {
            CHECK(false, "%s %s: particle %d at %g %g %g, velocity %g %g %g", name, emitter->GetData().name, i, a.x, a.y, a.z,
                  b.x, b.y, b.z);
            break;
        }
    }
    if (p.count > 0) {
        run->Add(p.position, p.count * 16);
        run->Add(p.velocity, p.count * 16);
        run->Add(p.scale, p.count * 16);
        run->Add(p.random, p.count * 16);
        run->Add(p.rotation, p.count * 16);
        run->Add(p.color, p.count * 16);
        run->Add(p.matrix[1], p.count * 16);
    }
    run->Add(&emitter->m_Color, 12);
    run->Add(&emitter->m_Alpha, 4);
    for (const detail::EmitterWork* child = emitter->GetFirstChild(); child; child = child->GetNext()) {
        CheckEmitter(child, name, run, emitters, particles);
    }
}

void CheckSet(EmitterSet* set, const char* name, Run* run) {
    int emitters = 0, particles = 0;
    for (int i = 0; i < set->m_CreatedEmitterCount; i++) {
        if (Emitter* emitter = set->GetAliveEmitter(i)) {
            CheckEmitter(static_cast<detail::EmitterWork*>(emitter), name, run, &emitters, &particles);
        }
    }
    run->particles += particles;
    run->mostParticles = std::max(run->mostParticles, particles);
    run->mostEmitters = std::max(run->mostEmitters, emitters);
}

// Callbacks like the game's for its lights: they read what the game reads.
intptr_t s_NextLight, s_Lights;
bool OnEmit(ParticleEmitArg& arg) {
    s_Run->calls[0]++;
    s_Lights++;
    arg.pUserData = reinterpret_cast<void*>(++s_NextLight);
    return true;
}
bool OnRemove(ParticleRemoveArg& arg) {
    s_Run->calls[1]++;
    s_Lights--;
    CHECK(arg.pUserData != nullptr, "a particle without its user data");
    return true;
}
void OnCalc(ParticleCalcArg& arg) {
    s_Run->calls[2]++;
    Emitter* e = arg.pEmitter;
    const int i = arg.particleIndex;
    CHECK(i < e->GetParticleCount() && arg.frame >= 0 && arg.frame < arg.life, "particle %d, age %g of %g", i, arg.frame, arg.life);
    float32x4_t scale, color, rotation, emitterColor = {e->m_Color.x, e->m_Color.y, e->m_Color.z, 0};
    CalcParticleScale(e->m_pCalcWork, &scale, e->m_pEmitterRes, &e->m_pParticleScale[i], &e->m_pParticleRandom[i], arg.life, arg.frame);
    CalcParticleColor(e->m_pCalcWork, &color, e->m_pEmitterRes, &e->m_pParticleRandom[i], e->m_ColorWork, &emitterColor,
                      e->m_Alpha, arg.life, arg.frame);
    CalcParticleRotate(e->m_pCalcWork, &rotation, e->m_pEmitterRes, &e->m_pParticleRotate[i], &e->m_pParticleRandom[i], arg.frame);
    s_Run->Add(&scale, 16);
    s_Run->Add(&color, 16);
    s_Run->Add(&rotation, 16);
    s_Run->Add(&e->m_pParticlePos[i], 12);
    s_Run->Add(&e->m_pParticleMatX[i], 16);
}
void OnPostCalc(EmitterPostCalcArg& arg) {
    s_Run->calls[3]++;
    CHECK(arg.pEmitter->m_pEmitterRes->m_pCustomActionParam != nullptr, "a light without parameters");
    s_Run->Add(&arg.pEmitter->m_WorldPosition, 16);
    s_Run->Add(&arg.pEmitter->m_ScaleA, 8);
}

void SetCallbacks(System* system) {
    CallbackSet set;
    set.m_ParticleEmit = OnEmit;
    set.m_ParticleRemove = OnRemove;
    set.m_ParticleCalc = OnCalc;
    set.m_EmitterPostCalc = OnPostCalc;
    for (int i = CallbackId_CustomAction1; i <= CallbackId_CustomAction5; i++) {
        system->SetCallback(static_cast<CallbackId>(i), set);
    }
}

void Step(System* system, float rate = 1.0f) {
    system->BeginFrame();
    system->Calculate(0, rate, BufferSwapMode_Swap);
    system->SwapBuffer();
}

struct Totals {
    int sets = 0, emitters = 0, empty = 0, endless = 0, open = 0;
};

/** All sets of one file, one after another. */
Run RunFile(const std::string& name, unsigned char* data, int fill, float rate, Totals* totals, bool isDamaged = false) {
    Run run;
    s_Run = &run;
    s_IsDamaged = isDamaged;
    s_NextLight = s_Lights = 0;
    TestHeap heap(fill);
    {
        System system(MakeConfig(&heap));
        SetCallbacks(&system);
        const size_t before = heap.blocks.size();
        const bool entered = system.EntryResource(&heap, data, 3, false, nullptr);
        CHECK(entered || isDamaged, "%s could not be entered", name.c_str());
        CHECK(system.GetResource(3) != nullptr && system.GetResource(2) == nullptr, "the resource's flag");
        const detail::ResourceFile* file = detail::GetWork(&system)->GetResource(3);
        for (int i = 0; i < file->GetSetCount(); i++) {
            const char* setName = file->GetSet(i)->name;
            const int id = system.SearchEmitterSetId(setName, 3);
            CHECK(isDamaged || id == i, "%s is set %d, not %d", setName, id, i);
            Handle handle;
            if (!system.CreateEmitterSetId(&handle, i, 3, 0, nullptr, false)) {
                CHECK(isDamaged, "%s could not be created", setName);
                continue;
            }
            CHECK(handle.IsValid(), "%s: the handle", setName);
            // A damaged set can be without emitters; it goes at the next step.
            CHECK(isDamaged || handle.GetEmitterSet()->IsAlive(), "%s: no emitters", setName);
            Run own;
            s_Run = &own;
            const bool isLoop = handle.GetEmitterSet()->IsLoop();
            int frame = 0;
            const int frames = isDamaged ? 12 : 200;
            for (; frame < frames && handle.IsValid(); frame++) {
                handle.GetEmitterSet()->SetMatrix(MakeMatrix(frame));
                Step(&system, rate);
                if (handle.IsValid()) {
                    CheckSet(handle.GetEmitterSet(), setName, &own);
                }
            }
            if (totals != nullptr) {
                totals->sets++;
                totals->emitters += file->GetSet(i)->totalCount;
                totals->endless += isLoop;
                totals->empty += own.mostParticles == 0;
                if (own.mostParticles == 0) {
                    printf("  no particles in %d frames: %s %s\n", frames, name.c_str(), setName);
                }
                if (own.mostParticles > 1500 || own.mostEmitters > 300) {
                    printf("  large: %s %s: %d particles, %d emitters\n", name.c_str(), setName, own.mostParticles, own.mostEmitters);
                }
            }
            if (handle.IsValid()) {
                handle.GetEmitterSet()->Fade();
                CHECK(handle.GetEmitterSet()->m_IsFadeRequest, "the fade request");
            }
            // Longer than the longest life would take minutes; most are gone after this.
            const int limit = isDamaged ? 12 : 400;
            for (frame = 0; frame < limit && handle.IsValid(); frame++) {
                Step(&system, rate);
                if (handle.IsValid()) {
                    CheckSet(handle.GetEmitterSet(), setName, &own);
                }
            }
            if (handle.IsValid()) {
                if (totals != nullptr) {
                    totals->open++;
                }
                handle.GetEmitterSet()->Kill(true);
            }
            CHECK(!handle.IsValid() && handle.GetEmitterSet() == nullptr, "%s: the handle after the end", setName);
            CHECK(s_Lights == 0, "%s: %lld user data left", setName, static_cast<long long>(s_Lights));
            CHECK(detail::GetWork(&system)->GetUsedEmitterCount() == 0, "%s: emitters left", setName);
            run.Add(&own.hash, 8);
            run.particles += own.particles;
            for (int c = 0; c < 4; c++) {
                run.calls[c] += own.calls[c];
            }
            s_Run = &run;
        }
        system.ClearResource(&heap, 3);
        CHECK(heap.blocks.size() == before, "%s: %zu blocks after ClearResource, %zu before", name.c_str(), heap.blocks.size(), before);
    }
    CHECK(heap.blocks.empty(), "%s: %zu blocks left", name.c_str(), heap.blocks.size());
    return run;
}

/** Many sets at once, so that emitters and sets run out. */
void TestCrowd(const std::vector<unsigned char>& bytes) {
    printf("crowd\n");
    GuardedFile guarded(bytes);
    Run run;
    s_Run = &run;
    s_Lights = 0;
    TestHeap heap;
    {
        System system(MakeConfig(&heap));
        SetCallbacks(&system);
        system.EntryResource(&heap, guarded.data, 0, false, nullptr);
        const int sets = detail::GetWork(&system)->GetResource(0)->GetSetCount();
        std::vector<Handle> handles;
        int refused = 0;
        for (int i = 0; i < 0x280; i++) {
            Handle handle;
            refused += !system.CreateEmitterSetId(&handle, i % sets, 0, 0, nullptr, false);
            handles.push_back(handle);
            if (i % 40 == 0) {
                Step(&system);
            }
        }
        for (int frame = 0; frame < 60; frame++) {
            Step(&system);
        }
        const int used = detail::GetWork(&system)->GetUsedEmitterCount();
        printf("  %d of %zu refused, %d emitters in use\n", refused, handles.size(), used);
        CHECK(used <= 0x400, "more emitters than there are");
        for (size_t i = 0; i < handles.size(); i += 2) {
            if (handles[i].IsValid()) {
                handles[i].GetEmitterSet()->Kill(i % 4 == 0);
            }
        }
        Step(&system);
        for (size_t i = 0; i < handles.size(); i += 2) {
            CHECK(!handles[i].IsValid(), "a killed set's handle");
        }
        // The resource goes while its sets still run.
        system.ClearResource(&heap, 0);
        for (Handle& handle : handles) {
            CHECK(!handle.IsValid(), "a handle to a set without its resource");
        }
        Step(&system);
    }
    CHECK(heap.blocks.empty(), "%zu blocks left", heap.blocks.size());
    CHECK(s_Lights == 0, "user data left");
}

/** Every allocation in turn is the last that works. */
void TestFullHeap(const std::vector<unsigned char>& bytes) {
    printf("full heap\n");
    GuardedFile guarded(bytes);
    Run run;
    s_Run = &run;
    s_Lights = 0;
    for (int limit = 0; limit < 120; limit++) {
        TestHeap heap;
        heap.failsAfter = limit;
        {
            System system(MakeConfig(&heap));
            SetCallbacks(&system);
            system.EntryResource(&heap, guarded.data, 0, false, nullptr);
            Handle handles[12];
            for (int i = 0; i < 12; i++) {
                system.CreateEmitterSetId(&handles[i], i * 7, 0, 0, nullptr, false);
            }
            for (int frame = 0; frame < 20; frame++) {
                Step(&system);
            }
            system.ClearResource(&heap, 0);
        }
        CHECK(heap.blocks.empty(), "limit %d: %zu blocks left", limit, heap.blocks.size());
    }
}

/** What the game does besides: scales, colours, visibility, forced frames, other groups, missing things. */
void TestInterface(const std::vector<unsigned char>& bytes) {
    printf("interface\n");
    GuardedFile guarded(bytes);
    Run run;
    s_Run = &run;
    TestHeap heap;
    System system(MakeConfig(&heap));
    CHECK(system.SearchEmitterSetId("Unknown", 0) == -1, "a set of an empty resource");
    Handle handle;
    CHECK(!system.CreateEmitterSetId(&handle, 0, 0, 0, nullptr, false) && !handle.IsValid(), "a set of an empty resource");
    CHECK(system.EntryResource(&heap, guarded.data, 0, false, nullptr), "the resource");
    CHECK(system.SearchEmitterSetId("no such set", 0) == -1 && system.SearchEmitterSetId("x", 99) == -1, "a missing set");
    CHECK(!system.CreateEmitterSetId(&handle, 100000, 0, 0, nullptr, false), "a missing set");
    CHECK(!system.CreateEmitterSetId(&handle, -1, 0, 0, nullptr, false), "a missing set");
    CHECK(!system.CreateEmitterSetId(&handle, 0, 0, 64, nullptr, false), "a missing group");
    const int sets = detail::GetWork(&system)->GetResource(0)->GetSetCount();
    for (int i = 0; i < sets; i++) {
        if (!system.CreateEmitterSetId(&handle, i, 0, 2, nullptr, false)) {
            CHECK(false, "set %d", i);
            continue;
        }
        EmitterSet* set = handle.GetEmitterSet();
        const nn::util::neon::Vector4fType color = {{0.5f, 0.25f, 1.0f, 0.5f}};
        set->SetEmissionRatioScale(0.5f);
        set->SetEmissionIntervalScale(2.0f);
        set->SetParticleLifeScale(0.5f);
        set->SetEmitterColor0(color);
        set->SetEmitterColor1(color);
        set->SetMatrix(MakeMatrix(i));
        CHECK(fabsf(set->m_Scale[0] - 2.0f) < 1e-4f && fabsf(set->m_Scale[2] - 2.0f) < 1e-4f, "the set's scale");
        for (int j = 0; j < set->m_pEmitterSetResource->m_EmitterCount; j++) {
            Emitter* emitter = set->GetAliveEmitter(j);
            CHECK(emitter != nullptr && emitter->m_pEmitterSet == set, "emitter %d", j);
            CHECK(emitter->m_pUserData == nullptr, "user data of a new emitter");
        }
        CHECK(set->GetAliveEmitter(-1) == nullptr && set->GetAliveEmitter(1000) == nullptr, "an emitter that is not there");
        Step(&system);  // another group: nothing moves
        CHECK(set->GetAliveEmitter(0) == nullptr || set->GetAliveEmitter(0)->GetParticleCount() == 0, "the group");
        set->ForceCalc(40);
        CHECK(handle.IsValid(), "ForceCalc took the set away");
        system.Calculate(2, 0.5f, BufferSwapMode_Swap);
        if (handle.IsValid()) {
            handle.GetEmitterSet()->SetVisible(false);
            system.Calculate(2, 0.0f, BufferSwapMode_Swap);
            CHECK(!system.IsHasRenderingEmitter(2, ~0u), "a hidden set is drawn");
            handle.GetEmitterSet()->Kill(true);
        }
    }
}

void TestDamaged(const std::vector<std::string>& names, int rounds) {
    printf("damaged files\n");
    uint32_t state = 12345;
    const auto next = [&](size_t below) {
        state = state * 1664525 + 1013904223;
        return static_cast<size_t>((static_cast<uint64_t>(state >> 4) * below) >> 28);
    };
    for (const std::string& name : names) {
        std::vector<unsigned char> bytes = ReadEffectFile(name);
        // The first part holds the sections; what follows is not read here.
        const size_t part = std::min<size_t>(bytes.size(), 0x40000);
        for (int round = 0; round < rounds; round++) {
            std::vector<unsigned char> damaged(bytes.begin(), bytes.begin() + (round % 3 == 0 ? next(part - 0x40) + 0x40 : part));
            const uint32_t size = static_cast<uint32_t>(damaged.size());
            const int changes = 1 << (round % 9);
            for (int i = 0; i < changes; i++) {
                const size_t at = next(damaged.size() - 4) & ~3ull;
                const uint32_t values[] = {0, 0xffffffff, 0x7fc00000, 0x7f800000, 0x80000000, 1, 0x20, static_cast<uint32_t>(next(1u << 27)) * 32};
                const uint32_t value = values[next(8)];
                memcpy(&damaged[at], &value, 4);
            }
            // Offsets are the most interesting; every tag of a section may get another one.
            for (int i = 0; i < changes; i++) {
                const size_t start = next(damaged.size() - 0x40);
                for (size_t at = start & ~3ull; at + 0x20 <= damaged.size() && at < start + 0x3000; at += 4) {
                    if (memcmp(&damaged[at], "EMTR", 4) == 0 || memcmp(&damaged[at], "ESET", 4) == 0 || memcmp(&damaged[at], "EA", 2) == 0) {
                        const uint32_t value = static_cast<uint32_t>(next(2) ? next(0x400) * 4 : next(damaged.size()));
                        memcpy(&damaged[at + 4 + next(7) * 4], &value, 4);
                        break;
                    }
                }
            }
            memcpy(&damaged[0], bytes.data(), 0x18);
            memcpy(&damaged[0x1c], &size, 4);
            GuardedFile guarded(damaged);
            RunFile(name + "*", guarded.data, 0xcd, 1.0f, nullptr, true);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::vector<std::string> names;
    bool isQuick = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "quick") == 0) {
            isQuick = true;
        } else {
            names.push_back(argv[i]);
        }
    }
    if (names.empty()) {
        names = GetFileNames();
    }
    Totals totals;
    for (const std::string& name : names) {
        const std::vector<unsigned char> bytes = ReadEffectFile(name);
        CHECK(!bytes.empty(), "%s is not there", name.c_str());
        if (bytes.empty()) {
            continue;
        }
        GuardedFile file(bytes);
        const Run first = RunFile(name, file.data, 0xcd, 1.0f, &totals);
        const Run second = RunFile(name, file.data, 0x5a, 1.0f, nullptr);
        CHECK(first.hash == second.hash, "%s: two runs differ", name.c_str());
        RunFile(name, file.data, 0xcd, 0.5f, nullptr);
        CHECK(memcmp(file.data, bytes.data(), bytes.size()) == 0, "%s: the file was written to", name.c_str());
        printf("%s: %lld particle frames, callbacks %d %d %d %d\n", name.c_str(), first.particles, first.calls[0], first.calls[1],
               first.calls[2], first.calls[3]);
    }
    printf("%d sets, %d emitters; %d endless, %d without particles, %d still running 400 frames after Fade\n", totals.sets,
           totals.emitters, totals.endless, totals.empty, totals.open);
    const std::vector<unsigned char> bytes = ReadEffectFile("CMN");
    TestInterface(bytes);
    TestCrowd(bytes);
    TestFullHeap(bytes);
    if (!isQuick) {
        TestDamaged(names, 40);
    }
    printf(g_Failures ? "%d FAILURES\n" : "all passed\n", g_Failures);
    return g_Failures != 0;
}
