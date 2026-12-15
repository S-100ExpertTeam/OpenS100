#include "pch.h"
#include "DatasetManagerUi.h"
#include "OpenS100.h"

#include "../GISLibrary/SystemDatabaseSession.h"
#include "../GeoMetryLibrary/TextCodec.h"

#include <shellapi.h>

#include <array>
#include <format>

namespace DatasetManagerUi
{
	GISLibrary::SystemDatabaseSession* Session(CWnd* parent)
	{
		if (!theApp.systemDatabase && parent)
		{
			parent->MessageBox(L"The System Database could not be opened; see the message shown at start-up.",
				L"Dataset Manager", MB_ICONWARNING);
		}
		return theApp.systemDatabase.get();
	}

	std::wstring Widen(const std::string& utf8)
	{
		return s100::text::ToWide(utf8);
	}

	void Report(CWnd* parent, const std::vector<s100::sdb::ImportResult>& results, const std::vector<std::string>& problems,
		const std::vector<std::string>& notes)
	{
		using s100::sdb::ImportOutcome;
		std::array<std::size_t, 7> counts{};
		for (const auto& result : results)
		{
			++counts[static_cast<std::size_t>(result.outcome)];
		}
		std::wstring text;
		for (const auto& note : notes)
		{
			text += Widen(note) + L"\n";
		}
		text += std::format(L"Added {}, replaced {}, updates {}, cancelled {}, removed {}, unchanged {}, not installed {}.",
			counts[static_cast<int>(ImportOutcome::Added)], counts[static_cast<int>(ImportOutcome::Replaced)],
			counts[static_cast<int>(ImportOutcome::UpdateAdded)], counts[static_cast<int>(ImportOutcome::Cancelled)],
			counts[static_cast<int>(ImportOutcome::Removed)], counts[static_cast<int>(ImportOutcome::Unchanged)],
			counts[static_cast<int>(ImportOutcome::Rejected)]);

		constexpr std::size_t listed = 12;
		std::size_t shown = 0;
		for (const auto& result : results)
		{
			if (result.outcome != ImportOutcome::Rejected)
			{
				continue;
			}
			if (shown++ == listed)
			{
				text += L"\n...";
				break;
			}
			text += L"\n" + result.source.filename().wstring() + L": " + Widen(result.message);
		}
		for (const auto& problem : problems)
		{
			text += L"\n" + Widen(problem);
		}
		const bool trouble = counts[static_cast<int>(ImportOutcome::Rejected)] > 0 || !problems.empty();
		if (parent)
		{
			parent->MessageBox(text.c_str(), L"Dataset Manager", trouble ? MB_ICONWARNING : MB_ICONINFORMATION);
		}
	}

	bool ConfirmRemoval(CWnd* parent, std::size_t count)
	{
		const std::wstring text = std::format(L"Remove {} item(s) from the System Database?\n"
			L"Their copies in the System Database are deleted; the files you imported them from are not touched.", count);
		return parent && parent->MessageBox(text.c_str(), L"Dataset Manager", MB_ICONQUESTION | MB_OKCANCEL) == IDOK;
	}

	void ShowInFolder(const std::filesystem::path& file)
	{
		const std::wstring arguments = L"/select,\"" + file.wstring() + L"\"";
		::ShellExecuteW(nullptr, L"open", L"explorer.exe", arguments.c_str(), nullptr, SW_SHOWNORMAL);
	}

	std::vector<std::filesystem::path> DroppedFiles(void* dropInfo)
	{
		const auto drop = static_cast<HDROP>(dropInfo);
		std::vector<std::filesystem::path> files;
		const UINT count = ::DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
		for (UINT i = 0; i < count; ++i)
		{
			std::wstring name(::DragQueryFileW(drop, i, nullptr, 0), L'\0');
			::DragQueryFileW(drop, i, name.data(), static_cast<UINT>(name.size() + 1));
			files.emplace_back(name);
		}
		return files;
	}

