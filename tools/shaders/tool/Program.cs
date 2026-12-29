using Ryujinx.Common.Memory;
using Ryujinx.Graphics.Shader;
using Ryujinx.Graphics.Shader.Translation;
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;

namespace PaperCutEncore.Shaders;

/// <summary>What the stage after a vertex or domain stage reads from it. It is part of the translation's key.</summary>
readonly record struct NextStage(UInt128 Components, int Locations, bool FixedFunction);

/// <summary>One translation: a stage's code, with what else decides the result.</summary>
sealed class Unit
{
    public string Key;
    public StageCode Code;
    public StageCode Next;
    public string Status = "";   // ok, invalid, failed
    public string Cause = "";
    public string Messages = "";
    public byte[] Module;
    public double TranslateMs, ValidateMs;
    public string Capabilities = "", Resources = "", Operations = "", Asked = "";
    public int InputBytes;
}

static class Program
{
    /// <summary>Set from outside: no other translation is begun.</summary>
    internal static volatile bool IsStopped;

    static int Main(string[] args) => Run(args, isProgram: true);

    internal static int Run(string[] args, bool isProgram)
    {
        if (isProgram)
            Ask(() => { Process.GetCurrentProcess().PriorityClass = ProcessPriorityClass.BelowNormal; return 0; });
        CultureInfo.DefaultThreadCurrentCulture = CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        try
        {
            switch (args.Length > 0 ? args[0] : "")
            {
                case "list": return List(args[1], args[2]);
                case "run": return Run(args);
                case "bench": return Bench(args);
                case "index": return Index(args[1], args[2]);
                case "names": return Names(args[1], args[2]);
                case "get": return Get(args[1], args[2], args[3]);
                case "describe": return Describe(args[1], args[2], int.Parse(args[3]), int.Parse(args[4]), Enum.Parse<Stage>(args[5], true));
                default:
                    Console.WriteLine("list <unpacked folder> <out.tsv>\n" +
                        "run <unpacked folder> <output folder> [threads=4] [seconds=100] [sample=N] [only=name,name] [validator=<folder of SPIRV-Tools-shared.dll, or none>]\n" +
                        "bench <unpacked folder> [threads=1] [only=name,name]\n" +
                        "index <unpacked folder> <output folder>\n" +
                        "names <unpacked folder> <output folder>\n" +
                        "get <output folder> <key> <file.spv>\n" +
                        "describe <unpacked folder> <archive> <container> <index> <stage>");
                    return 2;
            }
        }
        catch (Exception e)
        {
            Console.Error.WriteLine(e);
            return 1;
        }
    }

    // What a system may refuse, and what the work doesn't need.
    static long Ask(Func<long> what)
    {
        try
        {
            return what();
        }
        catch (Exception e) when (e is PlatformNotSupportedException or System.ComponentModel.Win32Exception or InvalidOperationException or UnauthorizedAccessException)
        {
            return 0;
        }
    }

    static string Option(string[] args, string name, string fallback) =>
        args.FirstOrDefault(a => a.StartsWith(name + "="))?[(name.Length + 1)..] ?? fallback;

    static IEnumerable<string> Files(string folder, string only) =>
        Directory.GetFiles(folder, "*.bin").OrderBy(x => x, StringComparer.Ordinal)
            .Where(f => only == "" || only.Split(',').Contains(Path.GetFileName(f)[..^4]) || only.Split(',').Contains(Path.GetFileName(f)[..^10]) || only.Split(',').Contains(Path.GetFileName(f)[..^9]));

    static Archive Open(string file) => new(Path.GetFileName(file)[..^4], File.ReadAllBytes(file));

