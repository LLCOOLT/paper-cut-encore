#pragma once
// The layout of an effect file (.ptcl, signature "VFXB"): a header and a tree of tagged sections. How each field was
// found, and which are guesses, is in docs/EFFECTS.md.

#include "types.h"

namespace nn {
namespace vfx {
namespace detail {

const u32 NoOffset = 0xffffffff;

constexpr u32 MakeTag(char a, char b, char c, char d) {
    return static_cast<u32>(static_cast<u8>(a)) | static_cast<u32>(static_cast<u8>(b)) << 8 |
           static_cast<u32>(static_cast<u8>(c)) << 16 | static_cast<u32>(static_cast<u8>(d)) << 24;
}

/** The start of every section. The offsets count from the section's own start. */
struct SectionHeader {
    u32 tag;
    u32 size;
    u32 childOffset;
    u32 nextOffset;
    u32 attributeOffset;
    u32 dataOffset;
    u32 reserved;
    u32 childCount;
};
static_assert(sizeof(SectionHeader) == 0x20, "SectionHeader layout");

const int NameSize = 0x40;
const int MaxKeys = 8;

/** What moves an emitter's particles. */
enum CalcType {
    CalcType_Cpu = 0,         // the library, step by step
    CalcType_VertexShader = 1,  // the vertex shader, from the start values and the age
    CalcType_StreamOut = 2,   // the console's compute shader; here the library does the same calculation
};

/** What a particle's coordinates are relative to. */
enum FollowType {
    FollowType_All = 0,       // the emitter's matrix of the frame
    FollowType_None = 1,      // the emitter's matrix at the particle's birth
    FollowType_Position = 2,  // the birth's axes at the emitter's place of the frame
};

enum ShapeType {
    ShapeType_Point = 0,
    ShapeType_Circle = 1,
    ShapeType_CircleDivided = 2,
    ShapeType_CircleFilled = 3,
    ShapeType_Sphere = 4,
    ShapeType_SphereDivided = 5,
    ShapeType_SpherePoints = 6,
    ShapeType_SphereFilled = 7,
    ShapeType_Cylinder = 8,
    ShapeType_CylinderFilled = 9,
    ShapeType_Box = 10,
    ShapeType_BoxFilled = 11,
    ShapeType_Line = 12,
    ShapeType_LineDivided = 13,
    ShapeType_Rectangle = 14,
    ShapeType_Primitive = 15,
};

/** A particle's value at one time: `time` is 0 to 1 in the emitter's own keys, frames in the curves (EA..). */
struct Key {
    f32 x, y, z, time;
};

/** One texture of an emitter. */
struct TextureData {
    u64 id;  // into the name table (GTNT); all ones: none
    u8 wrapU, wrapV, wrapW, filter;
    f32 maxLod;
    f32 lodBias;
    u8 pad_14[0x20 - 0x14];
};

/**
 * An emitter's data. Up to 0x750 it is the shaders' block "sysEmitterStaticUniformBlock" as it is; the words the file
 * leaves zero are filled in by the library.
 */
struct EmitterData {
    u8 pad_000[0x10];
    char name[NameSize];
    u32 flags;                   // 0x050: filled in
    u32 flags2;                  // 0x054: filled in
    u8 pad_058[8];
    s32 color0KeyCount;          // 0x060
    s32 alpha0KeyCount;
    s32 color1KeyCount;
    s32 alpha1KeyCount;
    s32 scaleKeyCount;           // 0x070
    s32 parameterKeyCount;
    u8 pad_078[8];
    f32 loopLength[5];           // 0x080: filled in: colour 0, alpha 0, colour 1, alpha 1, scale
    f32 loopRandom[5];           // 0x094: filled in
    u8 pad_0a8[8];
    f32 gravityDirection[3];     // 0x0b0
    f32 gravityScale;            // 0x0bc
    f32 airResistance;           // 0x0c0
    u8 pad_0c4[0x2c0 - 0xc4];
    struct TextureCoordinates {
        f32 scroll[2], scrollStart[2], scrollRandom[2];
        u8 pad_18[0x40 - 0x18];
        f32 repeat[2];           // 0x40: filled in
        f32 divisions[2];        // 0x48: of a texture with several pictures
    } coordinates[3];            // 0x2c0
    f32 colorScale;              // 0x3b0
    u8 pad_3b4[0xc];
    Key color0Keys[MaxKeys];     // 0x3c0
    Key alpha0Keys[MaxKeys];     // 0x440
    Key color1Keys[MaxKeys];     // 0x4c0
    Key alpha1Keys[MaxKeys];     // 0x540
    u8 pad_5c0[0x40];
    Key scaleKeys[MaxKeys];      // 0x600
    Key parameterKeys[MaxKeys];  // 0x680
    f32 rotation[3];             // 0x700
    u8 pad_70c[4];
    f32 rotationRandom[3];       // 0x710
    u8 pad_71c[4];
    f32 rotationSpeed[3];        // 0x720
    f32 rotationResistance;      // 0x72c
    f32 rotationSpeedRandom[3];  // 0x730
    u8 pad_73c[0x750 - 0x73c];
    // From here on only the library reads it.
    u8 isVisible;                // 0x750
    u8 seedType;                 // 0x751
    u8 calcType;                 // 0x752
    u8 followType;               // 0x753
    u8 pad_754;
    u8 fadesAlpha;               // 0x755
    u8 fadesInAlpha;             // 0x756
    u8 sortType;                 // 0x757
    u8 pad_758[3];
    u8 fadesScale;               // 0x75b
    u8 fadesInScale;             // 0x75c
    u8 pad_75d[3];
    u32 seed;                    // 0x760
    s32 drawPath;                // 0x764
    s32 fadeOutFrames;           // 0x768
    s32 fadeInFrames;            // 0x76c
    f32 translation[3];          // 0x770
    f32 translationRandom[3];    // 0x77c
    f32 emitterRotation[3];      // 0x788
    f32 emitterRotationRandom[3];  // 0x794
    f32 emitterScale[3];         // 0x7a0
    f32 color0[3];               // 0x7ac
    f32 alpha0;
    f32 color1[3];               // 0x7bc
    f32 alpha1;
    u8 pad_7cc[0x7d8 - 0x7cc];
    u8 inheritsVelocity;         // 0x7d8
    u8 inheritsScale;
    u8 inheritsRotation;
    u8 pad_7db;
    u8 inheritsColor0;           // 0x7dc
    u8 inheritsColor1;
    u8 inheritsAlpha0;
    u8 inheritsAlpha1;
    u8 pad_7e0[8];
    f32 inheritedVelocityRatio;  // 0x7e8
    f32 inheritedScaleRatio;     // 0x7ec
    u8 isOneTime;                // 0x7f0
    u8 isWorldGravity;           // 0x7f1
    u8 emitsByDistance;          // 0x7f2
    u8 pad_7f3;
    s32 startFrame;              // 0x7f4
    s32 startPercent;            // 0x7f8: children: of the parent particle's life
    s32 duration;                // 0x7fc
    f32 rate;                    // 0x800
    s32 rateRandom;              // 0x804: percent
    s32 interval;                // 0x808: frames between two emissions, less one
    s32 intervalRandom;          // 0x80c: frames
    f32 positionRandom;          // 0x810
    u8 pad_814[0x824 - 0x814];
    f32 distanceUnit;            // 0x824
    f32 distanceMin;             // 0x828
    f32 distanceMax;             // 0x82c
    u8 pad_830[8];
    u8 shapeType;                // 0x838
    u8 hasRandomStartAngle;      // 0x839
    u8 pad_83a[2];
    u8 sphereTable;              // 0x83c
    u8 spherePoints;             // 0x83d
    u8 pad_83e[2];
    f32 sweepLongitude;          // 0x840
    f32 sweepLatitude;           // 0x844
    f32 startLongitude;          // 0x848
    f32 startLatitude;           // 0x84c
    f32 hollow;                  // 0x850: the inner part left out is 1 - this
    u8 pad_854[4];
    f32 lineLength;              // 0x858
    f32 radius[3];               // 0x85c
    f32 formScale[3];            // 0x868
    s32 pointOrder;              // 0x874: 0 in turn, 1 random
    u64 shapePrimitiveId;        // 0x878
    s32 circlePoints;            // 0x880
    s32 circleRandom;            // 0x884: percent of a division
    s32 linePoints;              // 0x888
    s32 lineRandom;              // 0x88c
    u8 pad_890[8];
    u8 blends;                   // 0x898
    u8 testsDepth;
    u8 depthFunction;
    u8 writesDepth;
    u8 testsAlpha;
    u8 alphaFunction;
    u8 blendType;
    u8 cullType;                 // 0x89f
    f32 alphaReference;          // 0x8a0
    u8 pad_8a4[4];
    u8 isInfinite;               // 0x8a8
    u8 pad_8a9;
    u8 billboardType;            // 0x8aa
    u8 pad_8ab;
    u8 offsetType;               // 0x8ac
    u8 pad_8ad[3];
    u8 flipsRotation[3];         // 0x8b0
    u8 pad_8b3[5];
    s32 life;                    // 0x8b8
    s32 lifeRandom;              // 0x8bc: percent
    f32 dynamicsRandom;          // 0x8c0
    u32 meshAttributes;          // 0x8c4
    u64 primitiveId;             // 0x8c8
    u64 secondPrimitiveId;       // 0x8d0
    u8 loops[5];                 // 0x8d8
    u8 randomLoopStart[5];       // 0x8dd
    u8 pad_8e2[2];
    s32 loopFrames[5];           // 0x8e4
    u8 pad_8f8[0x914 - 0x8f8];
    s32 drawProgram;             // 0x914
    s32 computeProgram;          // 0x918
    u8 pad_91c[8];
    s32 customShader;            // 0x924
    u8 pad_928[0x93c - 0x928];
    s32 stripeType;              // 0x93c
    u8 pad_940[0x960 - 0x940];
    s32 customAction;            // 0x960
    f32 omniVelocity;            // 0x964
    f32 directionalVelocity;     // 0x968
    f32 direction[3];            // 0x96c
    f32 spreadAngle;             // 0x978: degrees
    f32 spreadXz;                // 0x97c
    f32 velocityRandom[3];       // 0x980
    f32 speedRandom;             // 0x98c: percent
    f32 emitterVelocityRatio;    // 0x990
    u8 pad_994[0x99c - 0x994];
    u8 color0Type;               // 0x99c: KeyType
    u8 color1Type, alpha0Type, alpha1Type;
    f32 fixedColor0[3];          // 0x9a0: the values for KeyType_Fixed
    f32 fixedAlpha0;
    f32 fixedColor1[3];          // 0x9b0
    f32 fixedAlpha1;
    f32 scale[3];                // 0x9c0
    f32 scaleRandom[3];          // 0x9cc: percent
    u8 pad_9d8[0x9e4 - 0x9d8];
    u8 fluctuatesAlpha;          // 0x9e4
    u8 fluctuatesScale;
    u8 pad_9e6;
    u8 fluctuationWave;
    u8 pad_9e8[8];
    TextureData textures[3];     // 0x9f0
    struct Pattern {
        u8 type;                 // 0 none, 1 fit to life, 2 once, 3 loop, 4 random
        u8 scrolls, rotates, scales;
        u8 repeat;               // bit 0: twice in u, bit 1: twice in v
        u8 flipsU, flipsV, randomStart;
        u8 pad_08[8];
    } patterns[3];               // 0xa50
    u8 pad_a80[0xac0 - 0xa80];
};
#define CHECK_OFFSET(field, offset) static_assert(offsetof(EmitterData, field) == offset, "EmitterData layout")
CHECK_OFFSET(gravityDirection, 0xb0);
CHECK_OFFSET(coordinates, 0x2c0);
CHECK_OFFSET(colorScale, 0x3b0);
CHECK_OFFSET(scaleKeys, 0x600);
CHECK_OFFSET(rotationSpeedRandom, 0x730);
CHECK_OFFSET(isVisible, 0x750);
CHECK_OFFSET(seed, 0x760);
CHECK_OFFSET(emitterScale, 0x7a0);
CHECK_OFFSET(alpha1, 0x7c8);
CHECK_OFFSET(inheritedVelocityRatio, 0x7e8);
CHECK_OFFSET(rate, 0x800);
CHECK_OFFSET(positionRandom, 0x810);
CHECK_OFFSET(distanceUnit, 0x824);
CHECK_OFFSET(shapeType, 0x838);
CHECK_OFFSET(radius, 0x85c);
CHECK_OFFSET(shapePrimitiveId, 0x878);
CHECK_OFFSET(linePoints, 0x888);
CHECK_OFFSET(blends, 0x898);
CHECK_OFFSET(alphaReference, 0x8a0);
CHECK_OFFSET(isInfinite, 0x8a8);
CHECK_OFFSET(flipsRotation, 0x8b0);
CHECK_OFFSET(life, 0x8b8);
CHECK_OFFSET(primitiveId, 0x8c8);
CHECK_OFFSET(loops, 0x8d8);
CHECK_OFFSET(loopFrames, 0x8e4);
CHECK_OFFSET(drawProgram, 0x914);
CHECK_OFFSET(customShader, 0x924);
CHECK_OFFSET(stripeType, 0x93c);
CHECK_OFFSET(customAction, 0x960);
CHECK_OFFSET(speedRandom, 0x98c);
CHECK_OFFSET(color0Type, 0x99c);
CHECK_OFFSET(fixedColor1, 0x9b0);
CHECK_OFFSET(scale, 0x9c0);
CHECK_OFFSET(fluctuationWave, 0x9e7);
CHECK_OFFSET(textures, 0x9f0);
CHECK_OFFSET(patterns, 0xa50);
#undef CHECK_OFFSET
static_assert(sizeof(EmitterData) == 0xac0, "EmitterData layout");

// The attributes that move particles, as they are in the file.

/** Keys that change one of a field's values; `time` is the particle's age, 0 to 1. */
struct FieldCurve {
    u8 isEnabled, loops, pad_02[2];
    u32 reserved[2];
    s32 keyCount;
    s32 loopFrames;
    Key keys[MaxKeys];
};
static_assert(sizeof(FieldCurve) == 148, "FieldCurve layout");

/** A stripe drawn behind each particle, along the way it came. Only what is used has a name. */
struct TrailData {  // EP03
    s32 axisType;  // 0 and 3: turned to the camera; 1, 2: about an axis of the emitter
    u32 reserved_04[5];
    f32 length;    // in frames
    u32 reserved_1c;
    f32 alphaStart, alphaEnd;
    u32 reserved_28[13];
    f32 widthStart, widthEnd;
    u32 reserved_64[8];
};
static_assert(offsetof(TrailData, widthStart) == 0x5c && sizeof(TrailData) == 132, "TrailData layout");

/** A stripe through all particles of the emitter. */
struct ConnectionData {  // EP02
    u32 reserved_00[4];
    f32 alphaStart;
    f32 reserved_14, reserved_18;
    f32 alphaEnd;
    f32 width;
    u32 reserved_24[2];
};
static_assert(sizeof(ConnectionData) == 44, "ConnectionData layout");

/** What the keys of a colour or an alpha mean. */
enum KeyType {
    KeyType_Fixed = 0,   // the value stands elsewhere, the keys are leftovers
    KeyType_Animated = 2,
    KeyType_Random = 3,  // each particle has one of them
};

enum StripeType {
    StripeType_None = 0,
    StripeType_Connection = 2,
    StripeType_Trail = 3,
    StripeType_Four = 4,  // EP04, not drawn
};

struct RandomFieldData {  // FRND
    u8 hasPhase, usesCustomWaves, usesAirResistance, pad_03;
    f32 amplitude[3];
    s32 period;
    f32 phaseSpeed, phaseRandom;
    f32 waveAmplitudes[4];
    f32 wavePeriods[4];
    FieldCurve curve;
};
static_assert(sizeof(RandomFieldData) == 208, "RandomFieldData layout");

struct KickFieldData {  // FRN1
    f32 amplitude[3];
    s32 period;
    FieldCurve curve;
};
static_assert(sizeof(KickFieldData) == 164, "KickFieldData layout");

struct MagnetFieldData {  // FMAG
    u8 followsEmitter;
    u8 axes[3];
    f32 power;
    f32 position[3];
    FieldCurve curve;
};
static_assert(sizeof(MagnetFieldData) == 168, "MagnetFieldData layout");

struct SpinFieldData {  // FSPN
    f32 speed;  // radians a frame
    s32 axis;
    f32 outwardSpeed;
    FieldCurve speedCurve;  // degrees a frame
    FieldCurve outwardCurve;
};
static_assert(sizeof(SpinFieldData) == 308, "SpinFieldData layout");

struct ConvergeFieldData {  // FCOV
    s32 followsEmitter;
    f32 position[3];
    f32 ratio;
    FieldCurve curve;
};
static_assert(sizeof(ConvergeFieldData) == 168, "ConvergeFieldData layout");

struct PushFieldData {  // FPAD
    s32 isWorld;
    f32 offset[3];
    FieldCurve curve;
};
static_assert(sizeof(PushFieldData) == 164, "PushFieldData layout");

struct CollisionFieldData {  // FCOL
    u8 kills, isWorld, pad_02[2];
    f32 height;
    f32 restitution;
    s32 bounceCount;  // -1: no limit
    f32 friction;
};
static_assert(sizeof(CollisionFieldData) == 20, "CollisionFieldData layout");

struct CurlFieldData {  // FCLN
    u8 pad_00, hasRandomOffset, isWorld, pad_03;
    f32 speed[3];
    f32 influence[3];
    f32 scale;
    f32 offset;
};
static_assert(sizeof(CurlFieldData) == 36, "CurlFieldData layout");

}  // namespace detail
}  // namespace vfx
}  // namespace nn
