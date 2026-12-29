namespace Ryujinx.Graphics.Shader.StructuredIr
{
    readonly struct BufferDefinition
    {
        public BufferLayout Layout { get; }
        public int Set { get; }
        public int Binding { get; }
        public string Name { get; }
        public StructureType Type { get; }
        /// <summary>PCE: the words of the buffer when they are part of the shader, which then has no binding for it.</summary>
        public int[] Contents { get; init; }

        public BufferDefinition(BufferLayout layout, int set, int binding, string name, StructureType type)
        {
            Layout = layout;
            Set = set;
            Binding = binding;
            Name = name;
            Type = type;
        }
    }
}
