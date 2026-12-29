// Scripts calling native functions with every kind of argument the game uses: many arguments, floats and integers mixed
// past the fourth, doubles, 64-bit numbers, signed/unsigned sub-32-bit integers and bools (in registers and spilled),
// vectors and Color4f (128-bit float32x4_t) by value and returned, Color4u8 (CAK | ALLINTS), Pod16, Handle24,
// Vec3NoDtor onto unaligned script locals, CScriptAny (ttQuestion ?&in / ?&out), methods and virtual methods.
#include <arm_neon.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include "angelscript.h"
#include "scriptany/scriptany.h"

struct Vec {
    float32x4_t v;
    Vec() : v(vdupq_n_f32(0)) {}
    Vec(float x, float y, float z) : v{x, y, z, 0} {}
    Vec(const Vec& o) : v(o.v) {}
    Vec& operator=(const Vec& o) { v = o.v; return *this; }
    ~Vec() {}
    float get(int i) const { return v[i]; }
    Vec plus(const Vec& o) const { Vec r; r.v = vaddq_f32(v, o.v); return r; }
};

struct Vec3NoDtor {
    float32x4_t v;
    Vec3NoDtor() : v(vdupq_n_f32(0)) {}
    Vec3NoDtor(float x, float y, float z) : v{x, y, z, 0} {}
    Vec3NoDtor(const Vec3NoDtor& o) : v(o.v) {}
    Vec3NoDtor& operator=(const Vec3NoDtor& o) { v = o.v; return *this; }
    float get(int i) const { return v[i]; }
};

struct Color4f {
    float32x4_t v;
    Color4f& operator=(const Color4f& o) { v = o.v; return *this; }
    float r() const { return v[0]; }
    float g() const { return v[1]; }
    float b() const { return v[2]; }
    float a() const { return v[3]; }
};

struct Color4u8 {
    uint8_t r, g, b, a;
    Color4u8& operator=(const Color4u8& o) { r = o.r; g = o.g; b = o.b; a = o.a; return *this; }
    void Set(uint8_t rr, uint8_t gg, uint8_t bb, uint8_t aa) { r = rr; g = gg; b = bb; a = aa; }
    Color4u8 ToSrgb() const {
        return Color4u8{
            static_cast<uint8_t>(r > 0 ? r - 1 : 0),
            static_cast<uint8_t>(g < 255 ? g + 1 : 255),
            b,
            a,
        };
    }
};

struct Pod16 {
    uint64_t lo;
    uint64_t hi;
};

struct Handle24 {
    uint64_t a;
    uint64_t b;
    uint64_t c;
};

struct Base {
    virtual ~Base() {}
    virtual float scale(float a, int b, double c) { return a * b + (float)c + bias; }
    float bias = 0.5f;
};
static Base s_Base;
static Base* GetBase() { return &s_Base; }

static int s_Failed, s_Checks;
static void Check(bool ok, int id) {
    ++s_Checks;
    if (!ok) {
        ++s_Failed;
        printf("check %d failed\n", id);
    }
}

static float Mixed(int a, float b, int c, float d, float e, int f, double g, asINT64 h, bool i, float j) {
    return a + b * 10 + c * 100 + d * 1000 + e * 2 + f * 3 + (float)g + (float)h + (i ? 0.25f : 0) + j;
}
static Vec Blend(Vec a, float t, Vec b, int n) {
    Vec r;
    r.v = vaddq_f32(vmulq_n_f32(a.v, t), vmulq_n_f32(b.v, (float)n));
    return r;
}
static double Half(double x) { return x / 2; }
static asINT64 Big(asINT64 a, unsigned b) { return a * b; }
static bool Not(bool a) { return !a; }
static signed char Small(signed char a, short b) { return (signed char)(a - b); }

static void Make(float x, float y, float z, Vec* p) { new (p) Vec(x, y, z); }
static void MakeEmpty(Vec* p) { new (p) Vec; }
static void MakeCopy(const Vec& o, Vec* p) { new (p) Vec(o); }
static void Drop(Vec* p) { p->~Vec(); }

static void NoopDrop(void*) {}
static void MakeV3(float x, float y, float z, Vec3NoDtor* p) { new (p) Vec3NoDtor(x, y, z); }
static void MakeV3Empty(Vec3NoDtor* p) { new (p) Vec3NoDtor; }
static void MakeV3Copy(const Vec3NoDtor& o, Vec3NoDtor* p) { new (p) Vec3NoDtor(o); }
static Vec3NoDtor MakeVec3Val(float x, float y, float z) { return Vec3NoDtor(x, y, z); }

