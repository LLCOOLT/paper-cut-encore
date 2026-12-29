// What the original's rules have changed in the game's tables, for the tests: the step "rule KIND NAME" says it.
#include "original_check.h"

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>

#include "../add_on/scriptarray/scriptarray.h"
#include "angelscript.h"

#include "as/context.h"
#include "as/manager.h"
#include "as/script.h"
#include "as/string.h"
#include "encore/original_battles.h"
#include "encore/original_rules.h"
#include "script/field.h"
#include "pouch/pouch.h"
#include "wld/btl/audience.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/data/item_data.h"

namespace {

/** The loaded script that has `wanted` among what `find` looks through; null if none has. */
template <class Find>
as::Script* FindScript(Find find) {
    for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        if (script->m_Built && script->m_Module != nullptr && find(script->m_Module)) {
            return script;
        }
    }
    return nullptr;
}

/** Starts a function of the room's own scripts: SPACE::NAME, with whole numbers after a colon: SPACE::NAME:3,1. */
void RunFunction(const std::string& call) {
    const size_t end = call.rfind(':') != std::string::npos && call.rfind(':') > call.rfind("::") + 1 ? call.rfind(':') : call.size();
    const std::string wanted = call.substr(0, end);
    asIScriptFunction* function = nullptr;
    as::Script* const script = FindScript([&](asIScriptModule* module) {
        for (asUINT i = 0; i < module->GetFunctionCount() && function == nullptr; i++) {
            asIScriptFunction* const one = module->GetFunctionByIndex(i);
            if (wanted == std::string(one->GetNamespace()) + "::" + one->GetName()) {
                function = one;
            }
        }
        return function != nullptr;
    });
    if (script == nullptr) {
        fprintf(stderr, "[rule] run %s FAILED: no loaded script has it\n", wanted.c_str());
        return;
    }
    const as::ContextHandle context =
        as::g_Manager->createContext("original_check", as::ScriptHandle(script), function->GetDeclaration(), function, 0, 0, as::CONTEXT_MAIN_THREAD);
    const char* number = call.c_str() + std::min(end + 1, call.size());
    for (asUINT i = 0; context.get() != nullptr && i < function->GetParamCount() && *number != '\0'; i++) {
        char* after = nullptr;
        const long value = strtol(number, &after, 10);
        int type = 0;
        function->GetParam(i, &type);
        type == asTYPEID_BOOL ? context.get()->m_ScriptContext->SetArgByte(i, value != 0) : context.get()->m_ScriptContext->SetArgDWord(i, static_cast<asDWORD>(value));
        number = *after == ',' ? after + 1 : after;
    }
    fprintf(stderr, "[rule] run %s %s\n", function->GetDeclaration(), context.get() != nullptr ? "begins" : "FAILED");
}

/** A list of texts that a loaded script keeps. */
void SayList(const std::string& name) {
    std::string said = " isn't loaded";
    FindScript([&](asIScriptModule* module) {
        for (asUINT i = 0; i < module->GetGlobalVarCount(); i++) {
            const char* own = nullptr;
            int type = 0;
            if (module->GetGlobalVar(i, &own, nullptr, &type) < 0 || own == nullptr || name != own) {
                continue;
            }
            void* const address = module->GetAddressOfGlobalVar(i);
            auto* const list = address == nullptr || (type & asTYPEID_OBJHANDLE) == 0 ? static_cast<CScriptArray*>(address) : *static_cast<CScriptArray**>(address);
            said = ":";
            for (asUINT k = 0; list != nullptr && k < list->GetSize(); k++) {
                said += std::string(" ") + static_cast<const as::string*>(list->At(k))->c_str();
            }
            return true;
        }
        return false;
    });
    fprintf(stderr, "[rule] list %s%s\n", name.c_str(), said.c_str());
}