    // The same table as census.py, from the archive's structure.
    static int List(string folder, string output)
    {
        using var w = new StreamWriter(output) { NewLine = "\n" };
        w.WriteLine("archive\tcontainer\tprograms\tvertex\thull\tdomain\tgeometry\tpixel\tcompute");
        foreach (string file in Files(folder, ""))
        {
            Archive a = Open(file);
            foreach (var c in a.Programs.GroupBy(p => p.Container).ToDictionary(g => g.Key, g => g.ToList()))
                w.WriteLine($"{a.Name}\t{c.Key}\t{c.Value.Count}\t" + string.Join('\t', Enumerable.Range(0, 6).Select(s => c.Value.Count(p => p.Stages[s] != null))));
            if (a.Name.EndsWith("bfsha") && a.ModelPrograms != a.Programs.Count)
                throw new InvalidOperationException($"{a.Name}: {a.ModelPrograms} programs in the models, {a.Programs.Count} in the containers");
        }
        return 0;
    }

    static string Hash(StageCode c, StageCode next)
    {
        var sha = new Sha256();
        void Add(StageCode s)
        {
            sha.AppendData(new[] { (byte)s.Stage, (byte)(s.IntegerTextures != 0 ? 1 : 0), (byte)(s.IntegerTarget ? 1 : 0) });
            sha.AppendData(s.Code.Span[s.ProgramStart..s.TotalSize]);
            if (s.Stage == Stage.Compute)
                sha.AppendData(Encoding.ASCII.GetBytes($"{s.GroupSize} {s.SharedMemorySize} {s.LocalMemorySize}"));
            if (s.Stage == Stage.Domain)
                sha.AppendData(Encoding.ASCII.GetBytes($"{s.TessPrimitive} {s.TessSpacing} {s.TessWinding}"));
        }
        Add(c);
        if (c.Stage == Stage.Vertex)
            sha.AppendData(IntegerInputs(c).SelectMany(BitConverter.GetBytes).ToArray());
        if (next != null)
        {
            NextStage n = Signature(next);
            sha.AppendData(Encoding.ASCII.GetBytes(n.ToString()));
        }
        return Convert.ToHexString(sha.GetHash().AsSpan(0, 12)).ToLowerInvariant();
    }

    static readonly ConcurrentDictionary<string, NextStage> _signatures = new();

    static NextStage Signature(StageCode pixel) => _signatures.GetOrAdd(Hash(pixel, null), _ =>
    {
        TranslatorContext t = Context(pixel, null, out Accessor _);
        return new NextStage(t.AttributeUsage.ThisInputAttributesComponents, t.AttributeUsage.UsedInputAttributes, t.UsesFixedFunctionInputs);
    });

    // Vertex inputs that hold integers. The code does not say so; the names do (_i0: bone indices).
    static int[] IntegerInputs(StageCode c) => c.Reflection == null ? [] :
        c.Reflection.Inputs.Where(x => (x.Name.StartsWith("_i") || x.Name.StartsWith("i_Index")) && x.Slot is >= 0 and < 32).Select(x => x.Slot).ToArray();

    static TranslatorContext Context(StageCode c, TextureTypes types, out Accessor accessor)
    {
        c.Verify();
        var attributes = new Array32<AttributeType>();
        if (c.Stage == Stage.Vertex)
            foreach (int i in IntegerInputs(c))
                attributes[i] = AttributeType.Uint;
        var outputs = new Array8<AttributeType>();
        if (c.IntegerTarget)
            outputs[0] = AttributeType.Uint;
        accessor = new Accessor(c, types, attributes, outputs);
        // DebugMode is how the translator's own project runs it for Vulkan. Without it expressions are merged,
        // which moves reads past writes and breaks calls of its helper functions.
        var options = new TranslationOptions(TargetLanguage.Spirv, TargetApi.Vulkan, TranslationFlags.DebugMode | (c.Stage == Stage.Compute ? TranslationFlags.Compute : TranslationFlags.None));
        return Translator.CreateContext(0, accessor, options);
    }

