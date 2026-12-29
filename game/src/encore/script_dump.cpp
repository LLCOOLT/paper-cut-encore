// PCE_SCRIPT_DUMP=FOLDER: loads every script file as the game does and writes its functions' code, with every function,
// type, variable and text that the code refers to by name, then ends the program. tools/scripts/decompile.py makes
// readable text of it. Lines are JSON arrays; what each holds is said where it is written.
#if ENCORE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/script.h"
// The library's own headers bring windows.h, whose functions of these names the NEON macros would break.
#undef __crc32b
#undef __crc32h
#undef __crc32w
#undef __crc32d
#undef __crc32cb
#undef __crc32ch
#undef __crc32cw
#undef __crc32cd
#define NOMINMAX
#include "../../lib/angelscript/source/as_module.h"
#include "../../lib/angelscript/source/as_objecttype.h"
#include "../../lib/angelscript/source/as_scriptengine.h"
#include "../../lib/angelscript/source/as_scriptfunction.h"

namespace {

std::string Quote(const char* text, size_t length) {
    std::string out = "\"";
    for (size_t i = 0; i < length; i++) {
        const unsigned char c = text[i];
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c < 0x20) {
            char code[8];
            snprintf(code, sizeof(code), "\\u%04x", c);
            out += code;
        } else {
            out += c;
        }
    }
    return out + "\"";
}
std::string Quote(const char* text) { return text != nullptr ? Quote(text, strlen(text)) : "null"; }
std::string Quote(const asCString& text) { return Quote(text.AddressOf(), text.GetLength()); }
std::string Number(long long number) { return std::to_string(number); }

std::string FullName(const asSNameSpace* space, const asCString& name) {
    std::string out;
    if (space != nullptr && space->name.GetLength() != 0) {
        out = std::string(space->name.AddressOf()) + "::";
    }
    return Quote((out + name.AddressOf()).c_str());
}

/** [type, stack dwords, kind]: the kind has the letters r reference, h handle, o object, e enum, f float, b bool. */
std::string DataType(const asCDataType& type) {
    std::string kind;
    kind += type.IsReference() ? "r" : "";
    kind += type.IsObjectHandle() ? "h" : "";
    kind += type.IsObject() || type.IsFuncdef() ? "o" : "";
    kind += type.IsEnumType() ? "e" : "";
    kind += type.IsFloatType() ? "f" : "";
    kind += type.IsBooleanType() ? "b" : "";
    return "[" + Quote(type.Format(nullptr, true)) + "," + Number(type.GetSizeOnStackDWords()) + ",\"" + kind + "\"]";
}

/** {"id", "name", "obj", "kind" (asEFuncType), "ret", "stack" (returns on the stack), "const", "p": [[type, name, default]]} */
std::string Function(const asCScriptFunction* function, int id) {
    std::string out = "{\"id\":" + Number(id) + ",\"name\":" +
                      (function->objectType != nullptr ? Quote(function->name) : FullName(function->nameSpace, function->name)) +
                      ",\"obj\":" + (function->objectType != nullptr ? FullName(function->objectType->nameSpace, function->objectType->name) : "null") +
                      ",\"kind\":" + Number(function->funcType) + ",\"ret\":" + DataType(function->returnType) +
                      ",\"stack\":" + (function->DoesReturnOnStack() ? "true" : "false") +
                      ",\"const\":" + (function->IsReadOnly() ? "true" : "false") + ",\"p\":[";
    for (asUINT i = 0; i < function->parameterTypes.GetLength(); i++) {
        const asCString* initial = i < function->defaultArgs.GetLength() ? function->defaultArgs[i] : nullptr;
        out += std::string(i != 0 ? "," : "") + "[" + DataType(function->parameterTypes[i]) + "," +
               (i < function->parameterNames.GetLength() ? Quote(function->parameterNames[i]) : "\"\"") + "," +
               (initial != nullptr ? Quote(*initial) : "null") + "]";
    }
    return out + "]}";
}

/** ["type", name, typeId, size, base, [[offset, property, type, compositeOffset, isIndirect]]] */
void WriteType(FILE* file, const asCObjectType* type) {
    std::string out = "[\"type\"," + FullName(type->nameSpace, type->name) + "," + Number(type->typeId) + "," + Number(type->size) + "," +
                      (type->derivedFrom != nullptr ? FullName(type->derivedFrom->nameSpace, type->derivedFrom->name) : "null") + ",[";
    for (asUINT i = 0; i < type->properties.GetLength(); i++) {
        const asCObjectProperty* property = type->properties[i];
        out += std::string(i != 0 ? "," : "") + "[" + Number(property->byteOffset) + "," + Quote(property->name) + "," +
               DataType(property->type) + "," + Number(property->compositeOffset) + "," + Number(property->isCompositeIndirect) + "]";
    }
    fprintf(file, "%s]]\n", out.c_str());
}

