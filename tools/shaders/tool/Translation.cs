using Ryujinx.Common.Memory;
using Ryujinx.Graphics.Shader;
using Ryujinx.Graphics.Shader.Translation;
using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Runtime.InteropServices;

namespace PaperCutEncore.Shaders;

/// <summary>
/// Where the resources of a program go in Vulkan. Nothing here depends on the program, so one pipeline layout
/// serves every drawing program. README.md explains the choice.
/// </summary>
public static class Mapping
{
    public const int UniformSet = 0, StorageSet = 1, TextureSet = 2, ImageSet = 3, TextureTableSet = 4, SamplerTableSet = 5;
    public const int UniformStride = 16, StorageStride = 16, TextureStride = 32, ImageStride = 8;
    /// <summary>The game's descriptor pools: 0x8000 textures and 0x100 samplers after at most 256 of the driver's own.</summary>
    public const int TextureTableSize = 0x8100, SamplerTableSize = 0x200;
    /// <summary>In the texture set of compute programs: the storage image in a slot, once more as a texture.</summary>
    public const int ImageAsTexture = 32;
    /// <summary>In the storage set of compute programs: uniform buffer slot 5 and up is at this plus the slot.</summary>
    public const int UniformAsStorage = 16;
    /// <summary>After a stage's 14 uniform slots. No program may read the first; the tool reports it. The second is
    /// only a name: the compiler's constants are a variable of the shader.</summary>
    public const int DriverBlock = 14, CompilerBlock = 15;

    /// <summary>The stage's place in the bindings. Compute has layouts of its own and starts at 0.</summary>
    public static int StageIndex(Stage stage) => stage switch
    {
        Stage.Vertex or Stage.Compute => 0,
        Stage.Pixel => 1,
        Stage.Domain => 2,
        Stage.Hull => 3,
        _ => 4,
    };
}

/// <summary>What the translator asks about the GPU, the shader's surroundings and the bindings.</summary>
sealed class Accessor : IGpuAccessor
{
    readonly StageCode _code;
    readonly byte[] _program;
    readonly TextureTypes _types;
    readonly GpuGraphicsState _state;
    public readonly List<string> Messages = new();
    /// <summary>Handles of textures whose type the code does not say and that had to be asked for.</summary>
    public readonly SortedSet<int> AskedTypes = new();
    /// <summary>Gives resources without a known place any binding, to be able to print the code.</summary>
    public bool Describing;
    int _any = 1000;

    public Accessor(StageCode code, TextureTypes types, Array32<AttributeType> attributes, Array8<AttributeType> outputs)
    {
        _code = code;
        _types = types;
        int end = code.ConstantSize != 0 ? code.ConstantStart : code.TotalSize;
        _program = code.Code[code.ProgramStart..end].ToArray();
        bool domain = code.Stage == Stage.Domain;
        _state = new GpuGraphicsState(
            earlyZForce: false,
            topology: InputTopology.Triangles,
            tessCw: domain && code.TessWinding == 0x900,
            tessPatchType: !domain ? TessPatchType.Triangles : code.TessPrimitive switch
            {
                4 => TessPatchType.Triangles,
                7 => TessPatchType.Quads,
                0x8e7a => TessPatchType.Isolines,
                _ => throw new InvalidOperationException("unknown patch type"),
            },
            tessSpacing: !domain ? TessSpacing.EqualSpacing : code.TessSpacing switch
            {
                0x202 => TessSpacing.EqualSpacing,
                0x8e7b => TessSpacing.FractionalOddSpacing,
                0x8e7c => TessSpacing.FractionalEventSpacing,
                _ => throw new InvalidOperationException("unknown spacing"),
            },
            alphaToCoverageEnable: false,
            alphaToCoverageDitherEnable: false,
            viewportTransformDisable: false,
            depthMode: false, // clip space is 0..1 in the game (gfx::Manager sets depth mode 1) and in Vulkan
            programPointSizeEnable: true,
            pointSize: 1,
            alphaTestCompare: AlphaTestOp.Always,
            alphaTestReference: 0,
            attributeTypes: attributes,
            hasConstantBufferDrawParameters: false,
            fragmentOutputTypes: outputs,
            dualSourceBlendEnable: false,
            yNegateEnabled: false,
            originUpperLeft: true,
            halvePrimitiveId: false);
    }