/** What Merlee's charm would do in this battle: how often each of its effects comes in so many draws. The charm stays as it was. */
void SayCharm() {
    const int DRAWS = 400;
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const u8 count = pouch.majinaiCount, effect = pouch.majinaiEffect;
    const s8 left = pouch.majinaiLeft;
    int drawn[8] = {};
    for (int i = 0; i < DRAWS; i++) {
        pouch.majinaiCount = 1;
        pouch.majinaiLeft = 1;
        pouch.majinaiEffect = 0;
        drawn[wld::btl::g_BattleWork->checkMajinai() & 7]++;
    }
    pouch.majinaiCount = count;
    pouch.majinaiLeft = left;
    pouch.majinaiEffect = effect;
    fprintf(stderr, "[rule] charm at level %d: attack %d, defense %d, star points %d, coins %d\n", pouch.level, drawn[wld::btl::MAJINAI_POWER_UP],
            drawn[wld::btl::MAJINAI_DEFENCE_UP], drawn[wld::btl::MAJINAI_EXP_UP], drawn[wld::btl::MAJINAI_COIN_UP]);
}

}  // namespace

void pce_SayOriginal(const std::string& kind, const std::string& name) {
    using namespace wld;
    const int which = atoi(name.c_str());
    if (kind == "price") {
        if (const fld::item::ItemData* item = fld::data::GetItemData(name.c_str())) {
            fprintf(stderr, "[rule] %s price=%d bargain=%d sale=%d bp=%d\n", name.c_str(), item->price, item->bargainPrice, item->tradePrice, item->needBp);
        }
    } else if (kind == "weapon") {
        if (const btl::data::WEAPON* weapon = btl::data::GetWeapon(name.c_str())) {
            fprintf(stderr, "[rule] %s power=%lld %lld %lld %lld %lld %lld flags=%x\n", name.c_str(), static_cast<long long>(weapon->m_RawPower[0]),
                    static_cast<long long>(weapon->m_RawPower[1]), static_cast<long long>(weapon->m_RawPower[2]), static_cast<long long>(weapon->m_RawPower[3]),
                    static_cast<long long>(weapon->m_RawPower[4]), static_cast<long long>(weapon->m_RawPower[5]), weapon->m_SpecialFlags);
        }
    } else if (kind == "crowd" && which >= 0 && which < btl::AUDIENCE_KIND_NUM) {
        const btl::AudienceKindParam& crowd = btl::g_AudienceKindParams[which];
        std::string items;
        for (const btl::AudienceItemKind* item = crowd.m_Items; item != nullptr && item->m_Item != nullptr; item++) {
            items += std::string(" ") + item->m_Item + ":" + std::to_string(item->m_Chance);
        }
        fprintf(stderr, "[rule] crowd %d weight=%g%s\n", which, static_cast<double>(crowd.m_SpWeight), items.c_str());
    } else if (kind == "field") {
        const FieldData* const number = GetParameter(name.c_str(), 0);
        fprintf(stderr, "[rule] field %s=%g\n", name.c_str(), number != nullptr ? static_cast<double>(number->m_Float) : -1.0);
    } else if (kind == "charm" && btl::g_BattleWork != nullptr) {
        SayCharm();
    } else if (kind == "run") {
        RunFunction(name);
    } else if (kind == "list") {
        SayList(name);
    } else if (kind == "shop") {
        pce_SayShop(name.c_str());
    } else if (kind == "units" && btl::g_BattleWork != nullptr) {
        for (s32 i = 0; i < 32; i++) {
            if (const btl::unit::BTLUNIT* unit = btl::g_BattleWork->getUnit(i)) {
                fprintf(stderr, "[rule] unit %d kind=%s level=%d hp=%d/%d poison=%d sleep=%d stop=%d barred=%d told=%d\n", i, unit->m_Kind.c_str(), unit->m_Rank,
                        unit->m_Hp, unit->m_MaxHp, unit->m_Status.m_PoisonTurn, unit->m_Status.m_SleepTurn, unit->m_Status.m_StopTurn, pce_IsTattleBarred(unit), pce_IsTattledInOtherForm(unit->m_Kind.c_str()));
            }
        }
    }
}
