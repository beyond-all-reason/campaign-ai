/*
 * script_check.cpp
 *
 * Compiles the AI's scripts without the game or the engine. Inadvisable but here we are.
 * You absolutely must put all your functions and classes in util/vscode/as.predefined.
 *
 * Run from the root of the repository:
 *   script_check data/script/dev/init.as data/script/dev/main.as
 *
 * The results that CI cares about are in main.
 */

#include "angelscript/include/angelscript.h"
#include "angelscript/add_on/aatc/aatc.hpp"
#include "angelscript/add_on/scriptarray/scriptarray.h"
#include "angelscript/add_on/scriptbuilder/scriptbuilder.h"
#include "angelscript/add_on/scriptdictionary/scriptdictionary.h"
#include "angelscript/add_on/scriptmath/scriptmath.h"
#include "angelscript/add_on/scriptstdstring/scriptstdstring.h"
#include "angelscript/add_on/weakref/weakref.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

static const char* PREDEFINED_FILE = "util/vscode/as.predefined";
static const char* REGISTRATION_DIR = "src/circuit/script";

struct SClass {
	std::string name;
	std::vector<std::string> members;
};

struct SPredefined {
	std::vector<SClass> classes;
	std::vector<std::string> typedefs;
	std::vector<std::string> globals;
};

// What as.predefined leaves out
struct SRegistrations {
	std::map<std::string, std::string> typeFlags;
	std::vector<std::string> funcdefs;
};

static void PrintMessage(const asSMessageInfo* msg, void*)
{
	const char* type = "error";
	if (msg->type == asMSGTYPE_WARNING) {
		type = "warning";
	} else if (msg->type == asMSGTYPE_INFORMATION) {
		type = "info";
	}
	if (msg->section[0] != '\0') {
		printf("%s:%d:%d: ", msg->section, msg->row, msg->col);
	}
	printf("%s: %s\n", type, msg->message);
}

static void DoNothing(asIScriptGeneric*)
{
}

static bool Contains(const std::string& text, const char* part)
{
	return text.find(part) != std::string::npos;
}

static std::vector<std::string> ReadLines(const std::filesystem::path& path)
{
	std::vector<std::string> lines;
	std::ifstream file(path);
	for (std::string line; std::getline(file, line);) {
		const size_t first = line.find_first_not_of(" \t");
		const size_t last = line.find_last_not_of(" \t\r");
		if (first != std::string::npos) {
			lines.push_back(line.substr(first, last - first + 1));
		}
	}
	return lines;
}

static SPredefined ReadPredefined()
{
	SPredefined predefined;
	bool isInClass = false;
	for (const std::string& line : ReadLines(PREDEFINED_FILE)) {
		const std::string decl = line.substr(0, line.rfind(';'));
		if (line.starts_with("class ")) {
			predefined.classes.push_back({line.substr(6, line.find_first_of("<{") - 6), {}});
			isInClass = true;
		} else if (line == "}") {
			isInClass = false;
		} else if (isInClass) {
			predefined.classes.back().members.push_back(decl);
		} else if (line.starts_with("typedef ")) {
			predefined.typedefs.push_back(decl.substr(8));
		} else {
			predefined.globals.push_back(decl);
		}
	}
	return predefined;
}

static SRegistrations ReadRegistrations()
{
	const std::string typeCall = "RegisterObjectType(\"";
	const std::string funcdefCall = "RegisterFuncdef(\"";
	SRegistrations registrations;
	for (const auto& entry : std::filesystem::directory_iterator(REGISTRATION_DIR)) {
		std::string code;
		for (const std::string& line : ReadLines(entry.path())) {
			if (!line.starts_with("//")) {
				code += line + " ";
			}
		}
		for (size_t pos = code.find(typeCall); pos != std::string::npos; pos = code.find(typeCall, pos)) {
			pos += typeCall.size();
			const size_t nameEnd = code.find('"', pos);
			registrations.typeFlags[code.substr(pos, nameEnd - pos)] = code.substr(nameEnd, code.find(';', nameEnd) - nameEnd);
		}
		for (size_t pos = code.find(funcdefCall); pos != std::string::npos; pos = code.find(funcdefCall, pos)) {
			pos += funcdefCall.size();
			registrations.funcdefs.push_back(code.substr(pos, code.find('"', pos) - pos));
		}
	}
	return registrations;
}

