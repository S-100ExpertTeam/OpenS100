#pragma once
// Planning a route on the chart of a view and checking it against the charts.
//
//   R            lay a route: each click puts the next waypoint down; R, Escape or a right click stops
//   drag         a waypoint to move it, a leg to put a waypoint into it
//   click        a waypoint to select it; Delete or Backspace takes it off
//   right click  on a waypoint or a leg: the same on a menu
//   Shift+R      takes the route off the chart
//
// Every change to the route checks it again (GISLibrary/RouteCheck.h): the corridor of each leg
// is searched for what the portrayal rules of the open cells flagged with an alert. What was
// found is highlighted inside the corridor and listed leg by leg in a box at the corner of the
// view.
//
// The view turns its mouse and key messages into the calls here and draws with Draw.

#include "../GISLibrary/AlertCatalogue.h"
#include "../GISLibrary/IRenderer.h"
#include "../GISLibrary/RouteCheck.h"
#include "../GISLibrary/RouteCheckLayer.h"
#include "../Route/RouteEdit.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class CGISLibraryApp;
class CWnd;
class PortrayalCatalogue;

class RoutePlanTool
{
public:
	RoutePlanTool();
	~RoutePlanTool();

	[[nodiscard]] bool HasRoute() const;
	[[nodiscard]] bool Laying() const;
	[[nodiscard]] const s100::route::RouteCheckResult& Check() const { return check; }

	// R: starts laying, or stops it.
	void ToggleLaying(CGISLibraryApp& gis);
	// Shift+R: no route.
	void Clear(CGISLibraryApp& gis);

	// The button went down. True when a waypoint or a leg was taken hold of: the view then
	// leaves its map where it is and hands the moves and the release here.
	bool ButtonDown(CGISLibraryApp& gis, CPoint point);
	void DragMove(CGISLibraryApp& gis, CPoint point);
	void DragEnd(CGISLibraryApp& gis, CPoint point);
	// The pointer moved with no button down.
	void PointerMove(CGISLibraryApp& gis, CPoint point);
	// A click that was not a drag. True when it was the route's: a waypoint put down or selected.
	bool Click(CGISLibraryApp& gis, CPoint point);
	// True when the right click was the route's (it ended the laying, or a menu was shown).
	bool RightClick(CGISLibraryApp& gis, CWnd& view, CPoint point);
	// True when the key was used.
	bool Key(CGISLibraryApp& gis, s100::route::RouteEditKey key);

	// The cells on the chart may have changed, or been portrayed again: the route is checked
	// again when they have.
	void ChartsMayHaveChanged(CGISLibraryApp& gis);

	// The highlights, the route, the guide of a route being laid and the box of the check.
	void Draw(CGISLibraryApp& gis, HDC deviceContext, const CRect& view);

private:
	std::unique_ptr<s100::route::RouteEditSession> session;
	s100::route::RouteCheckResult check;

	// The flagged geometry of the cells, and what it was taken from.
	std::vector<s100::alert::AlertSource> sources;
	std::vector<std::pair<const void*, std::size_t>> sourcesOf;
	// The alert catalogue of each portrayal catalogue, by its folder. Nodes of a map stay put.
	std::map<std::string, std::optional<s100::alert::AlertCatalogue>> catalogues;

	// The portrayal catalogue of the cells checked: the highlights are drawn with its symbols
	// and in the colours of its palette. Null with no cell on the chart.
	PortrayalCatalogue* portrayal = nullptr;
	GISLibrary::RouteCheckStyle style;
	std::string styleOf;   // the palette `style` was read for

	// The distance either side of the route that its legs have now, in nautical miles.
	double distance = 0.5;

	void Ensure(CGISLibraryApp& gis);
	// Gives the route the check distance of the settings when that has changed.
	void TakeCheckDistance();
	void Recheck();
	void DrawBox(s100::render::IRenderer& renderer, const CRect& view);
};
