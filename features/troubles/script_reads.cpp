// Two Troubles whose people are in one room: each person's script asks "is mine the one taken?" by comparing the save's word for it with
// a number. The number stands in the script's code behind the read, so the read can answer for the Trouble that is meant, and makes it the
// one Mario works on (Paper Cut's portTroubleCompare). What a Trouble keeps in the save has names of its own in this game: nothing
// else has to change with it.
#include "shared/windows_headers.h"  // before the processor's own instructions

#include <angelscript.h>
#include <string.h>

#include "../../game/lib/angelscript/source/as_context.h"
#include "types.h"

bool pce_FocusTrouble(s32 number);  // troubles.cpp

namespace {

/** The number that the running script compares the result of this call with, 0: none. */
s32 GetCompared() {
    asCContext* const context = static_cast<asCContext*>(asGetActiveContext());
    if (context == nullptr || context->m_regs.programPointer == nullptr) {
        return 0;
    }
    const asDWORD* code = context->m_regs.programPointer;
    const int call = *reinterpret_cast<const asBYTE*>(code);
    if (call != asBC_CALLSYS && call != asBC_Thiscall1) {
        return 0;
    }
    code += asBCTypeSize[asBCInfo[call].type];
    // The result goes into a variable, then that is compared.
    if (*reinterpret_cast<const asBYTE*>(code) != asBC_CpyRtoV4) {
        return 0;
    }
    const short variable = asBC_SWORDARG0(code);
    code += asBCTypeSize[asBCInfo[asBC_CpyRtoV4].type];
    return *reinterpret_cast<const asBYTE*>(code) == asBC_CMPIi && asBC_SWORDARG0(code) == variable ? asBC_INTARG(code) : 0;
}

}  // namespace

s32 pce_ReadTrouble(const char* name, s32 value) {
    if (value == 0 || strcmp(name, "GSW_IRI_NUM") != 0) {
        return value;
    }
    const s32 wanted = GetCompared();
    return wanted > 0 && wanted != value && pce_FocusTrouble(wanted) ? wanted : value;
}
