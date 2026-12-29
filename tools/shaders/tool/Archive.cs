using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Text;

namespace PaperCutEncore.Shaders;

/// <summary>The six stages in the order of the archive's program tables.</summary>
public enum Stage { Vertex, Hull, Domain, Geometry, Pixel, Compute }

/// <summary>The names a stage gives its resources and the slot of each.</summary>
public sealed class Reflection
{
    public readonly List<(string Name, int Slot)> Inputs = new();
    public readonly List<(string Name, int Slot)> Outputs = new();
    public readonly List<(string Name, int Slot)> Samplers = new();
    public readonly List<(string Name, int Slot)> UniformBuffers = new();
    public readonly List<(string Name, int Slot)> StorageBuffers = new();
    public readonly List<(string Name, int Slot)> Images = new();
}

/// <summary>The compiled code of one stage of one program.</summary>
public sealed class StageCode
{
    public Stage Stage;
    public ReadOnlyMemory<byte> Code;     // the whole code block, with the driver's header in front
    public ReadOnlyMemory<byte> Control;  // the compiler's description of the block
    public Reflection Reflection;

    /// <summary>The texture slots that the game binds a texture with an unsigned integer format to, a bit each.</summary>
    public uint IntegerTextures;
    /// <summary>Whether the colour target has an unsigned integer format.</summary>
    public bool IntegerTarget;

    int Word(int offset) => BinaryPrimitives.ReadInt32LittleEndian(Control.Span[offset..]);

    // Offsets in the control block, found by comparing blocks with their code. Verify() checks them.
    public int ProgramStart => Word(0x708);
    public int ConstantSize => Word(0x6fc);
    public int ConstantStart => Word(0x700);
    public int TotalSize => Word(0x704);
    public (int X, int Y, int Z) GroupSize => (Word(0x748), Word(0x74c), Word(0x750));
    // Compute stage, in bytes.
    public int SharedMemorySize => Word(0x754);
    public int LocalMemorySize => Word(0x758);
    // Domain stage, as OpenGL enumerants.
    public int TessPrimitive => Word(0x738);
    public int TessSpacing => Word(0x73c);
    public int TessWinding => Word(0x744);
    public bool TessPoints => Word(0x740) != 0;

    /// <summary>Throws when the control block does not describe the code block.</summary>
    public void Verify()
    {
        if (Control.Length < 0x880 || (uint)Word(0) != 0x98761234)
            throw new InvalidOperationException("unknown control block");
        if (TotalSize != Code.Length || ProgramStart <= 0 || ProgramStart >= Code.Length)
            throw new InvalidOperationException("control block does not fit the code");
        if (ConstantSize != 0 && (ConstantStart <= ProgramStart || ConstantStart + ConstantSize > Code.Length))
            throw new InvalidOperationException("constants outside the code");
        if ((ProgramStart == 0x100) != (Stage == Stage.Compute))
            throw new InvalidOperationException("unexpected start of the program");
    }
}

/// <summary>A program: one shader variation of a container.</summary>
public sealed class ShaderVariation
{
    public string Model;
    public int Container;
    public int Index;
    public readonly StageCode[] Stages = new StageCode[6];
}

/// <summary>Reads shader archives (FSHA), effect archives (VFXB) and bare shader containers (BNSH).</summary>
public sealed class Archive
{
    readonly byte[] _data;
    public readonly string Name;
    public readonly List<ShaderVariation> Programs = new();
    /// <summary>Programs that the shading models' own tables count, to compare with those of the containers.</summary>
    public int ModelPrograms;
    public int Containers;

    public Archive(string name, byte[] data)
    {
        Name = name;
        _data = data;
        if (Magic(0, "FSHA"))
            ReadShaderArchive();
        else if (Magic(0, "VFXB"))
            ReadEffectBlocks(U16(0x16));
        else if (Magic(0, "BNSH"))
            ReadContainer(0, "");
        else
            throw new InvalidOperationException("not a shader archive");
    }