    int Stage_ => Mapping.StageIndex(_code.Stage);

    public void Log(string message) => Messages.Add(message);

    public bool TryGetCompilerConstant(int offset, out int value)
    {
        value = 0;
        if (offset < 0 || offset * 4 + 4 > _code.ConstantSize)
            return false;
        value = BinaryPrimitives.ReadInt32LittleEndian(_code.Code.Span[(_code.ConstantStart + offset * 4)..]);
        return true;
    }

    public int[] GetCompilerConstants() =>
        MemoryMarshal.Cast<byte, int>(_code.Code.Span.Slice(_code.ConstantStart, _code.ConstantSize)).ToArray();

    public bool IsIntegerTexture(int handle) => handle >= 8 && handle < ImageTable && (_code.IntegerTextures >> (handle - 8) / 2 & 1) != 0;

    public uint ConstantBuffer1Read(int offset)
    {
        if (!TryGetCompilerConstant(offset / 4, out int value))
            throw new InvalidOperationException("jump table outside the constants");
        return (uint)value;
    }

    public ReadOnlySpan<ulong> GetCode(ulong address, int minimumSize)
    {
        if ((int)address + minimumSize > _program.Length)
            throw new InvalidOperationException($"code read past its end at {address:x}");
        return MemoryMarshal.Cast<byte, ulong>(_program.AsSpan((int)address, (_program.Length - (int)address) & ~7));
    }

    // Constant buffer 0 belongs to the driver, 1 to the compiler, 2 holds the texture handles, 3.. are the game's.
    public SetBindingPair CreateConstantBufferBinding(int index) => new(Mapping.UniformSet, Stage_ * Mapping.UniformStride + index switch
    {
        0 => Mapping.DriverBlock,
        1 => Mapping.CompilerBlock,
        >= 3 and < 17 => index - 3,
        // The translator asks when the code reads a handle there. Only an error if that read is still left at
        // the end, which Program.Translate checks.
        2 => HandleBlock,
        _ => throw new InvalidOperationException($"constant buffer {index}"),
    });

    // The driver block holds address and size (16 bytes) of each storage buffer. A compute stage has only eight
    // constant buffers in hardware, so that uniform buffers from slot 5 on are read through such a table too.
    public static int StorageSlot(Stage stage, int cbufSlot, int cbufOffset)
    {
        int first = stage == Stage.Compute ? StorageTableCompute : StorageTableGraphics + 0x40 * StorageTableStage(stage);
        int uniform = (cbufOffset - UniformTableCompute) / 4;
        if (stage == Stage.Compute && cbufSlot == 0 && cbufOffset % 4 == 0 && uniform is >= 5 and < 14)
            return Mapping.UniformAsStorage + uniform;
        int slot = (cbufOffset - first) / 4;
        if (cbufSlot != 0 || (cbufOffset - first) % 4 != 0 || slot < 0 || slot >= 16)
            throw new InvalidOperationException($"storage buffer at c{cbufSlot}[{cbufOffset * 4:x}]");
        return slot;
    }

    public bool IsStorageBufferAddress(int offset)
    {
        int first = _code.Stage == Stage.Compute ? UniformTableCompute : StorageTableGraphics + 0x40 * StorageTableStage(_code.Stage);
        return offset >= first && offset < (_code.Stage == Stage.Compute ? StorageTableCompute : first) + 0x40;
    }

    public bool QueryHasConstantBufferDrawParameters() => true;

    public const int UniformTableCompute = 0x210 / 4;
    public const int HandleBlock = 1000;
    public const int StorageTableCompute = 0x310 / 4, StorageTableGraphics = 0x110 / 4;

    static int StorageTableStage(Stage stage) => stage switch
    {
        Stage.Vertex => 0, Stage.Hull => 1, Stage.Domain => 2, Stage.Geometry => 3, _ => 4,
    };

    public SetBindingPair CreateStorageBufferBinding(int index, int cbufSlot, int cbufOffset) =>
        Describing ? DescribeStorage(cbufSlot, cbufOffset) : new(Mapping.StorageSet, Stage_ * Mapping.StorageStride + StorageSlot(_code.Stage, cbufSlot, cbufOffset));

    SetBindingPair DescribeStorage(int cbufSlot, int cbufOffset)
    {
        Console.WriteLine($"storage binding {_any} is at c{cbufSlot}[{cbufOffset * 4:x}]");
        return new(Mapping.StorageSet, _any++);
    }

