/*
   AngelCode Scripting Library
   Copyright (c) 2020-2020 Andreas Jonsson

   This software is provided 'as-is', without any express or implied
   warranty. In no event will the authors be held liable for any
   damages arising from the use of this software.

   Permission is granted to anyone to use this software for any
   purpose, including commercial applications, and to alter it and
   redistribute it freely, subject to the following restrictions:

   1. The origin of this software must not be misrepresented; you
      must not claim that you wrote the original software. If you use
      this software in a product, an acknowledgment in the product
      documentation would be appreciated but is not required.

   2. Altered source versions must be plainly marked as such, and
      must not be misrepresented as being the original software.

   3. This notice may not be removed or altered from any source
      distribution.

   The original version of this library can be located at:
   http://www.angelcode.com/angelscript/

   Andreas Jonsson
   andreas@angelcode.com
*/


//
// as_callfunc_arm64.cpp
//
// These functions handle the actual calling of system functions on the arm64 platform
//
// Written by Max Waine in July 2020, based on as_callfunc_arm.cpp
//


#include "as_config.h"

#ifndef AS_MAX_PORTABILITY
#if defined(AS_ARM64) || defined(AS_NX) // TTYD: Nintendo Switch uses the ARM64 calling code (AS_ARM is set for the rest)

#include "as_callfunc.h"
#include "as_scriptengine.h"
#include "as_texts.h"
#include "as_tokendef.h"
#include "as_context.h"
#include "../../../include/fake.h" // TTYD: FAKE_BARRIER

// ARM64 targets use has no software floating-point ABI, it's all hardware (or totally disabled)

#define HFA_RET_REGISTERS   4 // s0-s3/d0-d3
#define GP_ARG_REGISTERS    8 // x0-x7
#define FLOAT_ARG_REGISTERS 8 // v0-v7

BEGIN_AS_NAMESPACE

// x0-7:   Argument registers (pass params or return results. OK as volatile local variables)
// x8:     Indirect result register (e.g. address of large returned struct)
// x9-15:  Volatile local variable registers
// x16-17: Intra-procedure-call temporary registers
// x18:    Platform register (reserved for use of platform ABIs)
// x19-29: Non-volatile variable registers (must be saved and restored if modified)
// x29:    Frame pointer register
// x30:    Link register (where to return to)

// TTYD: the game ships its own ARM64 port, not upstream's. The arguments are packed into one
// DWORD buffer (general registers, stack, float registers and the float return area) with a
// parallel list of argument kinds (1 = one DWORD, 2 = two DWORDs, 0 ends the list), and a hand
// written thunk per calling convention group loads the registers and makes the call.

#if ENCORE
// Encore: standard AAPCS64 / Darwin ARM64 PCS caller (iOS, macOS ARM64, Android ARM64, Linux ARM64).
// The Switch-specific CallNX* thunks remain below for matching builds.
extern "C" asQWORD pce_CallARM64(const asQWORD* gpArgs, const asQWORD* fpArgs, const void* stackBytes,
                                 asQWORD stackByteSize, asFUNCTION_t func, void* sretPtr, asQWORD* outX1,
                                 asQWORD* outV0to3);

static void AppendStackBytes(asBYTE* stack, size_t& stackSize, size_t stackCap, const void* data, size_t bytes, size_t align)
{
	if( align < 1 ) align = 1;
	const size_t aligned = (stackSize + align - 1) & ~(align - 1);
	if( aligned + bytes <= stackCap )
	{
		memcpy(stack + aligned, data, bytes);
		stackSize = aligned + bytes;
	}
}

