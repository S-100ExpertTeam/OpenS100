#include "stdafx.h"
#include "DebugOutput.h"

#include "../GeoMetryLibrary/TextCodec.h"
#include "../LuaScriptingReference/LuaScriptingReference.h"

#include <iostream>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#endif
#include <string>

namespace
{
	std::recursive_mutex listening;
	std::function<void(std::string_view)> heard;

	void Tell(std::string_view text)
	{
		const std::lock_guard<std::recursive_mutex> lock(listening);
		if (heard)
		{
			heard(text);
		}
	}
}

namespace GISLibrary
{
	void SetDebugListener(std::function<void(std::string_view)> listener)
	{
		const std::lock_guard<std::recursive_mutex> lock(listening);
		heard = std::move(listener);
		set_lua_error_listener(heard ? +[](const char* text) { Tell(text); } : nullptr);
	}

	void DebugOutput(std::string_view text)
	{
		Tell(text);
#ifdef _WIN32
		::OutputDebugStringA(std::string(text).c_str());
#else
		std::clog << text;
#endif
	}

	void DebugOutput(std::wstring_view text)
	{
		Tell(s100::text::ToUtf8(text));
#ifdef _WIN32
		::OutputDebugStringW(std::wstring(text).c_str());
#else
		std::clog << s100::text::ToUtf8(text);
#endif
	}
}
