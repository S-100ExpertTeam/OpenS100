#include "stdafx.h"
#include "RouteCheck.h"

#include "../Route/Corridor.h"

#include <algorithm>
#include <array>
#include <tuple>

namespace s100::route
{
	RouteCheckResult CheckRoute(std::span<const Waypoint> route, std::span<const alert::AlertSource> sources,
		const RouteCheckOptions& options)
	{
		RouteCheckResult result;
		// In the order they were first met, as the web keeps them.
		std::vector<std::tuple<std::string, std::string, std::string>> keys;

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

			LegCheck check;
			check.legIndex = leg.legIndex;
			check.alerts = alert::DetectAlerts(leg.ring, sources, detection);
			check.area = std::move(leg.ring);

			for (const alert::DetectedAlert& found : check.alerts)
			{
				const auto key = std::make_tuple(found.sourceId, found.featureId, found.reference);
				const auto seen = std::find(keys.begin(), keys.end(), key);
				if (seen == keys.end())
				{
					keys.push_back(key);
					result.alerts.push_back(found);
				}
				else if (found.priority < result.alerts[seen - keys.begin()].priority)
				{
					result.alerts[seen - keys.begin()] = found;
				}
			}
			result.legs.push_back(std::move(check));
		}

		std::stable_sort(result.alerts.begin(), result.alerts.end(),
			[](const alert::DetectedAlert& a, const alert::DetectedAlert& b) { return a.priority < b.priority; });
		result.highestPriority = alert::HighestAlertPriority(result.alerts);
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