asQWORD CallSystemFunctionNative(asCContext *context, asCScriptFunction *descr, void *obj, asDWORD *args, void *retPointer, asQWORD &retQW2, void *secondObject)
{
	asCScriptEngine *engine = context->m_engine;
	asSSystemFunctionInterface *sysFunc = descr->sysFuncIntf;
	int callConv = sysFunc->callConv;
	asFUNCTION_t func = sysFunc->func;

	const bool isObjByValRet = descr->returnType.IsObject() && !descr->returnType.IsReference() && !descr->returnType.IsObjectHandle();
	const asDWORD retFlags = isObjByValRet ? descr->returnType.GetTypeInfo()->flags : 0;
	const size_t retBytes = isObjByValRet ? descr->returnType.GetSizeInMemoryBytes() : 0;
	const bool isAllFloatsRet = isObjByValRet && (retFlags & (asOBJ_APP_CLASS_ALLFLOATS | COMPLEX_RETURN_MASK)) == asOBJ_APP_CLASS_ALLFLOATS;
	const bool cppUsesSret = isObjByValRet && !isAllFloatsRet && ((retFlags & COMPLEX_RETURN_MASK) != 0 || retBytes > 16);

	alignas(16) asBYTE alignedRet[1024];
	const bool useBounce = cppUsesSret && sysFunc->hostReturnInMemory && retPointer != nullptr &&
						   ((reinterpret_cast<asPWORD>(retPointer) & 15) != 0) &&
						   !(retFlags & asOBJ_APP_CLASS_DESTRUCTOR) && retBytes <= sizeof(alignedRet);
	void *sretPtr = (cppUsesSret && sysFunc->hostReturnInMemory && retPointer != nullptr)
						? (useBounce ? static_cast<void*>(alignedRet) : retPointer)
						: nullptr;

	// Resolve virtual method table slot on ARM64 Itanium ABI (byte offset in func).
	if( callConv == ICC_VIRTUAL_THISCALL || callConv == ICC_VIRTUAL_THISCALL_RETURNINMEM ||
		callConv == ICC_VIRTUAL_THISCALL_OBJFIRST || callConv == ICC_VIRTUAL_THISCALL_OBJFIRST_RETURNINMEM ||
		callConv == ICC_VIRTUAL_THISCALL_OBJLAST || callConv == ICC_VIRTUAL_THISCALL_OBJLAST_RETURNINMEM )
	{
		asFUNCTION_t *vftable = *(asFUNCTION_t**)obj;
		func = vftable[(FuncPtrToUInt(func) & ~asPWORD(1)) / sizeof(asFUNCTION_t)];
	}

	asQWORD gpArgs[GP_ARG_REGISTERS] = {};
	asQWORD fpArgs[FLOAT_ARG_REGISTERS * 2] = {};  // 16 bytes per q register
	alignas(16) asBYTE stackBytes[2048] = {};
	size_t  gpCount = 0;
	size_t  fpCount = 0;
	size_t  stackSize = 0;

	auto pushGP = [&](asQWORD val, size_t bytes, size_t align)
	{
		if( gpCount < GP_ARG_REGISTERS )
		{
			gpArgs[gpCount++] = val;
		}
		else
		{
#ifdef __APPLE__
			AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), &val, bytes, align);
#else
			(void)bytes;
			(void)align;
			AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), &val, 8, 8);
#endif
		}
	};

	auto pushFloat = [&](asDWORD bits)
	{
		if( fpCount < FLOAT_ARG_REGISTERS )
		{
			asDWORD *slot = reinterpret_cast<asDWORD*>(&fpArgs[fpCount * 2]);
			slot[0] = bits;
			slot[1] = 0;
			slot[2] = 0;
			slot[3] = 0;
			fpCount++;
		}
		else
		{
#ifdef __APPLE__
			AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), &bits, 4, 4);
#else
			asQWORD slot = bits;
			AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), &slot, 8, 8);
