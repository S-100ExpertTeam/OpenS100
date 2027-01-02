#include "stdafx.h"
#include "lua_session.h"
#include "LuaScriptingReference.h"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>   // OutputDebugStringA
#endif

std::map<lua_State*, lua_session*> lua_session::m_state_session_map;

// Specialize templates here so that any unsupported specializations will result in unresolved external errors.
// This function is never actually called.
void lua_session::specialize()
{
	call<bool>("");
	call<double>("");
	call<std::string>("");
	call<const char*>("");
	call<lua_ref_ptr>("");

	pop<bool>();
	pop<double>();
	pop<std::string>();
	pop<const char*>();
	pop<lua_ref_ptr>();

	peek<bool>(0);
	peek<double>(0);
	peek<std::string>(0);
	peek<const char*>(0);
	peek<lua_ref_ptr>(0);
}

struct LuaPanicException : public std::runtime_error {
	using std::runtime_error::runtime_error;
};

static int atpanic(lua_State *l)
{
	const char* msg = lua_tostring(l, -1);
	throw LuaPanicException(msg ? msg : "Lua panic (no message)");
}

namespace
{
	// Puts the chunk of a rule file on the stack, or the reason why not, and returns the status.
	// The file is read here because Lua opens it by a narrow path, which Windows takes as the code
	// page of the system: a catalogue in a folder named otherwise was not found. Only text is
	// taken, since a chunk of bytecode is not checked and could reach past the restrictions below.
	int load_text(lua_State* l, const std::string& utf8_path)
	{
		std::ifstream in(std::filesystem::path(std::u8string(utf8_path.begin(), utf8_path.end())), std::ios::binary);
		std::string text{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
		if (!in.is_open() || in.bad())
		{
			lua_pushfstring(l, "cannot open %s", utf8_path.c_str());
			return LUA_ERRFILE;
		}
		if (text.starts_with(LUA_SIGNATURE[0]))
		{
			lua_pushfstring(l, "%s is not text", utf8_path.c_str());
			return LUA_ERRSYNTAX;
		}
		std::size_t begin = text.starts_with("\xEF\xBB\xBF") ? 3 : 0;
		if (begin < text.size() && text[begin] == '#')   // as luaL_loadfile does
		{
			begin = (std::min)(text.find('\n', begin), text.size());
		}
		return luaL_loadbuffer(l, text.data() + begin, text.size() - begin, ("@" + utf8_path).c_str());
	}

	// What require() finds a rule file with, in place of Lua's own searcher of package.path.
	// Returns how many values it left, or -1 with the message of an error to raise on the stack:
	// raised here, it would leap over the destructors.
	int find_rule(lua_State* l)
	{
		std::string name = lua_tostring(l, 1) != nullptr ? lua_tostring(l, 1) : "";
		lua_getglobal(l, "package");
		lua_getfield(l, -1, "path");
		const std::string path = lua_tostring(l, -1) != nullptr ? lua_tostring(l, -1) : "";
		std::replace(name.begin(), name.end(), '.', '/');
		std::string tried;
		for (std::size_t begin = 0; begin < path.size();)
		{
			const std::size_t end = (std::min)(path.find(';', begin), path.size());
			std::string file = path.substr(begin, end - begin);
			begin = end + 1;
			for (std::size_t at = 0; (at = file.find('?', at)) != std::string::npos; at += name.size())
			{
				file.replace(at, 1, name);
			}
			const int status = load_text(l, file);
			if (status == 0)
			{
				return 1;
			}
			if (status != LUA_ERRFILE)
			{
				return -1;
			}
			lua_pop(l, 1);
			tried += "\n\tno file '" + file + "'";
		}
		lua_pushlstring(l, tried.data(), tried.size());
		return 1;
	}

	int rule_searcher(lua_State* l)
	{
		const int count = find_rule(l);
		return count < 0 ? lua_error(l) : count;
	}
}

lua_session::lua_session()
{
	m_l = luaL_newstate();

	luaL_openlibs(m_l);

	// [SECURITY] Restrict the scripting environment available to portrayal catalogues.
	//
	// Portrayal catalogues are data, not trusted code: they arrive with an S-100
	// exchange set and are executed by this interpreter. The previous revision
	// assigned nil to a handful of globals, which is not sufficient, because
	// package.loaded still holds a live reference to every standard library that
	// luaL_openlibs() opened. A catalogue could recover them with
	//     require('os').execute(...)          -- or package.loaded.os.execute(...)
	// and, on the LuaJIT runtime this project links against, reach arbitrary
	// native code through the FFI library with
	//     require('ffi')
	//
	// The chunk below therefore clears each dangerous module from _G,
	// package.loaded and package.preload, drops the native module loaders, and
	// removes the bytecode/chunk loading entry points. Pure-Lua require() is
	// deliberately preserved: portrayal rule files use it to load sibling rules
	// (require 'PortrayalModel', require 'RESTRN01', ...).
	static const char kRestrictScriptEnvironment[] =
		"local blocked = { 'os', 'io', 'debug', 'ffi', 'jit' }\n"
		"for i = 1, #blocked do\n"
		"  local name = blocked[i]\n"
		"  _G[name] = nil\n"
		"  if package then\n"
		"    if package.loaded  then package.loaded[name]  = nil end\n"
		"    if package.preload then package.preload[name] = nil end\n"
		"  end\n"
		"end\n"
		"loadfile = nil\n"
		"dofile = nil\n"
		"load = nil\n"
		"loadstring = nil\n"
		"rawset = nil\n"
		"if string then string.dump = nil end\n"
		"if package then\n"
		"  package.loadlib = nil\n"
		"  package.cpath = ''\n"
		"  local loaders = package.loaders or package.searchers\n"
		"  if loaders then\n"
		"    for i = #loaders, 3, -1 do loaders[i] = nil end\n"
		"  end\n"
		"end\n";

	// A restriction that fails silently is worse than none, because callers keep
	// assuming it holds. luaL_dostring() reports both compile and runtime errors,
	// so the result is checked rather than discarded.
	if (luaL_dostring(m_l, kRestrictScriptEnvironment) != 0)
	{
		const char* message = lua_tostring(m_l, -1);
		std::string detail = message ? message : "(no message)";
		lua_close(m_l);
		m_l = nullptr;
		throw std::runtime_error(
			"lua_session: failed to restrict the script environment: " + detail);
	}

	// Confirm the restriction actually took effect before any catalogue runs.
	// This is what turns the block above from an assumption into a guarantee.
	static const char kVerifyScriptEnvironment[] =
		"local names = { 'os', 'io', 'debug', 'ffi', 'jit' }\n"
		"for i = 1, #names do\n"
		"  local name = names[i]\n"
		"  if _G[name] ~= nil then error('global still reachable: ' .. name, 0) end\n"
		"  if package and package.loaded and package.loaded[name] ~= nil then\n"
		"    error('package.loaded still holds: ' .. name, 0)\n"
		"  end\n"
		"  if pcall(require, name) then error('require still resolves: ' .. name, 0) end\n"
		"end\n"
		"if load or loadstring or loadfile or dofile then\n"
		"  error('a chunk loader is still reachable', 0)\n"
		"end\n";

	if (luaL_dostring(m_l, kVerifyScriptEnvironment) != 0)
	{
		const char* message = lua_tostring(m_l, -1);
		std::string detail = message ? message : "(no message)";
		lua_close(m_l);
		m_l = nullptr;
		throw std::runtime_error(
			"lua_session: script environment restriction did not hold: " + detail);
	}

	lua_getglobal(m_l, "package");
	lua_getfield(m_l, -1, "loaders");   // Lua 5.1 and LuaJIT
	if (lua_isnil(m_l, -1))
	{
		lua_pop(m_l, 1);
		lua_getfield(m_l, -1, "searchers");
	}
	lua_pushcfunction(m_l, rule_searcher);
	lua_rawseti(m_l, -2, 2);   // the searcher of package.path
	lua_pop(m_l, 2);

	lua_atpanic(m_l, atpanic);

	m_state_session_map[m_l] = this;
}

lua_session::lua_session(const lua_session &obj)
{
	m_l = obj.m_l;
}

lua_session::~lua_session()
{
	lua_close(m_l);
}

namespace
{
	std::atomic<void (*)(const char*)> error_listener = nullptr;

