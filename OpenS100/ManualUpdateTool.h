#pragma once
// Manual updates on the chart of a view (S-98 11.11.1, Appendix A).
//
//   E            the menu: the symbols of Appendix A to add, and the list of the updates
//   click        while adding: a point symbol is put down; a line or an area gets its next point
//   right click  or Enter: the line or the area is finished (Backspace takes the last point off)
//   Escape       nothing is added
//   click        on an update of the chart: its details, or remove it from the display
//
// What is entered is a feature of the Manual Updates feature catalogue of S-98 with the
// attributes the mariner gives it, the time it was entered and what was written about it. The
// updates are a layer of their own, "Manual updates", drawn with the portrayal catalogue of
// S-98: its features take part in the route check like those of a chart. An update removed from
// the display is kept in the list until the next voyage is begun there.
//
// The list is kept in ProgramData\data\manual_updates.xml.

#include "../GISLibrary/ManualUpdates.h"

#include <filesystem>
#include <functional>
#include <vector>

class CGISLibraryApp;
class CWnd;

class ManualUpdateTool
{
public:
	// The view draws its chart again, and what lists the layers is told of them.
	std::function<void()> onChanged;

	// The catalogues and the list are read and the layer is made. Nothing happens, and E says
	// why, when the catalogues are not there.
	void Open(CGISLibraryApp& gis, const std::filesystem::path& catalogueFolder, const std::filesystem::path& listFile);
	// The layer is made again from the list: after the layers were opened again, or a setting
	// the rules read was changed.
	void Sync(CGISLibraryApp& gis);

	// E.
	void Menu(CGISLibraryApp& gis, CWnd& view);
	// The list, with what can be done to an update.
	void ShowList(CGISLibraryApp& gis, CWnd& view);

	[[nodiscard]] bool Adding() const { return adding >= 0; }
	// True when the click was used.
	bool Click(CGISLibraryApp& gis, CWnd& view, CPoint point);
	bool RightClick(CGISLibraryApp& gis, CWnd& view, CPoint point);
	// True when there is something new to draw.
	bool PointerMove(CPoint point);
	// Escape, Enter and Backspace while adding. True when the key was used.
	bool Key(CGISLibraryApp& gis, CWnd& view, UINT key);

	// What is being added.
	void Draw(CGISLibraryApp& gis, HDC deviceContext);

	[[nodiscard]] const GISLibrary::ManualUpdates& Updates() const { return updates; }

private:
	GISLibrary::ManualUpdateCatalogues catalogues;
	GISLibrary::ManualUpdates updates;
	std::filesystem::path file;

	// The symbol being added (an index of ManualUpdateSymbols), or -1.
	int adding = -1;
	std::vector<std::pair<double, double>> positions;   // longitude, latitude
	CPoint pointer{ -1, -1 };

	void Finish(CGISLibraryApp& gis, CWnd& view);
	void Changed(CGISLibraryApp& gis);
	// The update of the chart under the point, or 0.
	[[nodiscard]] int UpdateAt(CGISLibraryApp& gis, CPoint point) const;
	// The dialog of an update. False when it was cancelled.
	bool Edit(CWnd& view, GISLibrary::ManualUpdate& update, bool isNew);

	friend class ManualUpdateListDialog;
};