#endif
		}
	};

	auto pushDouble = [&](asQWORD bits)
	{
		if( fpCount < FLOAT_ARG_REGISTERS )
		{
			fpArgs[fpCount * 2] = bits;
			fpArgs[fpCount * 2 + 1] = 0;
			fpCount++;
		}
		else
		{
			AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), &bits, 8, 8);
		}
	};

	// Implicit leading object pointer(s).
	if( callConv == ICC_THISCALL || callConv == ICC_THISCALL_RETURNINMEM ||
		callConv == ICC_VIRTUAL_THISCALL || callConv == ICC_VIRTUAL_THISCALL_RETURNINMEM ||
		callConv == ICC_CDECL_OBJFIRST || callConv == ICC_CDECL_OBJFIRST_RETURNINMEM ||
		callConv == ICC_THISCALL_OBJFIRST || callConv == ICC_THISCALL_OBJFIRST_RETURNINMEM ||
		callConv == ICC_VIRTUAL_THISCALL_OBJFIRST || callConv == ICC_VIRTUAL_THISCALL_OBJFIRST_RETURNINMEM ||
		callConv == ICC_THISCALL_OBJLAST || callConv == ICC_THISCALL_OBJLAST_RETURNINMEM ||
		callConv == ICC_VIRTUAL_THISCALL_OBJLAST || callConv == ICC_VIRTUAL_THISCALL_OBJLAST_RETURNINMEM )
	{
		pushGP(reinterpret_cast<asQWORD>(obj), 8, 8);
	}
	if( callConv == ICC_THISCALL_OBJFIRST || callConv == ICC_THISCALL_OBJFIRST_RETURNINMEM ||
		callConv == ICC_VIRTUAL_THISCALL_OBJFIRST || callConv == ICC_VIRTUAL_THISCALL_OBJFIRST_RETURNINMEM )
	{
		pushGP(reinterpret_cast<asQWORD>(secondObject), 8, 8);
	}

	int argsPos = 0;
	for( asUINT n = 0; n < descr->parameterTypes.GetLength(); n++ )
	{
		const asCDataType &parmType = descr->parameterTypes[n];
		if( parmType.IsObject() && !parmType.IsObjectHandle() && !parmType.IsReference() )
		{
			const asDWORD flags = parmType.GetTypeInfo()->flags;
			void *objPtr = nullptr;
			memcpy(&objPtr, &args[argsPos], sizeof(void*));
			argsPos += AS_PTR_SIZE;

			if( (flags & asOBJ_APP_ARRAY) || (flags & COMPLEX_MASK) )
			{
				// Passed by hidden reference; as_callfunc.cpp cleanArgs owns destruction/free.
				pushGP(reinterpret_cast<asQWORD>(objPtr), 8, 8);
			}
			else if( flags & asOBJ_APP_CLASS_ALLFLOATS )
			{
				const size_t bytes = parmType.GetSizeInMemoryBytes();
				if( (flags & asOBJ_APP_CLASS_ALIGN8) && bytes > 0 && bytes <= 32 && (bytes % 8) == 0 )
				{
					const size_t count = bytes / 8;
					if( fpCount + count <= FLOAT_ARG_REGISTERS )
					{
						asQWORD d[4] = {};
						memcpy(d, objPtr, bytes);
						for( size_t i = 0; i < count; i++ )
							pushDouble(d[i]);
					}
					else
					{
						fpCount = FLOAT_ARG_REGISTERS;
						AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), objPtr, bytes, 8);
					}
					engine->CallFree(objPtr);
				}
				else if( bytes == 16 )
				{
					// 128-bit NEON vector (e.g. util::Color4f with float32x4_t): one q register.
					if( fpCount < FLOAT_ARG_REGISTERS )
					{
						memcpy(&fpArgs[fpCount * 2], objPtr, 16);
						fpCount++;
					}
					else
					{
						fpCount = FLOAT_ARG_REGISTERS;
						AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), objPtr, 16, 16);
					}
					engine->CallFree(objPtr);
				}
				else if( bytes > 0 && bytes <= 12 && (bytes % 4) == 0 )
				{
					const size_t count = bytes / 4;
					if( fpCount + count <= FLOAT_ARG_REGISTERS )
					{
						const asDWORD *f = reinterpret_cast<const asDWORD*>(objPtr);
						for( size_t i = 0; i < count; i++ )
							pushFloat(f[i]);
					}
					else
					{
						fpCount = FLOAT_ARG_REGISTERS;
#ifdef __APPLE__
						AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), objPtr, bytes, 4);
#else
						AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), objPtr, bytes, 8);
