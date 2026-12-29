#pragma once
// Scenes that take a partner for granted who isn't there (missing_partner.cpp).

#include "encore/script_calls.h"

namespace pce {
namespace paper_cut {

/** Nobody follows Mario though a scene of the room may count on somebody. */
bool IsPartnerMissing();
/** A script calls a function of the game while that is so. */
pce_CallAnswer AskMissingPartner(asIScriptFunction* function, const u32* args, u64* answer);

}  // namespace paper_cut
}  // namespace pce
