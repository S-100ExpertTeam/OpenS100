// What a portrayal rule can reach in a Lua session (lua_session): the rules of a portrayal
// catalogue come with the data, so the session keeps the operating system away from them.
#include <stdexcept>
#include <fstream>
#include <filesystem>
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "FeatureCatalog/FeatureCatalogue.h"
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

// A rule file, and one it requires, are found in a folder whose name the code page of the system
// may not have.
TEST(LuaSession, ReadsRulesFromAFolderOfAnyName)
{
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / std::filesystem::path(u8"opens100-rules-\uD55C\uAE00-\u03B1");
	std::filesystem::create_directories(folder / "sub");
	std::ofstream(folder / "main.lua") << "\xEF\xBB\xBFrequire 'sub.other'\nfunction Answer() return Other() end\n";
	std::ofstream(folder / "sub" / "other.lua") << "function Other() return 'found' end\n";
	std::ofstream(folder / "compiled.lua", std::ios::binary) << "\x1bLJ\x02";
	const auto utf8 = [](const std::filesystem::path& path) {
		const std::u8string text = path.generic_u8string();
		return std::string(text.begin(), text.end());
	};
	{
		lua_session session;
		session.set_field("package", "path", utf8(folder) + "/?.lua");
		session.load_file(utf8(folder / "main.lua"));
		EXPECT_EQ(session.call<std::string>("Answer"), "found");
		// Bytecode is not checked by the interpreter, so it is not run.
		session.load_string("accepted = tostring(pcall(require, 'compiled')) function Accepted() return accepted end");
		EXPECT_EQ(session.call<std::string>("Accepted"), "false");
		session.load_string("accepted = tostring(pcall(require, 'missing'))");
		EXPECT_EQ(session.call<std::string>("Accepted"), "false");
	}
	std::filesystem::remove_all(folder);
}

// A catalogue whose rules lack a function is reported; the process goes on.
TEST(LuaSession, ThrowsForAFunctionTheRulesDoNotHave)
{
	lua_session session;
	EXPECT_THROW((void)session.call("NoSuchFunction"), std::runtime_error);
	EXPECT_THROW(session.set_field("no_such_table", "field", "value"), std::runtime_error);
}

TEST(FeatureCatalogue, IsReadFromAFolderOfAnyName)
{
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / std::filesystem::path(u8"opens100-fc-\uD55C\uAE00-\u03B1");
	std::filesystem::create_directories(folder);
	const std::filesystem::path file = folder / "S-101_FC.xml";
	std::filesystem::copy_file(testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml", file, std::filesystem::copy_options::overwrite_existing);
	{
		FeatureCatalogue catalogue;
		EXPECT_TRUE(catalogue.Read(file.wstring()));
		EXPECT_EQ(catalogue.getProductId(), "S-101");
	}
	std::filesystem::remove_all(folder);
}
