// See original_calls.h. The functions are looked for once, by their names; from then on a call costs one look into a table.
#include "original_calls.h"

#include <stdio.h>
#include <stdlib.h>

#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "as/string.h"
#include "encore/open_world.h"
#include "framework/kit.h"
#include "missing_partner.h"

namespace pce {
namespace original {
namespace {

OnCall* s_First;

std::vector<std::vector<const OnCall*>> s_ByFunction;  // by the number of the function
std::once_flag s_IsMade;
std::atomic<bool> s_IsPartnerMissing(false);  // scenes without a partner (missing_partner.cpp)
const bool s_IsTraced = getenv("PCE_RULES_TRACE") != nullptr;  // for the tests

std::atomic<bool> s_IsOpenWorld(false);

bool IsWanted(pce_OriginalRule rule) { return rule == OPEN_WORLD ? s_IsOpenWorld.load(std::memory_order_relaxed) : pce_IsOriginal(rule); }

std::string GetFullName(const asIScriptFunction* function) {
    std::string name;
    const asITypeInfo* const type = function->GetObjectType();
    const char* const space = type != nullptr ? type->GetNamespace() : function->GetNamespace();
    if (space != nullptr && *space != '\0') {
        name = std::string(space) + "::";
    }
    if (type != nullptr) {
        name += std::string(type->GetName()) + "::";
    }
    return name + function->GetName();
}

void MakeTable(asIScriptEngine* engine) {
    std::unordered_map<std::string, std::vector<const OnCall*>> names;
    for (const OnCall* call = s_First; call != nullptr; call = call->next) {
        names[call->function].push_back(call);
    }
    std::unordered_map<std::string, bool> found;
    const auto add = [&](asIScriptFunction* function) {
        const auto wanted = function != nullptr ? names.find(GetFullName(function)) : names.end();
        if (wanted == names.end()) {
            return;
        }
        const size_t id = static_cast<size_t>(function->GetId());
        if (id >= s_ByFunction.size()) {
            s_ByFunction.resize(id + 1);
        }
        s_ByFunction[id] = wanted->second;
        found[wanted->first] = true;
    };
    for (asUINT i = 0; i < engine->GetGlobalFunctionCount(); i++) {
        add(engine->GetGlobalFunctionByIndex(i));
    }
    for (asUINT t = 0; t < engine->GetObjectTypeCount(); t++) {
        const asITypeInfo* const type = engine->GetObjectTypeByIndex(t);
        for (asUINT i = 0; i < type->GetMethodCount(); i++) {
            add(type->GetMethodByIndex(i, false));
        }
    }
    for (const auto& name : names) {
        if (!found[name.first]) {
            fprintf(stderr, "[original] no such function: %s\n", name.first.c_str());
        }
    }
}

pce_CallAnswer Ask(asIScriptContext* context, asIScriptFunction* function, u32* args, u64* answer) {
    std::call_once(s_IsMade, MakeTable, context->GetEngine());
    const size_t id = static_cast<size_t>(function->GetId());
    if (s_IsPartnerMissing.load(std::memory_order_relaxed)) {
        const pce_CallAnswer said = paper_cut::AskMissingPartner(function, args, answer);
        if (said != PCE_CALL_RUN) {
            return said;
        }
    }
    if (id >= s_ByFunction.size() || s_ByFunction[id].empty()) {
        return PCE_CALL_RUN;
    }
    const Call call(context, function, args, answer);
    for (const OnCall* one : s_ByFunction[id]) {
        if (IsWanted(one->rule)) {
            const pce_CallAnswer said = one->run(call);
            if (s_IsTraced && said != PCE_CALL_RUN) {
                fprintf(stderr, "[original] rule %d: %s in %s %s (%x)\n", static_cast<int>(one->rule), one->function, call.getCaller(),
                        said == PCE_CALL_ANSWER ? "answered" : "left out", static_cast<unsigned>(*answer));
            }
            if (said != PCE_CALL_RUN) {
                return said;
            }
        }
    }
    return PCE_CALL_RUN;
}

// Nobody asks while no rule with a look at the scripts is chosen.
features::EachFrame s_Frame([] {
    s_IsOpenWorld.store(features::IsInGame() && pce_IsOpenWorld(), std::memory_order_relaxed);
    s_IsPartnerMissing.store(paper_cut::IsPartnerMissing(), std::memory_order_relaxed);
    bool isWanted = s_IsPartnerMissing.load(std::memory_order_relaxed);
    for (const OnCall* call = s_First; call != nullptr && !isWanted; call = call->next) {
        isWanted = IsWanted(call->rule);
    }
    pce_RuleCalls = isWanted ? Ask : nullptr;
});

}  // namespace

OnCall::OnCall(pce_OriginalRule rule, const char* function, pce_CallAnswer (*run)(const Call& call))
    : rule(rule), function(function), run(run), next(s_First) {
    s_First = this;
}

const char* Call::getText(u32 index) const {
    const as::string* const text = get<const as::string*>(index);
    return text != nullptr ? text->c_str() : "";
}

u32* Call::find(u32 index) const {
    u32* place = m_Args;
    for (u32 i = 0; i < index; i++) {
        int type = 0;
        asDWORD flags = 0;
        m_Function->GetParam(i, &type, &flags);
        const bool isPointer = (flags & asTM_INOUTREF) != 0 || (type & asTYPEID_MASK_OBJECT) != 0;
        place += isPointer || type == asTYPEID_INT64 || type == asTYPEID_UINT64 || type == asTYPEID_DOUBLE ? 2 : 1;
    }
    return place;
}

s32* Call::findNumber(const char* name) const {
    asIScriptModule* const module = m_Context->GetFunction(0)->GetModule();
    const int index = module != nullptr ? module->GetGlobalVarIndexByName(name) : -1;
    return index >= 0 ? static_cast<s32*>(module->GetAddressOfGlobalVar(static_cast<asUINT>(index))) : nullptr;
}

}  // namespace original
}  // namespace pce