    static void Translate(Unit u, bool keepNames)
    {
        long start = Stopwatch.GetTimestamp();
        u.InputBytes = u.Code.TotalSize - u.Code.ProgramStart;
        Accessor accessor = null;
        try
        {
            TranslatorContext t = Context(u.Code, null, out accessor);
            if (u.Next != null)
                t.SetNextStage(Context(u.Next, null, out Accessor _));
            else if (u.Code.Stage is Stage.Domain or Stage.Vertex)
                t.SetLastInVertexPipeline();
            ShaderProgram p = t.Translate();
            u.Module = CapabilityTrimmer.Run(p.BinaryCode, keepNames, out var capabilities, out var operations);
            u.Capabilities = string.Join(' ', capabilities);
            u.Operations = string.Join(' ', operations.Order());
            u.Resources = Resources(u.Code, t, p.Info);
            u.Status = "translated";
        }
        catch (Exception e)
        {
            u.Status = "failed";
            string at = e.StackTrace?.Split('\n').FirstOrDefault()?.Trim().Split(" in ")[0];
            u.Cause = $"{e.GetType().Name}: {e.Message} {at}".Replace('\t', ' ').Replace('\n', ' ').Replace("\r", "");
        }
        if (accessor != null)
        {
            u.Messages = string.Join("; ", accessor.Messages.Distinct()).Replace('\t', ' ');
            u.Asked = string.Join(' ', accessor.AskedTypes.Select(x => x.ToString("x")));
        }
        u.TranslateMs = Stopwatch.GetElapsedTime(start).TotalMilliseconds;
    }

    static string Resources(StageCode c, TranslatorContext t, ShaderProgramInfo info)
    {
        var s = new List<string>();
        foreach (var b in info.CBuffers)
        {
            if (b.Binding == Accessor.HandleBlock)
                throw new InvalidOperationException("reads a texture handle as data");
            int slot = b.Binding % Mapping.UniformStride;
            if (slot == Mapping.CompilerBlock)
                continue; // it is a variable of the shader, not a binding
            s.Add($"u{slot}");
            if (slot < 14 && c.Reflection != null && !c.Reflection.UniformBuffers.Any(x => x.Slot == slot))
                s.Add($"!u{slot}");
        }
        foreach (var b in info.SBuffers)
        {
            if (c.Stage == Stage.Compute && b.Binding >= Mapping.UniformAsStorage)
            {
                int uniform = b.Binding - Mapping.UniformAsStorage;
                s.Add($"us{uniform}");
                if (c.Reflection != null && !c.Reflection.UniformBuffers.Any(x => x.Slot == uniform))
                    s.Add($"!us{uniform}");
                continue;
            }
            int slot = b.Binding % Mapping.StorageStride;
            s.Add($"s{slot}{((b.Flags & BufferUsageFlags.Write) != 0 ? "w" : "")}");
            if (c.Reflection != null && !c.Reflection.StorageBuffers.Any(x => x.Slot == slot))
                s.Add($"!s{slot}");
        }
        foreach (var x in info.Textures)
        {
            if (x.Set != Mapping.TextureSet)
            {
                s.Add($"table{x.Set}:{x.Type.ToString().Replace(", ", "+")}");
                continue;
            }
            if (c.Stage == Stage.Compute && x.Binding >= Mapping.ImageAsTexture)
            {
                s.Add($"it{x.Binding - Mapping.ImageAsTexture}:{x.Type}");
                continue;
            }
            int slot = x.Binding % Mapping.TextureStride;
            s.Add($"t{slot}:{x.Type.ToString().Replace(", ", "+")}");
            if (c.Reflection != null && !c.Reflection.Samplers.Any(y => y.Slot == slot))
                s.Add($"!t{slot}");
        }
        foreach (var x in info.Images)
        {
            int slot = x.Binding % Mapping.ImageStride;
            s.Add($"i{slot}:{x.Type.ToString().Replace(", ", "+")}:{x.Format}{((x.Flags & TextureUsageFlags.ImageStore) != 0 ? ":w" : "")}");
            if (c.Reflection != null && !c.Reflection.Images.Any(y => y.Slot == slot))
                s.Add($"!i{slot}");
        }
        if (c.Stage is Stage.Vertex or Stage.Domain)
        {
            s.Add($"in:{t.AttributeUsage.UsedInputAttributes:x}");
            if (c.Reflection != null)
                for (int i = 0; i < 32; i++)
                    if ((t.AttributeUsage.UsedInputAttributes >> i & 1) != 0 && !c.Reflection.Inputs.Any(x => x.Slot == i))
                        s.Add($"!in{i}");
        }
        if (c.Stage == Stage.Pixel)
            s.Add($"out:{info.FragmentOutputMap:x}");
        return string.Join(' ', s);
    }

