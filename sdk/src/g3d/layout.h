#pragma once
// The layouts of nn::g3d's resources and objects in full. The game's headers declare only what the game reads; where
// they name a field, it is at the same place here (checked by the static_asserts there and the sizes here).
// The parts of the runtime objects that the game does not see ("ours") are laid out as we need them.

#include <arm_neon.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nn/g3d/g3d_AnimObj.h"
#include "nn/g3d/g3d_MaterialObj.h"
#include "nn/g3d/g3d_ModelObj.h"
#include "nn/g3d/g3d_ResFile.h"
#include "nn/g3d/g3d_ResSceneAnim.h"
#include "nn/g3d/g3d_ResShader.h"
#include "nn/g3d/g3d_ShapeObj.h"
#include "nn/g3d/g3d_SkeletonObj.h"
#include "nn/gfx/gfx_State.h"
#include "nn/util/util_Vector.h"

extern "C" [[noreturn]] void pce_missing(const char* what);

namespace nn {
namespace g3d {
namespace layout {

using nn::util::BinString;
using nn::util::ResDic;
typedef nn::util::MatrixRowMajor4x3fType Mtx43;
typedef nn::util::Vector3fType Vec3;

/** The class the game's header declares, seen with its full layout. */
template <class To, class From>
inline To& As(From& from) {
    static_assert(sizeof(To) == sizeof(From), "not the same object");
    return reinterpret_cast<To&>(from);
}

// --- Resources ---

struct FileRes {
    u8 header[0x20];
    const BinString* name;                    // 0x20
    ResModel* models;                         // 0x28
    const ResDic* modelDic;                   // 0x30
    u8 pad_38[0x58 - 0x38];
    void* anims[10];                          // 0x58: five kinds, an array and its dictionary each
    nn::gfx::MemoryPool* memoryPool;          // 0xa8
    const nn::gfx::MemoryPoolInfo* poolInfo;  // 0xb0
    ResExternalFile* externalFiles;           // 0xb8
    const ResDic* externalFileDic;            // 0xc0
    void* userPtr;                            // 0xc8
    const void* stringPool;                   // 0xd0
    u32 stringPoolSize;                       // 0xd8
    u16 modelCount;                           // 0xdc
    u16 pad_de[2];
    u16 animCounts[5];                        // 0xe2: skeletal, material, bone visibility, shape, scene
    u16 externalFileCount;                    // 0xec
    u16 pad_ee;
};
static_assert(sizeof(FileRes) == 0xf0, "FileRes layout");

struct VertexRes;

struct ModelRes {
    char signature[4];
    u32 flag;
    const BinString* name;
    const BinString* path;
    ResSkeleton* skeleton;     // 0x18
    VertexRes* vertices;       // 0x20
    ResShape* shapes;          // 0x28
    const ResDic* shapeDic;    // 0x30
    ResMaterial* materials;    // 0x38
    void* pad_40;
    const ResDic* materialDic;  // 0x48
    void* userData;
    const ResDic* userDataDic;
    void* userPtr;
    u16 vertexCount;           // 0x68
    u16 shapeCount;
    u16 materialCount;
    u16 pad_6e;
    u32 pad_70[2];
};
static_assert(sizeof(ModelRes) == 0x78, "ModelRes layout");

struct BoneRes {
    const BinString* name;
    void* userData;
    const ResDic* userDataDic;
    u8 pad_18[0x28 - 0x18];
    u16 index;            // 0x28
    u16 parent;           // 0x2a: 0xffff: none
    s16 smoothMtxIndex;   // 0x2c: its place in the smooth matrices, -1: none
    s16 rigidMtxIndex;    // 0x2e: its place in the palette among the rigid ones, -1: none
    s16 billboardIndex;   // 0x30
    u16 userDataCount;
    u32 flag;             // 0x34
    f32 scale[3];
    f32 rotate[4];
    f32 translate[3];
};
static_assert(sizeof(BoneRes) == 0x60, "BoneRes layout");

/** The bits of a bone's flags (and of its local matrix's, and of an animated bone's result). */
enum BoneFlag : u32 {
    BoneFlag_Visible = 1u << 0,
    BoneFlag_RotateModeMask = 7u << 12,  // 0: quaternion, 1: Euler angles, x first
    BoneFlag_BillboardShift = 16,
    BoneFlag_BillboardMask = 7u << 16,
    BoneFlag_SegmentScaleCompensate = 1u << 23,
    BoneFlag_LocalMask = 0x0f870000,     // what a local matrix keeps of its bone's flags
    BoneFlag_AnimMask = 0x0f800000,      // what an animation sets
};
enum Billboard {
    Billboard_None = 0,
    Billboard_Child = 1,
    Billboard_WorldViewVector = 2,
    Billboard_WorldViewPoint = 3,
    Billboard_ScreenViewVector = 4,
    Billboard_ScreenViewPoint = 5,
    Billboard_YAxisViewVector = 6,
    Billboard_YAxisViewPoint = 7,
};

struct SkeletonRes {
    char signature[4];
    u32 flag;                 // 0x04
    const ResDic* boneDic;
    BoneRes* bones;           // 0x10
    const s16* mtxToBone;     // 0x18
    const f32* invModelMtx;   // 0x20: transposed, 3 rows of 4
    void* pad_28;
    void* userPtr;
    u16 boneCount;            // 0x38
    u16 smoothMtxCount;
    u16 rigidMtxCount;
    u16 pad_3e;
};
static_assert(sizeof(SkeletonRes) == 0x40, "SkeletonRes layout");
enum ScaleMode { ScaleMode_None = 0, ScaleMode_Standard = 1, ScaleMode_Maya = 2, ScaleMode_Softimage = 3 };

struct VertexRes {
    char signature[4];
    u32 flag;
    const void* attrs;
    const ResDic* attrDic;
    nn::gfx::MemoryPool* memoryPool;        // 0x18
    nn::gfx::Buffer* bufferObjects;         // 0x20
    nn::gfx::Buffer** buffers;              // 0x28
    const nn::gfx::BufferInfo* bufferInfos;  // 0x30
    const void* bufferStates;               // 0x38
    void* userPtr;
    u32 memoryPoolOffset;                   // 0x48: the first buffer; the others follow, 8-aligned
    u8 attrCount;                           // 0x4c
    u8 bufferCount;
    u16 index;
    u32 vertexCount;                        // 0x50
    u8 skinCount;
    u8 pad_55[3];
};
static_assert(sizeof(VertexRes) == 0x58, "VertexRes layout");

struct SubMeshRes {
    u32 offset;  // in bytes
    u32 indexCount;
};
struct MeshRes {
    const SubMeshRes* subMeshes;
    nn::gfx::MemoryPool* memoryPool;
    nn::gfx::Buffer* indexBuffer;           // 0x10
    const nn::gfx::BufferInfo* bufferInfo;  // 0x18
    u32 memoryPoolOffset;                   // 0x20
    u32 topology;
    u32 indexFormat;                        // 0x28
    u32 indexCount;
    u32 firstVertex;                        // 0x30
    u16 subMeshCount;
    u16 pad_36;
};
static_assert(sizeof(MeshRes) == 0x38, "MeshRes layout");

struct BoundsRes {
    f32 center[3];
    f32 extent[3];
};
struct ShapeRes {
    char signature[4];
    u32 flag;
    const BinString* name;
    VertexRes* vertex;         // 0x10
    MeshRes* meshes;           // 0x18
    const u16* skinBones;      // 0x20: the bones that move it, by bone index
    void* keyShapes;
    const ResDic* keyShapeDic;
    const BoundsRes* bounds;   // 0x38: per mesh: its submeshes, then the whole
    const f32* radii;          // 0x40: per mesh, about the centre of the whole
    void* userPtr;
    u16 index;                 // 0x50
    u16 material;
    u16 bone;
    u16 vertexIndex;
    u16 skinBoneCount;         // 0x58
    u8 vtxSkinCount;
    u8 meshCount;
    u8 keyShapeCount;          // 0x5c
    u8 targetAttrCount;
    u16 pad_5e;
};
static_assert(sizeof(ShapeRes) == 0x60, "ShapeRes layout");

struct MaterialRes {
    char signature[4];
    u32 flag;
    const BinString* name;
    void* renderInfos;
    const ResDic* renderInfoDic;
    const ResShaderAssign* shaderAssign;      // 0x20
    const nn::gfx::TextureView** textures;    // 0x28
    const BinString* const* textureNames;     // 0x30
    nn::gfx::Sampler* samplers;               // 0x38
    const nn::gfx::SamplerInfo* samplerInfos;  // 0x40
    const ResDic* samplerDic;                 // 0x48
    struct ShaderParamRes* params;            // 0x50
    const ResDic* paramDic;                   // 0x58
    const u8* srcParam;                       // 0x60
    void* userData;
    const ResDic* userDataDic;
    u32* volatileFlags;                       // 0x78
    void* userPtr;
    nn::gfx::DescriptorSlot* samplerSlots;    // 0x88
    nn::gfx::DescriptorSlot* textureSlots;    // 0x90
    u16 index;                                // 0x98
    u16 renderInfoCount;
    u8 samplerCount;                          // 0x9c
    u8 textureCount;
    u16 paramCount;                           // 0x9e
    u16 volatileParamCount;
    u16 srcParamSize;                         // 0xa2
    u16 blockSize;                            // 0xa4: BindShaderParam's
    u16 userDataCount;
};
static_assert(sizeof(MaterialRes) == 0xa8, "MaterialRes layout");

struct ShaderParamRes {
    void* callback;
    const BinString* name;
    u8 type;             // 0x10: a ParamType
    u8 srcSize;
    u16 srcOffset;
    s32 offset;          // 0x14: in the uniform block, -1: not there
    u16 dependedIndex;
    u16 dependIndex;
    u32 pad_1c;
};
static_assert(sizeof(ShaderParamRes) == 0x20, "ShaderParamRes layout");
enum ParamType {
    ParamType_Bool = 0,    // to Bool4 = 3
    ParamType_Int = 4,     // to Int4 = 7
    ParamType_Uint = 8,    // to Uint4 = 11
    ParamType_Float = 12,  // to Float4 = 15
    ParamType_TexSrt = 30,
};
struct TexSrt {
    s32 mode;  // 0: Maya
    f32 scaleU, scaleV;
    f32 rotate;
    f32 translateU, translateV;
};
static_assert(sizeof(TexSrt) == 24, "TexSrt layout");

// --- Shader resources ---

struct ShaderOptionRes {
    const BinString* name;
    const ResDic* choiceDic;
    const void* choiceValues;
    u8 choiceCount;     // 0x18
    u8 defaultChoice;
    u16 blockOffset;
    u8 pad_1c;
    u8 keyOffset;
    u8 keyIndex;        // 0x1e
    u8 shift;           // 0x1f
    u32 mask;           // 0x20
    u32 pad_24;
};
static_assert(sizeof(ShaderOptionRes) == 0x28, "ShaderOptionRes layout");

struct UniformVarRes {
    const BinString* name;
    s32 index;
    u16 offset;       // 0x0c: one more than the offset; 0: not in the block
    u8 blockIndex;
    u8 pad_0f;
};
static_assert(sizeof(UniformVarRes) == 0x10, "UniformVarRes layout");
struct UniformBlockRes {
    const UniformVarRes* vars;
    const ResDic* varDic;
    const void* defaults;
    u8 index;
    u8 type;          // 0x19
    u16 size;         // 0x1a
    u16 varCount;     // 0x1c
    u16 pad_1e;
};
static_assert(sizeof(UniformBlockRes) == 0x20, "UniformBlockRes layout");
enum { UniformBlockType_Material = 1 };

struct ShaderVariationRes;
struct ShadingModelRes {
    const BinString* name;
    const ShaderOptionRes* staticOptions;  // 0x08
    const ResDic* staticOptionDic;
    const ShaderOptionRes* dynamicOptions;
    const ResDic* dynamicOptionDic;
    const void* attrs;                     // 0x28
    const ResDic* attrDic;
    const void* samplers;
    const ResDic* samplerDic;
    const void* images;
    const ResDic* imageDic;
    const UniformBlockRes* uniformBlocks;  // 0x58
    const ResDic* uniformBlockDic;
    const UniformVarRes* uniformVars;
    const void* storageBlocks;
    const ResDic* storageBlockDic;
    void* pad_80;
    struct ShaderProgramRes* programs;     // 0x88
    const u32* keyTable;                   // 0x90: the programs' keys, sorted as unsigned numbers
    void* archive;
    const void* symbols;
    void* shaderFile;                      // 0xa8: a whole .bnsh file
    u8 pad_b0[0xe0 - 0xb0];
    s32 defaultProgram;                    // 0xe0
    u16 staticOptionCount;
    u16 dynamicOptionCount;
    u16 programCount;                      // 0xe8
    u8 staticKeyLength;
    u8 dynamicKeyLength;
    u8 attrCount;                          // 0xec
    u8 samplerCount;
    u8 imageCount;
    u8 uniformBlockCount;                  // 0xef
    u8 pad_f0[0x10];
};
static_assert(sizeof(ShadingModelRes) == 0x100, "ShadingModelRes layout");

struct BinaryProgramRes {
    void* pad_00;
    const void* stages[6];   // 0x08
    u8 pad_38[0x60 - 0x38];
    u32 objectSize;          // 0x60
    u32 pad_64;
    void** object;           // 0x68: room for the shader object, zeros in the file; ours: the first word leads to it
};
struct ShaderVariationRes {
    void* source;
    void* intermediate;
    BinaryProgramRes* binary;  // 0x10
};
struct ShaderProgramRes {
    const s32* samplerTable;
    const void* imageTable;
    const void* uniformBlockTable;
    const void* storageBlockTable;
    ShaderVariationRes* variation;  // 0x20
    ShadingModelRes* shadingModel;
    u32 usedAttrs;
    u16 flag;
    u8 pad_36[0x40 - 0x36];
};
static_assert(sizeof(ShaderProgramRes) == 0x40, "ShaderProgramRes layout");

// --- Animation resources ---

struct CurveRes {
    const void* frames;
    const void* keys;
    u16 flag;           // 0x10
    u16 keyCount;
    u32 targetOffset;   // 0x14
    f32 startFrame;
    f32 endFrame;
    union {             // 0x20
        struct {
            f32 scale, offset, delta;
        } f;
        struct {
            s32 scale, offset, delta;
        } i;
    };
    u32 pad_2c;
};
static_assert(sizeof(CurveRes) == 0x30, "CurveRes layout");

/** One animated bone: what is in both places is as BoneFlag. */
struct BoneAnimRes {
    const BinString* name;
    const CurveRes* curves;
    const f32* base;            // 0x10: scale, rotate and translate, those the flags name
    u8 pad_18[0x28 - 0x18];
    u32 flag;                   // 0x28
    u8 beginRotate;
    u8 beginTranslate;
    u8 curveCount;              // 0x2e
    u8 beginBaseTranslate;
    u32 beginCurve;             // 0x30
    u32 pad_34;
};
static_assert(sizeof(BoneAnimRes) == 0x38, "BoneAnimRes layout");
enum { BaseFlag_Scale = 1 << 3, BaseFlag_Rotate = 1 << 4, BaseFlag_Translate = 1 << 5 };
enum { AnimFlag_Loop = 1 << 2 };
const u16 UnboundIndex = 0xffff;  // in the resources' bind tables

struct SkeletalAnimRes {
    char signature[4];
    u32 flag;                          // 0x04
    const BinString* name;
    const BinString* path;
    const ResSkeleton* boundSkeleton;  // 0x18: PreBind's
    u16* bindTable;                    // 0x20
    const BoneAnimRes* boneAnims;      // 0x28
    void* userData;
    const ResDic* userDataDic;
    s32 frameCount;                    // 0x40
    s32 curveCount;
    u32 bakedSize;
    u16 boneAnimCount;
    u16 userDataCount;
};
static_assert(sizeof(SkeletalAnimRes) == 0x50, "SkeletalAnimRes layout");

struct BoneVisibilityAnimRes {
    char signature[4];
    u32 flag;
    const BinString* name;
    const BinString* path;
    const ResModel* boundModel;       // 0x18
    u16* bindTable;                   // 0x20
    const CurveRes* curves;           // 0x28
    const u32* base;                  // 0x30: a bit per bone
    const BinString* const* names;    // 0x38
    void* userData;
    const ResDic* userDataDic;
    s32 frameCount;                   // 0x50
    u32 bakedSize;
    u16 boneAnimCount;
    u16 curveCount;
    u16 userDataCount;
    u16 pad_5e;
};
static_assert(sizeof(BoneVisibilityAnimRes) == 0x60, "BoneVisibilityAnimRes layout");

struct ParamAnimRes {
    const BinString* name;
    u16 beginCurve;       // the material's curves: the float ones first
    u16 floatCurveCount;
    u16 intCurveCount;
    u16 beginConstant;
    u16 constantCount;    // 0x10
    u16 paramIndex;       // 0x12: PreBind's
    u32 pad_14;
};
static_assert(sizeof(ParamAnimRes) == 0x18, "ParamAnimRes layout");
struct PatternAnimRes {
    const BinString* name;
    s16 curve;            // of the material's, -1: none
    s16 constant;         // the same
    u16 textureIndex;     // 0x0c: PreBind's
    u16 pad_0e;
};
static_assert(sizeof(PatternAnimRes) == 0x10, "PatternAnimRes layout");
struct AnimConstantRes {
    u32 targetOffset;
    u32 value;
};
struct PerMaterialAnimRes {
    const BinString* name;
    ParamAnimRes* params;               // 0x08
    PatternAnimRes* patterns;           // 0x10
    const CurveRes* curves;             // 0x18
    const AnimConstantRes* constants;   // 0x20
    u16 pad_28[3];
    s16 visibilityCurve;                // 0x2e
    s16 visibilityConstant;
    u16 paramCount;                     // 0x32
    u16 patternCount;
    u16 constantCount;
    u16 curveCount;                     // 0x38
    u16 pad_3a[3];
};
static_assert(sizeof(PerMaterialAnimRes) == 0x40, "PerMaterialAnimRes layout");
struct MaterialAnimRes {
    char signature[4];
    u32 flag;
    const BinString* name;
    const BinString* path;
    const ResModel* boundModel;             // 0x18
    u16* bindTable;                         // 0x20
    PerMaterialAnimRes* materials;          // 0x28
    const nn::gfx::TextureView** textures;  // 0x30
    const BinString* const* textureNames;   // 0x38
    void* userData;
    const ResDic* userDataDic;
    nn::gfx::DescriptorSlot* textureSlots;  // 0x50
    s32 frameCount;                         // 0x58
    u32 bakedSize;
    u16 userDataCount;
    u16 materialCount;                      // 0x62
    u16 curveCount;
    u16 paramPartCount;                     // 0x66: the parameters' curves and constants, of all materials
    u16 patternCount;
    u16 visibilityCount;
    u16 textureCount;                       // 0x6c
    u16 pad_6e;
};
static_assert(sizeof(MaterialAnimRes) == 0x70, "MaterialAnimRes layout");

struct LightAnimRes {
    char signature[4];
    u32 flag;
    const BinString* name;
    const CurveRes* curves;  // 0x10
    const u32* base;         // 0x18: the values the flags name
    u8 pad_20[0x48 - 0x20];
    s32 frameCount;          // 0x48
    u32 bakedSize;
    u16 userDataCount;
    u8 curveCount;           // 0x52
    u8 pad_53[5];
};
static_assert(sizeof(LightAnimRes) == 0x58, "LightAnimRes layout");
struct CameraAnimRes {
    char signature[4];
    u32 flag;
    const BinString* name;
    const CurveRes* curves;
    const u32* base;
    u8 pad_20[0x30 - 0x20];
    s32 frameCount;          // 0x30
    u32 bakedSize;
    u16 userDataCount;
    u8 curveCount;           // 0x3a
    u8 pad_3b[5];
};
static_assert(sizeof(CameraAnimRes) == 0x40, "CameraAnimRes layout");
struct FogAnimRes {
    char signature[4];
    u32 flag;
    const BinString* name;
    const CurveRes* curves;
    const u32* base;
    u8 pad_20[0x38 - 0x20];
    s32 frameCount;          // 0x38
    u32 bakedSize;
    u16 userDataCount;
    u8 curveCount;           // 0x42
    u8 pad_43[5];
};
static_assert(sizeof(FogAnimRes) == 0x48, "FogAnimRes layout");

// --- Runtime objects ---

struct SkeletonData {
    const SkeletonRes* res;
    u8 flag;                   // 0x08: SkeletonObj::BLOCK_BUFFER_VALID
    u8 bufferCount;            // ours
    bool hasBillboards;        // ours
    const BoneRes* bones;      // 0x10
    LocalMtx* locals;          // 0x18
    Mtx43* worlds;             // 0x20
    Mtx43* unscaled;           // ours: the world matrices without their own bone's scale
    Vec3* scales;              // ours: that scale
    Mtx43* views;              // ours: with billboards: both again for the view, unscaled first
    nn::gfx::Buffer* blocks;   // 0x40
    size_t blockSize;
    u16 boneCount;             // 0x50
    u16 callbackBone;
    ICalculateWorldCallback* callback;  // 0x58
};
static_assert(sizeof(SkeletonData) == sizeof(SkeletonObj), "SkeletonData layout");
static_assert(offsetof(SkeletonData, blocks) == 0x40 && offsetof(SkeletonData, callback) == 0x58, "SkeletonData layout");

struct ShapeData {
    const ShapeRes* res;
    u8 flag;                   // 0x08
    u8 bufferCount;            // ours
    u8 pad_0a[0x20 - 0x0a];
    nn::gfx::Buffer* blocks;   // 0x20
    f32* blendWeights;         // ours: one per key shape
    void* pad_30;
    Sphere* bounding;          // 0x38: per level of detail
    Aabb* subMeshBounding;     // 0x40
    u8 pad_48[0x70 - 0x48];
};
static_assert(sizeof(ShapeData) == sizeof(ShapeObj) && offsetof(ShapeData, bounding) == 0x38, "ShapeData layout");

struct MaterialData {
    MaterialRes* res;
    u16 blockFlag;             // 0x08
    u8 bufferCount;            // ours
    u32* dirty;                // 0x10: the parameters written since the last calculation
    u32* pending;              // ours: per buffer, those it does not have yet
    const ResShaderAssign* shaderAssign;  // 0x20
    u32 dirtyWords;            // ours: the words of `dirty`
    u8 flag;                   // 0x2c
    u8 pendingBuffers;         // ours: a bit per buffer with anything pending
    u8 pad_2e[0x40 - 0x2e];
    nn::gfx::Buffer* blocks;   // 0x40
    u8* srcParam;
    const nn::gfx::TextureView** textures;   // 0x50
    nn::gfx::DescriptorSlot* textureSlots;
    size_t blockSize;          // 0x60
    void* userPtr;
    void* pad_70;
    void (*textureCallback)(MaterialObj*, int);
};
static_assert(sizeof(MaterialData) == sizeof(MaterialObj), "MaterialData layout");
static_assert(offsetof(MaterialData, flag) == 0x2c && offsetof(MaterialData, blockSize) == 0x60, "MaterialData layout");

struct ModelData {
    const ModelRes* res;
    u32* boneVisibility;
    u32* materialVisibility;
    u8 bufferCount;
    u8 viewCount;
    u16 flags;
    void* viewBlocks;
    void* shapeUserArea;
    u16 shapeCount;            // 0x30
    u16 materialCount;
    SkeletonData* skeleton;    // 0x38
    ShapeData* shapes;
    MaterialData* materials;
    Sphere* bounding;          // 0x50: per level of detail
    void* userPtr;
    void* buffer;              // 0x60
    nn::gfx::MemoryPool* memoryPool;
    ptrdiff_t memoryPoolOffset;
    void (*boneVisibilityCallback)(ModelObj*, int);
    void (*materialVisibilityCallback)(ModelObj*, int);
    bool blockBufferValid;     // 0x88
    int lodCount;              // 0x8c
};
static_assert(sizeof(ModelData) == sizeof(ModelObj) && offsetof(ModelData, buffer) == 0x60, "ModelData layout");

/** ModelObj::InitializeArgument. */
struct ModelArgument {
    const ModelRes* res;
    void* skeleton;
    int counts[4];             // 0x10: the setters' views, skeleton, shape and material buffers
    int lodCount;              // 0x20
    void* userPtr;
    bool boundingEnabled;      // 0x30
    size_t workMemorySize;     // 0x38
    void* buffer;
    ModelObj::InitializeArgument::MemoryBlock blocks[9];
};
static_assert(sizeof(ModelArgument) == sizeof(ModelObj::InitializeArgument), "ModelArgument layout");

/** The alignment of a uniform block on the console, which the game's own arithmetic also uses. */
const size_t BlockAlignment = 0x100;

inline size_t AlignUp(size_t value, size_t alignment) { return (value + alignment - 1) & ~(alignment - 1); }

/** Hands out one allocation piece by piece; without memory it only counts. */
class WorkMemory {
public:
    explicit WorkMemory(void* base) : m_Base(static_cast<u8*>(base)), m_Used(0) {}

