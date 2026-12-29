using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using static Spv.Specification;

namespace PaperCutEncore.Shaders;

/// <summary>
/// Rewrites the list of capabilities of a module to what its code needs. The translator declares some that a
/// device may lack in every module. Also removes the names, which only a debugger reads.
/// </summary>
public static class CapabilityTrimmer
{
    static readonly Capability[] Trimmed =
    {
        Capability.GroupNonUniform, Capability.GroupNonUniformBallot, Capability.GroupNonUniformShuffle, Capability.GroupNonUniformVote,
        Capability.ImageBuffer, Capability.SampledBuffer, Capability.ImageGatherExtended, Capability.ImageQuery,
        Capability.Float64, Capability.DrawParameters, Capability.Sampled1D, Capability.Image1D,
        Capability.SampledCubeArray, Capability.ImageCubeArray, Capability.StorageImageExtendedFormats,
        Capability.StorageImageReadWithoutFormat, Capability.StorageImageWriteWithoutFormat,
        Capability.SampledImageArrayNonUniformIndexing, Capability.StorageImageArrayNonUniformIndexing,
        Capability.SampledImageArrayDynamicIndexing,
    };

    public static byte[] Run(byte[] module, bool keepNames, out Capability[] capabilities, out ushort[] operations)
    {
        ReadOnlySpan<uint> w = MemoryMarshal.Cast<byte, uint>(module);
        var need = new HashSet<Capability>();
        var ops = new HashSet<ushort>();
        var imageTypes = new Dictionary<uint, (Dim Dim, uint Sampled, uint Format)>(); // by type id
        var valueTypes = new Dictionary<uint, uint>();
        for (int i = 5; i < w.Length; i += (int)(w[i] >> 16))
        {
            var op = (Op)(w[i] & 0xffff);
            ops.Add((ushort)op);
            switch (op)
            {
                case Op.OpCapability:
                    if (!Trimmed.Contains((Capability)w[i + 1]))
                        need.Add((Capability)w[i + 1]);
                    break;
                case Op.OpTypeFloat when w[i + 2] == 64:
                    need.Add(Capability.Float64);
                    break;
                case Op.OpTypeImage:
                {
                    var dim = (Dim)w[i + 3];
                    bool array = w[i + 5] != 0;
                    uint sampled = w[i + 7], format = w[i + 8];
                    imageTypes[w[i + 1]] = (dim, sampled, format);
                    if (dim == Dim.Buffer)
                        need.Add(sampled == 2 ? Capability.ImageBuffer : Capability.SampledBuffer);
                    if (dim == Dim.Dim1D)
                        need.Add(sampled == 2 ? Capability.Image1D : Capability.Sampled1D);
                    if (dim == Dim.Cube && array)
                        need.Add(sampled == 2 ? Capability.ImageCubeArray : Capability.SampledCubeArray);
                    // Beyond the formats that Shader itself allows.
                    if (sampled == 2 && format != 0 && !((ImageFormat)format is ImageFormat.Rgba32f or ImageFormat.Rgba16f or ImageFormat.R32f
                        or ImageFormat.Rgba8 or ImageFormat.Rgba8Snorm or ImageFormat.Rgba32i or ImageFormat.Rgba16i or ImageFormat.Rgba8i
                        or ImageFormat.R32i or ImageFormat.Rgba32ui or ImageFormat.Rgba16ui or ImageFormat.Rgba8ui or ImageFormat.R32ui))
                        need.Add(Capability.StorageImageExtendedFormats);
                    break;
                }
                case Op.OpLoad:
                    valueTypes[w[i + 2]] = w[i + 1];
                    break;
                case Op.OpImageRead when Unknown(w[i + 3]):
                    need.Add(Capability.StorageImageReadWithoutFormat);
                    break;
                case Op.OpImageWrite when Unknown(w[i + 1]):
                    need.Add(Capability.StorageImageWriteWithoutFormat);
                    break;
                case Op.OpImageQuerySizeLod or Op.OpImageQuerySize or Op.OpImageQueryLod or Op.OpImageQueryLevels or Op.OpImageQuerySamples:
                    need.Add(Capability.ImageQuery);
                    break;
                case Op.OpDecorate when (Decoration)w[i + 2] == Decoration.BuiltIn:
                    switch ((BuiltIn)w[i + 3])
                    {
                        case BuiltIn.BaseVertex or BuiltIn.BaseInstance or BuiltIn.DrawIndex:
                            need.Add(Capability.DrawParameters);
                            break;
                        case BuiltIn.SubgroupSize or BuiltIn.SubgroupLocalInvocationId:
                            need.Add(Capability.GroupNonUniform);
                            break;
                        case BuiltIn.SubgroupEqMask or BuiltIn.SubgroupGeMask or BuiltIn.SubgroupGtMask or BuiltIn.SubgroupLeMask or BuiltIn.SubgroupLtMask:
                            need.Add(Capability.GroupNonUniformBallot);
                            break;
                    }
                    break;
                case Op.OpDecorate when (Decoration)w[i + 2] == Decoration.NonUniform:
                    need.Add(Capability.SampledImageArrayNonUniformIndexing);
                    break;
                case Op.OpGroupNonUniformAll or Op.OpGroupNonUniformAny or Op.OpGroupNonUniformAllEqual:
                    need.Add(Capability.GroupNonUniformVote);
                    break;
                case >= Op.OpGroupNonUniformBroadcast and <= Op.OpGroupNonUniformBallotFindMSB:
                    need.Add(Capability.GroupNonUniformBallot);
                    break;
                case Op.OpGroupNonUniformShuffle or Op.OpGroupNonUniformShuffleXor:
                    need.Add(Capability.GroupNonUniformShuffle);
                    break;
                default:
                {
                    int at = OperandsOfSample(op);
                    // Offset that is not constant, or four offsets.
                    if (at != 0 && (w[i] >> 16) > at && (w[i + at] & 0x30) != 0)
                        need.Add(Capability.ImageGatherExtended);
                    break;
                }
            }

            bool Unknown(uint image) => valueTypes.TryGetValue(image, out uint type) && imageTypes.TryGetValue(type, out var t) && t.Format == 0;
        }

        var result = new List<uint>(w.Length);
        for (int i = 0; i < 5; i++)
            result.Add(w[i]);
        foreach (Capability c in need.OrderBy(x => x))
        {
            result.Add(2u << 16 | (uint)Op.OpCapability);
            result.Add((uint)c);
        }
        for (int i = 5; i < w.Length; i += (int)(w[i] >> 16))
        {
            var op = (Op)(w[i] & 0xffff);
            if (op == Op.OpCapability || (!keepNames && op is Op.OpName or Op.OpMemberName))
                continue;
            for (int k = 0; k < w[i] >> 16; k++)
                result.Add(w[i + k]);
        }
        capabilities = need.OrderBy(x => x).ToArray();
        operations = ops.ToArray();
        return MemoryMarshal.AsBytes(CollectionsMarshal.AsSpan(result)).ToArray();
    }

