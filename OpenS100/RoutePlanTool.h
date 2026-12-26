#pragma once
// Planning a route on the chart of a view and checking it against the charts.
//
//   R            lay a route: each click puts the next waypoint down; R, Escape or a right click stops
//   drag         a waypoint to move it, a leg to put a waypoint into it
//   click        a waypoint to select it; Delete or Backspace takes it off
//   right click  on a waypoint or a leg: the same on a menu
//   Shift+R      takes the route off the chart
//   M            sails the route with a simulated own ship and monitors it; M again stops
//   U            the Uncertainty selector on and off (also in the settings)
//
// Every change to the route checks it again (GISLibrary/RouteCheck.h): the corridor of each leg
// is searched for what the portrayal rules of the open cells flagged with an alert. What was
// found is highlighted inside the corridor and listed leg by leg in a box at the corner of the
// view.
//
// While the route is monitored (Route/RouteTracker.h, RouteMonitor.h) the box reads the leg, the
// cross-track error, the distance, bearing and time to the waypoint and the alarms of the route;
// the charts are checked in the corridors of the leg sailed and of the next, and in the area in
// front of the ship, where the safety contour is an alarm (S-98 11.9.6). The viewer has no
// sensors: own ship is a simulated one that steers what the tracker orders, many times faster
// than the clock.
//
// With the Uncertainty selector on (S-98 11.9.10) the corridors and the area in front of the
// ship are made wider by as much as the charts say their positions may be out - the zone of
// confidence of the QualityOfBathymetricData under them. The wider corridors are drawn dashed
// and the box says by how much.
//
// A chart that opens its cells as the view needs them (the System Database, an exchange set) is
// asked for the cells along the whole route, so the legs off the screen are checked too, and
// against the largest scale there is rather than the one the view happens to show. The box says
// how many cells were opened for it.
//
// The view turns its mouse, key and timer messages into the calls here and draws with Draw.

#include "../GISLibrary/AlertCatalogue.h"
#include "../GISLibrary/IRenderer.h"
#include "../GISLibrary/RouteCheck.h"
#include "../GISLibrary/RouteCheckLayer.h"
#include "../Route/RouteEdit.h"
#include "../Route/RouteMonitor.h"
#include "../Route/RouteTracker.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class CGISLibraryApp;
class CWnd;
class Scaler;
class PortrayalCatalogue;

class RoutePlanTool
{
public:
	RoutePlanTool();
	~RoutePlanTool();

	[[nodiscard]] bool HasRoute() const;
	// The route there is, or null.
	[[nodiscard]] const s100::route::Route* CurrentRoute() const;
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

	// M: own ship is put at the first waypoint and sails the route, or the monitoring stops.
	// False when there is no route to sail.
	bool ToggleMonitoring(CGISLibraryApp& gis);
	[[nodiscard]] bool Monitoring() const { return tracker != nullptr; }
	// So much time went by on the clock: the simulated ship sails on and is watched again.
	// True when there is something new to draw.
	bool Tick(double seconds);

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

	// Cells checked that the view does not show, and those along the route left unopened
	// because there were too many.
	std::size_t beyondView = 0;
	std::size_t leftOut = 0;

	// The distance either side of the route that its legs have now, in nautical miles.
	double distance = 0.5;
	// The Uncertainty selector as the route was last checked with it.
	bool uncertainty = false;

	// Monitoring: the tracker is there while the route is monitored.
	std::unique_ptr<s100::route::RouteTracker> tracker;
	s100::route::OwnShipFix fix;
	std::optional<double> rateOfTurnLimit;
	bool arrived = false;
	std::optional<s100::route::RouteMonitorState> watch;
	s100::route::RouteMonitorCheck ahead;

	void StopMonitoring();
	// Reads the ship against the route and the charts where she is now.
	void Watch();
	void DrawMonitoring(s100::render::IRenderer& renderer, Scaler& scaler);

	void Ensure(CGISLibraryApp& gis);
	// Gives the route the check distance and the Uncertainty selector of the settings when
	// they have changed.
	void TakeCheckDistance();
	[[nodiscard]] s100::route::RouteMonitorCheckOptions Options() const;
	// The wider corridors searched with the Uncertainty selector on.
	void DrawExtended(s100::render::IRenderer& renderer, Scaler& scaler, const s100::route::RouteCheckResult& result);
	void Recheck();
	void DrawBox(s100::render::IRenderer& renderer, const CRect& view);
};