    template <class T>
    T* Take(size_t count) {
        m_Used = AlignUp(m_Used, alignof(T));
        T* result = m_Base != nullptr && count != 0 ? reinterpret_cast<T*>(m_Base + m_Used) : nullptr;
        m_Used += sizeof(T) * count;
        return result;
    }
    size_t GetUsed() const { return m_Used; }

private:
    u8* m_Base;
    size_t m_Used;
};

inline float32x4_t LoadFloat3(const f32* value) {
    float32x4_t v = vcombine_f32(vld1_f32(value), vdup_n_f32(0.0f));
    return vsetq_lane_f32(value[2], v, 2);
}

/** The index of `name` in `dic` (which may be missing), or -1. */
inline int FindIndex(const ResDic* dic, const BinString* name) {
    return dic != nullptr && name != nullptr ? dic->FindIndex(std::string_view(name->chars, name->length)) : -1;
}

// The steps ModelObj takes with its parts.
void ClearLocalMtx(SkeletonData& skeleton);
void CalculateWorld(SkeletonData& skeleton, const Mtx43& base);
void CalculateSkeletonBlock(SkeletonData& skeleton, int bufferIndex);
void CalculateBillboards(ModelData& model, const Mtx43& view, int bufferIndex);
void WriteShapeBlock(ShapeData& shape, const Mtx43& world, int bufferIndex);
void CalculateMaterialBlock(MaterialData& material, int bufferIndex);
void MarkAllDirty(MaterialData& material);

}  // namespace layout
}  // namespace g3d
}  // namespace nn