static void RegisterMember(asIScriptEngine* engine, const std::string& className, bool isValue, const std::string& decl)
{
	const char* name = className.c_str();
	if (decl.starts_with("~")) {
		engine->RegisterObjectBehaviour(name, asBEHAVE_DESTRUCT, "void f()", asFUNCTION(DoNothing), asCALL_GENERIC);
	} else if (decl.starts_with(className + "(")) {
		const std::string params = decl.substr(className.size());
		if (isValue) {
			engine->RegisterObjectBehaviour(name, asBEHAVE_CONSTRUCT, ("void f" + params).c_str(), asFUNCTION(DoNothing), asCALL_GENERIC);
		} else {
			engine->RegisterObjectBehaviour(name, asBEHAVE_FACTORY, (className + "@ f" + params).c_str(), asFUNCTION(DoNothing), asCALL_GENERIC);
		}
	} else if (Contains(decl, "(")) {
		engine->RegisterObjectMethod(name, decl.c_str(), asFUNCTION(DoNothing), asCALL_GENERIC);
	} else {
		engine->RegisterObjectProperty(name, decl.c_str(), 0);
	}
}

static void RegisterPredefined(asIScriptEngine* engine)
{
	const SPredefined predefined = ReadPredefined();
	SRegistrations registrations = ReadRegistrations();

	// The add-ons have already registered some of the file's types and functions.
	std::set<std::string> addOnFunctions;
	for (asUINT i = 0; i < engine->GetGlobalFunctionCount(); ++i) {
		addOnFunctions.insert(engine->GetGlobalFunctionByIndex(i)->GetName());
	}

	for (const std::string& decl : predefined.typedefs) {
		const size_t space = decl.rfind(' ');
		const std::string name = decl.substr(space + 1);
		if (engine->GetTypeInfoByName(name.c_str()) == nullptr) {
			engine->RegisterTypedef(name.c_str(), decl.substr(0, space).c_str());
		}
	}

	std::vector<SClass> classes;
	for (const SClass& cls : predefined.classes) {
		if (engine->GetTypeInfoByName(cls.name.c_str()) != nullptr) {
			continue;
		}
		const std::string& flags = registrations.typeFlags[cls.name];
		if (Contains(flags, "asOBJ_VALUE")) {
			// The scripts never run, so any size will do.
			engine->RegisterObjectType(cls.name.c_str(), 16, asOBJ_VALUE | (Contains(flags, "asOBJ_POD") ? asOBJ_POD : 0));
		} else {
			engine->RegisterObjectType(cls.name.c_str(), 0, asOBJ_REF | (Contains(flags, "asOBJ_NOHANDLE") ? asOBJ_NOHANDLE : asOBJ_NOCOUNT));
		}
		classes.push_back(cls);
	}
	for (const std::string& decl : registrations.funcdefs) {
		engine->RegisterFuncdef(decl.c_str());
	}
	for (const SClass& cls : classes) {
		const bool isValue = Contains(registrations.typeFlags[cls.name], "asOBJ_VALUE");
		for (const std::string& decl : cls.members) {
			RegisterMember(engine, cls.name, isValue, decl);
		}
	}

	static int globalProperty;
	for (const std::string& decl : predefined.globals) {
		const size_t paren = decl.find('(');
		if (paren == std::string::npos) {
			engine->RegisterGlobalProperty(decl.c_str(), &globalProperty);
			continue;
		}
		const size_t nameStart = decl.rfind(' ', paren) + 1;
		if (!addOnFunctions.contains(decl.substr(nameStart, paren - nameStart))) {
			engine->RegisterGlobalFunction(decl.c_str(), asFUNCTION(DoNothing), asCALL_GENERIC);
		}
	}
}

static bool DoesScriptCompile(asIScriptEngine* engine, const char* path)
{
	CScriptBuilder builder;
	return (builder.StartNewModule(engine, path) >= 0)
		&& (builder.AddSectionFromFile(path) >= 0)
		&& (builder.BuildModule() >= 0);
}

int main(int argc, char** argv)
{
	if (argc < 2) {
		printf("Usage: script_check <script.as> ...\n");
		return 1;
	}

	// The same settings and add-ons as CScriptManager::Init
	asIScriptEngine* engine = asCreateScriptEngine();
	engine->SetMessageCallback(asFUNCTION(PrintMessage), nullptr, asCALL_CDECL);
	engine->SetEngineProperty(asEP_ALLOW_MULTILINE_STRINGS, true);
	engine->SetEngineProperty(asEP_COMPILER_WARNINGS, 2);
	RegisterStdString(engine);
	RegisterScriptArray(engine, true);
	RegisterStdStringUtils(engine);
	RegisterScriptDictionary(engine);
	RegisterScriptMath(engine);
	RegisterScriptWeakRef(engine);
	aatc::RegisterAllContainers(engine);

	// Initializing the scripts' globals would call the registered functions, which do nothing here.
	engine->SetEngineProperty(asEP_INIT_GLOBAL_VARS_AFTER_BUILD, false);
	RegisterPredefined(engine);

	int failedCount = 0;
	for (int i = 1; i < argc; ++i) {
		const bool compiles = DoesScriptCompile(engine, argv[i]);
		printf("%s: %s\n", argv[i], compiles ? "compiles" : "does not compile");
		failedCount += compiles ? 0 : 1;
	}

	engine->ShutDownAndRelease();
	return (failedCount == 0) ? 0 : 1;
}
