#pragma once
// The game's scripts call its functions for everything they do, and a rule of the original can be put in there: a look at the
// calls of one function, which changes what is asked for, answers itself or leaves the call out.

#include <string.h>

#include "angelscript.h"
#include "encore/original_rules.h"
#include "encore/script_calls.h"

namespace pce {
namespace original {

/** No rule of the original: the looks an open world needs (world_open_scenes.cpp), asked in such a file. */
const pce_OriginalRule OPEN_WORLD = PCE_ORIGINAL_COUNT;

/** One call that a script makes. */
class Call {
public:
    Call(asIScriptContext* context, asIScriptFunction* function, u32* args, u64* answer)
        : m_Context(context), m_Function(function), m_Args(args), m_Answer(answer) {}

    /** The script's function that calls, without its namespace, and whether it is this one. */
    const char* getCaller() const { return m_Context->GetFunction(0)->GetName(); }
    bool isBy(const char* caller) const { return strcmp(getCaller(), caller) == 0; }
    /** The namespace of the caller, often the map's name; "" for none. */
    const char* getCallerSpace() const { return m_Context->GetFunction(0)->GetNamespace(); }
    /** The function that called the caller, `level` steps up; "" if there is none. */
    const char* getCallerOf(u32 level) const {
        return level < m_Context->GetCallstackSize() ? m_Context->GetFunction(level)->GetName() : "";
    }
    /** False when a call that waits is asked again. */
    bool isFirst() const { return m_Context->GetCustomFlag(); }

    /** An argument, counted from 0. One that is a reference or an object is a pointer to it. */
    template <class T>
    T get(u32 index) const {
        T value;
        memcpy(&value, find(index), sizeof(value));
        return value;
    }
    template <class T>
    void set(u32 index, T value) const {
        memcpy(find(index), &value, sizeof(value));
    }
    /** An argument that is a text. */
    const char* getText(u32 index) const;

    /** The call isn't made; it gives this number. */
    pce_CallAnswer answer(s32 value) const {
        *m_Answer = static_cast<u32>(value);
        return PCE_CALL_ANSWER;
    }
    pce_CallAnswer answer(bool value) const { return answer(static_cast<s32>(value)); }
    pce_CallAnswer answer(f32 value) const {
        u32 bits;
        memcpy(&bits, &value, sizeof(bits));
        *m_Answer = bits;
        return PCE_CALL_ANSWER;
    }

    asIScriptContext* getContext() const { return m_Context; }
    /** A number that the caller's script keeps for all its functions, by its name; null if it has none of that name. */
    s32* findNumber(const char* name) const;

private:
    u32* find(u32 index) const;

    asIScriptContext* m_Context;
    asIScriptFunction* m_Function;
    u32* m_Args;
    u64* m_Answer;
};

/**
 * A global object of this type has `run` asked for each call of `function` ("btl::unit::GetExp") while `rule` is the
 * original's. Several may look at the same function: the first that says anything but PCE_CALL_RUN decides. Scripts also run
 * beside the main thread.
 */
struct OnCall {
    OnCall(pce_OriginalRule rule, const char* function, pce_CallAnswer (*run)(const Call& call));

    pce_OriginalRule rule;
    const char* function;
    pce_CallAnswer (*run)(const Call& call);
    OnCall* next;
};

}  // namespace original
}  // namespace pce
