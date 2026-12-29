#ifndef PORT_ANIM_MODEL_H
#define PORT_ANIM_MODEL_H

/* A paper character's model file ("a/<name>", The Thousand-Year Door's and Super Paper Mario's) as portAnimDecode
 * (port/anim_pc.h) gives it: its parts, its draw calls and its animations' keyframes. The GameCube game's own animation
 * driver (include/driver/animdrv.h) has its files as these too. */
#include <dolphin/mtx.h>
#if __has_include(<dolphin/gx.h>)
#include <dolphin/gx.h> /* GXColor */
#else
typedef struct GXColor {
    u8 r, g, b, a;
} GXColor;
#endif

typedef struct AnimData AnimData;
typedef struct AnimPoseNode AnimPoseNode;
typedef struct AnimTexMtx AnimTexMtx;
typedef struct AnimTableEntry AnimTableEntry;

typedef struct AnimDrawCallEntry {
    s32 first; // 0x0
    s32 count; // 0x4, vertex count (renderProc passes it to GXBegin)
} AnimDrawCallEntry;

typedef struct AnimPoseShapeVertex {
    s32 first; // 0x0
    s32 count; // 0x4
} AnimPoseShapeVertex;

typedef struct AnimPoseShape {
    char name[64];                 // 0x0
    AnimPoseShapeVertex vtxPos;    // 0x40
    AnimPoseShapeVertex vtxNrm;    // 0x48
    AnimPoseShapeVertex vtxClr0;   // 0x50
    AnimPoseShapeVertex vtxTex[8]; // 0x58
    s32 shapeDrawStart;            // 0x98, first entry in AnimationPoseData.draws
    s32 shapeDrawCount;            // 0x9C, number of draws entries
    s32 dispMode;                  // 0xA0
    s32 cullMode;                  // 0xA4
} AnimPoseShape;

typedef struct AnimPoseShapeDraw {
    s32 texCount;          // 0x0
    u8 pad_04[0x8 - 0x4];  // 0x4, file data, never read
    s32 drawMode;          // 0x8
    u8 pad_0C[0x10 - 0xC]; // 0xC, file data, never read
    s32 texDataIds[8];     // 0x10
    u8 texArrayIds[8];     // 0x30
    s32 firstDrawCall;     // 0x38
    s32 drawCallCount;     // 0x3C
    s32 firstIdPos;        // 0x40
    s32 firstIdNrm;        // 0x44
    s32 firstIdClr0;       // 0x48
    s32 firstIdTex[8];     // 0x4C
} AnimPoseShapeDraw;

// all of these fall under "AnimPoseData"
typedef struct AnimKeyframe {
    f32 time;        // 0x0
    s32 vtxPosStart; // 0x4, index into AnimData.vtxPosDeltas
    s32 vtxPosCount; // 0x8
    s32 vtxNrmStart; // 0xC
    s32 vtxNrmCount; // 0x10
    s32 texStart;    // 0x14
    s32 texCount;    // 0x18
    s32 visStart;    // 0x1C
    s32 visCount;    // 0x20
    s32 nodeStart;   // 0x24
    s32 nodeCount;   // 0x28
} AnimKeyframe;

typedef struct AnimTexDelta {
    u8 step;    // 0x0, AnimTexMtx index step
    u8 bindAdd; // 0x1, added to texBindIdx
    u8 pad_2[2];
    f32 transS; // 0x4
    f32 transT; // 0x8
} AnimTexDelta;

typedef struct AnimValueKey {
    f32 time;  // 0x0
    s32 value; // 0x4, copied into AnimationPose.curKeyValue
} AnimValueKey;

struct AnimData {
    u32 size;                  // 0x0, byte size of this AnimData
    u32 loopInfoCount;         // 0x4, loopInfo records (3 words each)
    s32 keyframeCount;       // 0x8
    s32 vtxPosDeltaCount;      // 0xC, 4-byte entries in vtxPosDeltas
    s32 vtxNrmDeltaCount;      // 0x10, 4-byte entries in vtxNrmDeltas
    s32 texDeltaCount;         // 0x14, entries in texDeltas
    s32 visDeltaCount;         // 0x18, 2-byte entries in visDeltas
    s32 nodeDeltaCount;        // 0x1C, 4-byte entries in nodeDeltas
    s32 valueKeyCount;       // 0x20
    f32* loopInfo;           // 0x24, f32[]: [0] loop flag (as s32), [1] start, [2] end frame
    AnimKeyframe* keyframes; // 0x28
    u8* vtxPosDeltas;        // 0x2C, 4-byte entries: index step, s8 x/y/z (1/16)
    u8* vtxNrmDeltas;        // 0x30, same layout as vtxPosDeltas
    AnimTexDelta* texDeltas; // 0x34
    u8* visDeltas;           // 0x38, 2-byte entries: index step, add
    u8* nodeDeltas;          // 0x3C, 4-byte entries: index step, s8 value, s8 tangents
    AnimValueKey* valueKeys; // 0x40
    Vec bboxMin;             // 0x44, paper-mode bounds (animPaperPoseDispSub)
    Vec bboxMax;             // 0x50
};

