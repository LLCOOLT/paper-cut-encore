using System;

namespace Ryujinx.Common
{
    /// <summary>PCE: stands in for the original. Only the GLSL output, which is not used here, reads resources.</summary>
    public static class EmbeddedResources
    {
        public static string ReadAllText(string filename) => throw new NotSupportedException(filename);
    }
}
