#include "stdafx.h"
#include "RouteCheck.h"

#include "../Route/Corridor.h"
#include "../Route/RouteMonitor.h"

#include <algorithm>
#include <array>
#include <tuple>

namespace s100::route
{
	namespace
	{
		using AlertKey = std::tuple<std::string, std::string, std::string>;

		// Once per feature and alert, in the order they were first met, the more urgent kept.
		void Merge(std::vector<alert::DetectedAlert>& all, std::vector<AlertKey>& keys, const std::vector<alert::DetectedAlert>& found)
		{
			for (const alert::DetectedAlert& one : found)
			{
				const AlertKey key = std::make_tuple(one.sourceId, one.featureId, one.reference);
				const auto seen = std::find(keys.begin(), keys.end(), key);
				if (seen == keys.end())
				{
					keys.push_back(key);
					all.push_back(one);
				}
				else if (one.priority < all[seen - keys.begin()].priority)
				{
					all[seen - keys.begin()] = one;
				}
			}
		}

		void Finish(RouteCheckResult& result)
		{
			std::stable_sort(result.alerts.begin(), result.alerts.end(),
				[](const alert::DetectedAlert& a, const alert::DetectedAlert& b) { return a.priority < b.priority; });
			result.highestPriority = alert::HighestAlertPriority(result.alerts);
		}
	}

	RouteMonitorCheck CheckRouteMonitoring(std::span<const Waypoint> route, std::optional<std::size_t> activeLeg,
		const OwnShipFix& fix, std::span<const alert::AlertSource> sources, const RouteMonitorCheckOptions& options)
	{
		RouteMonitorCheck monitor;
		std::vector<AlertKey> keys;

		alert::AlertDetectionOptions detection;
		detection.from = fix.position;
		detection.priorities = options.priorities;
		detection.hiddenViewingGroups = options.hiddenViewingGroups;
		detection.boundaryAlerts = options.boundaryAlerts;

		// Ahead of the ship first: what is met there and on a leg is kept at the priority it has under way.
		monitor.lookAhead = alert::LookAheadArea(fix.position, fix.cog, fix.sog, options.lookAhead);
		detection.mode = alert::AlertMode::RouteMonitor;
		monitor.ahead = alert::DetectAlerts(monitor.lookAhead, sources, detection);
		Merge(monitor.check.alerts, keys, monitor.ahead);

		detection.mode = alert::AlertMode::RoutePlan;
		for (LegCorridor& leg : RouteMonitorAreas(route, activeLeg))
		{
			if (leg.legIndex == 0 || leg.legIndex >= route.size() || !route[leg.legIndex].HasLeg())
			{
				continue;
			}
			LegCheck check;
			check.legIndex = leg.legIndex;
			check.alerts = alert::DetectAlerts(leg.ring, sources, detection);
			check.area = std::move(leg.ring);
			Merge(monitor.check.alerts, keys, check.alerts);
			monitor.check.legs.push_back(std::move(check));
		}
		Finish(monitor.check);
		return monitor;
	}

	RouteCheckResult CheckRoute(std::span<const Waypoint> route, std::span<const alert::AlertSource> sources,
		const RouteCheckOptions& options)
	{
		RouteCheckResult result;
		// In the order they were first met, as the web keeps them.
		std::vector<AlertKey> keys;

		RouteCorridor corridor = RouteCorridorOf(route);
		for (LegCorridor& leg : corridor.legs)
		{
			if (leg.legIndex == 0 || leg.legIndex >= route.size() || !route[leg.legIndex].HasLeg())
			{
				continue;
			}
			alert::AlertDetectionOptions detection;
			detection.mode = alert::AlertMode::RoutePlan;
			detection.from = route[leg.legIndex - 1].position;
			detection.priorities = options.priorities;
			detection.hiddenViewingGroups = options.hiddenViewingGroups;
			detection.boundaryAlerts = options.boundaryAlerts;

			LegCheck check;
			check.legIndex = leg.legIndex;
			check.alerts = alert::DetectAlerts(leg.ring, sources, detection);
			check.area = std::move(leg.ring);

			Merge(result.alerts, keys, check.alerts);
			result.legs.push_back(std::move(check));
		}

		Finish(result);
		return result;
	}

	std::optional<std::string> LegIssueSummary(const LegCheck& leg)
	{
		if (leg.alerts.empty())
		{
			return std::nullopt;
		}
		std::array<int, 4> counts{};
		std::vector<std::string> messages;
		for (const alert::DetectedAlert& found : leg.alerts)
		{
			counts[static_cast<std::size_t>(found.priority)]++;
			if (std::find(messages.begin(), messages.end(), found.message) == messages.end())
			{
				messages.push_back(found.message);
			}
		}
		std::string summary;
		for (std::size_t i = 0; i < counts.size(); i++)
		{
			if (counts[i] == 0)
			{
				continue;
			}
			if (!summary.empty())
			{
				summary += ", ";
			}
			summary += alert::AlertPriorityName(static_cast<alert::AlertPriority>(i));
			summary += " " + std::to_string(counts[i]);
		}
		summary += ": ";
		for (std::size_t i = 0; i < messages.size(); i++)
		{
			if (i > 0)
			{
				summary += "; ";
			}
			summary += messages[i];
		}
		return summary;
	}
}