/** ["enum", name, [[name, value]]] */
void WriteEnum(FILE* file, const asCEnumType* type) {
    std::string out = "[\"enum\"," + FullName(type->nameSpace, type->name) + ",[";
    for (asUINT i = 0; i < type->enumValues.GetLength(); i++) {
        out += std::string(i != 0 ? "," : "") + "[" + Quote(type->enumValues[i]->name) + "," + Number(type->enumValues[i]->value) + "]";
    }
    fprintf(file, "%s]]\n", out.c_str());
}

class ModuleWriter {
public:
    ModuleWriter(FILE* file, asCModule* module) : m_File(file), m_Module(module), m_Engine(module->m_engine) {}

    void write() {
        for (asUINT i = 0; i < m_Module->m_enumTypes.GetLength(); i++) {
            WriteEnum(m_File, m_Module->m_enumTypes[i]);
        }
        for (asUINT i = 0; i < m_Module->m_classTypes.GetLength(); i++) {
            WriteType(m_File, m_Module->m_classTypes[i]);
        }
        // ["global", name, type], followed by the function that sets its first value.
        for (asUINT i = 0; i < m_Module->GetGlobalVarCount(); i++) {
            asCGlobalProperty* global = m_Module->m_scriptGlobals.Get(i);
            fprintf(m_File, "[\"global\",%s,%s]\n", FullName(global->nameSpace, global->name).c_str(), DataType(global->type).c_str());
            if (global->GetInitFunc() != nullptr) {
                writeFunction(global->GetInitFunc(), "init");
            }
        }
        for (asUINT i = 0; i < m_Module->m_scriptFunctions.GetLength(); i++) {
            if (m_Module->m_scriptFunctions[i]->funcType == asFUNC_SCRIPT) {
                writeFunction(m_Module->m_scriptFunctions[i], "function");
            }
        }
        // ["called", function, module it is in or null]
        for (int id : m_Called) {
            const asCScriptFunction* function = getFunction(id);
            const char* from = nullptr;
            if (id & FUNC_IMPORTED) {
                from = m_Engine->importedFunctions[id & ~FUNC_IMPORTED]->importFromModule.AddressOf();
            } else if (function != nullptr && function->module != nullptr) {
                from = function->module->GetName();
            }
            if (function != nullptr) {
                fprintf(m_File, "[\"called\",%s,%s]\n", Function(function, id).c_str(), Quote(from).c_str());
            }
        }
        // Types of other modules and of the program that the code uses.
        for (const asCTypeInfo* type : m_Types) {
            if (const asCObjectType* object = CastToObjectType(const_cast<asCTypeInfo*>(type))) {
                WriteType(m_File, object);
            }
        }
    }

private:
    asCScriptFunction* getFunction(int id) {
        if (id & FUNC_IMPORTED) {
            const asUINT index = id & ~FUNC_IMPORTED;
            return index < m_Engine->importedFunctions.GetLength() && m_Engine->importedFunctions[index] != nullptr
                       ? m_Engine->importedFunctions[index]->importedFunctionSignature : nullptr;
        }
        return id > 0 && static_cast<asUINT>(id) < m_Engine->scriptFunctions.GetLength() ? m_Engine->scriptFunctions[id] : nullptr;
    }

    std::string typeName(asCTypeInfo* type) {
        if (type == nullptr) {
            return "null";
        }
        if (type == &m_Engine->functionBehaviours) {
            return "\"function\"";
        }
        m_Types.insert(type);
        return Quote(asCDataType::CreateType(type, false).Format(nullptr, true));
    }

    std::string typeById(int id) {
        const asCDataType type = m_Engine->GetDataTypeFromTypeId(id);
        return type.GetTypeInfo() != nullptr ? typeName(type.GetTypeInfo()) : Quote(type.Format(nullptr, true));
    }

    /** What a global address is: {"g": name, "t": type}, or {"s": text} for a text's. */
    std::string global(asCScriptFunction* function, void* address) {
        if (address == nullptr) {
            return "null";
        }
        if (const asCGlobalProperty* property = function->GetPropertyByGlobalVarPtr(address)) {
            return "{\"g\":" + FullName(property->nameSpace, property->name) + ",\"t\":" + DataType(property->type) + "}";
        }
        asUINT length = 0;
        if (m_Engine->stringFactory->GetRawStringData(address, nullptr, &length) < 0) {
            return "{\"unknown\":" + Number(reinterpret_cast<asPWORD>(address)) + "}";
        }
        std::string text(length, '\0');
        m_Engine->stringFactory->GetRawStringData(address, &text[0], &length);
        return "{\"s\":" + Quote(text.data(), text.size()) + "}";
    }