    // The place of the image operands in a sampling instruction.
    static int OperandsOfSample(Op op) => op switch
    {
        Op.OpImageSampleImplicitLod or Op.OpImageSampleExplicitLod or Op.OpImageSampleProjImplicitLod or Op.OpImageSampleProjExplicitLod
            or Op.OpImageFetch => 5,
        Op.OpImageSampleDrefImplicitLod or Op.OpImageSampleDrefExplicitLod or Op.OpImageSampleProjDrefImplicitLod
            or Op.OpImageSampleProjDrefExplicitLod or Op.OpImageGather or Op.OpImageDrefGather => 6,
        _ => 0,
    };
}

/// <summary>The Khronos validator, called as a library: the same code as spirv-val.</summary>
public static unsafe class Validator
{
    const string Library = "SPIRV-Tools-shared";
    const int Vulkan11 = 18; // SPV_ENV_VULKAN_1_1

    [StructLayout(LayoutKind.Sequential)]
    struct Diagnostic { public nint Line, Column, Index; public byte* Error; public byte IsText; }

    [DllImport(Library)] static extern nint spvContextCreate(int environment);
    [DllImport(Library)] static extern int spvValidateBinary(nint context, uint* words, nint count, Diagnostic** diagnostic);
    [DllImport(Library)] static extern void spvDiagnosticDestroy(Diagnostic* diagnostic);

    [ThreadStatic] static nint _context;

    static bool _checks = true;

    /// <summary>"none": every module counts as valid. The players' PCs translate what has been checked here.</summary>
    public static void Load(string folder)
    {
        _checks = folder != "none";
        NativeLibrary.SetDllImportResolver(typeof(Validator).Assembly, (name, _, _) =>
            name == Library ? NativeLibrary.Load(System.IO.Path.Combine(folder, Library + ".dll")) : 0);
    }

    /// <summary>Null when the module is valid, otherwise the validator's message.</summary>
    public static string Check(byte[] module)
    {
        if (!_checks)
            return null;
        if (_context == 0)
            _context = spvContextCreate(Vulkan11);
        Diagnostic* d = null;
        int result;
        fixed (byte* p = module)
            result = spvValidateBinary(_context, (uint*)p, module.Length / 4, &d);
        string message = d != null ? Marshal.PtrToStringUTF8((nint)d->Error) : null;
        if (d != null)
            spvDiagnosticDestroy(d);
        return result == 0 ? null : message ?? $"error {result}";
    }
}