    // The game's only integer texture is the tile grid of the lighting (gfx::TileBasedObj): a pixel shader sets
    // bits in it with a logic operation, and the compute shaders fetch it from slot 26. The code moves its values
    // as plain words, so that nothing in the archive tells.
    static void SetFormats(string archive, string model, StageCode c)
    {
        if (archive != "lighting.bfsha")
            return;
        c.IntegerTarget = c.Stage == Stage.Pixel && model == "tile_primitive";
        c.IntegerTextures = c.Stage == Stage.Compute ? 1u << 26 : 0;
    }

    // The units of an archive in the order of its programs, and the line of each program.
    static IEnumerable<Unit> Units(Archive a, List<string> programs)
    {
        foreach (ShaderVariation p in a.Programs)
            foreach (StageCode c in p.Stages)
            {
                if (c == null)
                    continue;
                StageCode next = c.Stage == Stage.Vertex ? p.Stages[(int)Stage.Pixel] : null;
                SetFormats(a.Name, p.Model, c);
                if (next != null)
                    SetFormats(a.Name, p.Model, next);
                Unit u;
                try
                {
                    u = new Unit { Code = c, Next = next, Key = Hash(c, next) };
                }
                catch (Exception e)
                {
                    // Not to be lost: a program that cannot even be identified counts as failed.
                    u = new Unit { Code = c, Next = next, Key = $"bad-{a.Name}-{p.Container}-{p.Index}-{c.Stage}", Status = "failed", Cause = e.Message };
                }
                programs?.Add($"{a.Name}\t{p.Container}\t{p.Model}\t{p.Index}\t{c.Stage.ToString().ToLowerInvariant()}\t{u.Key}");
                yield return u;
            }
    }

