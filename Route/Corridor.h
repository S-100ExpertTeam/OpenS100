#pragma once
// The corridor a route is to be sailed in: the cross-track limits either side of every leg,
// joined at the waypoints so that the lines run on without a break.
//
// On the inside of a turn the two legs' limit lines cross and are cut at the crossing; on the
// outside they part, and the gap is closed with an arc about the waypoint. Where the limit
// changes from one leg to the next, a short connector steps across at the waypoint. The same
// lines give each leg a closed ring, which is what a route check looks inside.
//
// Ported from opens100-web packages/core/src/route/corridor.ts.
#include "Route.h"

#include <span>
#include <vector>

namespace s100::route
{
	enum class CorridorSide { Port, Starboard };

	// A limit line along the leg, a connector across a change of limit, or an arc round the
	// outside of a turn.
	enum class CorridorLineKind { Limit, Connector, Arc };

	struct CorridorLine
	{
		std::size_t legIndex = 0;   // index of the waypoint the leg reaches
		CorridorSide side = CorridorSide::Port;
		CorridorLineKind kind = CorridorLineKind::Limit;
		std::vector<Position> positions;
	};

	struct LegCorridor
	{
		std::size_t legIndex = 0;
		// Closed ring: the last position is the first.
		std::vector<Position> ring;
	};

	struct RouteCorridor
	{
		std::vector<CorridorLine> lines;
		// One per leg that has a length; a leg between coincident waypoints has none.
		std::vector<LegCorridor> legs;
	};

	// The corridor of the whole route.
	[[nodiscard]] RouteCorridor RouteCorridorOf(std::span<const Waypoint> route);

	// Nautical miles across the corridor at the waypoint a leg reaches: both limits together.
	[[nodiscard]] double CorridorWidth(const Waypoint& waypoint);

	// How far off the line of the leg `from`->`to` a position is, in nautical miles: negative to
	// port, positive to starboard.
	[[nodiscard]] double CrossTrackDistance(Position from, Position to, Position position);
}