struct AnimTableEntry {
    char name[60];  // 0x0
    AnimData* data; // 0x3C
};

typedef struct AnimPoseTexEntry {
    s32 bindId;    // 0x0
    s32 wrapFlags; // 0x4
} AnimPoseTexEntry;

typedef struct AnimTexBind {
    u8 pad_00[0x4 - 0x0];  // 0x0, never accessed
    u32 texId;             // 0x4, TPL texture index
    s32 texType;           // 0x8
    u8 pad_0C[0x40 - 0xC]; // 0xC, never accessed
} AnimTexBind;

struct AnimTexMtx {
    u8 texBindIdx; // 0x0
    u8 align[3];   // 0x1, padding before transS; never read (copied with the entry from the file)
    f32 transS;    // 0x4
    f32 transT;    // 0x8
    f32 scaleS;    // 0xC
    f32 scaleT;    // 0x10
    f32 rotate;    // 0x14
};

// end "AnimPoseData" substructs
struct AnimPoseNode {
    Vec translation;         // 0x0
    Vec scale;               // 0xC
    Vec rot1;                // 0x18
    Vec rot2;                // 0x24
    Vec rotationCenter;      // 0x30
    Vec scaleCenter;         // 0x3C
    Vec rotationTranslation; // 0x48
    Vec scaleTranslation;    // 0x54
};

typedef struct AnimPoseGroup {
    char name[64];      // 0x0
    s32 brotherGroupId; // 0x40
    s32 childGroupId;   // 0x44
    s32 shapeId;        // 0x48
    s32 visibilityId;   // 0x4C
    s32 nodeId;         // 0x50
    BOOL useSSC;        // 0x54, Segment Scale Compensation
} AnimPoseGroup;

// this is the structure of the actual stored files
typedef struct AnimationPoseData {
    u32 size;                     // 0x0
    char fileName[64];            // 0x4
    char textureName[64];         // 0x44
    char buildTime[64];           // 0x84
    u32 flags;                    // 0xC4
    s32 radius;                   // 0xC8
    s32 height;                   // 0xCC
    Vec bboxMin;                  // 0xD0
    Vec bboxMax;                  // 0xDC
    s32 shapeCount;               // 0xE8
    s32 drawCallCount;             // 0xEC, entries in drawCalls
    u32 bufferPosNum;             // 0xF0
    u32 bufferPosIdxNum;          // 0xF4
    u32 bufferNrmNum;             // 0xF8
    u32 bufferNrmIdxNum;          // 0xFC
    u32 clr0Num;                   // 0x100, entries in clr0VtxBuffer
    u32 clr0IdxNum;                // 0x104, entries in clr0Index
    u32 texIdxNum[8];              // 0x108, entries in each texIndex
    u32 texVtxNum;                 // 0x128, [S, T] pairs in texVtxBuffer
    u32 bufferTexAnimNum;         // 0x12C
    s32 texDataCount;             // 0x130
    s32 texBindCount;             // 0x134
    s32 drawCount;                 // 0x138, entries in draws
    u32 bufferVisibilityNum;      // 0x13C
    u32 bufferNodeNum;            // 0x140
    s32 groupCount;               // 0x144
    s32 animCount;                // 0x148
    AnimPoseShape* shapes;        // 0x14C
    AnimDrawCallEntry* drawCalls; // 0x150, finished name
    Vec* bufferVtxPos;            // 0x154
    u32* posIndex;                // 0x158, 32-bit index entries; GX draws use the low 16 bits
    Vec* nrmVtxBuffer;            // 0x15C
    u32* nrmIndex;                // 0x160, same entries as posIndex
    GXColor* clr0VtxBuffer;       // 0x164, finished name
    u32* clr0Index;               // 0x168, finished name, same entries as posIndex
    u32* texIndex[8];             // 0x16C, finished name, same entries as posIndex
    f32* texVtxBuffer;            // 0x18C, finished name, pointer to list of [S, T]
    AnimTexMtx* texAnimEntries;   // 0x190, copied into the pose buffer each keyframe reset
    AnimPoseTexEntry* texData;    // 0x194, indexed by AnimPoseShapeDraw.texDataIds
    AnimTexBind* texBinds;        // 0x198, texBindCount entries
    AnimPoseShapeDraw* draws;     // 0x19C
    s8* groupVisibility;          // 0x1A0, copied into the pose buffer each keyframe reset
    AnimPoseNode* nodeData;       // 0x1A4, copied into the pose buffer each keyframe reset
    AnimPoseGroup* groups;        // 0x1A8
    AnimTableEntry* anims;        // 0x1AC
} AnimationPoseData;

#endif