#endif
					}
					engine->CallFree(objPtr);
				}
				else
				{
					// Larger than 16 bytes: passed by hidden reference; cleanArgs frees when >= AS_LARGE_OBJ_MIN_SIZE.
					pushGP(reinterpret_cast<asQWORD>(objPtr), 8, 8);
#ifdef AS_LARGE_OBJS_PASSED_BY_REF
					if( parmType.GetSizeInMemoryDWords() < AS_LARGE_OBJ_MIN_SIZE )
						engine->CallFree(objPtr);
#else
					engine->CallFree(objPtr);
#endif
				}
			}
			else
			{
				const size_t bytes = parmType.GetSizeInMemoryBytes();
				if( bytes <= 16 )
				{
					const size_t qwords = (bytes + 7) / 8;
					asQWORD tmp[2] = {};
					memcpy(tmp, objPtr, bytes);
					if( gpCount + qwords <= GP_ARG_REGISTERS )
					{
						for( size_t i = 0; i < qwords; i++ )
							gpArgs[gpCount++] = tmp[i];
					}
					else
					{
						gpCount = GP_ARG_REGISTERS;
						AppendStackBytes(stackBytes, stackSize, sizeof(stackBytes), tmp, qwords * 8, 8);
					}
					engine->CallFree(objPtr);
				}
				else
				{
					// Larger than 16 bytes: passed by hidden reference; cleanArgs frees when >= AS_LARGE_OBJ_MIN_SIZE.
					pushGP(reinterpret_cast<asQWORD>(objPtr), 8, 8);
#ifdef AS_LARGE_OBJS_PASSED_BY_REF
					if( parmType.GetSizeInMemoryDWords() < AS_LARGE_OBJ_MIN_SIZE )
						engine->CallFree(objPtr);
#else
					engine->CallFree(objPtr);
#endif
				}
			}
		}
		else if( parmType.GetTokenType() == ttQuestion )
		{
			// Variable type (?&in / ?&out): void* ref followed by int refTypeId.
			asQWORD ptr = 0;
			memcpy(&ptr, &args[argsPos], sizeof(void*));
			argsPos += AS_PTR_SIZE;
			asDWORD typeId = args[argsPos++];
			pushGP(ptr, 8, 8);
			pushGP(typeId, 4, 4);
		}
		else if( parmType.IsFloatType() && !parmType.IsReference() )
		{
			pushFloat(args[argsPos++]);
		}
		else if( parmType.IsDoubleType() && !parmType.IsReference() )
		{
			asQWORD bits = 0;
			memcpy(&bits, &args[argsPos], 8);
			argsPos += 2;
			pushDouble(bits);
		}
		else if( parmType.IsReference() || parmType.IsObjectHandle() )
		{
			asQWORD ptr = 0;
			memcpy(&ptr, &args[argsPos], sizeof(void*));
			argsPos += AS_PTR_SIZE;
			pushGP(ptr, 8, 8);
		}
		else
		{
			const int dwords = parmType.GetSizeOnStackDWords();
			const size_t bytes = parmType.GetSizeInMemoryBytes();
			if( dwords >= 2 )
			{
				asQWORD val = 0;
				memcpy(&val, &args[argsPos], 8);
				argsPos += 2;
				pushGP(val, 8, 8);
			}
			else
			{
				asDWORD raw = args[argsPos++];
				asQWORD val = raw;
				if( parmType.IsBooleanType() )
					val = (raw & 0xffu) ? 1u : 0u;
				else if( parmType.IsUnsignedType() && bytes == 1 )
					val = raw & 0xffu;
				else if( parmType.IsUnsignedType() && bytes == 2 )
					val = raw & 0xffffu;
				else if( parmType.IsIntegerType() && bytes == 1 )
					val = static_cast<asQWORD>(static_cast<asINT64>(static_cast<signed char>(raw & 0xffu)));
				else if( parmType.IsIntegerType() && bytes == 2 )
					val = static_cast<asQWORD>(static_cast<asINT64>(static_cast<short>(raw & 0xffffu)));
				const size_t passBytes = (bytes == 1 || bytes == 2 || bytes == 4) ? bytes : 4;
				pushGP(val, passBytes, passBytes);
			}
		}
	}

	// Trailing object pointer.
	if( callConv == ICC_CDECL_OBJLAST || callConv == ICC_CDECL_OBJLAST_RETURNINMEM )
	{
		pushGP(reinterpret_cast<asQWORD>(obj), 8, 8);
	}
	else if( callConv == ICC_THISCALL_OBJLAST || callConv == ICC_THISCALL_OBJLAST_RETURNINMEM ||
			 callConv == ICC_VIRTUAL_THISCALL_OBJLAST || callConv == ICC_VIRTUAL_THISCALL_OBJLAST_RETURNINMEM )
	{
		pushGP(reinterpret_cast<asQWORD>(secondObject), 8, 8);
	}

	asQWORD outX1 = 0;
	asQWORD outV0to3[8] = {};  // 64 bytes: q0..q3
	asQWORD retQW = pce_CallARM64(gpArgs, fpArgs, stackBytes, stackSize, func, sretPtr, &outX1, outV0to3);
	retQW2 = outX1;

	if( useBounce )
	{
		memcpy(retPointer, alignedRet, retBytes);
	}

	if( sysFunc->hostReturnFloat )
	{
		if( sysFunc->hostReturnSize >= 2 )
			memcpy(&retQW, &outV0to3[0], 8);
		else
		{
			asDWORD f = 0;
			memcpy(&f, &outV0to3[0], 4);
			retQW = f;
		}
	}
	else if( isAllFloatsRet )
	{
		if( sysFunc->hostReturnInMemory )
		{
			if( retPointer != nullptr )
			{
				if( (retFlags & asOBJ_APP_CLASS_ALIGN8) && (retBytes == 16 || retBytes == 24 || retBytes == 32) )
				{
					for( size_t i = 0; i < retBytes / 8 && i < 4; i++ )
						memcpy(static_cast<asBYTE*>(retPointer) + i * 8, &outV0to3[i * 2], 8);
				}
				else if( retBytes == 16 )
				{
					// 128-bit NEON vector (e.g. util::Color4f): returned in q0.
					memcpy(retPointer, &outV0to3[0], 16);
				}
				else
				{
					for( size_t i = 0; i < retBytes / 4 && i < 4; i++ )
						memcpy(static_cast<asBYTE*>(retPointer) + i * 4, &outV0to3[i * 2], 4);
				}
			}
		}
		else
		{
			if( (retFlags & asOBJ_APP_CLASS_ALIGN8) && retBytes == 8 )
			{
				memcpy(&retQW, &outV0to3[0], 8);
			}
			else
			{
				asDWORD f[4] = {};
				for( size_t i = 0; i < retBytes / 4 && i < 3; i++ )
					memcpy(&f[i], &outV0to3[i * 2], 4);
				memcpy(&retQW, &f[0], 8);
				retQW2 = f[2];
			}
		}
	}
	else if( isObjByValRet && !cppUsesSret && sysFunc->hostReturnInMemory && retPointer != nullptr )
	{
		asQWORD regs[2] = {retQW, outX1};
		if( retBytes <= 16 )
			memcpy(retPointer, regs, retBytes);
	}

	return retQW;
}