static void MakeC4f(float r, float g, float b, float a, Color4f* p) { p->v = float32x4_t{r, g, b, a}; }
static void MakeC4fEmpty(Color4f* p) { p->v = vdupq_n_f32(0); }
static Color4f Color4fMix(Color4f a, float t, Color4f b) {
    Color4f r;
    r.v = vaddq_f32(vmulq_n_f32(a.v, 1.0f - t), vmulq_n_f32(b.v, t));
    return r;
}
static Color4f Color4fSpill(float f0, float f1, float f2, float f3, float f4, float f5, float f6, Color4f c) {
    Color4f r;
    r.v = float32x4_t{c.v[0] + f0 + f1 + f2, c.v[1] + f3 + f4, c.v[2] + f5, c.v[3] + f6};
    return r;
}

static void MakeC4u(uint8_t r, uint8_t g, uint8_t b, uint8_t a, Color4u8* p) { p->r = r; p->g = g; p->b = b; p->a = a; }
static void MakeC4uEmpty(Color4u8* p) { p->r = p->g = p->b = p->a = 0; }
static Color4u8 Color4u8Lerp(const Color4u8& a, const Color4u8& b, float t) {
    return Color4u8{
        static_cast<uint8_t>(a.r + (b.r - a.r) * t),
        static_cast<uint8_t>(a.g + (b.g - a.g) * t),
        static_cast<uint8_t>(a.b + (b.b - a.b) * t),
        static_cast<uint8_t>(a.a + (b.a - a.a) * t),
    };
}
static uint32_t Color4u8Sum(Color4u8 c) { return (uint32_t)c.r + c.g + c.b + c.a; }

static Pod16 MakePod16(uint64_t lo, uint64_t hi) { return Pod16{lo, hi}; }
static uint64_t CheckPod16(Pod16 p, uint64_t x) { return p.lo + p.hi + x; }

static Handle24 MakeHandle24(uint64_t a, uint64_t b, uint64_t c) { return Handle24{a, b, c}; }
static uint64_t CheckHandle24(Handle24 h, uint64_t x) { return h.a + h.b * 2 + h.c * 3 + x; }

static uint64_t SmallTypes(uint8_t u1, uint16_t u2, int8_t s1, int16_t s2, bool b1, uint8_t u3, uint16_t u4,
                           int8_t s3, int16_t s4, bool b2) {
    return (uint64_t)u1 + (uint64_t)u2 * 10 + (int64_t)s1 * 100 + (int64_t)s2 * 1000 + (b1 ? 5 : 0) +
           (uint64_t)u3 * 2 + (uint64_t)u4 * 3 + (int64_t)s3 * 7 + (int64_t)s4 * 11 + (b2 ? 13 : 0);
}

static void Message(const asSMessageInfo* m, void*) { printf("%d: %s\n", m->row, m->message); }

