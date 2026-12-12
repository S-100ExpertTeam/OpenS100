// What a portrayal rule can reach in a Lua session (lua_session): the rules of a portrayal
// catalogue come with the data, so the session keeps the operating system away from them.
#include <gtest/gtest.h>

#include "LuaScriptingReference/lua_session.h"

#include <string>

namespace
{
	// Whether the expression gives something in the session: the chunk sets a global to it.
	bool reaches(lua_session& session, const std::string& expression)
	{
		session.load_string("local ok, value = pcall(function() return " + expression + " end)\n"
			"probe = ok and value or nil");
		return session.get_global_type("probe") != LUA_TNIL;
	}
}

TEST(LuaSession, ARuleDoesNotReachTheOperatingSystem)
{
	lua_session session;
	for (const char* name : { "os", "io", "debug", "ffi", "jit" })
	{
		const std::string module(name);
		EXPECT_FALSE(reaches(session, module)) << module << " as a global";
		EXPECT_FALSE(reaches(session, "package.loaded." + module)) << module << " in package.loaded";
		EXPECT_FALSE(reaches(session, "package.preload." + module)) << module << " in package.preload";
		EXPECT_FALSE(reaches(session, "require('" + module + "')")) << module << " by require";
	}
	for (const char* name : { "load", "loadstring", "loadfile", "dofile", "rawset", "string.dump", "package.loadlib" })
	{
		EXPECT_FALSE(reaches(session, name)) << name;
	}
	// Only the loaders of Lua source are left: none that opens a native library.
	EXPECT_TRUE(reaches(session, "#package.loaders == 2"));
	EXPECT_TRUE(reaches(session, "package.cpath == ''"));
}

TEST(LuaSession, ARuleStillHasWhatTheRulesUse)
{
	lua_session session;
	for (const char* name : { "require", "rawget", "pcall", "string.format", "table.insert", "math.floor", "setmetatable" })
	{
		EXPECT_TRUE(reaches(session, name)) << name;
	}
}