    /** The name behind the instruction's pointer or number, or an empty text. */
    std::string resolve(asCScriptFunction* function, asDWORD* code) {
        switch (*reinterpret_cast<asBYTE*>(code)) {
        case asBC_PGA: case asBC_PshGPtr: case asBC_LDG: case asBC_PshG4: case asBC_LdGRdR4: case asBC_CpyGtoV4:
        case asBC_CpyVtoG4: case asBC_SetG4:
            return global(function, reinterpret_cast<void*>(asBC_PTRARG(code)));
        case asBC_OBJTYPE: case asBC_FREE: case asBC_REFCPY: case asBC_RefCpyV: case asBC_ALLOC:
            if (*reinterpret_cast<asBYTE*>(code) == asBC_ALLOC) {
                m_Called.insert(*reinterpret_cast<int*>(code + 1 + AS_PTR_SIZE));
            }
            return typeName(reinterpret_cast<asCObjectType*>(asBC_PTRARG(code)));
        case asBC_CALL: case asBC_CALLSYS: case asBC_CALLBND: case asBC_CALLINTF: case asBC_Thiscall1:
            m_Called.insert(asBC_INTARG(code));
            return "";
        case asBC_FuncPtr: {
            const asCScriptFunction* target = reinterpret_cast<asCScriptFunction*>(asBC_PTRARG(code));
            if (target == nullptr) {
                return "null";
            }
            m_Called.insert(target->id);
            return Number(target->id);
        }
        case asBC_ADDSi: case asBC_LoadThisR: case asBC_TYPEID: case asBC_Cast: case asBC_COPY:
            return typeById(asBC_INTARG(code));
        case asBC_LoadRObjR: case asBC_LoadVObjR: case asBC_SetListType:
            return typeById(*reinterpret_cast<int*>(code + 2));
        default:
            return "";
        }
    }

    /**
     * ["function" or "init", function, [[variable, type, stack offset, position]], [[stack offset, type]],
     *  [position, line, ...]], then for each instruction [position, name, [short arguments], [long arguments], meaning].
     */
    void writeFunction(asCScriptFunction* function, const char* word) {
        if (function->scriptData == nullptr) {
            return;
        }
        const auto& data = *function->scriptData;
        std::string out;
        for (asUINT i = 0; i < data.variables.GetLength(); i++) {
            const asSScriptVariable* variable = data.variables[i];
            out += std::string(i != 0 ? "," : "") + "[" + Quote(variable->name) + "," + DataType(variable->type) + "," +
                   Number(variable->stackOffset) + "," + Number(variable->declaredAtProgramPos) + "]";
        }
        out += "],[";
        for (asUINT i = 0; i < data.objVariablePos.GetLength(); i++) {
            out += std::string(i != 0 ? "," : "") + "[" + Number(data.objVariablePos[i]) + "," + typeName(data.objVariableTypes[i]) + "," +
                   Number(i < data.objVariablesOnHeap) + "]";
        }
        out += "],[";
        for (asUINT i = 0; i < data.lineNumbers.GetLength(); i++) {
            // The line is in the lower 20 bits of every second number.
            out += (i != 0 ? "," : "") + Number((i & 1) != 0 ? data.lineNumbers[i] & 0xfffff : data.lineNumbers[i]);
        }
        fprintf(m_File, "[\"%s\",%s,[%s]]\n", word, Function(function, function->id).c_str(), out.c_str());
        asDWORD* code = const_cast<asDWORD*>(data.byteCode.AddressOf());
        for (asUINT i = 0; i < data.byteCode.GetLength();) {
            writeInstruction(function, code + i, i);
            i += std::max(1, asBCTypeSize[asBCInfo[*reinterpret_cast<asBYTE*>(code + i)].type]);
        }
    }

    void writeInstruction(asCScriptFunction* function, asDWORD* code, asUINT position) {
        const asSBCInfo& info = asBCInfo[*reinterpret_cast<asBYTE*>(code)];
        // How many short arguments each form has, and at which dword its long ones begin.
        int shorts = 0, longs = 1;
        switch (info.type) {
        case asBCTYPE_W_ARG: case asBCTYPE_wW_ARG: case asBCTYPE_rW_ARG: case asBCTYPE_rW_DW_ARG: case asBCTYPE_wW_QW_ARG:
        case asBCTYPE_wW_DW_ARG: case asBCTYPE_rW_QW_ARG: case asBCTYPE_W_DW_ARG: case asBCTYPE_rW_DW_DW_ARG:
            shorts = 1;
            break;
        case asBCTYPE_wW_rW_ARG: case asBCTYPE_rW_rW_ARG: case asBCTYPE_wW_W_ARG: case asBCTYPE_wW_rW_DW_ARG: case asBCTYPE_rW_W_DW_ARG:
            shorts = 2;
            longs = 2;
            break;
        case asBCTYPE_wW_rW_rW_ARG:
            shorts = 3;
            longs = 2;
            break;
        default:
            break;
        }
        std::string out = "[" + Number(position) + ",\"" + info.name + "\",[";
        for (int i = 0; i < shorts; i++) {
            out += (i != 0 ? "," : "") + Number(reinterpret_cast<short*>(code)[i + 1]);
        }
        out += "],[";
        for (int i = longs; i < asBCTypeSize[info.type]; i++) {
            out += (i != longs ? "," : "") + Number(static_cast<int>(code[i]));
        }
        const std::string meaning = resolve(function, code);
        fprintf(m_File, "%s]%s%s]\n", out.c_str(), meaning.empty() ? "" : ",", meaning.c_str());
    }

