#pragma once
// Checking a planned route against the charts (MSC.530(106) A11.3, S-98 11.9.6): every leg's
// corridor is searched for the geometry the portrayal rules flagged with an alert, in the Alert
// Catalogue's route planning mode, where a safety contour is an indication rather than the alarm
// it is under way. The corridor is what RouteCorridorOf gives and a route layer draws, so what
// the check finds is what the mariner sees inside the limit lines.
//
// Ported from opens100-web packages/core/src/route/route-check.ts. It is here and not in the
// route module because that module knows nothing of charts.
#include "AlertDetection.h"

#include "../Route/OwnShipFix.h"
#include "../Route/Route.h"

#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace s100::route
{
	struct RouteCheckOptions
	{
		// The mariner's choice of priority by alert id, where the catalogue offers one.
		std::map<std::string, alert::AlertPriority> priorities;
		std::set<int> hiddenViewingGroups;
		// The alerts raised by coming near the boundary of an area and not by being in it: the
		// prohibited areas and the areas with special conditions (MSC.530(106) 11.3.7, 11.4.4).
		// A route through a wide caution area is flagged where it crosses into or out of it.
		std::set<std::string> boundaryAlerts{ "ProhAre" };
	};

	struct LegCheck
	{
		// Index of the waypoint the leg reaches.
		std::size_t legIndex = 0;
		// The corridor searched.
		std::vector<Position> area;
		// Most urgent first; range and bearing are from the start of the leg.
		std::vector<alert::DetectedAlert> alerts;
	};

	struct RouteCheckResult
	{
		std::vector<LegCheck> legs;
		// Every alert raised on any leg, once per feature and alert, most urgent first.
		std::vector<alert::DetectedAlert> alerts;
		std::optional<alert::AlertPriority> highestPriority;
	};

	[[nodiscard]] RouteCheckResult CheckRoute(std::span<const Waypoint> route, std::span<const alert::AlertSource> sources,
		const RouteCheckOptions& options = {});

	struct RouteMonitorCheckOptions : RouteCheckOptions
	{
		// The area in front of the ship that is searched: along her course made good, as long
		// as she runs in so many minutes.
		alert::LookAheadSettings lookAhead;
	};

	struct RouteMonitorCheck
	{
		// The legs watched and everything found on them or ahead of the ship, most urgent first.
		RouteCheckResult check;
		// The area searched in front of the ship, a closed ring.
		std::vector<Position> lookAhead;
		// What lies in it, at the priorities of the route monitoring mode.
		std::vector<alert::DetectedAlert> ahead;
	};

	// Checking while the route is sailed (MSC.530(106) 11.4, S-98 11.9.6). Two areas are
	// searched: the corridors of the leg the ship is on and of the next (`activeLeg` is the
	// index of the waypoint she makes for; none for no leg), where what is found is told as it
	// is when planning; and the area in front of the ship, where it is told at the priorities
	// of the route monitoring mode - the safety contour is an alarm there. Range and bearing
	// are from the ship.
	[[nodiscard]] RouteMonitorCheck CheckRouteMonitoring(std::span<const Waypoint> route, std::optional<std::size_t> activeLeg,
		const OwnShipFix& fix, std::span<const alert::AlertSource> sources, const RouteMonitorCheckOptions& options = {});

	// One line for the leg, as S-421 `routeWaypointLegIssue` carries it:
	// `Alarm 1, Indication 2: Crossing safety contour; Crossing navigational hazard`.
	// Nothing for a clear leg.
	[[nodiscard]] std::optional<std::string> LegIssueSummary(const LegCheck& leg);
}
