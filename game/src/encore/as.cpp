// The script binding's globals.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "as/handle.h"
#include "as/register.h"
#include "as/variable.h"
#include "script/game.h"

namespace as {

// The registrars' list heads: zero before any registrar runs.
RegisterNamespace* RegisterNamespace::s_Head;
RegisterObjectType* RegisterObjectType::s_Head;
RegisterFuncdef* RegisterFuncdef::s_Head;
RegisterObjectProperty* RegisterObjectProperty::s_Head;
RegisterObjectBehaviour* RegisterObjectBehaviour::s_Head;
RegisterObjectMethod* RegisterObjectMethod::s_Head;
RegisterGlobalFunction* RegisterGlobalFunction::s_Head;
RegisterGlobalProperty* RegisterGlobalProperty::s_Head;

HandleEntry g_HandleTable[HandlePtr::INVALID_INDEX];
u64 g_HandleSerial;

asIScriptEngine* g_Engine;
// The same pointer under the name the script code uses.
asIScriptEngine*& g_ScriptEngine = g_Engine;

}  // namespace as