    public static int TextureSlot(int cbufSlot, int handle)
    {
        int slot = (handle - 8) / 2;
        if ((cbufSlot != -1 && cbufSlot != 2) || (handle & 1) != 0 || slot is < 0 or >= 32)
            throw new InvalidOperationException($"texture handle at c{cbufSlot}[{handle:x}]");
        return slot;
    }

    public static int ImageSlot(int cbufSlot, int handle)
    {
        int slot = (handle - ImageTable) / 2;
        if ((cbufSlot != -1 && cbufSlot != 2) || (handle & 1) != 0 || slot is < 0 or >= 8)
            throw new InvalidOperationException($"image handle at c{cbufSlot}[{handle:x}]");
        return slot;
    }

    public const int ImageTable = 8 + 32 * 2;

    public SetBindingPair CreateTextureBinding(int count, bool isBuffer, int cbufSlot, int handle) =>
        Describing ? new(Mapping.TextureSet, _any++) : count != 1
            ? throw new InvalidOperationException("array of textures in a slot")
            : new(Mapping.TextureSet, _code.Stage == Stage.Compute && handle >= ImageTable
                ? Mapping.ImageAsTexture + ImageSlot(cbufSlot, handle) // the size of a storage image is asked like a texture's
                : Stage_ * Mapping.TextureStride + TextureSlot(cbufSlot, handle));

    public SetBindingPair CreateImageBinding(int count, bool isBuffer, int cbufSlot, int handle) =>
        Describing ? new(Mapping.ImageSet, _any++) : count != 1
            ? throw new InvalidOperationException("array of images in a slot")
            : new(Mapping.ImageSet, Stage_ * Mapping.ImageStride + ImageSlot(cbufSlot, handle));

    // Textures reached by a handle that the shader read from memory: tables that mirror the game's descriptor pools.
    // A binding for each type, all with the same indices.
    public int CreateExtraSet(bool isImage, SamplerType type, out int binding)
    {
        binding = isImage ? throw new InvalidOperationException("table of images") : type switch
        {
            SamplerType.None => 0,
            SamplerType.Texture2D => 0,
            SamplerType.TextureCube => 1,
            SamplerType.Texture2D | SamplerType.Array => 2,
            SamplerType.Texture3D => 3,
            SamplerType.TextureCube | SamplerType.Array => 4,
            _ => throw new InvalidOperationException($"table of {type}"),
        };
        return type == SamplerType.None ? Mapping.SamplerTableSet : Mapping.TextureTableSet;
    }

    public int QuerySamplerArrayLengthFromPool() => Mapping.SamplerTableSize;
    public int QueryTextureArrayLengthFromPool() => Mapping.TextureTableSize;
    public int QueryTextureArrayLengthFromBuffer(int slot) => 32;

    public SamplerType QuerySamplerType(int handle, int cbufSlot)
    {
        AskedTypes.Add(handle);
        return _types != null && _types.TryGet(handle, out SamplerType type) ? type : SamplerType.Texture2D;
    }

    public GpuGraphicsState QueryGraphicsState() => _state;
    public int QueryComputeLocalSizeX() => _code.GroupSize.X;
    public int QueryComputeLocalSizeY() => _code.GroupSize.Y;
    public int QueryComputeLocalSizeZ() => _code.GroupSize.Z;

    public int QueryComputeSharedMemorySize() => _code.SharedMemorySize;
    public int QueryComputeLocalMemorySize() => _code.LocalMemorySize;

    // The host: only what Vulkan 1.1 has everywhere, so that one translation serves every device.
    public bool QueryHostSupportsFragmentShaderInterlock() => false;
    public bool QueryHostSupportsGeometryShaderPassthrough() => false;
    public bool QueryHostSupportsViewportMask() => false;
    public bool QueryHostSupportsShaderFloat64() => false;
    public bool QueryHostSupportsTransformFeedback() => false;
    public bool QueryHostSupportsShaderNonUniformIndexing() => true;
}

/// <summary>Texture types by handle, from the code that says them.</summary>
public sealed class TextureTypes
{
    readonly Dictionary<int, SamplerType> _types = new();
    public void Set(int handle, SamplerType type) => _types[handle] = type;
    public bool TryGet(int handle, out SamplerType type) => _types.TryGetValue(handle, out type);
}