    // Translates and validates what the output folder does not have yet. Stops after the given time; run it
    // again to go on.
    static int Run(string[] args)
    {
        string folder = args[1], output = args[2];
        int threads = Math.Min(4, int.Parse(Option(args, "threads", "4"))), sample = int.Parse(Option(args, "sample", "0"));
        double seconds = double.Parse(Option(args, "seconds", "100"));
        Validator.Load(Option(args, "validator", "C:/VulkanSDK/Bin"));
        Directory.CreateDirectory(output + "/programs");
        string unitFile = output + "/units.tsv", moduleFile = output + "/modules.bin";
        var done = new HashSet<string>();
        if (File.Exists(unitFile))
            foreach (string line in File.ReadLines(unitFile))
                done.Add(line[..line.IndexOf('\t')]);
        using var unitWriter = new StreamWriter(unitFile, append: true) { NewLine = "\n" };
        using var modules = new FileStream(moduleFile, FileMode.Append);
        long clock = Stopwatch.GetTimestamp();
        bool Late() => IsStopped || Stopwatch.GetElapsedTime(clock).TotalSeconds > seconds;
        int count = 0, bad = 0;
        foreach (string file in Files(folder, Option(args, "only", "")))
        {
            Archive a = Open(file);
            var programs = new List<string>();
            var work = new BlockingCollection<Unit>();
            var units = Units(a, programs).ToList();
            var fresh = units.Where(u => done.Add(u.Key)).ToList();
            if (sample > 0 && fresh.Count > sample)
            {
                // Spread over the archive.
                var picked = Enumerable.Range(0, sample).Select(i => fresh[(int)((long)i * fresh.Count / sample)]).ToHashSet();
                foreach (Unit u in fresh.Where(u => !picked.Contains(u)))
                    done.Remove(u.Key);
                fresh = fresh.Where(picked.Contains).ToList();
            }
            File.WriteAllLines($"{output}/programs/{a.Name}.tsv", programs);
            foreach (Unit u in fresh)
                work.Add(u);
            work.CompleteAdding();
            // A fault of a thread's own would end the whole program, which on a phone is the app: the disk may be full.
            Exception fault = null;
            var workers = Enumerable.Range(0, threads).Select(_ => new Thread(() =>
            {
                try
                {
                while (fault == null && !Late() && work.TryTake(out Unit u))
                {
                    if (u.Status != "failed")
                        Translate(u, keepNames: false);
                    if (u.Module != null)
                    {
                        long t = Stopwatch.GetTimestamp();
                        u.Cause = Validator.Check(u.Module)?.Replace('\t', ' ').Replace('\n', ' ') ?? "";
                        // Valid is not enough: a message of the translator or a read of the driver's buffer means
                        // that the shader would not do what the original does.
                        u.Status = u.Cause != "" ? "invalid" : u.Messages != "" || u.Resources.Split(' ').Contains("u14") ? "suspect" : "ok";
                        u.ValidateMs = Stopwatch.GetElapsedTime(t).TotalMilliseconds;
                    }
                    lock (unitWriter)
                    {
                        count++;
                        if (u.Status != "ok")
                            bad++;
                        long at = modules.Position;
                        if (u.Module != null)
                            modules.Write(u.Module);
                        unitWriter.WriteLine(string.Join('\t', u.Key, u.Code.Stage.ToString().ToLowerInvariant(), u.Status, u.InputBytes,
                            u.Module?.Length ?? 0, at, u.TranslateMs.ToString("0.00"), u.ValidateMs.ToString("0.00"), u.Capabilities,
                            u.Resources, u.Operations, u.Asked, u.Messages, u.Cause));
                    }
                }
                }
                catch (Exception e)
                {
                    fault = e;
                }
            }, 16 << 20)).ToList();
            workers.ForEach(t => t.Start());
            workers.ForEach(t => t.Join());
            if (fault != null)
            {
                Console.WriteLine("problem: " + fault.Message);
                return 4;
            }
            unitWriter.Flush();
            modules.Flush();
            Console.WriteLine($"{a.Name}: {a.Programs.Count} programs, {units.Count} stages, {fresh.Count} new translations, {work.Count} left");
            if (IsStopped)
                return 3;
            if (Late())
            {
                Console.WriteLine("time is up; run again to go on");
                break;
            }
        }
        Console.WriteLine($"{count} translated in {Stopwatch.GetElapsedTime(clock).TotalSeconds:0.0} s, {bad} not valid, peak memory {Ask(() => Process.GetCurrentProcess().PeakWorkingSet64) >> 20} MB");
        return 0;
    }

    // Time from the unpacked archives to modules in memory, without the validator or any file written.
    static int Bench(string[] args)
    {
        int threads = Math.Min(4, int.Parse(Option(args, "threads", "1")));
        long clock = Stopwatch.GetTimestamp();
        var seen = new HashSet<string>();
        int stages = 0;
        long bytes = 0;
        var all = new List<Unit>();
        foreach (string file in Files(args[1], Option(args, "only", "")))
            foreach (Unit u in Units(Open(file), null))
            {
                stages++;
                if (seen.Add(u.Key))
                    all.Add(u);
            }
        double prepare = Stopwatch.GetElapsedTime(clock).TotalSeconds;
        int next = -1;
        var workers = Enumerable.Range(0, threads).Select(_ => new Thread(() =>
        {
            for (int i; (i = Interlocked.Increment(ref next)) < all.Count;)
            {
                Translate(all[i], keepNames: false);
                Interlocked.Add(ref bytes, all[i].Module?.Length ?? 0);
                all[i].Module = null;
            }
        }, 16 << 20)).ToList();
        workers.ForEach(t => t.Start());
        workers.ForEach(t => t.Join());
        var ms = all.Select(u => u.TranslateMs).Order().ToArray();
        Console.WriteLine($"{stages} stages, {all.Count} different; reading and hashing {prepare:0.0} s, all {Stopwatch.GetElapsedTime(clock).TotalSeconds:0.0} s on {threads} threads, {bytes >> 10} KB");
        Console.WriteLine($"ms each: median {ms[ms.Length / 2]:0.00}, 95% {ms[(int)(ms.Length * .95)]:0.00}, longest {ms[^1]:0.0}, mean {ms.Average():0.00}; peak memory {Ask(() => Process.GetCurrentProcess().PeakWorkingSet64) >> 20} MB");
        return 0;
    }

