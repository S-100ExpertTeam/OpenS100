#pragma once
// The turn at a waypoint: how far the course changes, where a ship turning on the planned
// radius leaves one leg and joins the next, and the arc she follows between. What the chart
// draws at a waypoint and what a route tracker steers by.
//
// Ported from opens100-web packages/core/src/route/turn.ts.
#include "S421Model.h"

#include <optional>
#include <vector>

namespace s100::route
{
	// The change of course at `at`, from the leg that arrives from `from` to the leg that leaves
	// for `to`: degrees in (-180, 180], positive to starboard. The legs are rhumb lines, so their
	// courses are rhumb line bearings.
	[[nodiscard]] double TurnAngle(Position from, Position at, Position to);

	// Nautical miles from where a turn of `turnAngleDegrees` on `radius` leaves the leg to the
	// waypoint: r * tan(angle / 2).
	[[nodiscard]] double TurnPointToWaypointDistance(double radius, double turnAngleDegrees);

	// Degrees per minute a ship at `speed` knots turns on `radius` nautical miles; infinity for
	// no radius.
	[[nodiscard]] double RateOfTurnForRadius(double speed, double radius);

	struct TurnGeometry
	{
		// Where the turn leaves the incoming leg and where it joins the outgoing one.
		Position start;
		Position end;
		Position centre;
		// Nautical miles from `start` (and from `end`) to the waypoint.
		double tangentDistance = 0.0;
		// The arc from `start` to `end`.
		std::vector<Position> arc;
	};

	// The turn at `at` on `radius` nautical miles, drawn as `steps` chords; nothing when the course
	// barely changes or a leg is too short to hold the turn's tangent.
	[[nodiscard]] std::optional<TurnGeometry> TurnGeometryAt(Position from, Position at, Position to, double radius, int steps = 32);
}