    FILE* m_File;
    asCModule* m_Module;
    asCScriptEngine* m_Engine;
    std::set<int> m_Called;
    std::set<const asCTypeInfo*> m_Types;
};

}  // namespace

/** Called before the first frame. */
void pce_DumpScripts() {
    namespace fs = std::filesystem;
    const char* folder = getenv("PCE_SCRIPT_DUMP");
    const char* game = getenv("PCE_ROM");
    if (folder == nullptr || game == nullptr) {
        return;
    }
    // The first values of the scripts' variables would call the game's functions, which need a map.
    as::g_Engine->SetEngineProperty(asEP_INIT_GLOBAL_VARS_AFTER_BUILD, false);
    fs::create_directories(folder);
    if (FILE* file = fopen((fs::path(folder) / "engine.jsonl").string().c_str(), "wb")) {
        asCScriptEngine* engine = static_cast<asCScriptEngine*>(as::g_Engine);
        for (asUINT i = 0; i < engine->registeredEnums.GetLength(); i++) {
            WriteEnum(file, engine->registeredEnums[i]);
        }
        for (asUINT i = 0; i < engine->registeredObjTypes.GetLength(); i++) {
            WriteType(file, engine->registeredObjTypes[i]);
        }
        // ["called", function, null]: every function of the program.
        for (asUINT i = 1; i < engine->scriptFunctions.GetLength(); i++) {
            if (engine->scriptFunctions[i] != nullptr) {
                fprintf(file, "[\"called\",%s,null]\n", Function(engine->scriptFunctions[i], i).c_str());
            }
        }
        fclose(file);
    }
    std::vector<std::string> paths;
    const fs::path root = fs::path(game);
    for (const auto& entry : fs::recursive_directory_iterator(root / "script")) {
        std::string path = entry.path().lexically_relative(root).generic_string();
        const size_t end = path.find(".bin");
        if (end != std::string::npos) {
            paths.push_back(path.substr(0, end));
        }
    }
    std::sort(paths.begin(), paths.end());
    int written = 0;
    for (const std::string& path : paths) {
        const std::string file = "contents:/" + path + ".bin";
        int loaded = 0;
        for (const as::Script* other = as::g_Manager->m_Scripts; other != nullptr; other = other->m_Next) {
            loaded++;
        }
        if (loaded > 60) {
            // The manager has room for 160 scripts, and one file can import 96.
            as::g_Manager->destroyScripts();
        }
        as::ScriptHandle script = as::g_Manager->openScriptNow(file.c_str(), true, false);
        if (script.get() == nullptr) {
            // Another file of the same name is loaded: only one of them can be.
            as::g_Manager->destroyScripts();
            script = as::g_Manager->openScriptNow(file.c_str(), true, false);
        }
        if (script.get() == nullptr || !as::g_Manager->buildScript(script, true) || script->m_Module == nullptr) {
            fprintf(stderr, "[dump] %s: not loaded\n", file.c_str());
            continue;
        }
        const fs::path target = fs::path(folder) / (path + ".jsonl");
        fs::create_directories(target.parent_path());
        FILE* out = fopen(target.string().c_str(), "wb");
        if (out == nullptr) {
            fprintf(stderr, "[dump] %s: can't be written\n", target.string().c_str());
            continue;
        }
        // ["file", path, [scripts it imports]]
        std::string imports;
        for (s32 i = 0; i < script->m_ImportCount; i++) {
            imports += (i != 0 ? "," : "") + Quote(script->m_ImportNames[i]);
        }
        fprintf(out, "[\"file\",%s,[%s]]\n", Quote(path.c_str()).c_str(), imports.c_str());
        ModuleWriter(out, static_cast<asCModule*>(script->m_Module)).write();
        fclose(out);
        written++;
    }
    fprintf(stderr, "[dump] %d of %d script files written to %s\n", written, static_cast<int>(paths.size()), folder);
    fflush(nullptr);
    _Exit(0);
}
#endif
