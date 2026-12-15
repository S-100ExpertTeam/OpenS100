#pragma once
// What is drawn of a planned route: the cross-track limits either side, the legs between the
// waypoints, the arc of each turn, the waypoints, the action points, and along each leg its
// course and length. A list of items in the order they are drawn, every one in positions: a
// view projects them and draws them (GISLibrary/RouteLayer), and a hit test finds them
// (RouteHitTest.h).
//
// From opens100-web packages/openlayers/src/route-layer.ts (redraw), lowered out of the map
// library as docs/plans/route-edit-core-plan.md has it. What a route check found is not here
// yet: there is no route check in this library.
#include "Corridor.h"
#include "Route.h"

#include <span>
#include <string>
#include <vector>

namespace s100::route
{
	enum class RouteSceneKind
	{
		Limit,         // a line of the corridor
		Leg,           // from the end of one turn to the start of the next
		LegLabel,      // at the middle of a leg: its course over its length, speed and rate of turn
		Turn,          // the arc at an intermediate waypoint
		Waypoint,
		ActionRadius,  // the ring an action point is due within
		ActionPoint,
	};

	struct RouteSceneItem
	{
		RouteSceneKind kind = RouteSceneKind::Waypoint;
		// The waypoint's index; for a leg, a limit and a leg label, the index of the waypoint the
		// leg reaches; for an action point, its index among the action points.
		std::size_t index = 0;
		// One position for a waypoint, an action point and a leg label; a line for the others (a
		// closed ring for an action radius).
		std::vector<Position> positions;
		std::string name;                          // Waypoint, ActionPoint
		CorridorSide side = CorridorSide::Port;    // Limit
		double bearing = 0.0;                      // LegLabel: the course of the leg
		std::string upper;                         // LegLabel: "045 deg"
		std::string lower;                         // LegLabel: "12.34 NM - 10.0 kn - 9.5 deg/min"
		std::string action;                        // ActionPoint: the required action
	};

	// The items of a route and its action points, in the order they are drawn.
	[[nodiscard]] std::vector<RouteSceneItem> BuildRouteScene(std::span<const Waypoint> route, std::span<const ActionPoint> actionPoints = {});

	// "045 deg", or "045.5 deg" with a digit asked for: three digits, as a bearing is written.
	[[nodiscard]] std::string FormatRouteBearing(double degrees, int fractionDigits = 0);

	// A distance the way it is read out: in nautical miles to two places ("12.34 NM"), in metres
	// when it is under a tenth of a mile ("150 m").
	[[nodiscard]] std::string FormatRouteDistance(double nauticalMiles);

	// "37 deg00.000'N  126 deg30.000'E": degrees and minutes to `decimals` places.
	[[nodiscard]] std::string FormatRoutePosition(Position position, int decimals = 3);

	// The label of a waypoint: "WP 3", with its name on a second line when it has one.
	[[nodiscard]] std::string WaypointLabel(std::size_t index, const std::string& name);
}
