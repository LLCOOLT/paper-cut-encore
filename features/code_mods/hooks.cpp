// The game's functions that native mods can put code around (encore/mod_hooks.h), by the names that Paper Cut's list has for them.
#include "encore/mod_hooks.h"

#include <string.h>

pce_ModHook* pce_GetModHook(const char* function) {
    static struct {
        const char* name;
        pce_ModHook hook;
    } s_Hooks[] = {
        {"pouchAddCoin", {}},          {"pouchSetCoin", {}},      {"pouchGetItem", {}},          {"pouchRemoveItem", {}},
        {"pouchEquipCheckBadge", {}},  {"BtlUnit_GetWeaponCost", {}}, {"BattlePreCheckDamage", {}}, {"BattleCheckDamage", {}},
        {"BattleCalculateDamage", {}}, {"BattleDamageDirect", {}},
        {"pouchAddStarPiece", {}},     {"pouchReviseMarioParam", {}}, {"BattleActionCommandCheckDefence", {}},
        {"BattleSetStatusDamageFromWeapon", {}}, {"BattleAttackDeclare", {}},
    };
    for (auto& entry : s_Hooks) {
        if (function != nullptr && strcmp(entry.name, function) == 0) {
            return &entry.hook;
        }
    }
    return nullptr;
}
