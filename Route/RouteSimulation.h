#pragma once
// Sailing a route as it is planned, for a simulated own ship: where a ship is that has sailed
// so many miles of the route, and how far it has come some seconds later at the planned speed
// of each leg. The legs are the rhumb lines between the waypoints, as in Route.h; no time is
// allowed for the turns.

#include "Route.h"

#include <cstddef>
#include <optional>
#include <span>

namespace s100::route
{
	struct RouteProgress
	{
		Position position;
		double course = 0.0;       // of the leg the ship is on, degrees true
		std::size_t toIndex = 0;   // the waypoint it is heading for
		double speed = 0.0;        // planned on that leg, knots; 0 when the leg has none
		bool finished = false;     // at the last waypoint

		friend bool operator==(const RouteProgress&, const RouteProgress&) = default;
	};

	// Where a ship is after `distance` nautical miles of the route. Before the start it is at the
	// first waypoint, past the end at the last. Nothing for a route of fewer than two waypoints.
	[[nodiscard]] std::optional<RouteProgress> RouteProgressAt(std::span<const Waypoint> route, double distance);

	// The distance sailed `seconds` after `distance` was, at the planned speed of each leg
	// (`defaultSpeed` knots on a leg that has none). Not past the end of the route.
	[[nodiscard]] double AdvanceAlongRoute(std::span<const Waypoint> route, double distance, double seconds, double defaultSpeed);
}
