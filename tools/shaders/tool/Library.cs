using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace PaperCutEncore.Shaders;

/// <summary>The tool as a library, for a system whose apps can't start a program (an iPhone): host/src/prepare.cpp calls it.</summary>
static unsafe class Library
{
    /// <summary>What is printed goes to the caller, a line at a time.</summary>
    sealed class Lines(delegate* unmanaged<byte*, void*, void> tell, void* user) : TextWriter
    {
        readonly StringBuilder _line = new();
        public override Encoding Encoding => Encoding.UTF8;

        public override void Write(char c)
        {
            lock (_line)
            {
                if (c != '\n')
                {
                    if (c != '\r')
                        _line.Append(c);
                    return;
                }
                fixed (byte* text = Encoding.UTF8.GetBytes(_line.ToString() + '\0'))
                    tell(text, user);
                _line.Clear();
            }
        }
    }

    /// <summary>The same as the program with these arguments; the answer is its exit code.</summary>
    [UnmanagedCallersOnly(EntryPoint = "pce_shader_tool")]
    static int RunTool(int count, byte** arguments, delegate* unmanaged<byte*, void*, void> tell, void* user)
    {
        try
        {
            var args = new string[count];
            for (int i = 0; i < count; i++)
                args[i] = Marshal.PtrToStringUTF8((nint)arguments[i]);
            var lines = new Lines(tell, user);
            Console.SetOut(lines);
            Console.SetError(lines);
            return Program.Run(args, isProgram: false);
        }
        catch
        {
            return 1; // nothing may be thrown into the caller
        }
    }

    /// <summary>Has the work end soon: the translation in hand is finished, no other is begun.</summary>
    [UnmanagedCallersOnly(EntryPoint = "pce_shader_tool_stop")]
    static void Stop(int stops) => Program.IsStopped = stops != 0;
}