#else

#define NX_GP_START       4   // paramBuffer[4..19]: x0-x7
#define NX_GP_DWORDS      16
#define NX_STACK_START    20  // paramBuffer[20..143]: stack arguments
#define NX_GP_QWORDS      144 // paramBuffer[144..147]: sizes the thunks read
#define NX_STACK_BYTES    146
#define NX_FLOAT_START    148 // paramBuffer[148..179]: v0-v7, 4 DWORDs each; also the float return values
#define NX_FLOAT_END      180

extern "C" asQWORD CallNXCdecl(int *buffer, int *argTypes, asINT64 gpBytes, asFUNCTION_t func, asQWORD *retQW2);
extern "C" asQWORD CallNXCdeclRetInMemory(int *buffer, int *argTypes, asINT64 gpBytes, asFUNCTION_t func, void *retPointer, asQWORD *retQW2);
extern "C" asQWORD CallNXThiscall(int *buffer, int *argTypes, asINT64 gpBytes, asFUNCTION_t func, void *obj, asQWORD *retQW2);
extern "C" asQWORD CallNXThiscallRetInMemory(int *buffer, int *argTypes, asINT64 gpBytes, asFUNCTION_t func, void *retPointer, void *obj, asQWORD *retQW2);
extern "C" asQWORD CallNXCdeclObjLast(int *buffer, int *argTypes, asINT64 gpBytes, asFUNCTION_t func, void *obj, asQWORD *retQW2);
extern "C" asQWORD CallNXCdeclObjLastRetInMemory(int *buffer, int *argTypes, asINT64 gpBytes, asFUNCTION_t func, void *retPointer, void *obj, asQWORD *retQW2);