    // What the archive says about a stage, and its instructions.
    static int Describe(string folder, string archive, int container, int index, Stage stage)
    {
        Archive a = Open($"{folder}/{archive}.bin");
        ShaderVariation v = a.Programs.First(p => p.Container == container && p.Index == index);
        StageCode c = v.Stages[(int)stage];
        Console.WriteLine($"{a.Name} {v.Model} {index} {stage}: code {c.ProgramStart:x}, constants {c.ConstantStart:x}+{c.ConstantSize:x}, size {c.TotalSize:x}, group {c.GroupSize}");
        if (c.Reflection is { } r)
            foreach (var (what, list) in new[] { ("in", r.Inputs), ("out", r.Outputs), ("texture", r.Samplers), ("uniform", r.UniformBuffers), ("storage", r.StorageBuffers), ("image", r.Images) })
                Console.WriteLine($"  {what}: {string.Join(", ", list.Select(x => $"{x.Name}={x.Slot}"))}");
        for (int i = 0; i < c.Control.Length; i += 4)
            if (BitConverter.ToUInt32(c.Control.Span[i..]) is var word and not 0)
                Console.Write($"{i:x}:{word:x} ");
        Console.WriteLine();
        SetFormats(a.Name, v.Model, c);
        for (int i = 0; i < c.ConstantSize; i += 4)
            Console.Write($"c1[{i:x}]={BitConverter.ToUInt32(c.Code.Span[(c.ConstantStart + i)..]):x} ");
        Console.WriteLine();
        c.Verify();
        var options = new TranslationOptions(TargetLanguage.Glsl, TargetApi.Vulkan, TranslationFlags.DebugMode | (stage == Stage.Compute ? TranslationFlags.Compute : 0));
        TranslatorContext t = Translator.CreateContext(0, new Accessor(c, null, default, default) { Describing = true }, options);
        Console.WriteLine(t.Translate().Code);
        Translator.CreateContext(0, new Accessor(c, null, default, default), new TranslationOptions(TargetLanguage.Spirv, TargetApi.Vulkan, options.Flags)).Translate();
        return 0;
    }