    bool Magic(long at, string text) => Encoding.ASCII.GetString(_data, (int)at, 4) == text;
    uint U32(long at) => BinaryPrimitives.ReadUInt32LittleEndian(_data.AsSpan((int)at));
    ushort U16(long at) => BinaryPrimitives.ReadUInt16LittleEndian(_data.AsSpan((int)at));
    long U64(long at) => BinaryPrimitives.ReadInt64LittleEndian(_data.AsSpan((int)at));
    string Text(long at) => Encoding.UTF8.GetString(_data, (int)at + 2, U16(at));

    void ReadShaderArchive()
    {
        long models = U64(0x48);
        int count = U16(0x78);
        for (int i = 0; i < count; i++)
        {
            long model = models + i * 0x100;
            string name = Text(U64(model));
            long container = U64(model + 0xa8);
            int programs = U16(model + 0xe8), before = Programs.Count;
            ModelPrograms += programs;
            ReadContainer(container, name);
            // Each program of the model has to point at a variation of its container.
            long table = U64(model + 0x88), first = container + U64(container + 0x80);
            int variations = Programs.Count - before;
            for (int p = 0; p < programs; p++)
            {
                long offset = U64(table + p * 0x40 + 0x20) - first;
                if (offset < 0 || offset % 0x40 != 0 || offset / 0x40 >= variations)
                    throw new InvalidOperationException($"{name}: program {p} has no variation");
            }
        }
    }

    // An effect archive is a tree of blocks: magic, size, first child, next sibling, attribute, data offset.
    // The shader blocks GRSN (drawing) and GRSC (compute) hold a container each.
    void ReadEffectBlocks(long at)
    {
        while (true)
        {
            string magic = Encoding.ASCII.GetString(_data, (int)at, 4);
            uint child = U32(at + 8), next = U32(at + 12), data = U32(at + 20);
            if (magic is "GRSN" or "GRSC")
                ReadContainer(at + data, magic == "GRSN" ? "draw" : "compute");
            if (child != 0xffffffff && child != 0)
                ReadEffectBlocks(at + child);
            if (next is 0xffffffff or 0)
                return;
            at += next;
        }
    }

    void ReadContainer(long b, string model)
    {
        if (!Magic(b, "BNSH") || !Magic(b + 0x60, "grsc"))
            throw new InvalidOperationException($"{model}: no container at {b:x}");
        int count = (int)U32(b + 0x7c);
        long first = b + U64(b + 0x80);
        for (int i = 0; i < count; i++)
        {
            long program = b + U64(first + i * 0x40 + 0x10);
            var v = new ShaderVariation { Model = model, Container = Containers, Index = i };
            long reflection = U64(program + 0x78);
            for (int s = 0; s < 6; s++)
            {
                long code = U64(program + 8 + s * 8);
                if (code == 0)
                    continue;
                code += b;
                v.Stages[s] = new StageCode
                {
                    Stage = (Stage)s,
                    Control = _data.AsMemory((int)(b + U64(code + 8)), (int)U32(code + 0x1c)),
                    Code = _data.AsMemory((int)(b + U64(code + 0x10)), (int)U32(code + 0x18)),
                    Reflection = reflection == 0 ? null : ReadReflection(b, U64(b + reflection + s * 8)),
                };
            }
            Programs.Add(v);
        }
        Containers++;
    }

    Reflection ReadReflection(long b, long offset)
    {
        if (offset == 0)
            return null;
        long at = b + offset;
        var r = new Reflection();
        long slots = b + U32(at + 0x38);
        void Read(long dictionary, uint first, List<(string, int)> into)
        {
            if (dictionary == 0)
                return;
            int count = (int)U32(b + dictionary + 4);
            for (int i = 0; i < count; i++)
                into.Add((Text(b + U64(b + dictionary + 8 + (i + 1) * 16 + 8)), (int)U32(slots + (first + i) * 4)));
        }
        Read(U64(at), 0, r.Inputs);
        Read(U64(at + 8), U32(at + 0x28), r.Outputs);
        Read(U64(at + 0x10), U32(at + 0x2c), r.Samplers);
        Read(U64(at + 0x18), U32(at + 0x30), r.UniformBuffers);
        Read(U64(at + 0x20), U32(at + 0x34), r.StorageBuffers);
        Read(U64(at + 0x50), U32(at + 0x4c), r.Images);
        return r;
    }
}
