#pragma once

#include "../SystemDatabase/Importer.h"

#include <filesystem>
#include <string>
#include <vector>

class CWnd;

namespace GISLibrary
{
	class SystemDatabaseSession;
}

// Helpers shared by the Dataset Manager tabs, which are thin views of the System Database
// (Documents/TechDocs/2026-11-10-system-database.md, SDB-7).
namespace DatasetManagerUi
{
	// The application's System Database; null (after telling the user) when it could not be opened.
	GISLibrary::SystemDatabaseSession* Session(CWnd* parent);

	// One message box summing up what an import did, listing the files that were not installed.
	// `notes` (UTF-8) come first and are information; `problems` make it a warning.
	void Report(CWnd* parent, const std::vector<s100::sdb::ImportResult>& results, const std::vector<std::string>& problems = {},
		const std::vector<std::string>& notes = {});

	// Asks before removing installed resources; true to go ahead.
	bool ConfirmRemoval(CWnd* parent, std::size_t count);

	// Shows the file in Explorer.
	void ShowInFolder(const std::filesystem::path& file);

	// The paths dropped on a window.
	std::vector<std::filesystem::path> DroppedFiles(void* dropInfo);

	std::wstring Widen(const std::string& utf8);

	// A small window over the Dataset Manager that says an import is under way: what is being
	// installed and how far it has got. It is on the screen as soon as it is made, before any
	// file is read. The import runs on the thread of the windows, so the window is kept alive
	// from the calls made here: the manager is disabled meanwhile and only this window is served.
	class ProgressWindow
	{
	public:
		explicit ProgressWindow(CWnd* owner);
		~ProgressWindow();
		ProgressWindow(const ProgressWindow&) = delete;
		ProgressWindow& operator=(const ProgressWindow&) = delete;

		// What is being worked on (a folder, an exchange set); the count starts again.
		void Source(const std::filesystem::path& source);
		// `done` of `total` are installed.
		void Step(std::size_t done, std::size_t total);
		// A line in place of the count, for work that is not counted.
		void Note(const std::wstring& text);

	private:
		void Serve();

		HWND disabled_ = nullptr;   // the window of the manager, enabled again at the end
		HWND window_ = nullptr;
		HWND source_ = nullptr;
		HWND count_ = nullptr;
		HWND bar_ = nullptr;
	};
}
