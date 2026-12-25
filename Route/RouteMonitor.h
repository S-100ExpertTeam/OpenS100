#pragma once
// Watching the ship against the route (MSC.530(106) 11.4): how far off the leg she is and to
// which side, how far and which way to the next waypoint, when she will get there, and what
// to raise - off the track past the cross-track limit, a turn coming up, the end of the route
// near.
//
// Reads a fix and nothing else of the ship. Which leg is active is the say of the tracker
// (RouteTracker.h); the monitor only measures against it.
//
// Ported from opens100-web packages/core/src/route/route-monitor.ts. Times are seconds.
#include "Corridor.h"
#include "OwnShipFix.h"
#include "Route.h"

#include <optional>
#include <span>
#include <vector>

namespace s100::route
{
	struct RouteMonitorSettings
	{
		// Minutes before the wheel-over point at which the turn is announced.
		double approachMinutes = 3.0;
		// Minutes before the last waypoint at which the end of the route is announced.
		double endOfRouteMinutes = 6.0;
	};

	enum class RouteAlarm { OffTrack, WaypointApproach, EndOfRoute };

	[[nodiscard]] const char* RouteAlarmName(RouteAlarm alarm);

	struct RouteMonitorState
	{
		// Index of the waypoint the active leg reaches.
		std::size_t activeLeg = 0;
		// Cross-track error in metres, negative to port of the leg.
		double xte = 0.0;
		// The limit of the leg on the side she is off to, in metres.
		double xteLimit = 0.0;
		// Nautical miles and degrees true to the next waypoint.
		double dtw = 0.0;
		double btw = 0.0;
		// The course of the leg, degrees true.
		double course = 0.0;
		// Seconds to the next waypoint at the present speed over the ground; none when stopped.
		std::optional<double> ttg;
		// The time of the fix and `ttg` together.
		std::optional<double> eta;
		// Nautical miles to the wheel-over point of the turn at the next waypoint; none without a turn.
		std::optional<double> distanceToWheelOver;
		std::vector<RouteAlarm> alarms;
	};

	struct RouteMonitorInput
	{
		OwnShipFix fix;
		// From the tracker: the waypoint being made for.
		std::optional<std::size_t> targetIndex;
		// The turn at it is in hand: the cross-track error is read against whichever of this
		// leg and the next she is nearer.
		bool alteringCourse = false;
		std::optional<double> distanceToWheelOver;
		RouteMonitorSettings settings;
	};

	// Nothing with no leg.
	[[nodiscard]] std::optional<RouteMonitorState> MonitorRoute(std::span<const Waypoint> route, const RouteMonitorInput& input);

	// The areas to watch for dangers while on `activeLeg`: its corridor and that of the next
	// leg, which is where the ship is bound (S-98 11.9.6).
	[[nodiscard]] std::vector<LegCorridor> RouteMonitorAreas(std::span<const Waypoint> route, std::optional<std::size_t> activeLeg);
}