    // index.tsv, by which the renderer finds the translation of a stage: stage number, hash of the code, hash of the
    // pixel shader's code (vertex shaders only, else 0), key in units.tsv. Fails when two programs with the same
    // code need different translations.
    static int Index(string folder, string output)
    {
        var status = File.ReadLines(output + "/units.tsv").Select(l => l.Split('\t')).ToDictionary(f => f[0], f => f[2]);
        var index = new Dictionary<(int, ulong, ulong), (string Key, string Where)>();
        var hashes = new Dictionary<ulong, byte[]>();
        int stages = 0, bad = 0;
        foreach (string file in Files(folder, ""))
        {
            Archive a = Open(file);
            var programs = new List<string>();
            foreach (Unit u in Units(a, programs))
            {
                stages++;
                string where = programs[^1].Replace('\t', ' ');
                var place = ((int)u.Code.Stage, CodeHash(u.Code), u.Code.Stage == Stage.Vertex && u.Next != null ? CodeHash(u.Next) : 0);
                if (status.GetValueOrDefault(u.Key) != "ok")
                {
                    Console.WriteLine($"no valid translation: {where}");
                    bad++;
                }
                else if (!index.TryAdd(place, (u.Key, where)) && index[place].Key != u.Key)
                {
                    Console.WriteLine($"same code, different translations: {index[place].Where} and {where}");
                    bad++;
                }
            }
        }
        File.WriteAllText(output + "/index.tsv", string.Concat(index.Select(x => $"{x.Key.Item1}\t{x.Key.Item2:x16}\t{x.Key.Item3:x16}\t{x.Value.Key}\n")));
        Console.WriteLine($"{stages} stages, {index.Count} lines, {bad} problems");
        return bad == 0 ? 0 : 1;

        ulong CodeHash(StageCode c)
        {
            ReadOnlySpan<byte> bytes = c.Code.Span;
            ulong h = HashShaderCode(bytes);
            if (!hashes.TryAdd(h, c.Code.ToArray()) && !bytes.SequenceEqual(hashes[h]))
                throw new InvalidOperationException("two codes with one hash");
            return h;
        }
    }

    // The same as HashShaderCode in host/src/vulkan/shader_folder.cpp.
    static ulong HashShaderCode(ReadOnlySpan<byte> bytes)
    {
        ulong h = unchecked((ulong)bytes.Length * 0x9e3779b97f4a7c15 + 1);
        for (; bytes.Length >= 8; bytes = bytes[8..])
            Mix(System.Buffers.Binary.BinaryPrimitives.ReadUInt64LittleEndian(bytes));
        foreach (byte b in bytes)
            Mix(b);
        return h != 0 ? h : 1;

        void Mix(ulong word)
        {
            h = unchecked((h ^ word) * 0xff51afd7ed558ccd);
            h ^= h >> 32;
        }
    }

    // What the choices that rest on names can be checked with: the names of all vertex inputs, with the type they
    // get, and of the textures whose type had to be assumed.
    static int Names(string folder, string output)
    {
        var asked = File.ReadLines(output + "/units.tsv").Select(l => l.Split('\t')).Where(f => f[11] != "")
            .ToDictionary(f => f[0], f => (Handles: f[11].Split(' ').Select(x => Convert.ToInt32(x, 16)).ToArray(), Resources: f[9].Split(' ')));
        var count = new SortedDictionary<string, int>(StringComparer.Ordinal);
        foreach (string file in Files(folder, ""))
        {
            Archive a = Open(file);
            foreach (Unit u in Units(a, null))
            {
                Reflection r = u.Code.Reflection;
                if (r == null)
                    continue;
                if (u.Code.Stage == Stage.Vertex)
                    foreach (var x in r.Inputs)
                        Add($"input\t{(IntegerInputs(u.Code).Contains(x.Slot) ? "uint" : "float")}\t{x.Name}\t{x.Slot}");
                if (asked.TryGetValue(u.Key, out var q))
                    foreach (int handle in q.Handles)
                    {
                        int slot = (handle - 8) / 2;
                        string type = q.Resources.FirstOrDefault(x => x.StartsWith($"t{slot}:")) ?? "-";
                        Add($"asked\t{a.Name} {u.Code.Stage}\t{r.Samplers.FirstOrDefault(x => x.Slot == slot).Name}\t{type}");
                    }
            }
        }
        foreach (var (name, n) in count)
            Console.WriteLine($"{name}\t{n}");
        return 0;

        void Add(string name) => count[name] = count.GetValueOrDefault(name) + 1;
    }

    static int Get(string output, string key, string file)
    {
        string[] line = File.ReadLines(output + "/units.tsv").First(l => l.StartsWith(key)).Split('\t');
        using FileStream f = File.OpenRead(output + "/modules.bin");
        f.Position = long.Parse(line[5]);
        var data = new byte[int.Parse(line[4])];
        f.ReadExactly(data);
        File.WriteAllBytes(file, data);
        return 0;
    }
}
