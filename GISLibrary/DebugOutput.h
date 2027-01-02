#pragma once
#include <functional>
#include <string_view>

namespace GISLibrary
{
	// Diagnostic text for a developer: the debugger output window on Windows, stderr elsewhere.
	void DebugOutput(std::string_view text);
	void DebugOutput(std::wstring_view text);

	// Gives the text (UTF-8) to the application too, and that of the portrayal rules; null ends
	// it. It is called on whichever thread has something to say, one call at a time.
	void SetDebugListener(std::function<void(std::string_view)> listener);
}