	ProgressWindow::ProgressWindow(CWnd* owner)
	{
		const HWND root = owner ? ::GetAncestor(owner->GetSafeHwnd(), GA_ROOT) : nullptr;
		const UINT dpi = root ? ::GetDpiForWindow(root) : USER_DEFAULT_SCREEN_DPI;
		const auto px = [dpi](int at96) { return ::MulDiv(at96, static_cast<int>(dpi), USER_DEFAULT_SCREEN_DPI); };

		constexpr DWORD style = WS_POPUP | WS_CAPTION;
		constexpr DWORD exStyle = WS_EX_DLGMODALFRAME;
		RECT frame{ 0, 0, px(440), px(96) };
		::AdjustWindowRectExForDpi(&frame, style, FALSE, exStyle, dpi);
		const int width = frame.right - frame.left;
		const int height = frame.bottom - frame.top;

		// Over the middle of the manager, or of the screen when there is none.
		RECT over{ 0, 0, ::GetSystemMetrics(SM_CXSCREEN), ::GetSystemMetrics(SM_CYSCREEN) };
		if (root)
		{
			::GetWindowRect(root, &over);
		}
		const int left = over.left + (over.right - over.left - width) / 2;
		const int top = over.top + (over.bottom - over.top - height) / 2;

		// The dialog class without a dialog procedure: a frame that paints itself and no more.
		window_ = ::CreateWindowExW(exStyle, WC_DIALOG, L"Dataset Manager", style, left, top, width, height, root, nullptr,
			AfxGetInstanceHandle(), nullptr);
		if (!window_)
		{
			return;
		}
		const int margin = px(14);
		const int inner = px(440) - 2 * margin;
		const auto child = [&](const wchar_t* type, DWORD childStyle, int y, int h) {
			return ::CreateWindowExW(0, type, L"", WS_CHILD | WS_VISIBLE | childStyle, margin, px(y), inner, px(h), window_,
				nullptr, AfxGetInstanceHandle(), nullptr);
		};
		source_ = child(WC_STATICW, SS_NOPREFIX | SS_PATHELLIPSIS, 12, 18);
		count_ = child(WC_STATICW, SS_NOPREFIX, 34, 18);
		bar_ = child(PROGRESS_CLASSW, 0, 62, 18);

		const WPARAM font = owner ? static_cast<WPARAM>(owner->SendMessage(WM_GETFONT)) : 0;
		for (const HWND control : { source_, count_ })
		{
			::SendMessageW(control, WM_SETFONT, font, FALSE);
		}
		::SetWindowTextW(count_, L"Starting...");

		// As a modal window does: the manager takes no input while files are installed.
		if (root && ::IsWindowEnabled(root))
		{
			::EnableWindow(root, FALSE);
			disabled_ = root;
		}
		::ShowWindow(window_, SW_SHOW);
		Serve();
	}

	ProgressWindow::~ProgressWindow()
	{
		// Enabled first, so that the manager is the window made active when this one goes.
		if (disabled_)
		{
			::EnableWindow(disabled_, TRUE);
		}
		if (window_)
		{
			::DestroyWindow(window_);
		}
	}

	void ProgressWindow::Source(const std::filesystem::path& source)
	{
		::SetWindowTextW(source_, source.c_str());
		::SetWindowTextW(count_, L"Looking through it...");
		::SendMessageW(bar_, PBM_SETPOS, 0, 0);
		Serve();
	}

	void ProgressWindow::Step(std::size_t done, std::size_t total)
	{
		::SetWindowTextW(count_, std::format(L"Installing {} of {}", done, total).c_str());
		::SendMessageW(bar_, PBM_SETRANGE32, 0, static_cast<LPARAM>(total));
		::SendMessageW(bar_, PBM_SETPOS, static_cast<WPARAM>(done), 0);
		Serve();
	}

	void ProgressWindow::Note(const std::wstring& text)
	{
		::SetWindowTextW(count_, text.c_str());
		Serve();
	}

	void ProgressWindow::Serve()
	{
		if (!window_)
		{
			return;
		}
		// Only the messages of this window and its controls: nothing else in the application
		// runs in the middle of an import, and Windows sees a thread that still answers.
		MSG message;
		while (::PeekMessageW(&message, window_, 0, 0, PM_REMOVE))
		{
			::TranslateMessage(&message);
			::DispatchMessageW(&message);
		}
		::RedrawWindow(window_, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
	}
}