	// The debugger output window on Windows, stderr elsewhere.
	void report_error(const std::string& text)
	{
		if (const auto listener = error_listener.load())
		{
			listener(text.c_str());
		}
#ifdef _WIN32
		OutputDebugStringA(text.c_str());
#else
		std::cerr << text;
#endif
	}
}

void set_lua_error_listener(void (*listener)(const char* text))
{
	error_listener = listener;
}

void lua_session::check_status(int status)
{
	if (status != 0 && status != LUA_YIELD)
	{
		const char *message = lua_tostring(m_l, -1);
		if (message)
		{
			report_error(std::string("[Lua Error] ") + message + "\n");
		}
		else
		{
			report_error("[Lua Error] (no message)\n");
		}
	}
}

lua_session* lua_session::get_session(lua_State *l)
{
	return m_state_session_map[l];
}

//
// Miscellaneous
//
void lua_session::load_file(std::string file_name)
{
	check_status(load_text(m_l, file_name));

	call_raw();
}

void lua_session::load_string(const std::string& chunk)
{
	check_status(luaL_loadstring(m_l, chunk.c_str()));

	call_raw();
}

void lua_session::register_function(std::string function_name, lua_CFunction function)
{
	lua_pushcfunction(m_l, function);

	lua_setglobal(m_l, function_name.c_str());
}

int lua_session::get_global_type(std::string global_name)
{
	lua_getglobal(m_l, global_name.c_str());

	int type = lua_type(m_l, -1);

	lua_pop(m_l, 1);

	return type;
}

void lua_session::get_function(std::string function_name)
{
	lua_getglobal(m_l, function_name.c_str());

	if (lua_type(m_l, -1) != LUA_TFUNCTION)
	{
		// Not exit(): the application is not this library's to end. The catalogue is at fault, and
		// whoever portrays with it catches this.
		lua_pop(m_l, 1);
		throw std::runtime_error("the rules have no function " + function_name);
	}
}

void lua_session::call_leave(std::string function_name, std::vector<lua_variant> parameters)
{
	get_function(function_name);

	for (auto parameter : parameters)
		push(parameter);

	check_status(lua_pcall(m_l, (int)parameters.size(), 1, 0));
}

lua_variant lua_session::call(std::string function_name, std::vector<lua_variant> parameters)
{
 	get_function(function_name);

	for (auto parameter : parameters)
		push(parameter);

	check_status(lua_pcall(m_l, (int)parameters.size(), 1, 0));
	return pop();
}

void lua_session::call_raw(int num_args, int num_results)
{
	check_status(lua_pcall(m_l, num_args, num_results, 0));
}

void lua_session::push(lua_variant value)
{
	if (std::holds_alternative<nullptr_t>(value))
		lua_pushnil(m_l);

	else if (std::holds_alternative<bool>(value))
		lua_pushboolean(m_l, std::get<bool>(value));

	else if (std::holds_alternative<int>(value))
		lua_pushnumber(m_l, std::get<int>(value));

	else if (std::holds_alternative<double>(value))
		lua_pushnumber(m_l, std::get<double>(value));

	else if (std::holds_alternative<std::string>(value))
		lua_pushstring(m_l, std::get<std::string>(value).c_str());

	else if (std::holds_alternative<const char *>(value))
		lua_pushstring(m_l, std::get<const char *>(value));

	else if (std::holds_alternative<lua_ref_ptr>(value))
	{
		auto ref = std::get<lua_ref_ptr>(value);

		if (ref == nullptr)
			lua_pushnil(m_l);
		else
			lua_rawgeti(m_l, LUA_REGISTRYINDEX, ref->get_reference());
	}

	else if (std::holds_alternative<std::vector<int>>(value))
		push_vector(std::get<std::vector<int>>(value));

	else if (std::holds_alternative<std::vector<double>>(value))
		push_vector(std::get<std::vector<double>>(value));

	else if (std::holds_alternative<std::vector<std::string>>(value))
		push_vector(std::get<std::vector<std::string>>(value));

	else if (std::holds_alternative<std::vector<lua_ref_ptr>>(value))
		push_vector(std::get<std::vector<lua_ref_ptr>>(value));

	else if (std::holds_alternative<std::optional<int>>(value))
		push_optional(std::get<std::optional<int>>(value));

	else if (std::holds_alternative<std::optional<double>>(value))
		push_optional(std::get<std::optional<double>>(value));

	else if (std::holds_alternative<std::optional<std::string>>(value))
		push_optional(std::get<std::optional<std::string>>(value));

	else
		assert(false);
}

void lua_session::push(std::vector<lua_variant> values)
{
	lua_createtable(m_l, (int)values.size(), 0);

	int i = 0;

	for (auto value : values)
	{
		push(value);

		lua_rawseti(m_l, -2, ++i);
	}
}

lua_variant lua_session::pop()
{
	lua_variant result;

	switch (lua_type(m_l, -1))
	{
		case LUA_TNIL:     result = lua_variant(); break;
		case LUA_TBOOLEAN: result = lua_variant((bool)lua_toboolean(m_l, -1)); break;
		case LUA_TNUMBER:  result = lua_variant(lua_tonumber(m_l, -1)); break;
		case LUA_TSTRING:  
		{
			result = lua_variant((std::string)lua_tostring(m_l, -1));
			break;
		}
		case LUA_TTABLE:
		{
			lua_ref_ptr p(new lua_reference(this));
			return lua_variant(p);
			//return lua_variant();
		}
		case LUA_TFUNCTION:
		{
			lua_ref_ptr p(new lua_reference(this));
			return lua_variant(p);
		}
		default:
			assert(false);
			result = lua_variant();
	}

	lua_remove(m_l, -1);
	return result;
}

lua_variant lua_session::peek(int index)
{
	lua_variant result;

	switch (lua_type(m_l, index))
	{
	case LUA_TNIL:     result = lua_variant(); break;
	case LUA_TBOOLEAN: result = lua_variant((bool)lua_toboolean(m_l, index)); break;
	case LUA_TNUMBER:  result = lua_variant(lua_tonumber(m_l, index)); break;
	case LUA_TSTRING:  result = lua_variant((std::string)lua_tostring(m_l, index)); break;

	default:
		assert(false);
		result = lua_variant();
	}

	return result;
}

//
// Table manipulation
//

void lua_session::set_field(std::string table_name, std::string field_name, std::string value)
{
	lua_getglobal(m_l, table_name.c_str());

	if (lua_type(m_l, -1) != LUA_TTABLE)
	{
		lua_pop(m_l, 1);
		throw std::runtime_error("the rules have no table " + table_name);
	}

	lua_pushstring(m_l, value.c_str());

	lua_setfield(m_l, -2, field_name.c_str());
}

//
// Diagnostics
//

void lua_session::capi_stack_dump()
{
	int top = lua_gettop(m_l);

	for (int i = 1; i <= top; i++)
	{
		int t = lua_type(m_l, i);

		switch (t)
		{
			case LUA_TSTRING:
				std::cout << lua_tostring(m_l, i) << std::endl;
				break;

			case LUA_TBOOLEAN:
				std::cout << (lua_toboolean(m_l, i) ? "true" : "false") << std::endl;
				break;

			case LUA_TNUMBER:
				std::cout << lua_tonumber(m_l, i) << std::endl;
				break;

			default:
				std::cout << lua_typename(m_l, t) << std::endl;
				break;
		}
	}

	std::cout << std::endl;
}

void lua_session::call_stack_trace()
{
	lua_Debug ar;

	int level = 1;

	while (lua_getstack(m_l, level++, &ar) == 1)
	{
		lua_getinfo(m_l, "nSlu", &ar);

		if (ar.name)
			std::cout << '\t' << ar.short_src << " (" << ar.currentline << "): " << ar.name << std::endl;
		else
			std::cout << '\t' << ar.short_src << " (" << ar.currentline << ")" << std::endl;


		int local = 1;
		const char *local_name;

		while (local_name = lua_getlocal(m_l, &ar, local++))
		{
			std::cout << "\t\t" << local_name << "=";

			auto value = this->pop();

			if (std::holds_alternative<nullptr_t>(value))
				std::cout << "nil";

			else if (std::holds_alternative<bool>(value))
				std::cout << (std::get<bool>(value) ? "true" : "false");

			else if (std::holds_alternative<int>(value))
				std::cout << std::get<int>(value);

			else if (std::holds_alternative<double>(value))
				std::cout << std::get<double>(value);

			else if (std::holds_alternative<std::string>(value))
				std::cout << "\"" << std::get<std::string>(value) << "\"";

			else if (std::holds_alternative<const char *>(value))
				std::cout << "\"" << std::get<const char *>(value) << "\"";

			std::cout << std::endl;
		}
	}
	std::cout << std::endl;
}
