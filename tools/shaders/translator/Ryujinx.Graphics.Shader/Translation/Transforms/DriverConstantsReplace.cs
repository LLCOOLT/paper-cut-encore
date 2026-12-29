using Ryujinx.Graphics.Shader.IntermediateRepresentation;
using Ryujinx.Graphics.Shader.Translation.Optimizations;
using System.Collections.Generic;
using static Ryujinx.Graphics.Shader.IntermediateRepresentation.OperandHelper;

namespace Ryujinx.Graphics.Shader.Translation.Transforms
{
    /// <summary>
    /// PCE (not part of the original translator): replaces what the shader reads from the driver's constant
    /// buffer, so that nobody has to fill one.
    /// </summary>
    static class DriverConstantsReplace
    {
        // The number of work groups of the dispatch, three words.
        private const int NumWorkGroupsOffset = 0x200 / 4;

        public static void RunPass(TransformContext context)
        {
            foreach (BasicBlock block in context.Blocks)
            {
                for (LinkedListNode<INode> node = block.Operations.First; node != null; node = node.Next)
                {
                    RunPass(context, node);
                }
            }
        }

        private static void RunPass(TransformContext context, LinkedListNode<INode> node)
        {
            for (int srcIndex = 0; srcIndex < node.Value.SourcesCount; srcIndex++)
            {
                Operand src = node.Value.GetSource(srcIndex);

                if (src == null || src.Type != OperandType.ConstantBuffer)
                {
                    continue;
                }

                int offset = src.GetCbufOffset();

                if (src.GetCbufSlot() == 2)
                {
                    // Texture handles that TryConvertChoice left behind.
                    Set(node.Value, srcIndex, Const(BindlessElimination.BoundHandle(offset)));
                }
                else if (src.GetCbufSlot() != 0)
                {
                    continue;
                }
                else if (context.Stage == ShaderStage.Compute &&
                    offset is >= NumWorkGroupsOffset and < NumWorkGroupsOffset + 3 &&
                    node.Value is Operation)
                {
                    Operand value = Local();
                    node.List.AddBefore(node, new Operation(
                        Instruction.Load,
                        StorageKind.Input,
                        value,
                        Const((int)IoVariable.NumWorkGroups),
                        Const(offset - NumWorkGroupsOffset)));
                    Set(node.Value, srcIndex, value);
                }
                else if (context.GpuAccessor.IsStorageBufferAddress(offset))
                {
                    Set(node.Value, srcIndex, Const(0));
                }
            }
        }

        private static void Set(INode node, int index, Operand value)
        {
            if (node is PhiNode phi)
            {
                phi.SetSource(index, value);
            }
            else
            {
                ((Operation)node).SetSource(index, value);
            }
        }
    }
}
