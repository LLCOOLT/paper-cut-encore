// The question of a mode's script whether the story has come to a point.

#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/open_world.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"

namespace {

bool IsReached(const as::string& event) {
    as::Context::current()->done();
    return pce_HasStoryReached(event.c_str());
}

as::RegisterNamespace s_Namespace("story");
as::RegisterGlobalFunction s_IsReached("story", asFUNCTION(IsReached), "bool IsReached(const string& event)");

}  // namespace
