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

	// One line for the leg, as S-421 `routeWaypointLegIssue` carries it:
	// `Alarm 1, Indication 2: Crossing safety contour; Crossing navigational hazard`.
	// Nothing for a clear leg.
	[[nodiscard]] std::optional<std::string> LegIssueSummary(const LegCheck& leg);
}