// 0x71000db480
asQWORD CallSystemFunctionNative(asCContext *context, asCScriptFunction *descr, void *obj, asDWORD *args, void *retPointer, asQWORD &retQW2, void *secondObject)
{
	asCScriptEngine *engine = context->m_engine;
	asSSystemFunctionInterface *sysFunc = descr->sysFuncIntf;
	int callConv = sysFunc->callConv;
	asFUNCTION_t func = sysFunc->func;
	asQWORD retQW = 0;

	if( sysFunc->hostReturnInMemory )
	{
		// Small float aggregates come back in the float registers
		if( (descr->returnType.GetTypeInfo()->flags & (asOBJ_APP_CLASS_ALLFLOATS | COMPLEX_RETURN_MASK)) == asOBJ_APP_CLASS_ALLFLOATS &&
			descr->returnType.GetSizeInMemoryBytes() <= 8 )
			callConv--;
		callConv++;
	}

	int argTypes[235];
	int paramBuffer[232];
	// TTYD: declaration order sets the loop phi order (and so the register assignment)
	int freeFloatSlot = NX_FLOAT_START;
	int stackPos = NX_STACK_START;
	int gpPos;
	int gpCount;
	int argIdx;
	int freeDoubleSlot = NX_FLOAT_START;
	int argsPos = 0;
	int stackCount = 0;

	if( callConv >= ICC_THISCALL_OBJFIRST && callConv <= ICC_VIRTUAL_THISCALL_OBJFIRST_RETURNINMEM )
	{
		paramBuffer[NX_GP_START] = (asPWORD)secondObject;
		paramBuffer[NX_GP_START+1] = (asPWORD)secondObject;
		argTypes[0] = 2;
		gpCount = 2;
		gpPos = NX_GP_START + 2;
		argIdx = 1;
	}
	else
	{
		argIdx = 0;
		gpPos = NX_GP_START;
		gpCount = 0;
	}


	for( asUINT n = 0; n < descr->parameterTypes.GetLength(); n++ )
	{
		const asCDataType &parmType = descr->parameterTypes[n];
		asDWORD flags;
		if( parmType.IsObject() && !parmType.IsObjectHandle() && !parmType.IsReference() &&
			!((flags = parmType.GetTypeInfo()->flags) & asOBJ_APP_ARRAY) )
		{
			// Float aggregates go in the float registers if they fit, else on the stack
			if( !(flags & COMPLEX_MASK) )
			{
				const int parmDWords = parmType.GetSizeInMemoryDWords();
				if( flags & asOBJ_APP_CLASS_ALLFLOATS )
				{
					const int parmBytes = parmType.GetSizeInMemoryBytes();
					const int slot = freeFloatSlot > freeDoubleSlot ? freeFloatSlot : freeDoubleSlot;
					if( parmDWords <= NX_FLOAT_END - slot )
					{
						void *contents;
						memcpy(&paramBuffer[slot], contents = *(void**)&args[argsPos], parmBytes);
						freeFloatSlot = freeDoubleSlot = slot + parmDWords;
						engine->CallFree(contents);
					}
					else
					{
						const int stackDWords = parmType.GetSizeOnStackDWords();
						void *contents = *(void**)&args[argsPos];
						memcpy(&paramBuffer[stackPos], contents, parmBytes);
						stackPos += parmDWords;
						stackCount += stackDWords;
						engine->CallFree(contents);
					}
					argsPos += 2;
				}
				else
				{
					if( parmDWords <= 4 )
					{
						const int parmBytes = parmType.GetSizeInMemoryBytes();
						void *contents;
						memcpy(&paramBuffer[gpPos], contents = *(void**)&args[argsPos], parmBytes);
						engine->CallFree(contents);
						gpPos += parmDWords;
						gpCount += parmDWords;
						argsPos += 2;
						if( parmDWords & 1 ) gpPos++;
						if( parmDWords & 1 ) gpCount++;
						switch( parmDWords )
						{
						case 4: argTypes[argIdx++] = 2; argTypes[argIdx] = 2; break;
						case 3: argTypes[argIdx++] = 2; argTypes[argIdx] = 1; break;
						case 2: argTypes[argIdx] = 2; break;
						default: argTypes[argIdx] = 1; break;
						}
					}
					else
					{
						const int parmDWords = parmType.GetSizeOnStackDWords();
						int value = args[argsPos++];
						if( gpCount < NX_GP_DWORDS )
						{
							int kind = 1;
							int pos = gpPos;
							if( parmDWords < 2 ) {} // one DWORD: only the store below
							else { paramBuffer[pos++] = value; value = args[argsPos++]; kind = 2; }
							paramBuffer[pos] = value;
							argTypes[argIdx] = kind;
							gpPos += 2;
							gpCount += 2;
						}
						else
						{
							int kind = 1;
							int pos = stackPos;
							if( parmDWords < 2 ) {} // one DWORD: only the store below
							else { paramBuffer[pos++] = value; value = args[argsPos++]; kind = 2; }
							paramBuffer[pos] = value;
							argTypes[argIdx] = kind;
							stackPos += 2;
							stackCount += 2;
						}
					}
					argIdx++;
				}
			}
			else if( flags & asOBJ_APP_CLASS_ALLFLOATS )
			{
				const int parmDWords = parmType.GetSizeInMemoryDWords();
				const int parmBytes = parmType.GetSizeInMemoryBytes();
				// TTYD: the slot counters are copied to locals here and written back after the if (block-local copies change the join's phi order)
				int freeFloat = freeFloatSlot, freeDouble = freeDoubleSlot;
				const int slot = freeFloat > freeDouble ? freeFloat : freeDouble;
				FAKE_BARRIER(); // FAKE: no code, but it lengthens parmBytes' live range by one instruction, which gives the loop main's x21/x22
				if( parmDWords <= NX_FLOAT_END - slot )
				{
					int *dest = &paramBuffer[slot];
					void *contents = *(void**)&args[argsPos];
					const size_t size = parmBytes;
					memcpy(dest, contents, size);
					freeDouble = freeFloat = slot + parmDWords;
					engine->CallFree(contents);
				}
				else
				{
					const int stackDWords = parmType.GetSizeOnStackDWords();
					int *dest = &paramBuffer[stackPos];
					void *contents = *(void**)&args[argsPos];
					const size_t size = parmBytes;
					memcpy(dest, contents, size);
					stackPos += parmDWords;
					stackCount += stackDWords;
					engine->CallFree(contents);
				}
				freeFloatSlot = freeFloat;
				freeDoubleSlot = freeDouble;
				argsPos += 2;
			}
			else
			{
				const int parmDWords = parmType.GetSizeOnStackDWords();
				int value = args[argsPos++];
				int kind = 1;
				if( gpCount < NX_GP_DWORDS )
				{
					int pos = gpPos;
					if( parmDWords < 2 ) {} // one DWORD: only the store below
					else { paramBuffer[pos++] = value; value = args[argsPos++]; kind = 2; }
					gpPos += 2;
					gpCount += 2;
					paramBuffer[pos] = value;
					argTypes[argIdx] = kind;
				}
				else
				{
					int pos = stackPos;
					if( parmDWords < 2 ) {} // one DWORD: only the store below
					else { paramBuffer[pos++] = value; value = args[argsPos++]; kind = 2; }
					paramBuffer[pos] = value;
					argTypes[argIdx] = kind;
					stackCount += 2;
					stackPos += 2;
				}
				argIdx++;
			}
		}
		else if( parmType.IsFloatType() && !parmType.IsReference() )
		{
			if( freeFloatSlot < NX_FLOAT_END )
			{
				if( freeFloatSlot == freeDoubleSlot )
					freeDoubleSlot += 4;
				paramBuffer[freeFloatSlot++] = args[argsPos];
				paramBuffer[freeFloatSlot++] = 1;
				paramBuffer[freeFloatSlot++] = 1;
				paramBuffer[freeFloatSlot++] = 1;
			}
			else
			{
				paramBuffer[stackPos++] = args[argsPos];
				stackCount++;
				argTypes[argIdx++] = 1;
			}
			argsPos++;
		}
		else if( parmType.IsDoubleType() && !parmType.IsReference() )
		{
			if( freeDoubleSlot < NX_FLOAT_END - 1 )
			{
				const int cur = freeDoubleSlot;
				const int lo = args[argsPos], hi = args[argsPos+1];
				if( freeFloatSlot == cur )
					freeFloatSlot += 4;
				int *slot = &paramBuffer[cur];
				freeDoubleSlot += 4;
				slot[0] = lo;
				slot[1] = hi;
				slot[2] = 1;
				slot[3] = 1;
			}
			else
			{
				const int idx = argIdx;
				int *dest = &paramBuffer[stackPos];
				dest[0] = args[argsPos];
				dest[1] = args[argsPos+1];
				stackPos += 2;
				stackCount += 2;
				argIdx = idx + 1;
				argTypes[idx] = 2;
			}
			argsPos += 2;
		}
		else
		{
			const int parmDWords = parmType.GetSizeOnStackDWords();
			if( gpCount < NX_GP_DWORDS )
			{
				switch( parmDWords )
				{
				case 3:
					paramBuffer[gpPos] = args[argsPos];
					paramBuffer[gpPos+1] = args[argsPos+1];
					argsPos += 2;
					gpPos += 2;
					gpCount += 2;
					argTypes[argIdx++] = 2;
					if( gpCount < NX_GP_DWORDS )
					{
						paramBuffer[gpPos] = args[argsPos];
						gpPos += 2;
						gpCount += 2;
						argTypes[argIdx] = 1;
					}
					else
					{
						paramBuffer[stackPos] = args[argsPos];
						stackPos += 2;
						stackCount += 2;
						argTypes[argIdx] = 1;
					}
					break;
				case 2:
					paramBuffer[gpPos] = args[argsPos];
					paramBuffer[gpPos+1] = args[argsPos+1];
					argsPos++;
					gpPos += 2;
					gpCount += 2;
					argTypes[argIdx] = 2;
					break;
				default:
					paramBuffer[gpPos] = args[argsPos];
					gpPos += 2;
					gpCount += 2;
					argTypes[argIdx] = 1;
					break;
				}
			}
			else
			{
				int kind = 1;
				int pos = stackPos;
				if( parmDWords == 2 )
				{
					paramBuffer[pos++] = args[argsPos++];
					kind = 2;
				}
				argTypes[argIdx] = kind;
				paramBuffer[pos] = args[argsPos];
				stackPos += 2;
				stackCount += 2;
			}
			argsPos++;
			argIdx++;
		}
	}

	if( callConv >= ICC_THISCALL_OBJLAST && callConv <= ICC_VIRTUAL_THISCALL_OBJLAST_RETURNINMEM )
	{
		if( gpCount < NX_GP_DWORDS )
		{
			paramBuffer[gpPos] = (asPWORD)secondObject;
			paramBuffer[gpPos+1] = (asPWORD)secondObject;
			gpPos += 2;
			gpCount += 2;
		}
		else
		{
			paramBuffer[stackPos] = (asPWORD)secondObject;
			paramBuffer[stackPos+1] = (asPWORD)secondObject;
			stackPos += 2;
			stackCount += 2;
		}
		argTypes[argIdx++] = 2;
	}

	argTypes[argIdx] = 0;
	paramBuffer[NX_GP_QWORDS] = gpPos >> 1;
	paramBuffer[NX_GP_QWORDS+1] = 0;
	paramBuffer[NX_STACK_BYTES] = stackCount << 2;
	paramBuffer[NX_STACK_BYTES+1] = 0;

	int *buffer = &paramBuffer[NX_GP_START];
	asFUNCTION_t *vftable; // TTYD: vtable read as its own statement, as in upstream as_callfunc_arm.cpp
	switch( callConv )
	{
	case ICC_CDECL:
	case ICC_STDCALL:
		retQW = CallNXCdecl(buffer, argTypes, (gpCount<<2), func, &retQW2);
		break;
	case ICC_CDECL_RETURNINMEM:
	case ICC_STDCALL_RETURNINMEM:
		retQW = CallNXCdeclRetInMemory(buffer, argTypes, (gpCount<<2), func, retPointer, &retQW2);
		break;
	case ICC_THISCALL:
	case ICC_CDECL_OBJFIRST:
	case ICC_THISCALL_OBJLAST:
	case ICC_THISCALL_OBJFIRST:
		retQW = CallNXThiscall(buffer, argTypes, (gpCount<<2), func, obj, &retQW2);
		break;
	case ICC_THISCALL_RETURNINMEM:
	case ICC_CDECL_OBJFIRST_RETURNINMEM:
	case ICC_THISCALL_OBJLAST_RETURNINMEM:
	case ICC_THISCALL_OBJFIRST_RETURNINMEM:
		retQW = CallNXThiscallRetInMemory(buffer, argTypes, (gpCount<<2), func, retPointer, obj, &retQW2);
		break;
	case ICC_VIRTUAL_THISCALL:
	case ICC_VIRTUAL_THISCALL_OBJLAST:
	case ICC_VIRTUAL_THISCALL_OBJFIRST:
		vftable = *(asFUNCTION_t**)obj;
		retQW = CallNXThiscall(buffer, argTypes, (gpCount<<2), vftable[FuncPtrToUInt(func)>>2], obj, &retQW2);
		break;
	case ICC_VIRTUAL_THISCALL_RETURNINMEM:
	case ICC_VIRTUAL_THISCALL_OBJLAST_RETURNINMEM:
	case ICC_VIRTUAL_THISCALL_OBJFIRST_RETURNINMEM:
		vftable = *(asFUNCTION_t**)obj;
		retQW = CallNXThiscallRetInMemory(buffer, argTypes, (gpCount<<2) + 4, vftable[FuncPtrToUInt(func)>>2], retPointer, obj, &retQW2);
		break;
	case ICC_CDECL_OBJLAST:
		retQW = CallNXCdeclObjLast(buffer, argTypes, (gpCount<<2), func, obj, &retQW2);
		break;
	case ICC_CDECL_OBJLAST_RETURNINMEM:
		retQW = CallNXCdeclObjLastRetInMemory(buffer, argTypes, (gpCount<<2), func, retPointer, obj, &retQW2);
		break;
	default:
		context->SetInternalException(TXT_INVALID_CALLING_CONVENTION);
		retQW = 0;
		break;
	}

	if( sysFunc->hostReturnFloat )
	{
		if( sysFunc->hostReturnSize >= 2 )
			retQW = *(asQWORD*)&paramBuffer[NX_FLOAT_START];
		else
			retQW = *(asDWORD*)&paramBuffer[NX_FLOAT_START];
	}
	else if( descr->returnType.IsObject() && !descr->returnType.IsReference() && !descr->returnType.IsObjectHandle() &&
		(descr->returnType.GetTypeInfo()->flags & (asOBJ_APP_CLASS_ALLFLOATS | COMPLEX_RETURN_MASK)) == asOBJ_APP_CLASS_ALLFLOATS )
	{
		// Copy the float aggregate out of the float return registers
		memcpy(retPointer, &paramBuffer[NX_FLOAT_START], descr->returnType.GetSizeInMemoryBytes());
	}

	return retQW;
}

#endif // ENCORE

END_AS_NAMESPACE

#endif // AS_ARM64
#endif // AS_MAX_PORTABILITY




