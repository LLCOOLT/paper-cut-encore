// Not part of the library: for the test tools.
#include <string.h>
#include "as_context.h"
#include "as_scriptengine.h"
#include "as_scriptfunction.h"
#include "as_module.h"

/** The game's function a script waits in, or null. */
const char *pce_GetWaitingFunction(asIScriptContext *script)
{
	asCContext *context = static_cast<asCContext*>(script);
	if( !context || context->m_customPointer == 0 || context->GetCustomInt() != 0 || context->m_regs.programPointer == 0 )
		return 0;
	const asUINT id = asBC_INTARG(context->m_regs.programPointer);
	if( id >= context->m_engine->scriptFunctions.GetLength() || context->m_engine->scriptFunctions[id] == 0 )
		return 0;
	return context->m_engine->scriptFunctions[id]->GetDeclaration(true, true, true);
}

/** Prints the calls of the function that a script is in, in the order of its code; the place it is at has a mark. */
void pce_PrintCalls(asIScriptContext *script)
{
	asCContext *context = static_cast<asCContext*>(script);
	if( !context || context->m_currentFunction == 0 || context->m_currentFunction->scriptData == 0 )
		return;
	asCScriptFunction *function = context->m_currentFunction;
	const asDWORD *code = function->scriptData->byteCode.AddressOf();
	const asUINT length = function->scriptData->byteCode.GetLength();
	fprintf(stderr, "calls of %s:\n", function->GetName());
	fprintf(stderr, "  numbers:");
	for( int i = 4; i <= 100 && i / 4 <= (int)function->scriptData->variableSpace; i += 4 )
		fprintf(stderr, " v%d=%d", i / 4, *(const int*)(context->m_regs.stackFramePointer - i / 4));
	fprintf(stderr, "\n");
	for( asUINT i = 0; i < length; )
	{
		const asBYTE op = *(const asBYTE*)(code + i);
		const int size = asBCTypeSize[asBCInfo[op].type];
		const char *mark = code + i <= context->m_regs.programPointer && context->m_regs.programPointer < code + i + size ? "  <<" : "";
		if( op == asBC_CALLSYS || op == asBC_CALL || op == asBC_CALLINTF || op == asBC_ALLOC || op == asBC_Thiscall1 || op == asBC_CALLBND )
		{
			const asUINT id = op == asBC_ALLOC ? (asUINT)*(const int*)(code + i + 1 + AS_PTR_SIZE) : (asUINT)asBC_INTARG(code + i);
			const asCScriptFunction *called = id < context->m_engine->scriptFunctions.GetLength() ? context->m_engine->scriptFunctions[id] : 0;
			if( op == asBC_CALLBND )
			{
				const asUINT bound = id & ~FUNC_IMPORTED;
				if( bound < context->m_engine->importedFunctions.GetLength() && context->m_engine->importedFunctions[bound] )
					called = context->m_engine->importedFunctions[bound]->importedFunctionSignature;
			}
			fprintf(stderr, "  %4u %s %s%s\n", i, asBCInfo[op].name, called ? called->GetDeclaration(true, true, true) : "?", mark);
		}
		else if( asBCInfo[op].type == asBCTYPE_DW_ARG && asBCInfo[op].name[0] == 'J' )
			fprintf(stderr, "  %4u %s to %d%s\n", i, asBCInfo[op].name, (int)i + 2 + asBC_INTARG(code + i), mark);
		else if( op == asBC_CpyGtoV4 )
			fprintf(stderr, "  %4u CpyGtoV4 v%d, now %d%s\n", i, *(const short*)((const asBYTE*)(code + i) + 2), *(const int*)asBC_PTRARG(code + i), mark);
		else if( size == 2 )
		{
			// Comparisons and sums with a fixed number: the variable, then the number as a float and as it is.
			float number;
			memcpy(&number, code + i + 1, sizeof(number));
			fprintf(stderr, "  %4u %s v%d %g %d%s\n", i, asBCInfo[op].name, *(const short*)((const asBYTE*)(code + i) + 2), number, asBC_INTARG(code + i), mark);
		}
		else
			fprintf(stderr, "  %4u %s v%d%s\n", i, asBCInfo[op].name, *(const short*)((const asBYTE*)(code + i) + 2), mark);
		i += size > 0 ? size : 1;
	}
}