int main() {
    asSetGlobalMemoryFunctions(malloc, free);  // the game sets its own; there is no default
    asIScriptEngine* e = asCreateScriptEngine();
    int bad = 0;
    auto r = [&](int x) { if (x < 0) { ++bad; printf("registration error %d\n", x); } };
    r(e->SetMessageCallback(asFUNCTION(Message), nullptr, asCALL_CDECL));
    RegisterScriptAny(e);

    r(e->RegisterObjectType("Vec", sizeof(Vec), asOBJ_VALUE | asOBJ_APP_CLASS_CDAK));
    r(e->RegisterObjectBehaviour("Vec", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(MakeEmpty), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Vec", asBEHAVE_CONSTRUCT, "void f(float,float,float)", asFUNCTION(Make), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Vec", asBEHAVE_CONSTRUCT, "void f(const Vec &in)", asFUNCTION(MakeCopy), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Vec", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(Drop), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectMethod("Vec", "Vec &opAssign(const Vec &in)", asMETHOD(Vec, operator=), asCALL_THISCALL));
    r(e->RegisterObjectMethod("Vec", "float get(int) const", asMETHOD(Vec, get), asCALL_THISCALL));
    r(e->RegisterObjectMethod("Vec", "Vec opAdd(const Vec &in) const", asMETHOD(Vec, plus), asCALL_THISCALL));

    r(e->RegisterObjectType("Vec3NoDtor", sizeof(Vec3NoDtor), asOBJ_VALUE | asOBJ_APP_CLASS_CK | asOBJ_APP_CLASS_COPY_CONSTRUCTOR | asOBJ_APP_CLASS_ALLFLOATS));
    r(e->RegisterObjectBehaviour("Vec3NoDtor", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(MakeV3Empty), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Vec3NoDtor", asBEHAVE_CONSTRUCT, "void f(float,float,float)", asFUNCTION(MakeV3), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Vec3NoDtor", asBEHAVE_CONSTRUCT, "void f(const Vec3NoDtor &in)", asFUNCTION(MakeV3Copy), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Vec3NoDtor", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(NoopDrop), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectMethod("Vec3NoDtor", "Vec3NoDtor &opAssign(const Vec3NoDtor &in)", asMETHOD(Vec3NoDtor, operator=), asCALL_THISCALL));
    r(e->RegisterObjectMethod("Vec3NoDtor", "float get(int) const", asMETHOD(Vec3NoDtor, get), asCALL_THISCALL));

    r(e->RegisterObjectType("Color4f", sizeof(Color4f), asOBJ_VALUE | asOBJ_APP_CLASS_C | asOBJ_APP_CLASS_ALLFLOATS));
    r(e->RegisterObjectBehaviour("Color4f", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(MakeC4fEmpty), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Color4f", asBEHAVE_CONSTRUCT, "void f(float,float,float,float)", asFUNCTION(MakeC4f), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Color4f", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(NoopDrop), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectMethod("Color4f", "Color4f &opAssign(const Color4f &in)", asMETHOD(Color4f, operator=), asCALL_THISCALL));
    r(e->RegisterObjectMethod("Color4f", "float get_r() const property", asMETHOD(Color4f, r), asCALL_THISCALL));
    r(e->RegisterObjectMethod("Color4f", "float get_g() const property", asMETHOD(Color4f, g), asCALL_THISCALL));
    r(e->RegisterObjectMethod("Color4f", "float get_b() const property", asMETHOD(Color4f, b), asCALL_THISCALL));
    r(e->RegisterObjectMethod("Color4f", "float get_a() const property", asMETHOD(Color4f, a), asCALL_THISCALL));

    r(e->RegisterObjectType("Color4u8", sizeof(Color4u8), asOBJ_VALUE | asOBJ_APP_CLASS_CA | asOBJ_APP_CLASS_ALLINTS));
    r(e->RegisterObjectBehaviour("Color4u8", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(MakeC4uEmpty), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Color4u8", asBEHAVE_CONSTRUCT, "void f(uint8,uint8,uint8,uint8)", asFUNCTION(MakeC4u), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectBehaviour("Color4u8", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(NoopDrop), asCALL_CDECL_OBJLAST));
    r(e->RegisterObjectMethod("Color4u8", "Color4u8 &opAssign(const Color4u8 &in)", asMETHOD(Color4u8, operator=), asCALL_THISCALL));
    r(e->RegisterObjectProperty("Color4u8", "uint8 r", offsetof(Color4u8, r)));
    r(e->RegisterObjectProperty("Color4u8", "uint8 g", offsetof(Color4u8, g)));
    r(e->RegisterObjectProperty("Color4u8", "uint8 b", offsetof(Color4u8, b)));
    r(e->RegisterObjectProperty("Color4u8", "uint8 a", offsetof(Color4u8, a)));
    r(e->RegisterObjectMethod("Color4u8", "void Set(uint8,uint8,uint8,uint8)", asMETHOD(Color4u8, Set), asCALL_THISCALL));
    r(e->RegisterObjectMethod("Color4u8", "Color4u8 ToSrgb() const", asMETHOD(Color4u8, ToSrgb), asCALL_THISCALL));

    r(e->RegisterObjectType("Pod16", sizeof(Pod16), asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS | asOBJ_APP_CLASS_ALLINTS));
    r(e->RegisterObjectProperty("Pod16", "uint64 lo", offsetof(Pod16, lo)));
    r(e->RegisterObjectProperty("Pod16", "uint64 hi", offsetof(Pod16, hi)));

    r(e->RegisterObjectType("Handle24", sizeof(Handle24), asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS | asOBJ_APP_CLASS_ALLINTS));
    r(e->RegisterObjectProperty("Handle24", "uint64 a", offsetof(Handle24, a)));
    r(e->RegisterObjectProperty("Handle24", "uint64 b", offsetof(Handle24, b)));
    r(e->RegisterObjectProperty("Handle24", "uint64 c", offsetof(Handle24, c)));

    r(e->RegisterObjectType("Base", 0, asOBJ_REF | asOBJ_NOCOUNT));
    r(e->RegisterObjectMethod("Base", "float scale(float, int, double)", asMETHOD(Base, scale), asCALL_THISCALL));
    r(e->RegisterGlobalFunction("Base@ GetBase()", asFUNCTION(GetBase), asCALL_CDECL));
    r(e->RegisterGlobalFunction("void Check(bool, int)", asFUNCTION(Check), asCALL_CDECL));
    r(e->RegisterGlobalFunction("float Mixed(int,float,int,float,float,int,double,int64,bool,float)", asFUNCTION(Mixed), asCALL_CDECL));
    r(e->RegisterGlobalFunction("Vec Blend(Vec, float, Vec, int)", asFUNCTION(Blend), asCALL_CDECL));
    r(e->RegisterGlobalFunction("double Half(double)", asFUNCTION(Half), asCALL_CDECL));
    r(e->RegisterGlobalFunction("int64 Big(int64, uint)", asFUNCTION(Big), asCALL_CDECL));
    r(e->RegisterGlobalFunction("bool Not(bool)", asFUNCTION(Not), asCALL_CDECL));
    r(e->RegisterGlobalFunction("int8 Small(int8, int16)", asFUNCTION(Small), asCALL_CDECL));
    r(e->RegisterGlobalFunction("Vec3NoDtor MakeVec3Val(float,float,float)", asFUNCTION(MakeVec3Val), asCALL_CDECL));
    r(e->RegisterGlobalFunction("Color4f Color4fMix(Color4f, float, Color4f)", asFUNCTION(Color4fMix), asCALL_CDECL));
    r(e->RegisterGlobalFunction("Color4f Color4fSpill(float,float,float,float,float,float,float,Color4f)", asFUNCTION(Color4fSpill), asCALL_CDECL));
    r(e->RegisterGlobalFunction("Color4u8 Color4u8Lerp(const Color4u8 &in, const Color4u8 &in, float)", asFUNCTION(Color4u8Lerp), asCALL_CDECL));
    r(e->RegisterGlobalFunction("uint Color4u8Sum(Color4u8)", asFUNCTION(Color4u8Sum), asCALL_CDECL));
    r(e->RegisterGlobalFunction("Pod16 MakePod16(uint64, uint64)", asFUNCTION(MakePod16), asCALL_CDECL));
    r(e->RegisterGlobalFunction("uint64 CheckPod16(Pod16, uint64)", asFUNCTION(CheckPod16), asCALL_CDECL));
    r(e->RegisterGlobalFunction("Handle24 MakeHandle24(uint64, uint64, uint64)", asFUNCTION(MakeHandle24), asCALL_CDECL));
    r(e->RegisterGlobalFunction("uint64 CheckHandle24(Handle24, uint64)", asFUNCTION(CheckHandle24), asCALL_CDECL));
    r(e->RegisterGlobalFunction("uint64 SmallTypes(uint8,uint16,int8,int16,bool,uint8,uint16,int8,int16,bool)", asFUNCTION(SmallTypes), asCALL_CDECL));

    const char* code = R"(
void main() {
  for (int k = 0; k < 200; k++) {
    Check(Mixed(1, 2, 3, 4, 5, 6, 7.0, 8, true, 9) == 1 + 20 + 300 + 4000 + 10 + 18 + 7 + 8 + 0.25f + 9, 1);
    Vec v = Blend(Vec(1, 2, 3), 2.0f, Vec(10, 20, 30), 3);
    Check(v.get(0) == 32 && v.get(1) == 64 && v.get(2) == 96, 2);
    Vec w = v + Vec(1, 1, 1);
    Check(w.get(0) == 33 && w.get(2) == 97, 3);
    Check(Half(5.0) == 2.5, 4);
    Check(Big(5000000000, 3) == 15000000000, 5);
    Check(!Not(true) && Not(false), 6);
    Check(Small(-100, 20) == -120, 7);
    Check(GetBase().scale(1.5f, 4, 2.0) == 8.5f, 8);

    // 9: Color4f 128-bit NEON vector passed & returned in q registers.
    Color4f cf = Color4fMix(Color4f(1.0f, 2.0f, 3.0f, 4.0f), 0.5f, Color4f(5.0f, 6.0f, 7.0f, 8.0f));
    Check(cf.r == 3.0f && cf.g == 4.0f && cf.b == 5.0f && cf.a == 6.0f, 9);

    // 10: Color4f spilled onto the stack past v7.
    Color4f cs = Color4fSpill(1, 2, 3, 4, 5, 6, 7, Color4f(10, 20, 30, 40));
    Check(cs.r == 16.0f && cs.g == 29.0f && cs.b == 36.0f && cs.a == 47.0f, 10);

    // 11: Color4u8 (CAK | ALLINTS) construct, mutate, pass by value, return by value.
    uint8 pad = 255;
    Color4u8 c1(200, 100, 50, pad);
    c1.Set(255, 128, 64, 255);
    Color4u8 c2 = c1.ToSrgb();
    Check(c2.r == 254 && c2.g == 129 && c2.b == 64 && c2.a == 255, 11);
    Color4u8 c3 = Color4u8Lerp(Color4u8(0, 0, 0, 0), Color4u8(100, 200, 50, 250), 0.5f);
    Check(c3.r == 50 && c3.g == 100 && c3.b == 25 && c3.a == 125 && Color4u8Sum(c3) == 300, 12);

    // 13: Vec3NoDtor onto unaligned script local.
    uint8 unalign = 7;
    Vec3NoDtor v3 = MakeVec3Val(11.0f, 22.0f, 33.0f);
    Check(unalign == 7 && v3.get(0) == 11.0f && v3.get(1) == 22.0f && v3.get(2) == 33.0f, 13);

    // 14: Pod16 (16-byte trivial integer struct) passed & returned by value.
    Pod16 p16 = MakePod16(0x1122334455667788, 0x0102030405060708);
    Check(p16.lo == 0x1122334455667788 && p16.hi == 0x0102030405060708, 14);
    Check(CheckPod16(p16, 1) == 0x122436485a6c7e91, 15);

    // 16: Handle24 (24-byte trivial struct, sret & passed by hidden reference).
    Handle24 h24 = MakeHandle24(10, 20, 30);
    Check(h24.a == 10 && h24.b == 20 && h24.c == 30 && CheckHandle24(h24, 5) == 145, 16);

    // 17: Unsigned/signed sub-32-bit integers & bools in registers and spilled past x7.
    uint64 st = SmallTypes(255, 60000, -10, -2, true, 250, 1000, -5, 3, true);
    Check(st == 255 + 600000 - 1000 - 2000 + 5 + 500 + 3000 - 35 + 33 + 13, 17);

    // 18-20: CScriptAny (ttQuestion ?&in / ?&out) for primitives, value types, and object handles.
    any aInt;
    int64 iv = 1234567890123;
    aInt.store(iv);
    int64 ivOut = 0;
    Check(aInt.retrieve(ivOut) && ivOut == 1234567890123, 18);

    any aDbl;
    double dv = 3.25;
    aDbl.store(dv);
    double dvOut = 0;
    Check(aDbl.retrieve(dvOut) && dvOut == 3.25, 19);

    any aBool;
    bool bv = true;
    aBool.store(bv);
    bool bvOut = false;
    Check(aBool.retrieve(bvOut) && bvOut, 20);

    any aVec;
    aVec.store(v);
    Vec vOut;
    Check(aVec.retrieve(vOut) && vOut.get(0) == 32 && vOut.get(1) == 64 && vOut.get(2) == 96, 21);

    any aCol;
    aCol.store(cf);
    Color4f cfOut;
    Check(aCol.retrieve(cfOut) && cfOut.r == 3.0f && cfOut.a == 6.0f, 22);

    any aC8;
    aC8.store(c2);
    Color4u8 c8Out;
    Check(aC8.retrieve(c8Out) && c8Out.r == 254 && c8Out.g == 129 && c8Out.a == 255, 23);

    any aObj;
    Base@ bRef = GetBase();
    aObj.store(@bRef);
    Base@ bOut = null;
    Check(aObj.retrieve(@bOut) && bOut !is null && bOut is bRef, 24);
  }
}
)";
    asIScriptModule* m = e->GetModule("t", asGM_ALWAYS_CREATE);
    m->AddScriptSection("t", code);
    if (m->Build() < 0) return 3;
    asIScriptContext* c = e->CreateContext();
    c->Prepare(m->GetFunctionByDecl("void main()"));
    int x = c->Execute();
    if (x != asEXECUTION_FINISHED) {
        printf("stopped: %d %s\n", x, c->GetExceptionString() ? c->GetExceptionString() : "");
        return 4;
    }
    printf("%d checks, %d failed, %d registration errors\n", s_Checks, s_Failed, bad);
    c->Release();
    e->Release();
    return s_Failed || bad || s_Checks != 24 * 200;
}
